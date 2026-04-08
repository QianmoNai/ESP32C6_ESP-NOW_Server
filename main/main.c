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
#include "Serial.h"

// 串口接收回调函数 - 支持从机状态控制
static void serial_rx_callback(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0) {
        return;
    }
    
    // 将数据转换为字符串
    char rx_str[16] = {0};
    size_t copy_len = (len < sizeof(rx_str) - 1) ? len : (sizeof(rx_str) - 1);
    memcpy(rx_str, data, copy_len);
    rx_str[copy_len] = '\0';
    
    // 去除换行符
    for (int i = 0; i < strlen(rx_str); i++) {
        if (rx_str[i] == '\r' || rx_str[i] == '\n') {
            rx_str[i] = '\0';
            break;
        }
    }
    
    // 检查是否为4位数字
    if (strlen(rx_str) == 4) {
        bool is_all_digits = true;
        for (int i = 0; i < 4; i++) {
            if (rx_str[i] < '0' || rx_str[i] > '9') {
                is_all_digits = false;
                break;
            }
        }
        
        if (is_all_digits) {
            // 检查是否为查询命令 (9999)
            if (strcmp(rx_str, "9999") == 0) {
                // 查询当前从机状态
                char status_str[5];
                espnow_get_all_slave_status(status_str);
                // Serial_Printf("\r\n[STATUS] 当前从机状态: %s\r\n", status_str);
                // Serial_Printf("[STATUS] 从机1: %c, 从机2: %c, 从机3: %c, 从机4: %c\r\n",
                //              status_str[0], status_str[1], status_str[2], status_str[3]);
                Serial_Printf("%c%c%c%c\r\n",status_str[0], status_str[1], status_str[2], status_str[3]);
                return;
            }
            else
            {
                // 设置从机状态
                espnow_set_all_slave_status(rx_str);
                char status_str[5];
                espnow_get_all_slave_status(status_str);
                // Serial_Printf("\r\n[CONFIG] 从机状态已更新: %s\r\n", status_str);
                Serial_Printf("%s\r\n", status_str);
                return;
            }
        }
    }
    
    // 非命令格式，回显接收到的数据
    // Serial_Printf("\r\n[ECHO] 收到: %s\r\n", rx_str);
    // Serial_Printf("[HELP] 发送4位数字设置状态(如1234)，发送9999查询状态\r\n");
}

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
        // 获取从机控制状态字符串
        char slave_status_str[5];
        espnow_get_all_slave_status(slave_status_str);
        
        // 创建包含从机控制状态的消息
        uint32_t timestamp = esp_timer_get_time() / 1000;
        snprintf(test_msg, sizeof(test_msg), "MSG#%s@%lums", slave_status_str, timestamp);
        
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
            
            // 从指定MAC地址接收的数据转发到串口
            // MAC: 60:55:F9:68:A7:80
            const uint8_t target_mac[6] = {0x60, 0x55, 0xF9, 0x68, 0xA7, 0x80};
            if (memcmp(received_packet.src_mac, target_mac, 6) == 0) {
                Serial_Write(received_packet.data, received_packet.data_len);
            }
            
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
    
    // 初始化串口
    Serial_Init();
    Serial_Set_Rx_Callback(serial_rx_callback);
    // Serial_Write_String("Serial port initialized!\r\n");
    // Serial_Printf("ESP32-C6 Serial Demo - Build: %s %s\r\n", __DATE__, __TIME__);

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
    uint8_t example_slave2[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4F, 0xC4};
    uint8_t example_slave3[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4E, 0x08};
    uint8_t example_slave4[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x52, 0x64};
    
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
