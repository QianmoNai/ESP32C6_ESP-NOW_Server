#ifndef SERIAL_H
#define SERIAL_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/uart.h"

// 默认串口配置
#define SERIAL_UART_NUM         UART_NUM_1
#define SERIAL_BUF_SIZE         1024
#define SERIAL_RD_BUF_SIZE      1024
#define SERIAL_TASK_STACK_SIZE  4096
#define SERIAL_TASK_PRIORITY    5
#define SERIAL_QUEUE_SIZE       20

// 默认引脚配置 (ESP32-C6)
#define SERIAL_DEFAULT_TX_PIN   18
#define SERIAL_DEFAULT_RX_PIN   19

// 默认波特率
#define SERIAL_DEFAULT_BAUD_RATE 115200

// 串口状态
typedef enum {
    SERIAL_STATUS_UNINITIALIZED = 0,
    SERIAL_STATUS_INITIALIZED,
    SERIAL_STATUS_ERROR
} serial_status_t;

// 串口配置结构体
typedef struct {
    uart_port_t uart_num;
    int tx_pin;
    int rx_pin;
    int baud_rate;
    int data_bits;
    int parity;
    int stop_bits;
    int flow_ctrl;
} serial_config_t;

// 接收数据回调函数类型
typedef void (*serial_rx_callback_t)(const uint8_t *data, size_t len);

/**
 * @brief 初始化串口
 * 
 * @return esp_err_t 
 */
esp_err_t Serial_Init(void);

/**
 * @brief 使用自定义配置初始化串口
 * 
 * @param config 串口配置
 * @return esp_err_t 
 */
esp_err_t Serial_Init_Custom(serial_config_t *config);

/**
 * @brief 反初始化串口
 * 
 * @return esp_err_t 
 */
esp_err_t Serial_Deinit(void);

/**
 * @brief 发送数据
 * 
 * @param data 数据缓冲区
 * @param len 数据长度
 * @return int 实际发送的字节数，-1表示错误
 */
int Serial_Write(const uint8_t *data, size_t len);

/**
 * @brief 发送字符串
 * 
 * @param str 字符串
 * @return int 实际发送的字节数，-1表示错误
 */
int Serial_Write_String(const char *str);

/**
 * @brief 发送格式化字符串
 * 
 * @param format 格式字符串
 * @param ... 可变参数
 * @return int 实际发送的字节数，-1表示错误
 */
int Serial_Printf(const char *format, ...);

/**
 * @brief 读取数据（阻塞）
 * 
 * @param data 数据缓冲区
 * @param max_len 最大读取长度
 * @param timeout_ms 超时时间（毫秒）
 * @return int 实际读取的字节数，-1表示错误
 */
int Serial_Read(uint8_t *data, size_t max_len, uint32_t timeout_ms);

/**
 * @brief 读取一行数据（阻塞，直到遇到换行符或超时）
 * 
 * @param buf 数据缓冲区
 * @param max_len 最大读取长度
 * @param timeout_ms 超时时间（毫秒）
 * @return int 实际读取的字节数，-1表示错误
 */
int Serial_Read_Line(char *buf, size_t max_len, uint32_t timeout_ms);

/**
 * @brief 设置接收回调函数
 * 
 * @param callback 回调函数
 */
void Serial_Set_Rx_Callback(serial_rx_callback_t callback);

/**
 * @brief 获取当前串口状态
 * 
 * @return serial_status_t 
 */
serial_status_t Serial_Get_Status(void);

/**
 * @brief 获取当前可读取的数据长度
 * 
 * @return size_t 
 */
size_t Serial_Available(void);

/**
 * @brief 清空接收缓冲区
 * 
 * @return esp_err_t 
 */
esp_err_t Serial_Flush(void);

/**
 * @brief 设置波特率
 * 
 * @param baud_rate 波特率
 * @return esp_err_t 
 */
esp_err_t Serial_Set_Baud_Rate(uint32_t baud_rate);

#endif // SERIAL_H
