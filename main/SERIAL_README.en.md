**English** | [简体中文](SERIAL_README.md)

# UART module

This page describes the UART driver in [`Serial.h`](Serial/Serial.h) and [`Serial.c`](Serial/Serial.c). The 4-digit host command that sits on top of it is in the [project overview](../README.md#uart).

## Connection

`Serial_Init()` uses UART1:

| Signal | GPIO |
| --- | --- |
| TX | 18 |
| RX | 19 |
| GND | common ground with the other device |

Cross the lines: this board’s TX goes to the other device’s RX, and this board’s RX goes to the other device’s TX. The pad level is 3.3 V.

## Defaults

From `Serial.h` and the struct filled in by `Serial_Init()`:

| Setting | Value |
| --- | --- |
| Port | `UART_NUM_1` |
| TX / RX | GPIO 18 / GPIO 19 |
| Baud | 115200 |
| Format | 8 data bits, no parity, 1 stop bit |
| Flow control | off |
| Event queue | `SERIAL_QUEUE_SIZE` (20) |
| Driver RX and TX buffers | `SERIAL_BUF_SIZE * 2` (2048 bytes each) |
| Chunk buffer in the RX task | `SERIAL_RD_BUF_SIZE` (1024 bytes) |
| RX task | name `serial_rx`, stack 4096, priority 5 |

`Serial_Init_Custom()` takes a `serial_config_t` with the port, pins, baud, data bits, parity, stop bits, and flow control. A second init while the status is already `SERIAL_STATUS_INITIALIZED` returns `ESP_OK` and leaves the driver in place.

## What the RX task does

`serial_rx_task` waits on the UART event queue. On `UART_DATA` it reads the chunk and, when a callback is registered, calls it with that pointer and length. It then logs the length and a hex dump. It does not echo the bytes and it does not print a periodic counter.

Overflow and ring-buffer-full events flush the port and reset the event queue. Break, parity, and framing events are logged.

`app_main()` registers `serial_rx_callback` from `main.c`. That callback is the 4-digit command parser. `Serial_Read` and `Serial_Read_Line` pull bytes from the same driver. With the callback installed, those reads compete with the RX task for the same bytes.

## API

| Function | Behavior |
| --- | --- |
| `Serial_Init()` | Install UART1 with the defaults above. Returns `esp_err_t`. |
| `Serial_Init_Custom(serial_config_t *)` | Same path with a caller-supplied config. `NULL` returns `ESP_ERR_INVALID_ARG`. |
| `Serial_Deinit()` | Delete the RX task and the driver. Returns `ESP_OK` when the port was already down. |
| `Serial_Write(data, len)` | `uart_write_bytes`, then wait up to 100 ms for TX done. Returns the byte count, or `-1` if the port is down, the pointer is `NULL`, `len` is 0, or the write fails. |
| `Serial_Write_String(str)` | `Serial_Write` of `strlen(str)`. `NULL` returns `-1`. |
| `Serial_Printf(format, ...)` | Format into a 512-byte stack buffer, then `Serial_Write_String`. Returns `-1` when the port is down, `format` is `NULL`, or the formatted text does not fit. |
| `Serial_Read(data, max_len, timeout_ms)` | `uart_read_bytes`. Returns the driver result: a byte count, `0` when the timeout expires with nothing read, or a negative value on error. Returns `-1` when the port is down or the arguments are empty. |
| `Serial_Read_Line(buf, max_len, timeout_ms)` | Read until CR or LF, or until `timeout_ms`. Each byte read waits up to 100 ms, so the call can run slightly past `timeout_ms`. Stores characters only, drops the line ending, and returns how many characters were stored. A timeout with an empty buffer returns `0`. A timeout mid-line returns the characters collected so far. Returns `-1` when the port is down or the arguments are empty. |
| `Serial_Set_Rx_Callback(fn)` | Save the callback. The signature is `void (*)(const uint8_t *data, size_t len)`. |
| `Serial_Get_Status()` | `SERIAL_STATUS_UNINITIALIZED`, `SERIAL_STATUS_INITIALIZED`, or `SERIAL_STATUS_ERROR`. |
| `Serial_Available()` | Bytes currently buffered, from `uart_get_buffered_data_len`. Returns `0` when the port is down. |
| `Serial_Flush()` | `uart_flush`. Returns `ESP_ERR_INVALID_STATE` when the port is down. |
| `Serial_Set_Baud_Rate(baud_rate)` | `uart_set_baudrate`. Returns `ESP_ERR_INVALID_STATE` when the port is down. |

## Bring-up checks

- TX and RX are crossed, both sides use the same baud, both sides share ground, and the other device is 3.3 V compatible.
- GPIO18 and GPIO19 are the pins in `Serial.h`. The LCD uses GPIO5, GPIO6, and GPIO7, so those are not the UART pins in this project.
- A 4-digit command has to arrive in one callback chunk. `1234` split into `12` and `34` is ignored by the host parser.
- `Serial_Printf` replies, including the `9999` query, come out of UART1 TX. The USB log from `idf.py monitor` is a different port.
