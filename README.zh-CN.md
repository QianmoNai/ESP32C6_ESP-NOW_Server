[English](README.md) | **简体中文**

# ESP32-C6 ESP-NOW 主机（1.47 寸 LCD）

基于 ESP-IDF 的 **ESP32-C6** 主机程序。UART1 接收 4 位控制指令，ESP-NOW 把该状态广播给 4 个从机，1.47 寸 ST7789 屏幕显示主机状态和每个从机是否在线。

GitHub 默认打开的是英文 [README.md](README.md)。本文件是同一份说明的中文版。其余笔记的短索引在 [docs/README.md](docs/README.md)。

<p align="center">
  <a href="#what-it-is">项目定位</a> ·
  <a href="#hardware">硬件与引脚</a> ·
  <a href="#build">编译与烧录</a> ·
  <a href="#uart">串口指令</a> ·
  <a href="#esp-now">ESP-NOW</a> ·
  <a href="#screen">屏幕</a> ·
  <a href="#layout">目录</a> ·
  <a href="README.md"><strong>English</strong></a>
</p>

<a id="what-it-is"></a>

## 项目定位

这个工程是比赛或联调用的主机程序，不是通用板级模板。CMake 工程名是 `ESP32-C6-LCD-1.47-Test`。仓库默认分支是 `test`。

上电后的实际路径：

1. 以 STA 模式启动 Wi-Fi，并把信道设为 `1`。不连接路由器。
2. 初始化 ESP-NOW、GPIO8 上的一颗 WS2812、LCD 与背光、LVGL，以及 UART1。
3. 把当前 4 位从机状态广播一次。
4. 之后等到下一帧 4 位串口指令，再广播一次。
5. 配置好的从机 MAC 发来单字节回包时，LCD 上更新 D1–D4 的在线状态。

[`main/Wireless/UDP.c`](main/Wireless/UDP.c) 会参与编译，但 `app_main()` 没有调用 `udp_comm_init()`，正常启动不会打开 UDP 套接字。[`main/main.c`](main/main.c) 里的四个 LVGL 演示（`lv_demo_widgets` 等）处于注释状态，实际界面是 `Lvgl_Example1()`。工程没有注册触摸控制器。

### 当前实现

- ST7789T 屏幕，分辨率 `172x320`
- LVGL 状态界面：ESP-NOW 是否就绪、本机 MAC、当前信道、D1–D4 在线或离线
- GPIO8 上一颗 WS2812 的颜色循环
- UART1 指令输入，默认 `115200` 8N1
- ESP-NOW 广播发送，以及按源 MAC 处理回包
- 源码里保留了 UDP 模块，启动路径未调用它

<a id="hardware"></a>

## 硬件与引脚

### LCD

引脚来自 [`main/LCD_Driver/ST7789.h`](main/LCD_Driver/ST7789.h)。面板驱动是 SPI2 上的 ST7789T，172×320，X 偏移 34。`LCD_Init()` 会在 X 方向镜像面板，并把背光设为 75。随后 `app_main()` 调用 `BK_Light(50)`，所以启动完成后背光是 0–100 量程上的 50。背光 PWM 用 GPIO22 上的 LEDC，频率 5 kHz。

| 功能 | GPIO |
| --- | --- |
| LCD SCLK | 7 |
| LCD MOSI | 6 |
| LCD MISO | 5 |
| LCD CS | 14 |
| LCD DC | 15 |
| LCD RST | 21 |
| 背光 | 22 |

### 其他引脚

| 功能 | GPIO | 来源 |
| --- | --- | --- |
| WS2812 数据 | 8 | [`main/RGB/RGB.h`](main/RGB/RGB.h)（`BLINK_GPIO`） |
| UART1 TX | 18 | [`main/Serial/Serial.h`](main/Serial/Serial.h) |
| UART1 RX | 19 | [`main/Serial/Serial.h`](main/Serial/Serial.h) |

WS2812 走 `RGB_Example` 的颜色循环，不用来表示链路状态。UART 为 3.3 V TTL：TX 与 RX 交叉，并与对端共地。

<a id="software"></a>

## 软件环境

依赖声明在 [`main/idf_component.yml`](main/idf_component.yml)，本树锁定版本在 [`dependencies.lock`](dependencies.lock)：

| 组件 | 声明 | 本树锁定 |
| --- | --- | --- |
| ESP-IDF | `>=4.4` | 5.4.2 |
| `lvgl/lvgl` | `~8.3.0` | 8.3.11 |
| `espressif/led_strip` | `^2.4.1` | 2.5.5 |

已提交的 `sdkconfig` 目标是 `esp32c6`，CPU 160 MHz，Flash 4 MB，LVGL 色深 16。[`sdkconfig.defaults`](sdkconfig.defaults) 另外请求了 80 MHz 八线 PSRAM。已提交的 `sdkconfig` 没有打开 PSRAM，因此沿用这份 `sdkconfig` 的构建不会启用 PSRAM。[`partitions.csv`](partitions.csv) 是自定义分区表：`nvs` 在 `0x9000`（24 KB），`factory` 在 `0x10000`（2 MB），以及一个 `flash_test` FAT 分区（528 KB）。

需要本机已安装带 ESP32-C6 工具链的 ESP-IDF、CMake 和 Python 3。组件目录已经在仓库里，便于直接构建。

<a id="build"></a>

## 编译与烧录

安装支持 ESP32-C6 的 ESP-IDF 后，在仓库根目录执行：

```bash
. $IDF_PATH/export.sh
idf.py set-target esp32c6
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

`set-target` 用于第一次选择目标。本树已经是 `esp32c6`。环境变化后可以用 `idf.py reconfigure` 刷新 CMake 工程。把 `/dev/ttyUSB0` 换成板子实际出现的串口设备。

<a id="boot"></a>

## 启动后会发生什么

[`main/main.c`](main/main.c) 里 `app_main()` 的顺序：

1. `Wireless_Init()`：NVS、Wi-Fi STA、信道 1、`espnow_comm_init()`
2. `RGB_Init()` 与 `RGB_Example()`
3. `LCD_Init()` 与 `BK_Light(50)`
4. `LVGL_Init()` 与 `Lvgl_Example1()`
5. `Serial_Init()`，并注册串口接收回调
6. 创建 `espnow_send_task`（优先级 4，栈 4096）和 `espnow_receive_task`（优先级 3，栈 4096）
7. 主循环每 10 ms 调用一次 `lv_timer_handler()`

`espnow_comm_init()` 还会创建优先级 5 的 `espnow_task`。从机控制状态初始为 `0000`。发送任务先把这个状态广播一次，然后阻塞在任务通知上。

<a id="uart"></a>

## 串口控制协议

解析在 [`main/main.c`](main/main.c) 的 `serial_rx_callback()`。UART1 为 115200 8N1，无硬件流控。接收任务把每一段 UART 数据交给回调。回调最多保留 15 字节，在第一个 `\r` 或 `\n` 处结束这一行，并且只接受剩下的内容正好是 4 个数字的情况。该行结束符之后的字节不会再当成第二条指令。一条指令被拆进两次 UART 事件时会被忽略，其他输入也会被忽略。该函数里的回显和帮助回复处于注释状态。

| 输入 | 效果 |
| --- | --- |
| `0000` | 保存 `0 0 0 0`，然后广播一次 |
| `1234` | 保存这四位数字（每位 `0`–`9`），然后广播一次 |
| `9999` | 不改四位数字，在 UART 上回写这四位加 `\r\n`，然后广播一次 |

串口触发的广播最多尝试 3 次，两次失败之间间隔 100 ms。上电那一次广播只发一次。与这条指令协议分开的串口模块 API 见 [SERIAL_README.md](main/SERIAL_README.md)。

<a id="esp-now"></a>

## ESP-NOW 通信

### 信道与对等节点

信道是 [`main/Wireless/Wireless.h`](main/Wireless/Wireless.h) 里的 `ESPNOW_DEFAULT_CHANNEL`（`1`）。从机需要使用同一信道。添加对等节点时加密关闭，信道取当前 Wi-Fi 信道。初始化时会加入广播地址 `FF:FF:FF:FF:FF:FF`。其他地址在收到数据包时再加入。本模块的单包最大长度是 250 字节。

### 广播内容

发送任务广播如下 ASCII 字符串：

```text
MSG#1234@5678ms
```

`1234` 是已保存的四位数字。`5678` 来自 `esp_timer_get_time() / 1000`，单位是毫秒（esp_timer 从启动起计时）。这四位是控制状态，不是屏幕上的在线标志。

### 从机 MAC

四个地址是 [`main/Wireless/ESPNOW.c`](main/Wireless/ESPNOW.c) 里的 `slave_macs`。`app_main()` 没有调用 `espnow_set_slave_mac()`。联调前改这个数组，或者在使用前调用 `espnow_set_slave_mac(slave_id, mac)`，`slave_id` 为 1 到 4。

| 屏幕标签 | ID | 仓库中的 MAC |
| --- | --- | --- |
| D1 | 1 | `58:E6:C5:C1:4B:E0` |
| D2 | 2 | `58:E6:C5:C1:4F:C4` |
| D3 | 3 | `58:E6:C5:C1:4E:08` |
| D4 | 4 | `58:E6:C5:C1:52:64` |

### 来自 `60:55:F9:68:A7:80` 的数据

这个地址不属于四个从机。它是 `ESPNOW.c` 里的 `serial_forward_mac`，`main.c` 里写了同一组字节。

| 该 MAC 的载荷 | 固件行为 |
| --- | --- |
| 单字节 `0xA4` | 向该 MAC 单播 4 字节。第 *n* 字节在从机 *n* 按下面的对等节点规则在线时为 `0x01`，否则为 `0x00`。`0xA4` 本身不写入 UART。 |
| 其他载荷 | 用 `Serial_Write` 写到 UART1 |

对等节点规则是 `espnow_is_slave_online()`：该从机 MAC 是已启用的对等节点，且 `last_seen_time` 落在 `SLAVE_ONLINE_TIMEOUT_MS`（500 ms）以内。

### 同一个队列有两个读者

`espnow_task`（优先级 5）和 `espnow_receive_task`（优先级 3）都对 `espnow_receive_queue` 调用 `xQueueReceive`。每个包只会被其中一个任务取走。两个任务都实现了 `60:55:F9:68:A7:80` 的回复和 UART 转发。只有 `espnow_receive_task` 会调用 `update_udp_status_display()`，D1–D4 由这次调用更新。

<a id="screen"></a>

## 屏幕显示

`Lvgl_Example1()` 建立两组标签。

主机侧每 2 秒按 `espnow_get_status()` 刷新：

| ESP-NOW 状态 | 标签 |
| --- | --- |
| `ESPNOW_STATUS_INITIALIZED` | `ESP-NOW Ready`，随后 `MAC:` 为本机地址，`Channel:` 为 `get_current_wifi_channel()` |
| `ESPNOW_STATUS_INITIALIZING` | `Initializing` |
| 未初始化或错误 | `Error` |

从机侧每 100 ms 刷新：

- 四行分别是 `D1` 到 `D4`。
- 该从机配置的 MAC 在最近 500 ms 内，把**单字节**包送到了 `update_udp_status_display()`，则该行显示为绿色并以 `on` 结尾。
- 否则该行为红色并以 `off` 结尾。
- `on` / `off` 前面的文字保持 `--`，直到收到**大于 `0x0F`** 的单字节。该字节以两位十六进制显示，并同时写入 UART1。
- `0x00`–`0x0F` 的单字节会刷新 500 ms 在线窗口，不改变十六进制文字，也不写入 UART。
- 长度不是 1 的包会把该行文字设回 `--`，并且不刷新在线窗口。

`update_udp_send_time()` 是空函数。发出广播不会清除或重新开始屏幕上的在线窗口。

<a id="layout"></a>

## 目录结构

```text
.
├── README.md                 英文总览（GitHub 默认页）
├── README.zh-CN.md           中文总览
├── docs/README.md            简短双语索引
├── PROJECT-README.md         较早的中文提纲
├── CMakeLists.txt
├── sdkconfig
├── sdkconfig.defaults
├── partitions.csv
├── dependencies.lock
├── components
│   ├── espressif__led_strip
│   └── lvgl__lvgl
└── main
    ├── main.c
    ├── SERIAL_README.md      串口模块，中文
    ├── SERIAL_README.en.md   串口模块，英文
    ├── LCD_Driver            ST7789T 与背光
    ├── LVGL_Driver           LVGL 刷新与时基
    ├── LVGL_UI               状态界面
    ├── RGB                   WS2812
    ├── Serial                UART1
    └── Wireless              Wi-Fi、ESP-NOW，以及未启动的 UDP
```

各目录职责：

- `main/LCD_Driver`：LCD 与背光
- `main/LVGL_Driver`：LVGL 刷新与显示适配
- `main/LVGL_UI`：当前状态界面
- `main/RGB`：WS2812
- `main/Serial`：UART1
- `main/Wireless`：ESP-NOW、Wi-Fi，以及未接入启动路径的 UDP

<a id="limits"></a>

## 已知限制

- 从机数量、MAC 地址和信道都是编译期数据。运行中的界面不能修改它们。
- UDP 已参与链接，启动时未调用。
- 只有 `espnow_receive_task` 从共享队列取到的包才会推动 D1–D4。优先级更高的 `espnow_task` 可以先取走该包。
- 屏幕上的 500 ms 窗口和 `0xA4` 使用的对等节点窗口是两套判断。同一个从机在 LCD 上和在 4 字节回复里的结果可以不同。
- 回包迟到或丢失时，对应行会变成 `off`，直到下一个单字节包。
- 四位指令数字是广播载荷。屏幕不打印这四位数字。
- 工程面向联调与演示，没有整理成量产镜像。

<a id="next"></a>

## 建议的下一步

下面几项尚未实现：

1. 把从机 MAC、信道和串口参数做成 `menuconfig` 配置项。
2. 为 README 增加接线照片或状态界面照片。
3. 在启动路径调用 `udp_comm_init()`，或者不再编译未使用的 UDP 模块。
4. 在主机说明之外补上从机固件说明。本仓库只有主机。

<a id="license"></a>

## 许可证

仓库根目录没有 `LICENSE` 文件。下列文件各自保留原有条款：

- [`components/espressif__led_strip/LICENSE`](components/espressif__led_strip/LICENSE)：该组件为 Apache License 2.0
- [`components/lvgl__lvgl/LICENCE.txt`](components/lvgl__lvgl/LICENCE.txt)：MIT licence，Copyright (c) 2021 LVGL Kft，适用于 LVGL
- [`main/main.c`](main/main.c) 文件开头带有乐鑫 SPDX 头，`SPDX-License-Identifier: CC0-1.0`

## 联系方式

- QQ：`2275012286`

---

<p align="center">
  <a href="README.md">English</a> ·
  <a href="docs/README.md">文档索引</a> ·
  <a href="main/SERIAL_README.md">串口模块</a>
</p>
