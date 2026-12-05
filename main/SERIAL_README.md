[English](SERIAL_README.en.md) | **简体中文**

# 串口模块

本页说明 [`Serial.h`](Serial/Serial.h) 和 [`Serial.c`](Serial/Serial.c) 里的 UART 驱动。叠在它上面的 4 位主机指令见[项目总览](../README.zh-CN.md#uart)。

## 接线

`Serial_Init()` 使用 UART1：

| 信号 | GPIO |
| --- | --- |
| TX | 18 |
| RX | 19 |
| GND | 与对端共地 |

交叉连接：本机 TX 接对端 RX，本机 RX 接对端 TX。电平为 3.3 V。

## 默认参数

来自 `Serial.h`，以及 `Serial_Init()` 填入的配置：

| 项目 | 值 |
| --- | --- |
| 端口 | `UART_NUM_1` |
| TX / RX | GPIO 18 / GPIO 19 |
| 波特率 | 115200 |
| 格式 | 8 数据位，无校验，1 停止位 |
| 流控 | 关闭 |
| 事件队列 | `SERIAL_QUEUE_SIZE`（20） |
| 驱动 RX / TX 缓冲区 | `SERIAL_BUF_SIZE * 2`（各 2048 字节） |
| 接收任务的分段缓冲 | `SERIAL_RD_BUF_SIZE`（1024 字节） |
| 接收任务 | 名称 `serial_rx`，栈 4096，优先级 5 |

`Serial_Init_Custom()` 接受 `serial_config_t`，其中包含端口、引脚、波特率、数据位、校验、停止位和流控。状态已经是 `SERIAL_STATUS_INITIALIZED` 时再次初始化会返回 `ESP_OK`，并保留现有驱动。

## 接收任务实际做什么

`serial_rx_task` 等待 UART 事件队列。遇到 `UART_DATA` 时读出这一段数据；若已注册回调，就用该指针和长度调用回调。随后打印长度和十六进制转储。它不回显字节，也不按周期打印计数。

硬件 FIFO 溢出和环形缓冲满时，会清空端口并复位事件队列。Break、校验错误和帧错误会写日志。

`app_main()` 注册的是 `main.c` 里的 `serial_rx_callback`，也就是 4 位指令解析。`Serial_Read` 和 `Serial_Read_Line` 从同一个驱动取字节。回调已安装时，这两次读取会和接收任务争用同一批数据。

## API

| 函数 | 行为 |
| --- | --- |
| `Serial_Init()` | 按上表安装 UART1。返回 `esp_err_t`。 |
| `Serial_Init_Custom(serial_config_t *)` | 用调用者提供的配置走同一路径。`NULL` 返回 `ESP_ERR_INVALID_ARG`。 |
| `Serial_Deinit()` | 删除接收任务和驱动。端口已经关闭时返回 `ESP_OK`。 |
| `Serial_Write(data, len)` | `uart_write_bytes`，然后最多等待 100 ms 直到发送完成。返回字节数；端口未就绪、指针为 `NULL`、`len` 为 0 或写入失败时返回 `-1`。 |
| `Serial_Write_String(str)` | 对 `strlen(str)` 调用 `Serial_Write`。`NULL` 返回 `-1`。 |
| `Serial_Printf(format, ...)` | 格式化到 512 字节的栈缓冲，再调用 `Serial_Write_String`。端口未就绪、`format` 为 `NULL`，或格式化结果放不下时返回 `-1`。 |
| `Serial_Read(data, max_len, timeout_ms)` | `uart_read_bytes`。返回驱动结果：字节数、超时且没有读到数据时为 `0`，错误时为负值。端口未就绪或参数为空时返回 `-1`。 |
| `Serial_Read_Line(buf, max_len, timeout_ms)` | 读到 CR 或 LF，或直到 `timeout_ms`。每读一个字节最多等 100 ms，因此返回时间可能略晚于 `timeout_ms`。只保存字符，丢掉换行符，返回保存的字符数。超时且缓冲为空时返回 `0`。行写到一半超时则返回已经收集的字符。端口未就绪或参数为空时返回 `-1`。 |
| `Serial_Set_Rx_Callback(fn)` | 保存回调。类型为 `void (*)(const uint8_t *data, size_t len)`。 |
| `Serial_Get_Status()` | `SERIAL_STATUS_UNINITIALIZED`、`SERIAL_STATUS_INITIALIZED` 或 `SERIAL_STATUS_ERROR`。 |
| `Serial_Available()` | `uart_get_buffered_data_len` 得到的当前缓冲字节数。端口未就绪时返回 `0`。 |
| `Serial_Flush()` | `uart_flush`。端口未就绪时返回 `ESP_ERR_INVALID_STATE`。 |
| `Serial_Set_Baud_Rate(baud_rate)` | `uart_set_baudrate`。端口未就绪时返回 `ESP_ERR_INVALID_STATE`。 |

## 联调时可以核对的点

- TX 与 RX 已交叉，两端波特率相同，两端共地，对端电平兼容 3.3 V。
- GPIO18 和 GPIO19 才是 `Serial.h` 里的引脚。本工程的 LCD 使用 GPIO5、GPIO6 和 GPIO7，它们不是 UART 引脚。
- 4 位指令需要落在同一次回调里。`1234` 被拆成 `12` 和 `34` 时，主机解析会忽略。
- `Serial_Printf` 的回复，包括 `9999` 查询，从 UART1 TX 输出。`idf.py monitor` 看到的 USB 日志是另一个口。
