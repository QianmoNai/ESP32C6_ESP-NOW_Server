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
#include "ESPNOW.h"

// ESP-NOW发送任务 - 专门负责发送数据
static void espnow_send_task(void *pvParameters)
{
    printf("ESP-NOW send task started\n");
    
    // 等待ESP-NOW初始化完成
    while (espnow_get_status() != ESPNOW_STATUS_INITIALIZED) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
    printf("ESP-NOW initialized, starting communication test with all devices\n");
    
    // 获取设备MAC地址并打印
    uint8_t device_mac[6];
    get_device_mac(device_mac);
    char mac_str[18];
    mac_to_str(device_mac, mac_str, sizeof(mac_str));
    printf("Device MAC: %s\n", mac_str);
    
    // 定期发送测试数据
    uint32_t counter = 0;
    char test_msg[128];
    uint32_t send_success_count = 0;
    uint32_t send_fail_count = 0;
    uint32_t last_stats_time = xTaskGetTickCount();
    
    // 设置任务优先级高于接收任务，确保发送及时
    vTaskPrioritySet(NULL, 4);
    
    printf("[SEND-TASK] ESP-NOW发送任务已启动，优先级: %d\n", uxTaskPriorityGet(NULL));
    
    while (1) {
        // 创建更详细的测试消息
        uint32_t timestamp = esp_timer_get_time() / 1000;
        snprintf(test_msg, sizeof(test_msg), "MSG#%lu@%lums", counter, timestamp);
        
        // 添加发送重试机制
        esp_err_t result = ESP_FAIL;
        int retry_count = 0;
        const int max_retries = 3;
        
        while (result != ESP_OK && retry_count < max_retries) {
            result = espnow_broadcast_data((uint8_t *)test_msg, strlen(test_msg));
            
            if (result == ESP_OK) {
                send_success_count++;
                printf("[SEND-TASK] 成功发送广播消息 #%lu (重试: %d)\n", counter, retry_count);
                // 更新发送时间，用于状态判断
                update_udp_send_time();
                break;
            } else {
                retry_count++;
                printf("[SEND-TASK] 发送消息 #%lu 失败 (尝试: %d/%d): %s\n", 
                       counter, retry_count, max_retries, esp_err_to_name(result));
                
                if (retry_count < max_retries) {
                    // 重试前短暂延时
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
            }
        }
        
        if (result != ESP_OK) {
            send_fail_count++;
            printf("[SEND-TASK] 消息 #%lu 发送失败，已重试 %d 次\n", counter, max_retries);
        }
        
        // 每10次发送输出一次统计信息
        if (counter % 10 == 0 && counter > 0) {
            float success_rate = (send_success_count + send_fail_count) > 0 ? 
                               (float)send_success_count / (send_success_count + send_fail_count) * 100 : 0;
            printf("[SEND-STATS] 发送统计 - 成功: %lu, 失败: %lu, 成功率: %.1f%%\n", 
                   send_success_count, send_fail_count, success_rate);
        }
        
        // 每30秒输出一次详细性能统计
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_stats_time) >= (30 * configTICK_RATE_HZ)) {
            printf("[SEND-STATS] 输出详细性能统计...\n");
            espnow_print_stats();
            last_stats_time = current_time;
        }
        
        counter++;
        
        // 每100ms发送一次测试消息
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// ESP-NOW接收任务 - 专门负责接收数据
static void espnow_receive_task(void *pvParameters)
{
    printf("ESP-NOW receive task started\n");
    
    // 等待ESP-NOW初始化完成
    while (espnow_get_status() != ESPNOW_STATUS_INITIALIZED) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
    printf("ESP-NOW initialized, starting data reception\n");
    
    // 添加ESP-NOW诊断
    uint8_t device_mac[6];
    get_device_mac(device_mac);
    char mac_str[18];
    mac_to_str(device_mac, mac_str, sizeof(mac_str));
    printf("ESP-NOW diagnosis: Device MAC: %s, Channel: %d\n", mac_str, get_current_wifi_channel());
    
    espnow_packet_t received_packet;
    uint32_t receive_count = 0;
    uint32_t last_diag_time = xTaskGetTickCount();
    
    // 设置任务优先级较低，优先处理发送
    vTaskPrioritySet(NULL, 3);
    
    while (1) {
        // 检查接收队列中的数据 - 接收来自任何MAC地址的数据
        // 使用更长的等待时间，减少CPU占用
        while (xQueueReceive(espnow_receive_queue, &received_packet, pdMS_TO_TICKS(200)) == pdTRUE) {
            char src_mac[18];
            mac_to_str(received_packet.src_mac, src_mac, sizeof(src_mac));
            
            receive_count++;
            printf("Received %d bytes from %s (RSSI: %d, total: %lu): ", 
                   (int)received_packet.data_len, src_mac, received_packet.rssi, receive_count);
                   
            // 打印接收到的数据内容
            for (int i = 0; i < received_packet.data_len && i < 100; i++) {
                printf("%c", received_packet.data[i]);
            }
            printf("\n");
            
            // 更新UI显示
            update_udp_status_display(src_mac, 
                                    (const char*)received_packet.data, received_packet.data_len);
        }
        
        // 每30秒输出一次接收统计
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_diag_time) >= (30 * configTICK_RATE_HZ)) {
            printf("Receive diagnosis: Total received=%lu packets in last 30 seconds\n", receive_count);
            receive_count = 0;
            last_diag_time = current_time;
            
            // 重新检查ESP-NOW状态
            printf("ESP-NOW status: %s, Channel: %d\n", 
                   espnow_get_status() == ESPNOW_STATUS_INITIALIZED ? "OK" : "ERROR",
                   get_current_wifi_channel());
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
    
    // 配置从机MAC地址示例（请根据实际情况修改）
    // 这里使用示例MAC地址，实际使用时请替换为真实的从机MAC地址
    uint8_t example_slave1[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE0};
    uint8_t example_slave2[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE1};
    uint8_t example_slave3[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE2};
    uint8_t example_slave4[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE3};
    
    configure_slave_mac(1, example_slave1);
    configure_slave_mac(2, example_slave2);
    configure_slave_mac(3, example_slave3);
    configure_slave_mac(4, example_slave4);
    
    // 创建ESP-NOW发送任务 - 更高优先级，更大栈空间
    xTaskCreate(espnow_send_task, "espnow_send", 4096, NULL, 4, NULL);
    
    // 创建ESP-NOW接收任务 - 较低优先级，独立处理
    xTaskCreate(espnow_receive_task, "espnow_receive", 4096, NULL, 3, NULL);

    while (1) {
        // raise the task priority of LVGL and/or reduce the handler period can improve the performance
        vTaskDelay(pdMS_TO_TICKS(10));
        // The task running lv_timer_handler should have lower priority than that running `lv_tick_inc`
        lv_timer_handler();
    }
}
