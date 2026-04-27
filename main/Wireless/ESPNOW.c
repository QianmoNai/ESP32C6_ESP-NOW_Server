#include "ESPNOW.h"
#include "Wireless.h"
#include "Serial.h"

static const char *TAG = "ESPNOW";

// 全局变量定义
espnow_status_t espnow_status = ESPNOW_STATUS_UNINITIALIZED;
espnow_peer_t espnow_peers[MAX_PEERS];
QueueHandle_t espnow_receive_queue = NULL;
static TaskHandle_t espnow_task_handle = NULL;
static SemaphoreHandle_t espnow_mutex = NULL;
static uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static const uint8_t serial_forward_mac[6] = {0x60, 0x55, 0xF9, 0x68, 0xA7, 0x80};
#define SLAVE_ONLINE_TIMEOUT_MS 500U

// 性能统计全局变量
static espnow_stats_t espnow_stats = {0};

// 从机控制状态全局变量
static slave_control_t slave_control = {0};
static uint8_t slave_macs[MAX_SLAVES][6] = {
    {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE0},
    {0x58, 0xE6, 0xC5, 0xC1, 0x4F, 0xC4},
    {0x58, 0xE6, 0xC5, 0xC1, 0x4E, 0x08},
    {0x58, 0xE6, 0xC5, 0xC1, 0x52, 0x64},
};

static bool espnow_is_mac_online(const uint8_t *mac_addr, uint32_t timeout_ms)
{
    if (mac_addr == NULL) {
        return false;
    }

    bool is_online = false;
    uint32_t current_time_ms = (uint32_t)(esp_timer_get_time() / 1000);

    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        ESP_LOGW(TAG, "Failed to take mutex when checking peer online state");
        return false;
    }

    for (int i = 0; i < MAX_PEERS; i++) {
        if (!espnow_peers[i].enabled) {
            continue;
        }

        if (memcmp(espnow_peers[i].mac_addr, mac_addr, 6) != 0) {
            continue;
        }

        uint32_t elapsed_ms = current_time_ms - espnow_peers[i].last_seen_time;
        is_online = (elapsed_ms <= timeout_ms);
        break;
    }

    xSemaphoreGive(espnow_mutex);
    return is_online;
}

bool espnow_are_slave1_and_slave2_online(void)
{
    return espnow_is_slave_online(1) && espnow_is_slave_online(2);
}

// 初始化ESP-NOW模块
esp_err_t espnow_comm_init(void)
{
    ESP_LOGI(TAG, "Initializing ESP-NOW module");
    
    // 创建互斥锁
    espnow_mutex = xSemaphoreCreateMutex();
    if (espnow_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create mutex");
        return ESP_ERR_NO_MEM;
    }
    
    // 初始化从机控制状态
    espnow_init_slave_control();
    
    // 初始化对等节点列表
    memset(espnow_peers, 0, sizeof(espnow_peers));
    
    // 创建接收队列
    espnow_receive_queue = xQueueCreate(ESPNOW_QUEUE_SIZE, sizeof(espnow_packet_t));
    if (espnow_receive_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create receive queue");
        vSemaphoreDelete(espnow_mutex);
        return ESP_ERR_NO_MEM;
    }
    
    // 初始化ESP-NOW
    espnow_status = ESPNOW_STATUS_INITIALIZING;
    esp_err_t ret = esp_now_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize ESP-NOW: %s", esp_err_to_name(ret));
        vQueueDelete(espnow_receive_queue);
        vSemaphoreDelete(espnow_mutex);
        espnow_status = ESPNOW_STATUS_ERROR;
        return ret;
    }
    
    // 注册发送回调函数
    ret = esp_now_register_send_cb(espnow_send_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register send callback: %s", esp_err_to_name(ret));
        esp_now_deinit();
        vQueueDelete(espnow_receive_queue);
        vSemaphoreDelete(espnow_mutex);
        espnow_status = ESPNOW_STATUS_ERROR;
        return ret;
    }
    
    // 注册接收回调函数
    ret = esp_now_register_recv_cb(espnow_recv_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register recv callback: %s", esp_err_to_name(ret));
        esp_now_unregister_send_cb();
        esp_now_deinit();
        vQueueDelete(espnow_receive_queue);
        vSemaphoreDelete(espnow_mutex);
        espnow_status = ESPNOW_STATUS_ERROR;
        return ret;
    }
    
    // 添加广播对等节点
    ret = espnow_add_peer(broadcast_mac);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add broadcast peer: %s", esp_err_to_name(ret));
        esp_now_unregister_send_cb();
        esp_now_unregister_recv_cb();
        esp_now_deinit();
        vQueueDelete(espnow_receive_queue);
        vSemaphoreDelete(espnow_mutex);
        espnow_status = ESPNOW_STATUS_ERROR;
        return ret;
    }
    
    // 创建ESP-NOW处理任务
    if (xTaskCreate(espnow_task, "espnow_task", 4096, NULL, 5, &espnow_task_handle) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create ESP-NOW task");
        esp_now_unregister_send_cb();
        esp_now_unregister_recv_cb();
        esp_now_deinit();
        vQueueDelete(espnow_receive_queue);
        vSemaphoreDelete(espnow_mutex);
        espnow_status = ESPNOW_STATUS_ERROR;
        return ESP_ERR_NO_MEM;
    }
    
    espnow_status = ESPNOW_STATUS_INITIALIZED;
    
    // 重置性能统计
    espnow_reset_stats();
    
    // 获取并打印设备MAC地址
    uint8_t device_mac[6];
    get_device_mac(device_mac);
    char mac_str[18];
    mac_to_str(device_mac, mac_str, sizeof(mac_str));
    ESP_LOGI(TAG, "ESP-NOW initialized successfully. Device MAC: %s", mac_str);
    
    return ESP_OK;
}

// 反初始化ESP-NOW模块
esp_err_t espnow_deinit(void)
{
    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        espnow_status = ESPNOW_STATUS_UNINITIALIZED;
        
        // 删除任务
        if (espnow_task_handle != NULL) {
            vTaskDelete(espnow_task_handle);
            espnow_task_handle = NULL;
        }
        
        // 移除所有对等节点
        espnow_remove_all_peers();
        
        // 反注册回调函数
        esp_now_unregister_send_cb();
        esp_now_unregister_recv_cb();
        
        // 反初始化ESP-NOW
        esp_now_deinit();
        
        // 删除队列
        if (espnow_receive_queue != NULL) {
            vQueueDelete(espnow_receive_queue);
            espnow_receive_queue = NULL;
        }
        
        // 删除互斥锁
        xSemaphoreGive(espnow_mutex);
        vSemaphoreDelete(espnow_mutex);
        espnow_mutex = NULL;
        
        ESP_LOGI(TAG, "ESP-NOW module deinitialized");
        return ESP_OK;
    }
    
    ESP_LOGE(TAG, "Failed to deinitialize ESP-NOW module");
    return ESP_FAIL;
}

// 发送数据到指定MAC地址
esp_err_t espnow_send_data(const uint8_t *data, size_t len, const uint8_t *dest_mac)
{
    if (espnow_status != ESPNOW_STATUS_INITIALIZED) {
        ESP_LOGE(TAG, "ESP-NOW not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (data == NULL || len == 0 || len > ESPNOW_DATA_MAXLEN) {
        ESP_LOGE(TAG, "Invalid data");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (dest_mac == NULL) {
        ESP_LOGE(TAG, "Invalid destination MAC address");
        return ESP_ERR_INVALID_ARG;
    }
    
    esp_err_t ret = esp_now_send(dest_mac, data, len);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send data: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // 更新统计信息
    espnow_stats.total_packets_sent++;
    espnow_stats.total_bytes_sent += len;
    
    char mac_str[18];
    mac_to_str(dest_mac, mac_str, sizeof(mac_str));
    ESP_LOGI(TAG, "Sent %d bytes to %s", len, mac_str);
    
    return ESP_OK;
}

// 广播数据到所有设备
esp_err_t espnow_broadcast_data(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0 || len > ESPNOW_DATA_MAXLEN) {
        ESP_LOGE(TAG, "[TX-ERROR] 无效的数据参数: data=%p, len=%d (最大: %d)", 
                 data, (int)len, ESPNOW_DATA_MAXLEN);
        return ESP_ERR_INVALID_ARG;
    }
    
    // 打印当前WiFi信道用于调试
    uint8_t current_channel = get_current_wifi_channel();
    
    // 打印数据内容（前32字节）
    ESP_LOGI(TAG, "[TX-BROADCAST] 信道: %d, 长度: %d字节", current_channel, (int)len);
    
    // 打印数据内容的十六进制格式
    printf("[TX-DATA] ");
    for (int i = 0; i < len && i < 32; i++) {
        printf("%02X ", data[i]);
        if ((i + 1) % 16 == 0) printf("\n[TX-DATA] ");
    }
    if (len > 32) printf("... (共%d字节)", (int)len);
    printf("\n");
    
    // 打印数据内容的字符串格式（如果是可打印字符）
    printf("[TX-STR] ");
    for (int i = 0; i < len && i < 64; i++) {
        if (data[i] >= 32 && data[i] <= 126) {
            printf("%c", data[i]);
        } else {
            printf(".");
        }
    }
    if (len > 64) printf("...");
    printf("\n");
    
    esp_err_t result = espnow_send_data(data, len, broadcast_mac);
    
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "[TX-BROADCAST] 广播发送成功 (信道: %d)", current_channel);
    } else {
        ESP_LOGE(TAG, "[TX-BROADCAST] 广播发送失败 (信道: %d, 错误: %s)", 
                 current_channel, esp_err_to_name(result));
    }
    
    return result;
}

// 添加对等节点
esp_err_t espnow_add_peer(const uint8_t *mac_addr)
{
    if (mac_addr == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to take mutex");
        return ESP_ERR_TIMEOUT;
    }
    
    // 检查是否已存在
    for (int i = 0; i < MAX_PEERS; i++) {
        if (espnow_peers[i].enabled && memcmp(espnow_peers[i].mac_addr, mac_addr, 6) == 0) {
            ESP_LOGW(TAG, "Peer already exists");
            xSemaphoreGive(espnow_mutex);
            return ESP_ERR_INVALID_ARG;
        }
    }
    
    // 找空位添加
    int peer_idx = -1;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (!espnow_peers[i].enabled) {
            peer_idx = i;
            break;
        }
    }
    
    if (peer_idx == -1) {
        ESP_LOGE(TAG, "Peer list is full");
        xSemaphoreGive(espnow_mutex);
        return ESP_ERR_NO_MEM;
    }
    
    // 添加到ESP-NOW
    esp_now_peer_info_t peer_info = {0};
    memcpy(peer_info.peer_addr, mac_addr, 6);
    peer_info.channel = get_current_wifi_channel();  // 动态获取当前WiFi信道
    peer_info.ifidx = ESP_IF_WIFI_STA;
    peer_info.encrypt = false;
    
    esp_err_t ret = esp_now_add_peer(&peer_info);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add peer: %s", esp_err_to_name(ret));
        xSemaphoreGive(espnow_mutex);
        return ret;
    }
    
    // 更新本地对等节点列表
    memcpy(espnow_peers[peer_idx].mac_addr, mac_addr, 6);
    espnow_peers[peer_idx].status = ESPNOW_PEER_INITIALIZED;
    espnow_peers[peer_idx].last_seen_time = esp_timer_get_time() / 1000;
    espnow_peers[peer_idx].send_success_count = 0;
    espnow_peers[peer_idx].send_fail_count = 0;
    espnow_peers[peer_idx].enabled = true;
    
    char mac_str[18];
    mac_to_str(mac_addr, mac_str, sizeof(mac_str));
    ESP_LOGI(TAG, "Added peer %s on channel %d", mac_str, get_current_wifi_channel());
    
    xSemaphoreGive(espnow_mutex);
    return ESP_OK;
}

// 移除对等节点
esp_err_t espnow_remove_peer(const uint8_t *mac_addr)
{
    if (mac_addr == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to take mutex");
        return ESP_ERR_TIMEOUT;
    }
    
    // 查找并移除对等节点
    for (int i = 0; i < MAX_PEERS; i++) {
        if (espnow_peers[i].enabled && memcmp(espnow_peers[i].mac_addr, mac_addr, 6) == 0) {
            // 从ESP-NOW移除
            esp_err_t ret = esp_now_del_peer(mac_addr);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to remove peer: %s", esp_err_to_name(ret));
                xSemaphoreGive(espnow_mutex);
                return ret;
            }
            
            // 更新本地对等节点列表
            espnow_peers[i].enabled = false;
            
            char mac_str[18];
            mac_to_str(mac_addr, mac_str, sizeof(mac_str));
            ESP_LOGI(TAG, "Removed peer %s", mac_str);
            
            xSemaphoreGive(espnow_mutex);
            return ESP_OK;
        }
    }
    
    xSemaphoreGive(espnow_mutex);
    return ESP_ERR_NOT_FOUND;
}

// 移除所有对等节点
esp_err_t espnow_remove_all_peers(void)
{
    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to take mutex");
        return ESP_ERR_TIMEOUT;
    }
    
    // 移除所有对等节点
    for (int i = 0; i < MAX_PEERS; i++) {
        if (espnow_peers[i].enabled) {
            esp_now_del_peer(espnow_peers[i].mac_addr);
            espnow_peers[i].enabled = false;
        }
    }
    
    ESP_LOGI(TAG, "Removed all peers");
    
    xSemaphoreGive(espnow_mutex);
    return ESP_OK;
}

// 更新所有对等节点的信道（当WiFi信道改变时调用）
esp_err_t espnow_update_peer_channels(void)
{
    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to take mutex");
        return ESP_ERR_TIMEOUT;
    }
    
    uint8_t current_channel = get_current_wifi_channel();
    ESP_LOGI(TAG, "Updating all peers to channel %d", current_channel);
    
    // 遍历所有对等节点，更新其信道配置
    for (int i = 0; i < MAX_PEERS; i++) {
        if (espnow_peers[i].enabled) {
            // 先移除旧的对等节点
            esp_err_t ret = esp_now_del_peer(espnow_peers[i].mac_addr);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Failed to remove peer %02X:%02X:%02X:%02X:%02X:%02X: %s", 
                         espnow_peers[i].mac_addr[0], espnow_peers[i].mac_addr[1], 
                         espnow_peers[i].mac_addr[2], espnow_peers[i].mac_addr[3],
                         espnow_peers[i].mac_addr[4], espnow_peers[i].mac_addr[5],
                         esp_err_to_name(ret));
                continue;
            }
            
            // 重新添加对等节点，使用新的信道
            esp_now_peer_info_t peer_info = {0};
            memcpy(peer_info.peer_addr, espnow_peers[i].mac_addr, 6);
            peer_info.channel = current_channel;
            peer_info.ifidx = ESP_IF_WIFI_STA;
            peer_info.encrypt = false;
            
            ret = esp_now_add_peer(&peer_info);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to re-add peer %02X:%02X:%02X:%02X:%02X:%02X on channel %d: %s", 
                         espnow_peers[i].mac_addr[0], espnow_peers[i].mac_addr[1], 
                         espnow_peers[i].mac_addr[2], espnow_peers[i].mac_addr[3],
                         espnow_peers[i].mac_addr[4], espnow_peers[i].mac_addr[5],
                         current_channel, esp_err_to_name(ret));
                // 标记为禁用
                espnow_peers[i].enabled = false;
            } else {
                ESP_LOGD(TAG, "Updated peer %02X:%02X:%02X:%02X:%02X:%02X to channel %d", 
                         espnow_peers[i].mac_addr[0], espnow_peers[i].mac_addr[1], 
                         espnow_peers[i].mac_addr[2], espnow_peers[i].mac_addr[3],
                         espnow_peers[i].mac_addr[4], espnow_peers[i].mac_addr[5],
                         current_channel);
            }
        }
    }
    
    xSemaphoreGive(espnow_mutex);
    return ESP_OK;
}

// 检查是否为对等节点
bool espnow_is_peer(const uint8_t *mac_addr)
{
    if (mac_addr == NULL) {
        return false;
    }
    
    for (int i = 0; i < MAX_PEERS; i++) {
        if (espnow_peers[i].enabled && memcmp(espnow_peers[i].mac_addr, mac_addr, 6) == 0) {
            return true;
        }
    }
    return false;
}

// 获取ESP-NOW状态
espnow_status_t espnow_get_status(void)
{
    return espnow_status;
}

// 获取对等节点数量
size_t espnow_get_peer_count(void)
{
    size_t count = 0;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (espnow_peers[i].enabled) {
            count++;
        }
    }
    return count;
}

// 获取对等节点列表
void espnow_get_peer_list(espnow_peer_t **peer_list, size_t *peer_count)
{
    if (peer_list != NULL) {
        *peer_list = espnow_peers;
    }
    if (peer_count != NULL) {
        *peer_count = espnow_get_peer_count();
    }
}

// ESP-NOW发送回调函数
void espnow_send_cb(const uint8_t *mac_addr, esp_now_send_status_t status)
{
    char mac_str[18];
    mac_to_str(mac_addr, mac_str, sizeof(mac_str));
    
    if (status == ESP_NOW_SEND_SUCCESS) {
        ESP_LOGI(TAG, "[TX-SUCCESS] 发送到 %s 成功", mac_str);
        espnow_stats.send_success_count++;
    } else {
        ESP_LOGE(TAG, "[TX-FAIL] 发送到 %s 失败 (状态: %d)", mac_str, status);
        espnow_stats.send_fail_count++;
    }
    
    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        // 查找对应的对等节点并更新统计信息
        for (int i = 0; i < MAX_PEERS; i++) {
            if (espnow_peers[i].enabled && memcmp(espnow_peers[i].mac_addr, mac_addr, 6) == 0) {
                if (status == ESP_NOW_SEND_SUCCESS) {
                    espnow_peers[i].send_success_count++;
                } else {
                    espnow_peers[i].send_fail_count++;
                }
                
                // 计算成功率
                uint32_t total = espnow_peers[i].send_success_count + espnow_peers[i].send_fail_count;
                float success_rate = total > 0 ? (float)espnow_peers[i].send_success_count / total * 100 : 0;
                
                ESP_LOGD(TAG, "[STATS] %s - 成功: %lu, 失败: %lu, 成功率: %.1f%%", 
                         mac_str, espnow_peers[i].send_success_count, 
                         espnow_peers[i].send_fail_count, success_rate);
                break;
            }
        }
        xSemaphoreGive(espnow_mutex);
    }
}

// ESP-NOW接收回调函数
void espnow_recv_cb(const esp_now_recv_info_t *recv_info, const uint8_t *data, int data_len)
{
    char mac_str[18];
    mac_to_str(recv_info->src_addr, mac_str, sizeof(mac_str));
    
    if (data == NULL || data_len <= 0 || data_len > ESPNOW_DATA_MAXLEN) {
        ESP_LOGE(TAG, "[RX-ERROR] 来自 %s 的数据无效: data=%p, len=%d", 
                 mac_str, data, data_len);
        return;
    }
    
    // 获取当前时间戳
    int64_t timestamp = esp_timer_get_time() / 1000;
    
    ESP_LOGI(TAG, "[RX-PACKET] 来源: %s, 长度: %d字节, RSSI: %d, 时间: %lldms", 
             mac_str, data_len, recv_info->rx_ctrl->rssi, timestamp);
    
    // 更新统计信息
    espnow_stats.total_packets_recv++;
    espnow_stats.total_bytes_recv += data_len;
    
    // 更新RSSI统计
    if (espnow_stats.min_rssi == 0 || recv_info->rx_ctrl->rssi < espnow_stats.min_rssi) {
        espnow_stats.min_rssi = recv_info->rx_ctrl->rssi;
    }
    if (recv_info->rx_ctrl->rssi > espnow_stats.max_rssi) {
        espnow_stats.max_rssi = recv_info->rx_ctrl->rssi;
    }
    
    // 计算平均RSSI
    if (espnow_stats.total_packets_recv > 0) {
        espnow_stats.avg_rssi = (espnow_stats.avg_rssi * (espnow_stats.total_packets_recv - 1) + 
                               recv_info->rx_ctrl->rssi) / espnow_stats.total_packets_recv;
    }
    
    // 打印数据内容的十六进制格式
    printf("[RX-DATA] ");
    for (int i = 0; i < data_len && i < 32; i++) {
        printf("%02X ", data[i]);
        if ((i + 1) % 16 == 0) printf("\n[RX-DATA] ");
    }
    if (data_len > 32) printf("... (共%d字节)", data_len);
    printf("\n");
    
    // 打印数据内容的字符串格式（如果是可打印字符）
    printf("[RX-STR] ");
    for (int i = 0; i < data_len && i < 64; i++) {
        if (data[i] >= 32 && data[i] <= 126) {
            printf("%c", data[i]);
        } else {
            printf(".");
        }
    }
    if (data_len > 64) printf("...");
    printf("\n");
    
    // 来自 MAC: 60:55:F9:68:A7:80 的数据只入队给接收任务串口转发，不再修改从机状态。
    if (memcmp(recv_info->src_addr, serial_forward_mac, 6) == 0) {
        ESP_LOGI(TAG, "[RX-FORWARD] 来自 %s 的数据将仅通过串口转发", mac_str);
    }
    
    // 创建数据包
    espnow_packet_t packet;
    memcpy(packet.src_mac, recv_info->src_addr, 6);
    packet.data_len = data_len;
    memcpy(packet.data, data, data_len);
    packet.rssi = recv_info->rx_ctrl->rssi;
    
    // 发送到队列
    if (xQueueSend(espnow_receive_queue, &packet, pdMS_TO_TICKS(10)) != pdTRUE) {
        // 队列满时，使用覆盖方式发送最新数据
        xQueueOverwrite(espnow_receive_queue, &packet);
        ESP_LOGW(TAG, "[RX-WARNING] 接收队列已满，覆盖旧数据");
        espnow_stats.queue_full_count++;
    } else {
        ESP_LOGD(TAG, "[RX-QUEUE] 数据已加入接收队列");
    }
    
    // 更新对等节点信息
    bool peer_found = false;
    if (xSemaphoreTake(espnow_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        for (int i = 0; i < MAX_PEERS; i++) {
            if (espnow_peers[i].enabled && memcmp(espnow_peers[i].mac_addr, recv_info->src_addr, 6) == 0) {
                espnow_peers[i].last_seen_time = timestamp;
                peer_found = true;
                ESP_LOGD(TAG, "[RX-PEER] 更新对等节点 %s 的最后见到时间", mac_str);
                break;
            }
        }
        xSemaphoreGive(espnow_mutex);
    }
    
    // 如果是新的对等节点，自动添加
    if (!peer_found) {
        ESP_LOGI(TAG, "[RX-NEW] 发现新的对等节点 %s，尝试添加", mac_str);
        esp_err_t ret = espnow_add_peer(recv_info->src_addr);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "[RX-NEW] 成功添加新对等节点 %s", mac_str);
        } else {
            ESP_LOGE(TAG, "[RX-NEW] 添加新对等节点失败: %s", esp_err_to_name(ret));
        }
    }
}

// ESP-NOW处理任务
void espnow_task(void *pvParameters)
{
    ESP_LOGI(TAG, "ESP-NOW task started");
    
    espnow_packet_t received_packet;
    uint32_t receive_count = 0;
    uint32_t last_stats_time = xTaskGetTickCount();
    uint32_t last_detailed_stats_time = xTaskGetTickCount();
    
    while (espnow_status == ESPNOW_STATUS_INITIALIZED) {
        // 检查接收队列中的数据
        while (xQueueReceive(espnow_receive_queue, &received_packet, pdMS_TO_TICKS(200)) == pdTRUE) {
            char src_mac[18];
            mac_to_str(received_packet.src_mac, src_mac, sizeof(src_mac));
            
            receive_count++;
            if (memcmp(received_packet.src_mac, serial_forward_mac, 6) == 0) {
                if (received_packet.data_len == 1 && received_packet.data[0] == 0xA4) {
                    uint8_t reply[4] = {0};
                    espnow_get_all_slave_online_states(reply, sizeof(reply));
                    ESP_LOGI(TAG, "[RX-REPLY#%lu] Received A4 from %s, reply via ESPNOW=%02X %02X %02X %02X",
                             receive_count, src_mac, reply[0], reply[1], reply[2], reply[3]);
                    esp_err_t ret = espnow_send_data(reply, sizeof(reply), received_packet.src_mac);
                    if (ret != ESP_OK) {
                        ESP_LOGW(TAG, "[RX-REPLY] Failed to send A4 reply to %s: %s",
                                 src_mac, esp_err_to_name(ret));
                    } else {
                        ESP_LOGI(TAG, "[RX-REPLY] Sent 4 byte reply %02X %02X %02X %02X to %s via ESPNOW",
                                 reply[0], reply[1], reply[2], reply[3], src_mac);
                    }
                    continue;
                }

                ESP_LOGI(TAG, "[RX-FORWARD#%lu] Forwarding %d bytes from %s to serial",
                         receive_count, (int)received_packet.data_len, src_mac);
                if (Serial_Get_Status() == SERIAL_STATUS_INITIALIZED) {
                    Serial_Write(received_packet.data, received_packet.data_len);
                } else {
                    ESP_LOGW(TAG, "[RX-FORWARD] Serial not initialized, dropping packet from %s", src_mac);
                }
                continue;
            }

            ESP_LOGI(TAG, "[RX#%lu] Received %d bytes from %s (RSSI: %d)", 
                     receive_count, (int)received_packet.data_len, src_mac, received_packet.rssi);
            
            // 打印接收到的数据内容
            for (int i = 0; i < received_packet.data_len && i < 100; i++) {
                printf("%c", received_packet.data[i]);
            }
            printf("\n");
        }
        
        // 每30秒输出一次简单统计信息
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_stats_time) >= (30 * configTICK_RATE_HZ)) {
            ESP_LOGI(TAG, "[STATS] 最近30秒接收了 %lu 个数据包", receive_count);
            receive_count = 0;
            last_stats_time = current_time;
        }
        
        // 每2分钟输出一次详细统计信息
        if ((current_time - last_detailed_stats_time) >= (120 * configTICK_RATE_HZ)) {
            ESP_LOGI(TAG, "[STATS] 输出详细性能统计...");
            espnow_print_stats();
            last_detailed_stats_time = current_time;
        }
        
        // 短暂延时，让出CPU时间给其他任务
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    ESP_LOGI(TAG, "ESP-NOW task stopped");
    vTaskDelete(NULL);
}

// MAC地址转字符串
void mac_to_str(const uint8_t *mac, char *str, size_t max_len)
{
    if (mac == NULL || str == NULL || max_len < 18) {
        return;
    }
    
    snprintf(str, max_len, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

// 字符串转MAC地址
esp_err_t str_to_mac(const char *str, uint8_t *mac)
{
    if (str == NULL || mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    int values[6];
    if (sscanf(str, "%X:%X:%X:%X:%X:%X", 
               &values[0], &values[1], &values[2], 
               &values[3], &values[4], &values[5]) != 6) {
        return ESP_ERR_INVALID_ARG;
    }
    
    for (int i = 0; i < 6; i++) {
        if (values[i] < 0 || values[i] > 255) {
            return ESP_ERR_INVALID_ARG;
        }
        mac[i] = (uint8_t)values[i];
    }
    
    return ESP_OK;
}

// 获取设备MAC地址
void get_device_mac(uint8_t *mac)
{
    if (mac == NULL) {
        return;
    }
    
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
}

// 重置性能统计
void espnow_reset_stats(void)
{
    memset(&espnow_stats, 0, sizeof(espnow_stats));
    espnow_stats.start_time_ms = esp_timer_get_time() / 1000;
    espnow_stats.min_rssi = 0;
    espnow_stats.max_rssi = -127;
    ESP_LOGI(TAG, "[STATS] 性能统计已重置");
}

// 获取性能统计
void espnow_get_stats(espnow_stats_t *stats)
{
    if (stats != NULL) {
        memcpy(stats, &espnow_stats, sizeof(espnow_stats));
    }
}

// 打印性能统计
void espnow_print_stats(void)
{
    uint32_t runtime_ms = (esp_timer_get_time() / 1000) - espnow_stats.start_time_ms;
    float runtime_sec = runtime_ms / 1000.0f;
    
    printf("\n========== ESP-NOW 性能统计 ==========\n");
    printf("运行时间: %.2f 秒\n", runtime_sec);
    printf("发送统计:\n");
    printf("  总包数: %lu\n", espnow_stats.total_packets_sent);
    printf("  总字节数: %lu\n", espnow_stats.total_bytes_sent);
    printf("  成功数: %lu\n", espnow_stats.send_success_count);
    printf("  失败数: %lu\n", espnow_stats.send_fail_count);
    
    if (espnow_stats.send_success_count + espnow_stats.send_fail_count > 0) {
        float success_rate = (float)espnow_stats.send_success_count / 
                           (espnow_stats.send_success_count + espnow_stats.send_fail_count) * 100;
        printf("  成功率: %.1f%%\n", success_rate);
    }
    
    if (runtime_sec > 0) {
        printf("  发送速率: %.1f 包/秒\n", espnow_stats.total_packets_sent / runtime_sec);
        printf("  发送速率: %.1f 字节/秒\n", espnow_stats.total_bytes_sent / runtime_sec);
    }
    
    printf("接收统计:\n");
    printf("  总包数: %lu\n", espnow_stats.total_packets_recv);
    printf("  总字节数: %lu\n", espnow_stats.total_bytes_recv);
    
    if (runtime_sec > 0) {
        printf("  接收速率: %.1f 包/秒\n", espnow_stats.total_packets_recv / runtime_sec);
        printf("  接收速率: %.1f 字节/秒\n", espnow_stats.total_bytes_recv / runtime_sec);
    }
    
    printf("RSSI统计:\n");
    printf("  最小值: %d dBm\n", espnow_stats.min_rssi);
    printf("  最大值: %d dBm\n", espnow_stats.max_rssi);
    printf("  平均值: %.1f dBm\n", espnow_stats.avg_rssi);
    
    printf("其他统计:\n");
    printf("  队列满次数: %lu\n", espnow_stats.queue_full_count);
    printf("  当前对等节点数: %d\n", (int)espnow_get_peer_count());
    
    // 打印对等节点详情
    espnow_peer_t *peer_list;
    size_t peer_count;
    espnow_get_peer_list(&peer_list, &peer_count);
    
    if (peer_count > 0) {
        printf("对等节点详情:\n");
        for (int i = 0; i < MAX_PEERS; i++) {
            if (espnow_peers[i].enabled) {
                char mac_str[18];
                mac_to_str(espnow_peers[i].mac_addr, mac_str, sizeof(mac_str));
                printf("  %s - 发送成功: %lu, 发送失败: %lu, 最后见到: %lu ms\n",
                       mac_str, espnow_peers[i].send_success_count,
                       espnow_peers[i].send_fail_count, espnow_peers[i].last_seen_time);
            }
        }
    }
    
    printf("=========================================\n\n");
}

// 获取当前WiFi信道
uint8_t get_current_wifi_channel(void)
{
    wifi_second_chan_t second_chan;
    uint8_t primary_chan;
    esp_err_t ret = esp_wifi_get_channel(&primary_chan, &second_chan);
    if (ret == ESP_OK) {
        ESP_LOGD(TAG, "Current WiFi channel: %d", primary_chan);
        return primary_chan;
    } else {
        ESP_LOGE(TAG, "Failed to get WiFi channel: %s", esp_err_to_name(ret));
        return ESPNOW_DEFAULT_CHANNEL; // 返回默认信道
    }
}

// ==================== 从机控制状态函数实现 ====================

esp_err_t espnow_set_slave_mac(uint8_t slave_id, const uint8_t *mac_addr)
{
    if (slave_id < 1 || slave_id > MAX_SLAVES) {
        ESP_LOGE(TAG, "无效的从机ID: %d (有效范围: 1-%d)", slave_id, MAX_SLAVES);
        return ESP_ERR_INVALID_ARG;
    }

    if (mac_addr == NULL) {
        ESP_LOGE(TAG, "从机 %d MAC地址为空", slave_id);
        return ESP_ERR_INVALID_ARG;
    }

    memcpy(slave_macs[slave_id - 1], mac_addr, 6);
    ESP_LOGI(TAG, "从机 %d MAC设置为: %02X:%02X:%02X:%02X:%02X:%02X",
             slave_id,
             mac_addr[0], mac_addr[1], mac_addr[2],
             mac_addr[3], mac_addr[4], mac_addr[5]);
    return ESP_OK;
}

const uint8_t *espnow_get_slave_mac(uint8_t slave_id)
{
    if (slave_id < 1 || slave_id > MAX_SLAVES) {
        ESP_LOGE(TAG, "无效的从机ID: %d (有效范围: 1-%d)", slave_id, MAX_SLAVES);
        return NULL;
    }

    return slave_macs[slave_id - 1];
}

uint8_t espnow_find_slave_id_by_mac(const uint8_t *mac_addr)
{
    if (mac_addr == NULL) {
        return 0;
    }

    for (uint8_t i = 0; i < MAX_SLAVES; i++) {
        if (memcmp(slave_macs[i], mac_addr, 6) == 0) {
            return i + 1;
        }
    }

    return 0;
}

bool espnow_is_slave_online(uint8_t slave_id)
{
    const uint8_t *slave_mac = espnow_get_slave_mac(slave_id);
    return espnow_is_mac_online(slave_mac, SLAVE_ONLINE_TIMEOUT_MS);
}

void espnow_get_all_slave_online_states(uint8_t *states, size_t len)
{
    if (states == NULL || len < MAX_SLAVES) {
        ESP_LOGE(TAG, "在线状态输出缓冲区无效: states=%p, len=%d", states, (int)len);
        return;
    }

    for (uint8_t i = 0; i < MAX_SLAVES; i++) {
        states[i] = espnow_is_slave_online(i + 1) ? 0x01 : 0x00;
    }
}

// 初始化从机控制状态
void espnow_init_slave_control(void)
{
    memset(&slave_control, 0, sizeof(slave_control));
    // 默认所有从机状态为0
    for (int i = 0; i < MAX_SLAVES; i++) {
        slave_control.slave_status[i] = 0;
    }
    ESP_LOGI(TAG, "从机控制状态已初始化，默认状态: 0000");
}

// 设置指定从机的状态
void espnow_set_slave_status(uint8_t slave_id, uint8_t status)
{
    if (slave_id < 1 || slave_id > MAX_SLAVES) {
        ESP_LOGE(TAG, "无效的从机ID: %d (有效范围: 1-%d)", slave_id, MAX_SLAVES);
        return;
    }
    
    if (status > 9) {
        ESP_LOGW(TAG, "从机状态值 %d 超出范围(0-9)，将自动取模", status);
        status = status % 10;
    }
    
    slave_control.slave_status[slave_id - 1] = status;
    
    ESP_LOGI(TAG, "从机 %d 状态已设置为: %d", slave_id, status);
    ESP_LOGI(TAG, "当前所有从机状态: %d%d%d%d", 
             slave_control.slave_status[0],
             slave_control.slave_status[1],
             slave_control.slave_status[2],
             slave_control.slave_status[3]);
}

// 获取指定从机的状态
uint8_t espnow_get_slave_status(uint8_t slave_id)
{
    if (slave_id < 1 || slave_id > MAX_SLAVES) {
        ESP_LOGE(TAG, "无效的从机ID: %d (有效范围: 1-%d)", slave_id, MAX_SLAVES);
        return 0;
    }
    
    return slave_control.slave_status[slave_id - 1];
}

// 获取所有从机状态字符串
void espnow_get_all_slave_status(char *status_str)
{
    if (status_str == NULL) {
        return;
    }
    
    // 使用字符常量 '0'-'9' 来避免格式化警告
    status_str[0] = '0' + slave_control.slave_status[0];
    status_str[1] = '0' + slave_control.slave_status[1];
    status_str[2] = '0' + slave_control.slave_status[2];
    status_str[3] = '0' + slave_control.slave_status[3];
    status_str[4] = '\0';
}

// 设置所有从机状态
void espnow_set_all_slave_status(const char *status_str)
{
    if (status_str == NULL || strlen(status_str) < 4) {
        ESP_LOGE(TAG, "无效的状态字符串，需要4位数字");
        return;
    }
    
    for (int i = 0; i < MAX_SLAVES; i++) {
        char c = status_str[i];
        if (c >= '0' && c <= '9') {
            slave_control.slave_status[i] = c - '0';
        } else {
            ESP_LOGW(TAG, "状态字符串第 %d 位无效: '%c'，使用默认值 0", i + 1, c);
            slave_control.slave_status[i] = 0;
        }
    }
    
    ESP_LOGI(TAG, "所有从机状态已设置为: %d%d%d%d",
             slave_control.slave_status[0],
             slave_control.slave_status[1],
             slave_control.slave_status[2],
             slave_control.slave_status[3]);
}

// 切换指定从机的状态 (0 <-> 1)
void espnow_toggle_slave_status(uint8_t slave_id)
{
    if (slave_id < 1 || slave_id > MAX_SLAVES) {
        ESP_LOGE(TAG, "无效的从机ID: %d (有效范围: 1-%d)", slave_id, MAX_SLAVES);
        return;
    }
    
    // 切换状态：0变1，非0变0
    uint8_t current_status = slave_control.slave_status[slave_id - 1];
    uint8_t new_status = (current_status == 0) ? 1 : 0;
    slave_control.slave_status[slave_id - 1] = new_status;
    
    ESP_LOGI(TAG, "[TOGGLE] 从机 %d 状态切换: %d -> %d", slave_id, current_status, new_status);
    ESP_LOGI(TAG, "当前所有从机状态: %d%d%d%d", 
             slave_control.slave_status[0],
             slave_control.slave_status[1],
             slave_control.slave_status[2],
             slave_control.slave_status[3]);
}
