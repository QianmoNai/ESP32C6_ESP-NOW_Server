#include "Serial.h"
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

static const char *TAG = "SERIAL";

// 串口状态
static serial_status_t s_serial_status = SERIAL_STATUS_UNINITIALIZED;

// 串口配置
static uart_port_t s_uart_num = SERIAL_UART_NUM;

// 接收队列
static QueueHandle_t s_uart_queue = NULL;

// 接收回调函数
static serial_rx_callback_t s_rx_callback = NULL;

// 接收任务句柄
static TaskHandle_t s_rx_task_handle = NULL;

// 接收缓冲区
static uint8_t s_rx_buffer[SERIAL_RD_BUF_SIZE];

/**
 * @brief 串口接收任务
 */
static void serial_rx_task(void *pvParameters)
{
    uart_event_t event;
    
    ESP_LOGI(TAG, "Serial RX task started");
    
    while (1) {
        // 等待UART事件
        if (xQueueReceive(s_uart_queue, (void *)&event, pdMS_TO_TICKS(100))) {
            switch (event.type) {
                case UART_DATA:
                    // 有数据可读
                    if (event.size > 0) {
                        int len = uart_read_bytes(s_uart_num, s_rx_buffer, 
                                                  event.size < SERIAL_RD_BUF_SIZE ? event.size : SERIAL_RD_BUF_SIZE,
                                                  pdMS_TO_TICKS(100));
                        if (len > 0) {
                            // 如果设置了回调函数，则调用
                            if (s_rx_callback != NULL) {
                                s_rx_callback(s_rx_buffer, len);
                            }
                            
                            // 打印接收到的数据
                            ESP_LOGI(TAG, "Received %d bytes", len);
                            ESP_LOG_BUFFER_HEXDUMP(TAG, s_rx_buffer, len, ESP_LOG_INFO);
                        }
                    }
                    break;
                    
                case UART_FIFO_OVF:
                    ESP_LOGW(TAG, "HW FIFO Overflow");
                    uart_flush(s_uart_num);
                    xQueueReset(s_uart_queue);
                    break;
                    
                case UART_BUFFER_FULL:
                    ESP_LOGW(TAG, "Ring Buffer Full");
                    uart_flush(s_uart_num);
                    xQueueReset(s_uart_queue);
                    break;
                    
                case UART_BREAK:
                    ESP_LOGI(TAG, "UART Break");
                    break;
                    
                case UART_PARITY_ERR:
                    ESP_LOGW(TAG, "UART Parity Error");
                    break;
                    
                case UART_FRAME_ERR:
                    ESP_LOGW(TAG, "UART Frame Error");
                    break;
                    
                case UART_PATTERN_DET:
                    ESP_LOGI(TAG, "UART Pattern Detected");
                    break;
                    
                default:
                    ESP_LOGI(TAG, "UART event type: %d", event.type);
                    break;
            }
        }
    }
}

esp_err_t Serial_Init(void)
{
    serial_config_t config = {
        .uart_num = SERIAL_UART_NUM,
        .tx_pin = SERIAL_DEFAULT_TX_PIN,
        .rx_pin = SERIAL_DEFAULT_RX_PIN,
        .baud_rate = SERIAL_DEFAULT_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };
    
    return Serial_Init_Custom(&config);
}

esp_err_t Serial_Init_Custom(serial_config_t *config)
{
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_serial_status == SERIAL_STATUS_INITIALIZED) {
        ESP_LOGW(TAG, "Serial already initialized");
        return ESP_OK;
    }
    
    s_uart_num = config->uart_num;
    
    // UART配置参数
    uart_config_t uart_config = {
        .baud_rate = config->baud_rate,
        .data_bits = config->data_bits,
        .parity = config->parity,
        .stop_bits = config->stop_bits,
        .flow_ctrl = config->flow_ctrl,
        .source_clk = UART_SCLK_DEFAULT,
    };
    
    // 安装UART驱动
    esp_err_t ret = uart_driver_install(s_uart_num, 
                                        SERIAL_BUF_SIZE * 2, 
                                        SERIAL_BUF_SIZE * 2, 
                                        SERIAL_QUEUE_SIZE, 
                                        &s_uart_queue, 
                                        0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to install UART driver: %s", esp_err_to_name(ret));
        s_serial_status = SERIAL_STATUS_ERROR;
        return ret;
    }
    
    // 配置UART参数
    ret = uart_param_config(s_uart_num, &uart_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to config UART: %s", esp_err_to_name(ret));
        uart_driver_delete(s_uart_num);
        s_serial_status = SERIAL_STATUS_ERROR;
        return ret;
    }
    
    // 设置UART引脚
    ret = uart_set_pin(s_uart_num, config->tx_pin, config->rx_pin, 
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set UART pins: %s", esp_err_to_name(ret));
        uart_driver_delete(s_uart_num);
        s_serial_status = SERIAL_STATUS_ERROR;
        return ret;
    }
    
    // 创建接收任务
    BaseType_t task_ret = xTaskCreate(serial_rx_task, 
                                      "serial_rx", 
                                      SERIAL_TASK_STACK_SIZE, 
                                      NULL, 
                                      SERIAL_TASK_PRIORITY, 
                                      &s_rx_task_handle);
    if (task_ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create RX task");
        uart_driver_delete(s_uart_num);
        s_serial_status = SERIAL_STATUS_ERROR;
        return ESP_FAIL;
    }
    
    s_serial_status = SERIAL_STATUS_INITIALIZED;
    ESP_LOGI(TAG, "Serial initialized: UART%d, TX=%d, RX=%d, Baud=%d", 
             s_uart_num, config->tx_pin, config->rx_pin, config->baud_rate);
    
    return ESP_OK;
}

esp_err_t Serial_Deinit(void)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        return ESP_OK;
    }
    
    // 删除接收任务
    if (s_rx_task_handle != NULL) {
        vTaskDelete(s_rx_task_handle);
        s_rx_task_handle = NULL;
    }
    
    // 删除UART驱动
    esp_err_t ret = uart_driver_delete(s_uart_num);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to delete UART driver: %s", esp_err_to_name(ret));
        return ret;
    }
    
    s_uart_queue = NULL;
    s_serial_status = SERIAL_STATUS_UNINITIALIZED;
    s_rx_callback = NULL;
    
    ESP_LOGI(TAG, "Serial deinitialized");
    return ESP_OK;
}

int Serial_Write(const uint8_t *data, size_t len)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        ESP_LOGE(TAG, "Serial not initialized");
        return -1;
    }
    
    if (data == NULL || len == 0) {
        return -1;
    }
    
    int written = uart_write_bytes(s_uart_num, (const char *)data, len);
    
    if (written < 0) {
        ESP_LOGE(TAG, "Failed to write data");
        return -1;
    }
    
    // 等待发送完成
    uart_wait_tx_done(s_uart_num, pdMS_TO_TICKS(100));
    
    return written;
}

int Serial_Write_String(const char *str)
{
    if (str == NULL) {
        return -1;
    }
    
    return Serial_Write((const uint8_t *)str, strlen(str));
}

int Serial_Printf(const char *format, ...)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        ESP_LOGE(TAG, "Serial not initialized");
        return -1;
    }
    
    if (format == NULL) {
        return -1;
    }
    
    char buf[512];
    va_list args;
    va_start(args, format);
    int len = vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
    
    if (len < 0 || len >= sizeof(buf)) {
        ESP_LOGW(TAG, "Buffer overflow or format error");
        return -1;
    }
    
    return Serial_Write_String(buf);
}

int Serial_Read(uint8_t *data, size_t max_len, uint32_t timeout_ms)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        ESP_LOGE(TAG, "Serial not initialized");
        return -1;
    }
    
    if (data == NULL || max_len == 0) {
        return -1;
    }
    
    int len = uart_read_bytes(s_uart_num, data, max_len, pdMS_TO_TICKS(timeout_ms));
    
    return len;
}

int Serial_Read_Line(char *buf, size_t max_len, uint32_t timeout_ms)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        ESP_LOGE(TAG, "Serial not initialized");
        return -1;
    }
    
    if (buf == NULL || max_len == 0) {
        return -1;
    }
    
    size_t idx = 0;
    uint8_t c;
    TickType_t start_tick = xTaskGetTickCount();
    TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    
    while (idx < max_len - 1) {
        // 检查超时
        if ((xTaskGetTickCount() - start_tick) >= timeout_ticks) {
            break;
        }
        
        int len = uart_read_bytes(s_uart_num, &c, 1, pdMS_TO_TICKS(100));
        if (len <= 0) {
            continue;
        }
        
        if (c == '\n' || c == '\r') {
            if (idx > 0) {
                break;
            }
        } else {
            buf[idx++] = c;
        }
    }
    
    buf[idx] = '\0';
    
    return idx;
}

void Serial_Set_Rx_Callback(serial_rx_callback_t callback)
{
    s_rx_callback = callback;
}

serial_status_t Serial_Get_Status(void)
{
    return s_serial_status;
}

size_t Serial_Available(void)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        return 0;
    }
    
    size_t available = 0;
    uart_get_buffered_data_len(s_uart_num, &available);
    
    return available;
}

esp_err_t Serial_Flush(void)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        return ESP_ERR_INVALID_STATE;
    }
    
    return uart_flush(s_uart_num);
}

esp_err_t Serial_Set_Baud_Rate(uint32_t baud_rate)
{
    if (s_serial_status != SERIAL_STATUS_INITIALIZED) {
        return ESP_ERR_INVALID_STATE;
    }
    
    esp_err_t ret = uart_set_baudrate(s_uart_num, baud_rate);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Baud rate changed to %lu", baud_rate);
    }
    
    return ret;
}
