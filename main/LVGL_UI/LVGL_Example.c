#include "LVGL_Example.h"
#include "UDP.h"
#include "ESPNOW.h"
#include "Serial.h"

// ESP-NOW状态显示UI相关变量
lv_obj_t *wifi_status_label;  // 保留变量名以避免修改太多代码
lv_obj_t *wifi_ssid_label;    // 将显示MAC地址
lv_obj_t *wifi_ip_label;      // 将显示信道

// UDP状态显示UI相关变量
lv_obj_t *slave1_label;
lv_obj_t *slave2_label;
lv_obj_t *slave3_label;
lv_obj_t *slave4_label;

// 性能统计显示UI相关变量
lv_obj_t *stats_sent_label;
lv_obj_t *stats_recv_label;
lv_obj_t *stats_success_label;
lv_obj_t *stats_rssi_label;

// UDP统计变量
static char slave1_data[64] = "--";
static char slave2_data[64] = "--";
static char slave3_data[64] = "--";
static char slave4_data[64] = "--";

// 状态跟踪变量
static bool slave1_status = false;
static bool slave2_status = false;
static bool slave3_status = false;
static bool slave4_status = false;
static uint32_t slave1_last_send_time = 0;
static uint32_t slave2_last_send_time = 0;
static uint32_t slave3_last_send_time = 0;
static uint32_t slave4_last_send_time = 0;
static uint32_t slave1_last_recv_time = 0;
static uint32_t slave2_last_recv_time = 0;
static uint32_t slave3_last_recv_time = 0;
static uint32_t slave4_last_recv_time = 0;

// 函数声明
static void update_wifi_status_timer_cb(lv_timer_t * t);
static void update_udp_status_timer_cb(lv_timer_t * t);

void Lvgl_Example1(void){
  // 创建ESP-NOW和设备状态显示界面
  wifi_status_ui_create(lv_scr_act());
  udp_status_ui_create(lv_scr_act());
}

// 简单的WiFi状态显示UI实现 - 添加颜色美化
void wifi_status_ui_create(lv_obj_t *parent)
{
    // 创建ESP-NOW区域标题
    lv_obj_t *wifi_title = lv_label_create(parent);
    lv_label_set_text(wifi_title, "ESP-NOW Status");
    lv_obj_set_style_text_font(wifi_title, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(wifi_title, lv_color_hex(0x2E7D32), 0);  // 深绿色
    lv_obj_align(wifi_title, LV_ALIGN_TOP_MID, 0, 10);
    
    // 创建WiFi状态标签
    wifi_status_label = lv_label_create(parent);
    lv_label_set_text(wifi_status_label, "Status: Initializing...");
    lv_obj_set_style_text_color(wifi_status_label, lv_color_hex(0x1B5E20), 0);  // 深绿色
    lv_obj_align(wifi_status_label, LV_ALIGN_TOP_MID, 0, 40);
    
    // 创建SSID标签
    wifi_ssid_label = lv_label_create(parent);
    lv_label_set_text(wifi_ssid_label, "SSID: --");
    lv_obj_set_style_text_color(wifi_ssid_label, lv_color_hex(0x33691E), 0);  // 中绿色
    lv_obj_align(wifi_ssid_label, LV_ALIGN_TOP_MID, 0, 65);
    
    // 创建IP地址标签
    wifi_ip_label = lv_label_create(parent);
    lv_label_set_text(wifi_ip_label, "IP: --.--.--.--");
    lv_obj_set_style_text_color(wifi_ip_label, lv_color_hex(0x33691E), 0);  // 中绿色
    lv_obj_align(wifi_ip_label, LV_ALIGN_TOP_MID, 0, 90);
    
    // 创建定时器更新状态
    lv_timer_create(update_wifi_status_timer_cb, 2000, NULL);
}

// UDP状态显示UI实现 - 添加颜色美化
void udp_status_ui_create(lv_obj_t *parent)
{
    // 创建从机1标签
    slave1_label = lv_label_create(parent);
    lv_label_set_text(slave1_label, "D1: --");
    lv_obj_set_style_text_font(slave1_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave1_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave1_label, LV_ALIGN_TOP_MID, 0, 150);
    
    // 创建从机2标签
    slave2_label = lv_label_create(parent);
    lv_label_set_text(slave2_label, "D2: --");
    lv_obj_set_style_text_font(slave2_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave2_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave2_label, LV_ALIGN_TOP_MID, 0, 175);
    
    // 创建从机3标签
    slave3_label = lv_label_create(parent);
    lv_label_set_text(slave3_label, "D3: --");
    lv_obj_set_style_text_font(slave3_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave3_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave3_label, LV_ALIGN_TOP_MID, 0, 200);
    
    // 创建从机4标签
    slave4_label = lv_label_create(parent);
    lv_label_set_text(slave4_label, "D4: --");
    lv_obj_set_style_text_font(slave4_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave4_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave4_label, LV_ALIGN_TOP_MID, 0, 225);
    
    // 创建定时器更新UDP状态 - 提高刷新率
    lv_timer_create(update_udp_status_timer_cb, 100, NULL);
}

static void update_wifi_status_timer_cb(lv_timer_t * t)
{
    // 更新ESP-NOW状态显示（替代WiFi状态）
    espnow_status_t status = espnow_get_status();
    
    switch (status) {
        case ESPNOW_STATUS_INITIALIZED:
            lv_label_set_text(wifi_status_label, "ESP-NOW Ready");
            lv_obj_set_style_text_color(wifi_status_label, lv_color_hex(0x00FF00), LV_PART_MAIN);
            
            // 显示设备MAC地址
            uint8_t mac[6];
            get_device_mac(mac);
            lv_label_set_text_fmt(wifi_ssid_label, "MAC: %02X:%02X:%02X:%02X:%02X:%02X", 
                                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            
            // 显示当前信道
            lv_label_set_text_fmt(wifi_ip_label, "Channel: %d", get_current_wifi_channel());
            break;
            
        case ESPNOW_STATUS_INITIALIZING:
            lv_label_set_text(wifi_status_label, "Initializing");
            lv_obj_set_style_text_color(wifi_status_label, lv_color_hex(0xFFFF00), LV_PART_MAIN);
            lv_label_set_text(wifi_ssid_label, "MAC: --");
            lv_label_set_text(wifi_ip_label, "Channel: --");
            break;
            
        case ESPNOW_STATUS_UNINITIALIZED:
        case ESPNOW_STATUS_ERROR:
            lv_label_set_text(wifi_status_label, "Error");
            lv_obj_set_style_text_color(wifi_status_label, lv_color_hex(0xFF0000), LV_PART_MAIN);
            lv_label_set_text(wifi_ssid_label, "MAC: --");
            lv_label_set_text(wifi_ip_label, "Channel: --");
            break;
    }
}

// 更新UDP状态定时器回调
static void update_udp_status_timer_cb(lv_timer_t * t)
{
    char slave1_text[80];
    char slave2_text[80];
    char slave3_text[80];
    char slave4_text[80];
    
    // 获取当前时间（tick）
    // uint32_t current_time = xTaskGetTickCount();
    // 离线超时阈值：发送后 500ms 内未收到回包则判为离线
    const uint32_t OFFLINE_TIMEOUT_MS = 500;
    const uint32_t OFFLINE_TIMEOUT_TICKS = OFFLINE_TIMEOUT_MS * configTICK_RATE_HZ / 1000;

    // 判断从机1状态：发送过 且 接收时间在发送时间之后 且 距发送时间不超过超时阈值
    if (slave1_last_send_time > 0 &&
        slave1_last_recv_time >= slave1_last_send_time &&
        (slave1_last_recv_time - slave1_last_send_time) <= OFFLINE_TIMEOUT_TICKS) {
        slave1_status = true;
    } else {
        slave1_status = false;
    }

    // 判断从机2状态
    if (slave2_last_send_time > 0 &&
        slave2_last_recv_time >= slave2_last_send_time &&
        (slave2_last_recv_time - slave2_last_send_time) <= OFFLINE_TIMEOUT_TICKS) {
        slave2_status = true;
    } else {
        slave2_status = false;
    }

    // 判断从机3状态
    if (slave3_last_send_time > 0 &&
        slave3_last_recv_time >= slave3_last_send_time &&
        (slave3_last_recv_time - slave3_last_send_time) <= OFFLINE_TIMEOUT_TICKS) {
        slave3_status = true;
    } else {
        slave3_status = false;
    }

    // 判断从机4状态
    if (slave4_last_send_time > 0 &&
        slave4_last_recv_time >= slave4_last_send_time &&
        (slave4_last_recv_time - slave4_last_send_time) <= OFFLINE_TIMEOUT_TICKS) {
        slave4_status = true;
    } else {
        slave4_status = false;
    }
    
    // 更新从机1显示，包含状态
    if (slave1_status) {
        snprintf(slave1_text, sizeof(slave1_text), "D1: %.30s on", slave1_data);
        lv_obj_set_style_text_color(slave1_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave1_text, sizeof(slave1_text), "D1: %.30s off", slave1_data);
        lv_obj_set_style_text_color(slave1_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新从机2显示，包含状态
    if (slave2_status) {
        snprintf(slave2_text, sizeof(slave2_text), "D2: %.30s on", slave2_data);
        lv_obj_set_style_text_color(slave2_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave2_text, sizeof(slave2_text), "D2: %.30s off", slave2_data);
        lv_obj_set_style_text_color(slave2_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新从机3显示，包含状态
    if (slave3_status) {
        snprintf(slave3_text, sizeof(slave3_text), "D3: %.30s on", slave3_data);
        lv_obj_set_style_text_color(slave3_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave3_text, sizeof(slave3_text), "D3: %.30s off", slave3_data);
        lv_obj_set_style_text_color(slave3_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新从机4显示，包含状态
    if (slave4_status) {
        snprintf(slave4_text, sizeof(slave4_text), "D4: %.30s on", slave4_data);
        lv_obj_set_style_text_color(slave4_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave4_text, sizeof(slave4_text), "D4: %.30s off", slave4_data);
        lv_obj_set_style_text_color(slave4_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新显示
    lv_label_set_text(slave1_label, slave1_text);
    lv_label_set_text(slave2_label, slave2_text);
    lv_label_set_text(slave3_label, slave3_text);
    lv_label_set_text(slave4_label, slave4_text);
}

// 从机MAC地址配置（全局变量，方便修改）
static uint8_t slave1_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE0};  // 从机1 MAC
static uint8_t slave2_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4F, 0xC4};  // 从机2 MAC
static uint8_t slave3_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4E, 0x08};  // 从机3 MAC
static uint8_t slave4_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x52, 0x64};  // 从机4 MAC

// 配置从机MAC地址的函数
void configure_slave_mac(int slave_id, const uint8_t *mac_addr)
{
    if (mac_addr == NULL) return;
    
    switch (slave_id) {
        case 1:
            memcpy(slave1_mac, mac_addr, 6);
            printf("[CONFIG] 从机1 MAC设置为: %02X:%02X:%02X:%02X:%02X:%02X\n",
                   mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
            break;
        case 2:
            memcpy(slave2_mac, mac_addr, 6);
            printf("[CONFIG] 从机2 MAC设置为: %02X:%02X:%02X:%02X:%02X:%02X\n",
                   mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
            break;
        case 3:
            memcpy(slave3_mac, mac_addr, 6);
            printf("[CONFIG] 从机3 MAC设置为: %02X:%02X:%02X:%02X:%02X:%02X\n",
                   mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
            break;
        case 4:
            memcpy(slave4_mac, mac_addr, 6);
            printf("[CONFIG] 从机4 MAC设置为: %02X:%02X:%02X:%02X:%02X:%02X\n",
                   mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
            break;
        default:
            printf("[CONFIG] 错误：无效的从机ID %d\n", slave_id);
            break;
    }
}

// 更新ESP-NOW接收数据显示
void update_udp_status_display(const char *source_mac, const char *data, size_t data_len)
{
    // 定义从机MAC地址（示例地址，需要根据实际情况修改）
    const uint8_t slave1_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE0};  // 示例MAC1
    const uint8_t slave2_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4F, 0xC4};  // 示例MAC2
    const uint8_t slave3_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4E, 0x08};  // 示例MAC3
    const uint8_t slave4_mac[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x52, 0x64};  // 示例MAC4
    
    // 将字符串MAC转换为字节数组进行比较
    uint8_t received_mac[6];
    if (source_mac && strlen(source_mac) >= 17) {
        // 解析MAC地址字符串格式 "XX:XX:XX:XX:XX:XX"
        sscanf(source_mac, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx", 
               &received_mac[0], &received_mac[1], &received_mac[2],
               &received_mac[3], &received_mac[4], &received_mac[5]);
    } else {
        return;  // 无效的MAC地址
    }
    
    // 解析从机返回的状态值 (uint8_t 类型)
    uint8_t status_value = 0;
    if (data != NULL && data_len >= 1) {
        status_value = (uint8_t)data[0];
    }

    // 判断是从机 1-4
    if (memcmp(received_mac, slave1_mac, 6) == 0) {
        if (data != NULL && data_len == 1 && status_value > 0x0F) {
            snprintf(slave1_data, sizeof(slave1_data), "%02X", status_value);
            printf("[UI-UPDATE] 从机 1 (%s) 状态值：%02X\n", source_mac, status_value);
            // 单字节且不在 0x00~0x0F 范围内，转发到 UART1
            Serial_Write((const uint8_t *)data, 1);
        } else if(data != NULL && data_len == 1 && status_value <= 0x0F){
            slave1_last_recv_time = xTaskGetTickCount();
        }else {
            snprintf(slave1_data, sizeof(slave1_data), "--");
            printf("[UI-UPDATE] 从机 1 (%s) 无数据\n", source_mac);
        }

    } else if (memcmp(received_mac, slave2_mac, 6) == 0) {
        if (data != NULL && data_len == 1 && status_value > 0x0F) {
            snprintf(slave2_data, sizeof(slave2_data), "%02X", status_value);
            printf("[UI-UPDATE] 从机 2 (%s) 状态值：%02X\n", source_mac, status_value);
            // 单字节且不在 0x00~0x0F 范围内，转发到 UART1
            Serial_Write((const uint8_t *)data, 1);
        } else if(data != NULL && data_len == 1 && status_value <= 0x0F){
            slave2_last_recv_time = xTaskGetTickCount();
        }else {
            snprintf(slave2_data, sizeof(slave2_data), "--");
            printf("[UI-UPDATE] 从机 2 (%s) 无数据\n", source_mac);
        }

    } else if (memcmp(received_mac, slave3_mac, 6) == 0) {
        if (data != NULL && data_len == 1 && status_value > 0x0F) {
            snprintf(slave3_data, sizeof(slave3_data), "%02X", status_value);
            printf("[UI-UPDATE] 从机 3 (%s) 状态值：%02X\n", source_mac, status_value);
            // 单字节且不在 0x00~0x0F 范围内，转发到 UART1
            Serial_Write((const uint8_t *)data, 1);
        } else if (data != NULL && data_len == 1 && status_value <= 0x0F){
            slave3_last_recv_time = xTaskGetTickCount();
        }else {
            snprintf(slave3_data, sizeof(slave3_data), "--");
            printf("[UI-UPDATE] 从机 3 (%s) 无数据\n", source_mac);
        }

    } else if (memcmp(received_mac, slave4_mac, 6) == 0) {
        if (data != NULL && data_len == 1 && status_value > 0x0F) {
            snprintf(slave4_data, sizeof(slave4_data), "%02X", status_value);
            printf("[UI-UPDATE] 从机 4 (%s) 状态值：%02X\n", source_mac, status_value);
            // 单字节且不在 0x00~0x0F 范围内，转发到 UART1
            Serial_Write((const uint8_t *)data, 1);
        } else if(data != NULL && data_len == 1 && status_value <= 0x0F){
            slave4_last_recv_time = xTaskGetTickCount();
        }else {
            snprintf(slave4_data, sizeof(slave4_data), "--");
            printf("[UI-UPDATE] 从机 4 (%s) 无数据\n", source_mac);
        }

    } else {
        printf("[UI-UPDATE] 未知设备 (%s) 数据：%zu 字节\n", source_mac, data_len);
    }


    // // 检查数据是否为有效的文本格式（包含可打印字符）
    // bool is_text_data = false;
    // if (data && data_len > 0) {
    //     // 检查是否包含"MSG#"字符串，表明这是文本数据
    //     for (size_t i = 0; i < data_len - 3; i++) {
    //         if (strncmp(&data[i], "MSG#", 4) == 0) {
    //             is_text_data = true;
    //             break;
    //         }
    //     }
    // }
    
    // // 提取数据中的数字部分（从"MSG#123@1234567890ms"中提取"123"）
    // char extracted_num[16] = {0};
    // if (is_text_data) {
    //     // 查找"MSG#"后的数字
    //     const char *msg_start = strstr(data, "MSG#");
    //     if (msg_start) {
    //         msg_start += 4; // 跳过"MSG#"
    //         // 查找"@"符号
    //         const char *at_pos = strstr(msg_start, "@");
    //         if (at_pos) {
    //             // 提取"#"和"@"之间的数字
    //             size_t num_len = at_pos - msg_start;
    //             if (num_len > 0 && num_len < sizeof(extracted_num)) {
    //                 strncpy(extracted_num, msg_start, num_len);
    //                 extracted_num[num_len] = '\0';
    //             }
    //         }
    //     }
    // }
    
    // 判断是从机1还是从机2
    // if (memcmp(received_mac, slave1_mac, 6) == 0) {
    //     // 从机1数据
    //     if (is_text_data && strlen(extracted_num) > 0) {
    //         // 文本数据 - 只显示提取的数字
    //         snprintf(slave1_data, sizeof(slave1_data), "%s", extracted_num);
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机1 (%s) 数据更新: %s (原始: %.30s)\n", source_mac, extracted_num, data);
    //     } else {
    //         // 二进制数据或无效格式 - 显示二进制标记
    //         snprintf(slave1_data, sizeof(slave1_data), "BIN");
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机1 (%s) 接收到二进制数据 (%zu 字节)\n", source_mac, data_len);
    //     }
        
    //     // 记录接收时间
    //     slave1_last_recv_time = xTaskGetTickCount();
        
    // } else if (memcmp(received_mac, slave2_mac, 6) == 0) {
    //     // 从机2数据
    //     if (is_text_data && strlen(extracted_num) > 0) {
    //         // 文本数据 - 只显示提取的数字
    //         snprintf(slave2_data, sizeof(slave2_data), "%s", extracted_num);
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机2 (%s) 数据更新: %s (原始: %.30s)\n", source_mac, extracted_num, data);
    //     } else {
    //         // 二进制数据或无效格式 - 显示二进制标记
    //         snprintf(slave2_data, sizeof(slave2_data), "BIN");
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机2 (%s) 接收到二进制数据 (%zu 字节)\n", source_mac, data_len);
    //     }
        
    //     // 记录接收时间
    //     slave2_last_recv_time = xTaskGetTickCount();
        
    // } else if (memcmp(received_mac, slave3_mac, 6) == 0) {
    //     // 从机3数据
    //     if (is_text_data && strlen(extracted_num) > 0) {
    //         // 文本数据 - 只显示提取的数字
    //         snprintf(slave3_data, sizeof(slave3_data), "%s", extracted_num);
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机3 (%s) 数据更新: %s (原始: %.30s)\n", source_mac, extracted_num, data);
    //     } else {
    //         // 二进制数据或无效格式 - 显示二进制标记
    //         snprintf(slave3_data, sizeof(slave3_data), "BIN");
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机3 (%s) 接收到二进制数据 (%zu 字节)\n", source_mac, data_len);
    //     }
        
    //     // 记录接收时间
    //     slave3_last_recv_time = xTaskGetTickCount();
        
    // } else if (memcmp(received_mac, slave4_mac, 6) == 0) {
    //     // 从机4数据
    //     if (is_text_data && strlen(extracted_num) > 0) {
    //         // 文本数据 - 只显示提取的数字
    //         snprintf(slave4_data, sizeof(slave4_data), "%s", extracted_num);
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机4 (%s) 数据更新: %s (原始: %.30s)\n", source_mac, extracted_num, data);
    //     } else {
    //         // 二进制数据或无效格式 - 显示二进制标记
    //         snprintf(slave4_data, sizeof(slave4_data), "BIN");
    //         // 打印调试信息
    //         printf("[UI-UPDATE] 从机4 (%s) 接收到二进制数据 (%zu 字节)\n", source_mac, data_len);
    //     }
        
    //     // 记录接收时间
    //     slave4_last_recv_time = xTaskGetTickCount();
        
    // } else {
    //     // 未知MAC地址，打印调试信息但不更新UI
    //     if (is_text_data) {
    //         printf("[UI-UPDATE] 未知设备 (%s) 文本数据: %.30s\n", source_mac, data);
    //     } else {
    //         printf("[UI-UPDATE] 未知设备 (%s) 二进制数据 (%zu 字节)\n", source_mac, data_len);
    //     }
    // }
}

// 更新UDP发送时间
void update_udp_send_time(void)
{
    // 广播发送，更新所有从机的发送时间，并清零接收时间，等待新一轮回包
    uint32_t current_time = xTaskGetTickCount();
    slave1_last_send_time = current_time;
    slave2_last_send_time = current_time;
    slave3_last_send_time = current_time;
    slave4_last_send_time = current_time;
    // 清零接收时间，确保本轮发送后重新判断在线状态
    slave1_last_recv_time = 0;
    slave2_last_recv_time = 0;
    slave3_last_recv_time = 0;
    slave4_last_recv_time = 0;
}