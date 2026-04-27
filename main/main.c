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

// 发送任务句柄，用于任务通知触发发送
static TaskHandle_t espnow_send_task_handle = NULL;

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
                Serial_Printf("%c%c%c%c\r\n", status_str[0], status_str[1], status_str[2], status_str[3]);
                // 查询命令也触发一次ESP-NOW发送
                if (espnow_send_task_handle != NULL) {
                    xTaskNotifyGive(espnow_send_task_handle);
                }
                return;
            }
            else
            {
                // 设置从机状态
                espnow_set_all_slave_status(rx_str);
                char status_str[5];
                espnow_get_all_slave_status(status_str);
                //Serial_Printf("%s\r\n", status_str);
                // 触发ESP-NOW发送任务发送一次
                if (espnow_send_task_handle != NULL) {
                    xTaskNotifyGive(espnow_send_task_handle);
                }
                return;
            }
        }
    }

    // 非命令格式，回显接收到的数据
    // Serial_Printf("\r\n[ECHO] 收到: %s\r\n", rx_str);
    // Serial_Printf("[HELP] 发送4位数字设置状态(如1234)，发送9999查询状态\r\n");
}

// ESP-NOW发送任务 - 仅在收到串口指令时触发一次发送
static void espnow_send_task(void *pvParameters)
{
    printf("ESP-NOW send task started\n");

    // 等待ESP-NOW初始化完成
    while (espnow_get_status() != ESPNOW_STATUS_INITIALIZED) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    printf("ESP-NOW initialized, waiting for serial command to trigger send\n");

    // 获取设备MAC地址并打印
    uint8_t device_mac[6];
    get_device_mac(device_mac);
    char mac_str[18];
    mac_to_str(device_mac, mac_str, sizeof(mac_str));
    printf("Device MAC: %s\n", mac_str);

    uint32_t counter = 0;
    char test_msg[128];

    printf("[SEND-TASK] ESP-NOW发送任务已就绪，上电发送一次初始状态...\n");

    // 上电后立即发送一次当前状态
    {
        char slave_status_str[5];
        espnow_get_all_slave_status(slave_status_str);
        uint32_t timestamp = esp_timer_get_time() / 1000;
        snprintf(test_msg, sizeof(test_msg), "MSG#%s@%lums", slave_status_str, timestamp);
        esp_err_t result = espnow_broadcast_data((uint8_t *)test_msg, strlen(test_msg));
        if (result == ESP_OK) {
            printf("[SEND-TASK] 上电初始发送成功: %s\n", test_msg);
            update_udp_send_time();
        } else {
            printf("[SEND-TASK] 上电初始发送失败: %s\n", esp_err_to_name(result));
        }
        counter++;
    }

    printf("[SEND-TASK] 等待串口指令触发后续发送...\n");

    while (1) {
        // 阻塞等待串口回调的任务通知（永久等待，不超时）
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // 收到通知，获取当前从机状态并发送一次
        char slave_status_str[5];
        espnow_get_all_slave_status(slave_status_str);

        uint32_t timestamp = esp_timer_get_time() / 1000;
        snprintf(test_msg, sizeof(test_msg), "MSG#%s@%lums", slave_status_str, timestamp);

        // 发送重试机制
        esp_err_t result = ESP_FAIL;
        int retry_count = 0;
        const int max_retries = 3;

        while (result != ESP_OK && retry_count < max_retries) {
            result = espnow_broadcast_data((uint8_t *)test_msg, strlen(test_msg));

            if (result == ESP_OK) {
                printf("[SEND-TASK] 串口指令触发，成功发送广播消息 #%lu: %s\n", counter, test_msg);
                update_udp_send_time();
                break;
            } else {
                retry_count++;
                printf("[SEND-TASK] 发送消息 #%lu 失败 (尝试: %d/%d): %s\n",
                       counter, retry_count, max_retries, esp_err_to_name(result));
                if (retry_count < max_retries) {
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
            }
        }

        if (result != ESP_OK) {
            printf("[SEND-TASK] 消息 #%lu 发送失败，已重试 %d 次\n", counter, max_retries);
        }

        counter++;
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
                if (received_packet.data_len == 1 && received_packet.data[0] == 0xA4) {
                    uint8_t reply[4] = {0};
                    espnow_get_all_slave_online_states(reply, sizeof(reply));
                    esp_err_t ret = espnow_send_data(reply, sizeof(reply), received_packet.src_mac);
                    printf("[RX-REPLY] Received A4 from %s, reply via ESPNOW=%02X %02X %02X %02X, ret=%s\n",
                           src_mac, reply[0], reply[1], reply[2], reply[3], esp_err_to_name(ret));
                } else {
                    Serial_Write(received_packet.data, received_packet.data_len);
                }
                continue;
            }

            // 更新UI显示
            update_udp_status_display(src_mac,
                                    (const char*)received_packet.data, received_packet.data_len);
        }

        // 每30秒输出一次接收统计
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_diag_time) >= (30 * configTICK_RATE_HZ)) {
            //printf("Receive diagnosis: Total received=%lu packets in last 30 seconds\n", receive_count);
            receive_count = 0;
            last_diag_time = current_time;

            // 重新检查ESP-NOW状态
            // printf("ESP-NOW status: %s, Channel: %d\n",
            //        espnow_get_status() == ESPNOW_STATUS_INITIALIZED ? "OK" : "ERROR",
            //        get_current_wifi_channel());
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

    // 从机MAC默认值统一由 ESPNOW 模块维护。
    // 如需修改，从这里调用 espnow_set_slave_mac(slave_id, mac_addr) 即可。

    // 创建ESP-NOW发送任务，保存句柄用于任务通知
    xTaskCreate(espnow_send_task, "espnow_send", 4096, NULL, 4, &espnow_send_task_handle);

    // 创建ESP-NOW接收任务 - 较低优先级，独立处理
    xTaskCreate(espnow_receive_task, "espnow_receive", 4096, NULL, 3, NULL);

    while (1) {
        // raise the task priority of LVGL and/or reduce the handler period can improve the performance
        vTaskDelay(pdMS_TO_TICKS(10));
        // The task running lv_timer_handler should have lower priority than that running `lv_tick_inc`
        lv_timer_handler();
    }
}
