# 串口通信模块使用说明

## 概述
本模块实现了 ESP32-C6 的 UART 串口通信功能，支持数据的发送和接收。

## 硬件连接
```
ESP32-C6          外部设备
┌─────────┐      ┌─────────┐
│ GPIO4   │──────│ RX      │  (TX)
│ GPIO5   │──────│ TX      │  (RX)
│ GND     │──────│ GND     │
└─────────┘      └─────────┘
```

**注意**：
- TX 接 RX，RX 接 TX（交叉连接）
- ESP32-C6 使用 3.3V 电平，确保外部设备兼容
- 共地是必须的

## 配置参数
在 `Serial.h` 中可以修改以下配置：

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `SERIAL_UART_NUM` | `UART_NUM_1` | 使用的 UART 端口号 |
| `SERIAL_TX_PIN` | `GPIO_NUM_4` | TX 引脚 |
| `SERIAL_RX_PIN` | `GPIO_NUM_5` | RX 引脚 |
| `SERIAL_BAUD_RATE` | `115200` | 波特率 |
| `SERIAL_RX_BUF_SIZE` | `256` | 接收缓冲区大小 |
| `SERIAL_TX_BUF_SIZE` | `256` | 发送缓冲区大小 |

## API 接口

### 1. 初始化
```c
esp_err_t serial_comm_init(void);
```
初始化串口通信，包括驱动安装、参数配置和 GPIO 设置。

**返回值**：
- `ESP_OK`: 成功
- 其他：失败原因

### 2. 发送字符串
```c
int serial_send_string(const char *str);
```
发送以 null 结尾的字符串。

**参数**：
- `str`: 要发送的字符串

**返回值**：实际发送的字节数，失败返回 -1

### 3. 发送数据
```c
int serial_send_data(const uint8_t *data, size_t len);
```
发送二进制数据。

**参数**：
- `data`: 数据缓冲区指针
- `len`: 数据长度

**返回值**：实际发送的字节数，失败返回 -1

### 4. 读取数据（非阻塞）
```c
int serial_read_data(uint8_t *buffer, size_t max_len);
```
立即读取缓冲区中可用的数据，不等待。

**参数**：
- `buffer`: 接收缓冲区
- `max_len`: 最大读取长度

**返回值**：实际读取的字节数，无数据返回 0，失败返回 -1

### 5. 读取一行（带超时）
```c
int serial_read_line(char *buffer, size_t max_len, uint32_t timeout_ms);
```
读取以 `\n` 结尾的一行数据，支持超时控制。

**参数**：
- `buffer`: 接收缓冲区
- `max_len`: 最大读取长度
- `timeout_ms`: 超时时间（毫秒）

**返回值**：
- `>0`: 实际读取的字节数
- `0`: 读取到部分数据但超时
- `-1`: 完全超时，未读取到数据

## 使用示例

### 基本使用
```c
#include "Serial.h"

void app_main(void)
{
    // 初始化串口
    esp_err_t ret = serial_comm_init();
    if (ret != ESP_OK) {
        printf("串口初始化失败：%s\n", esp_err_to_name(ret));
        return;
    }
    
    // 发送欢迎信息
    serial_send_string("系统启动成功！\n");
    
    while (1) {
        // 方式 1: 读取一行数据
        char line[256];
        int len = serial_read_line(line, sizeof(line), 100);
        if (len > 0) {
            printf("收到：%s\n", line);
            
            // 处理命令
            if (strcmp(line, "LED_ON") == 0) {
                // 打开 LED
                serial_send_string("LED 已打开\n");
            }
        }
        
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
```

### 发送定时数据
```c
static void send_periodic_task(void *pvParameters)
{
    char buffer[64];
    uint32_t counter = 0;
    
    while (1) {
        snprintf(buffer, sizeof(buffer), 
                 "[SENSOR] Counter: %lu\n", counter++);
        serial_send_string(buffer);
        vTaskDelay(pdMS_TO_TICKS(1000));  // 每秒发送一次
    }
}
```

### 解析命令
```c
static void command_processor_task(void *pvParameters)
{
    char command[256];
    
    while (1) {
        int len = serial_read_line(command, sizeof(command), 1000);
        if (len > 0) {
            // 解析并执行命令
            if (strncmp(command, "SET:", 4) == 0) {
                // 处理 SET 命令
                int value = atoi(&command[4]);
                printf("设置值为：%d\n", value);
            } else if (strcmp(command, "STATUS") == 0) {
                // 处理 STATUS 命令
                serial_send_string("系统运行正常\n");
            }
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
```

## 串口接收任务
系统自动创建了一个串口接收任务，具有以下特性：

1. **行缓冲模式**：自动识别以 `\n` 结尾的完整数据包
2. **Echo 回显**：接收到的数据会自动回发，便于调试
3. **统计信息**：每 10 秒输出一次接收统计
4. **独立任务**：优先级为 3，栈空间 4096 字节

## 注意事项

1. **引脚冲突**：确保 TX/RX 引脚未被其他外设占用
2. **缓冲区大小**：TX 和 RX 缓冲区均不能为 0，否则会导致功能异常
3. **波特率匹配**：通信双方必须使用相同的波特率
4. **电平匹配**：ESP32-C6 使用 3.3V 逻辑电平
5. **共地连接**：必须确保两个设备共地

## 调试技巧

1. **查看日志**：所有串口操作都会通过 ESP_LOG 输出
2. **Echo 测试**：发送数据会自动回显，验证连接是否正常
3. **统计监控**：定期查看接收统计，了解数据流量
4. **逻辑分析仪**：如需深入调试，可使用逻辑分析仪捕获波形

## 常见问题

### Q: 无法接收到数据？
A: 检查以下几点：
- TX/RX 是否交叉连接
- 波特率是否一致
- 是否共地
- 引脚配置是否正确

### Q: 发送的数据乱码？
A: 可能原因：
- 波特率不匹配
- 电平不兼容（如连接 5V 设备）
- 接地不良

### Q: 只能发不能收？
A: 检查：
- RX 引脚配置是否正确
- 外部设备的 TX 是否正常工作
- `uart_driver_install` 的 RX 缓冲区是否分配

## 扩展功能

如需更多功能，可以在 `Serial.c` 中添加：
- 中断驱动接收
- DMA 传输支持
- 硬件流控制（RTS/CTS）
- 自定义协议解析
