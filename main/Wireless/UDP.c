#include "UDP.h"

static const char *TAG = "UDP";

// 全局变量定义
udp_status_t udp_status = UDP_STATUS_DISCONNECTED;
udp_target_t target_ips[MAX_TARGET_IPS];
QueueHandle_t udp_receive_queue = NULL;
static int udp_socket = -1;
static TaskHandle_t udp_task_handle = NULL;
static SemaphoreHandle_t udp_mutex = NULL;

// 初始化UDP模块
esp_err_t udp_comm_init(void)
{
    ESP_LOGI(TAG, "Initializing UDP module");
    
    // 创建互斥锁
    udp_mutex = xSemaphoreCreateMutex();
    if (udp_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create mutex");
        return ESP_ERR_NO_MEM;
    }
    
    // 初始化目标IP列表
    memset(target_ips, 0, sizeof(target_ips));
    
    // 创建接收队列 - 增加队列大小以提高处理能力
    udp_receive_queue = xQueueCreate(20, sizeof(udp_packet_t));
    if (udp_receive_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create receive queue");
        vSemaphoreDelete(udp_mutex);
        return ESP_ERR_NO_MEM;
    }
    
    // 创建UDP socket
    udp_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (udp_socket < 0) {
        ESP_LOGE(TAG, "Failed to create socket: errno %d", errno);
        vQueueDelete(udp_receive_queue);
        vSemaphoreDelete(udp_mutex);
        return ESP_FAIL;
    }
    
    // 设置socket选项，允许地址重用
    int opt = 1;
    setsockopt(udp_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    // 启用广播接收
    int broadcast = 1;
    setsockopt(udp_socket, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));
    
    // 绑定socket到指定端口
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(UDP_PORT);
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    
    if (bind(udp_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        ESP_LOGE(TAG, "Failed to bind socket to port %d: errno %d (%s)", UDP_PORT, errno, strerror(errno));
        close(udp_socket);
        udp_socket = -1;
        vQueueDelete(udp_receive_queue);
        vSemaphoreDelete(udp_mutex);
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "Socket successfully bound to port %d", UDP_PORT);
    
    // 保持socket为阻塞模式，使用超时来控制
    
    // 创建UDP处理任务 - 增加栈空间，设置更高优先级
    if (xTaskCreate(udp_task, "udp_task", 8192, NULL, 5, &udp_task_handle) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create UDP task");
        close(udp_socket);
        udp_socket = -1;
        vQueueDelete(udp_receive_queue);
        vSemaphoreDelete(udp_mutex);
        return ESP_FAIL;
    }
    
    udp_status = UDP_STATUS_CONNECTED;
    ESP_LOGI(TAG, "UDP module initialized successfully on port %d", UDP_PORT);
    
    return ESP_OK;
}

// 反初始化UDP模块
esp_err_t udp_deinit(void)
{
    if (xSemaphoreTake(udp_mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
        udp_status = UDP_STATUS_DISCONNECTED;
        
        // 删除任务
        if (udp_task_handle != NULL) {
            vTaskDelete(udp_task_handle);
            udp_task_handle = NULL;
        }
        
        // 关闭socket
        if (udp_socket >= 0) {
            close(udp_socket);
            udp_socket = -1;
        }
        
        // 删除队列
        if (udp_receive_queue != NULL) {
            vQueueDelete(udp_receive_queue);
            udp_receive_queue = NULL;
        }
        
        // 删除互斥锁
        xSemaphoreGive(udp_mutex);
        vSemaphoreDelete(udp_mutex);
        udp_mutex = NULL;
        
        ESP_LOGI(TAG, "UDP module deinitialized");
        return ESP_OK;
    }
    
    ESP_LOGE(TAG, "Failed to deinitialize UDP module");
    return ESP_FAIL;
}

// 发送数据到指定IP和端口
esp_err_t udp_send_data(const uint8_t *data, size_t len, uint32_t target_ip, uint16_t target_port)
{
    if (udp_status != UDP_STATUS_CONNECTED || udp_socket < 0) {
        ESP_LOGE(TAG, "UDP not connected");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (data == NULL || len == 0) {
        ESP_LOGE(TAG, "Invalid data");
        return ESP_ERR_INVALID_ARG;
    }
    
    struct sockaddr_in dest_addr;
    memset(&dest_addr, 0, sizeof(dest_addr));
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(target_port);
    dest_addr.sin_addr.s_addr = target_ip;
    
    int sent_bytes = sendto(udp_socket, data, len, 0, 
                           (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    
    if (sent_bytes < 0) {
        ESP_LOGE(TAG, "Failed to send data: errno %d", errno);
        return ESP_FAIL;
    }
    
    char ip_str[16];
    addr_to_ip_str(target_ip, ip_str, sizeof(ip_str));
    ESP_LOGI(TAG, "Sent %d bytes to %s:%d", sent_bytes, ip_str, target_port);
    
    return ESP_OK;
}

// 广播数据到所有目标IP
esp_err_t udp_broadcast_data(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    
    // 使用广播地址发送到网络中的所有设备
    uint32_t broadcast_ip = ip_str_to_addr("255.255.255.255");
    esp_err_t result = udp_send_data(data, len, broadcast_ip, UDP_PORT);
    
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Broadcast sent to all devices on port %d", UDP_PORT);
    } else {
        ESP_LOGE(TAG, "Failed to send broadcast: %s", esp_err_to_name(result));
    }
    
    return result;
}

// 添加目标IP
esp_err_t udp_add_target_ip(const char *ip_str, uint16_t port)
{
    if (ip_str == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    uint32_t ip_addr = ip_str_to_addr(ip_str);
    if (ip_addr == 0) {
        ESP_LOGE(TAG, "Invalid IP address: %s", ip_str);
        return ESP_ERR_INVALID_ARG;
    }
    
    // 检查是否已存在
    for (int i = 0; i < MAX_TARGET_IPS; i++) {
        if (target_ips[i].enabled && target_ips[i].ip_addr == ip_addr && 
            target_ips[i].port == port) {
            ESP_LOGW(TAG, "IP %s:%d already exists", ip_str, port);
            return ESP_ERR_INVALID_ARG;
        }
    }
    
    // 找空位添加
    for (int i = 0; i < MAX_TARGET_IPS; i++) {
        if (!target_ips[i].enabled) {
            target_ips[i].ip_addr = ip_addr;
            target_ips[i].port = port;
            target_ips[i].enabled = true;
            ESP_LOGI(TAG, "Added target IP %s:%d", ip_str, port);
            return ESP_OK;
        }
    }
    
    ESP_LOGE(TAG, "Target IP list is full");
    return ESP_ERR_NO_MEM;
}

// 移除目标IP
esp_err_t udp_remove_target_ip(uint32_t ip_addr)
{
    for (int i = 0; i < MAX_TARGET_IPS; i++) {
        if (target_ips[i].enabled && target_ips[i].ip_addr == ip_addr) {
            target_ips[i].enabled = false;
            char ip_str[16];
            addr_to_ip_str(ip_addr, ip_str, sizeof(ip_str));
            ESP_LOGI(TAG, "Removed target IP %s", ip_str);
            return ESP_OK;
        }
    }
    
    return ESP_ERR_NOT_FOUND;
}

// 检查是否为目标IP
bool udp_is_target_ip(uint32_t ip_addr)
{
    for (int i = 0; i < MAX_TARGET_IPS; i++) {
        if (target_ips[i].enabled && target_ips[i].ip_addr == ip_addr) {
            return true;
        }
    }
    return false;
}

// 获取UDP状态
udp_status_t udp_get_status(void)
{
    return udp_status;
}

// UDP处理任务 - 优化版本
void udp_task(void *pvParameters)
{
    ESP_LOGI(TAG, "UDP task started on port %d", UDP_PORT);
    
    // 分配静态缓冲区，避免每次重新分配
    static char rx_buffer[UDP_BUFFER_SIZE];
    struct sockaddr_in source_addr;
    socklen_t socklen = sizeof(source_addr);
    uint32_t receive_count = 0;
    uint32_t timeout_count = 0;
    
    // 设置任务优先级最高，确保及时处理网络数据
    vTaskPrioritySet(NULL, 5);
    
    // 设置接收超时为100ms，提高响应速度
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 100000; // 100ms
    setsockopt(udp_socket, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    
    // 增加socket接收缓冲区大小
    int recv_buf_size = 64 * 1024; // 64KB
    setsockopt(udp_socket, SOL_SOCKET, SO_RCVBUF, &recv_buf_size, sizeof(recv_buf_size));
    
    while (udp_status == UDP_STATUS_CONNECTED) {
        // 重置socklen
        socklen = sizeof(source_addr);

        int len = recvfrom(udp_socket, rx_buffer, sizeof(rx_buffer) - 1, 0,
                          (struct sockaddr *)&source_addr, &socklen);
        
        if (len > 0) {
            receive_count++;
            uint32_t src_ip = source_addr.sin_addr.s_addr;
            uint16_t src_port = ntohs(source_addr.sin_port);
            
            // 确保字符串以null结尾
            rx_buffer[len] = '\0';
            
            // 创建数据包
            udp_packet_t packet;
            packet.src_ip = src_ip;
            packet.src_port = src_port;
            packet.data_len = len;
            memcpy(packet.data, rx_buffer, len);
            
            // 发送到队列，使用更短的超时时间
            if (xQueueSend(udp_receive_queue, &packet, pdMS_TO_TICKS(10)) != pdTRUE) {
                // 队列满时，使用覆盖方式发送最新数据
                xQueueOverwrite(udp_receive_queue, &packet);
                ESP_LOGW(TAG, "UDP receive queue full, overwriting with latest data");
            } else {
                char ip_str[16];
                addr_to_ip_str(src_ip, ip_str, sizeof(ip_str));
                ESP_LOGD(TAG, "[RX#%lu] Received %d bytes from %s:%d", receive_count, len, ip_str, src_port);
            }
        } else if (len < 0) {
            if (errno == EAGAIN || errno == ETIMEDOUT) {
                timeout_count++;
                // 减少状态打印频率，提高性能
                if (timeout_count % 200 == 0) {
                    ESP_LOGD(TAG, "UDP listening... (timeout #%lu, received %lu packets so far)", 
                             timeout_count, receive_count);
                }
            } else {
                ESP_LOGE(TAG, "recvfrom failed: errno %d (%s)", errno, strerror(errno));
                vTaskDelay(pdMS_TO_TICKS(100));
            }
        }
        // 移除不必要的延时，让任务尽可能快地处理数据
    }
    
    ESP_LOGI(TAG, "UDP task stopped. Total received: %lu packets", receive_count);
    vTaskDelete(NULL);
}

// IP地址字符串转数字
uint32_t ip_str_to_addr(const char *ip_str)
{
    if (ip_str == NULL) return 0;
    
    uint32_t addr = 0;
    int octet = 0;
    int octet_count = 0;
    
    for (int i = 0; ip_str[i] != '\0'; i++) {
        if (ip_str[i] == '.') {
            if (octet_count >= 3) return 0;
            addr = (addr << 8) | octet;
            octet = 0;
            octet_count++;
        } else if (ip_str[i] >= '0' && ip_str[i] <= '9') {
            octet = octet * 10 + (ip_str[i] - '0');
            if (octet > 255) return 0;
        } else {
            return 0;
        }
    }
    
    if (octet_count != 3) return 0;
    addr = (addr << 8) | octet;
    
    return htonl(addr);
}

// 数字IP地址转字符串
void addr_to_ip_str(uint32_t ip_addr, char *ip_str, size_t max_len)
{
    if (ip_str == NULL || max_len < 16) return;
    
    ip_addr = ntohl(ip_addr);
    snprintf(ip_str, max_len, "%lu.%lu.%lu.%lu", 
             (unsigned long)(ip_addr >> 24) & 0xFF,
             (unsigned long)(ip_addr >> 16) & 0xFF,
             (unsigned long)(ip_addr >> 8) & 0xFF,
             (unsigned long)ip_addr & 0xFF);
}