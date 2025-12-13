/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include "ST7789.h"
#include "RGB.h"
#include "Wireless.h"
#include "LVGL_Example.h"
#include "UDP.h"

// UDP发送任务 - 专门负责发送数据
static void udp_send_task(void *pvParameters)
{
    printf("UDP send task started\n");
    
    // 等待WiFi连接
    while (get_wifi_status() != WIFI_STATUS_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
    printf("WiFi connected, starting UDP send test\n");
    
    // 等待UDP初始化完成
    while (udp_get_status() != UDP_STATUS_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
    printf("UDP initialized, starting communication test with all devices\n");
    
    // 定期发送测试数据
    uint32_t counter = 0;
    char test_msg[128];
    uint32_t send_success_count = 0;
    uint32_t send_fail_count = 0;
    
    // 设置任务优先级高于接收任务，确保发送及时
    vTaskPrioritySet(NULL, 4);
    
    while (1) {
        // 发送测试数据到所有设备
        snprintf(test_msg, sizeof(test_msg), "%lu", counter);
        
        // 添加发送重试机制
        esp_err_t result = ESP_FAIL;
        int retry_count = 0;
        const int max_retries = 3;
        
        while (result != ESP_OK && retry_count < max_retries) {
            result = udp_broadcast_data((uint8_t *)test_msg, strlen(test_msg));
            
            if (result == ESP_OK) {
                send_success_count++;
                printf("Sent broadcast message #%lu to all devices (retry %d)\n", counter, retry_count);
                // 更新发送时间，用于状态判断
                update_udp_send_time();
                break;
            } else {
                retry_count++;
                printf("Send attempt %d failed for message #%lu: %s\n", retry_count, counter, esp_err_to_name(result));
                
                if (retry_count < max_retries) {
                    // 重试前短暂延时
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
            }
        }
        
        if (result != ESP_OK) {
            send_fail_count++;
            printf("Failed to send broadcast message #%lu after %d retries\n", counter, max_retries);
        }
        
        // 每10次发送输出一次统计信息
        if (counter % 10 == 0 && counter > 0) {
            float success_rate = (float)send_success_count / (send_success_count + send_fail_count) * 100;
            printf("Send statistics: Success=%lu, Fail=%lu, Success Rate=%.1f%%\n", 
                   send_success_count, send_fail_count, success_rate);
        }
        
        counter++;
        
        // 每3秒发送一次测试消息（降低频率）
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// UDP接收任务 - 专门负责接收数据
static void udp_receive_task(void *pvParameters)
{
    printf("UDP receive task started\n");
    
    // 等待WiFi连接
    while (get_wifi_status() != WIFI_STATUS_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
    // 等待UDP初始化完成
    while (udp_get_status() != UDP_STATUS_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
    printf("UDP initialized, starting data reception\n");
    
    // 添加网络诊断
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (netif) {
        esp_netif_ip_info_t ip_info;
        if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
            printf("Network diagnosis: IP=" IPSTR ", Netmask=" IPSTR ", Gateway=" IPSTR "\n",
                   IP2STR(&ip_info.ip), IP2STR(&ip_info.netmask), IP2STR(&ip_info.gw));
        } else {
            printf("Network diagnosis: Failed to get IP info\n");
        }
    } else {
        printf("Network diagnosis: Failed to get network interface\n");
    }
    
    udp_packet_t received_packet;
    uint32_t receive_count = 0;
    uint32_t last_diag_time = xTaskGetTickCount();
    
    // 设置任务优先级较低，优先处理发送
    vTaskPrioritySet(NULL, 3);
    
    while (1) {
        // 检查接收队列中的数据 - 接收来自任何IP的数据
        // 使用更长的等待时间，减少CPU占用
        while (xQueueReceive(udp_receive_queue, &received_packet, pdMS_TO_TICKS(200)) == pdTRUE) {
            char src_ip[16];
            addr_to_ip_str(received_packet.src_ip, src_ip, sizeof(src_ip));
            
            receive_count++;
            printf("Received %d bytes from %s:%d (total: %lu): ", 
                   (int)received_packet.data_len, src_ip, received_packet.src_port, receive_count);
                   
            // 打印接收到的数据内容
            for (int i = 0; i < received_packet.data_len && i < 100; i++) {
                printf("%c", received_packet.data[i]);
            }
            printf("\n");
            
            // 更新UI显示
            update_udp_status_display(src_ip, received_packet.src_port, 
                                    (const char*)received_packet.data, received_packet.data_len);
        }
        
        // 每30秒输出一次接收统计
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_diag_time) >= (30 * configTICK_RATE_HZ)) {
            printf("Receive diagnosis: Total received=%lu packets in last 30 seconds\n", receive_count);
            receive_count = 0;
            last_diag_time = current_time;
            
            // 重新检查网络状态
            if (netif) {
                esp_netif_ip_info_t ip_info;
                if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
                    printf("Network status: OK, IP=" IPSTR "\n", IP2STR(&ip_info.ip));
                } else {
                    printf("Network status: Error getting IP info\n");
                }
            }
        }
        
        // 短暂延时，让出CPU时间给其他任务
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void)
{
    Wireless_Init();
    RGB_Init();
    RGB_Example();
    LCD_Init();
    BK_Light(50);
    LVGL_Init();                            // returns the screen object

/********************* Demo *********************/
    Lvgl_Example1();

    // lv_demo_widgets();
    // lv_demo_keypad_encoder();
    // lv_demo_benchmark();
    // lv_demo_stress();
    // lv_demo_music();
    
    // 创建UDP发送任务 - 更高优先级，更大栈空间
    xTaskCreate(udp_send_task, "udp_send", 4096, NULL, 4, NULL);
    
    // 创建UDP接收任务 - 较低优先级，独立处理
    xTaskCreate(udp_receive_task, "udp_receive", 4096, NULL, 3, NULL);

    while (1) {
        // raise the task priority of LVGL and/or reduce the handler period can improve the performance
        vTaskDelay(pdMS_TO_TICKS(10));
        // The task running lv_timer_handler should have lower priority than that running `lv_tick_inc`
        lv_timer_handler();
    }
}
