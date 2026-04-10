# ESP32-C6 LCD 1.47 测试工程

基于 ESP-IDF 的 ESP32-C6 1.47 寸 LCD 演示工程，当前主要用于做一个带屏幕的人机界面主控，通过串口接收 4 位控制指令，再用 ESP-NOW 广播控制 4 个从机，同时在屏幕上显示主机状态和从机在线情况。

## 项目定位

这个工程不是通用模板，而是一个偏比赛/联调场景的主机程序。当前默认运行链路如下：

1. 初始化 Wi-Fi STA 模式，但不连接路由器
2. 固定在 ESP-NOW 信道 `1`
3. 初始化 LCD、背光、LVGL 界面、RGB 灯和 UART1
4. 上电后向 4 个从机广播一次当前状态
5. 后续通过串口输入 4 位数字命令触发新的 ESP-NOW 广播
6. 接收从机回包，在 LCD 上显示 D1-D4 的在线状态

## 当前实现的功能

- ST7789T 屏幕驱动，分辨率 `172x320`
- LVGL 状态界面，显示：
  - ESP-NOW 是否初始化成功
  - 本机 MAC 地址
  - 当前信道
  - 4 个从机的在线/离线状态
- WS2812 RGB 灯控制
- UART1 指令输入，默认波特率 `115200`
- ESP-NOW 广播发送与接收
- 预留 UDP 模块代码

## 需要先知道的实际状态

- 默认主链路是 `串口 + ESP-NOW + LCD UI`
- `UDP.c` 已经实现，但 `app_main()` 里当前没有调用 `udp_comm_init()`，所以默认运行时不会启用 UDP 通信
- 从机数量在当前逻辑里固定按 `4` 个处理
- 代码中已经写死了 4 个示例从机 MAC 地址，联调前必须改成你自己的设备地址

## 硬件与引脚

### LCD 接口

来自 [`main/LCD_Driver/ST7789.h`](./main/LCD_Driver/ST7789.h)：

| 功能 | GPIO |
| --- | --- |
| LCD SCLK | 7 |
| LCD MOSI | 6 |
| LCD MISO | 5 |
| LCD CS | 14 |
| LCD DC | 15 |
| LCD RST | 21 |
| 背光 | 22 |

### 其他外设

| 功能 | GPIO | 说明 |
| --- | --- | --- |
| WS2812 数据口 | 8 | 来自 `main/RGB/RGB.h` |
| UART1 TX | 18 | 来自 `main/Serial/Serial.h` |
| UART1 RX | 19 | 来自 `main/Serial/Serial.h` |

## 软件环境

- ESP-IDF `v5.x`，建议优先使用支持 ESP32-C6 的稳定版本
- CMake
- Python 3
- 已安装 ESP32-C6 工具链

工程中的 [`main/idf_component.yml`](./main/idf_component.yml) 声明了这些依赖：

- `lvgl/lvgl ~8.3.0`
- `espressif/led_strip ^2.4.1`

仓库里也已经包含了对应组件目录，便于直接构建。

## 快速开始

### 1. 配置 ESP-IDF

```bash
idf.py set-target esp32c6
```

如果你是第一次构建，建议再执行一次：

```bash
idf.py reconfigure
```

### 2. 编译

```bash
idf.py build
```

### 3. 烧录并查看日志

```bash
idf.py flash monitor
```

指定串口示例：

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

## 启动后会发生什么

`app_main()` 的初始化顺序如下：

1. `Wireless_Init()`
2. `RGB_Init()` 和 `RGB_Example()`
3. `LCD_Init()` 和 `BK_Light(50)`
4. `LVGL_Init()` 与 `Lvgl_Example1()`
5. `Serial_Init()`，并注册串口接收回调
6. 配置 4 个从机 MAC 地址
7. 创建 ESP-NOW 发送任务和接收任务
8. 主循环持续调用 `lv_timer_handler()`

上电后，主机会立即广播一次当前状态；之后每次收到合法串口指令时再发送一次。

## 串口控制协议

当前串口协议很简单，定义在 [`main/main.c`](./main/main.c)：

- 输入必须是 `4` 位数字
- 每一位分别代表 1 个从机的状态
- 例如 `1234` 表示将 4 个从机状态分别设置为 `1 2 3 4`
- 输入 `9999` 不修改状态，而是查询当前状态并通过串口回发

### 示例

```text
0000    关闭/清零四个从机状态
1234    依次设置四个从机状态
9999    查询当前状态
```

非 4 位数字的串口输入当前不会参与控制逻辑。

## ESP-NOW 通信说明

### 默认信道

- 固定信道：`1`
- 代码位置：[`main/Wireless/Wireless.h`](./main/Wireless/Wireless.h)

如果你的从机工作在其他信道，需要同步修改主机和从机配置。

### 广播内容

发送任务会广播类似下面的字符串：

```text
MSG#1234@5678ms
```

其中：

- `1234` 是 4 个从机的当前控制状态
- `5678ms` 是启动后的毫秒时间戳

### 从机 MAC 配置

当前在 [`main/main.c`](./main/main.c) 中写了 4 个示例地址：

```c
uint8_t example_slave1[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE0};
uint8_t example_slave2[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4F, 0xC4};
uint8_t example_slave3[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4E, 0x08};
uint8_t example_slave4[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x52, 0x64};
```

联调前请务必替换成你实际从机的 MAC 地址。

## 屏幕显示逻辑

当前 LVGL 界面主要显示两类信息：

- 主机侧：
  - ESP-NOW 初始化状态
  - 本机 MAC
  - 当前信道
- 从机侧：
  - D1-D4 最近状态值
  - 在线 / 离线判断结果

在线判定逻辑使用一个较短超时窗口：

- 主机每次发送后记录发送时间
- 如果对应从机在 `500ms` 内回包，则标记为在线
- 否则显示为离线

## 目录结构

```text
.
├── README.md
├── CMakeLists.txt
├── sdkconfig.defaults
├── partitions.csv
├── components
│   ├── espressif__led_strip
│   └── lvgl__lvgl
└── main
    ├── main.c
    ├── LCD_Driver
    ├── LVGL_Driver
    ├── LVGL_UI
    ├── RGB
    ├── Serial
    └── Wireless
```

各目录职责：

- `main/LCD_Driver`：LCD 与背光驱动
- `main/LVGL_Driver`：LVGL 刷新与显示适配
- `main/LVGL_UI`：当前状态展示界面
- `main/RGB`：WS2812 控制
- `main/Serial`：UART1 收发
- `main/Wireless`：ESP-NOW、Wi-Fi、UDP

## 已知限制

- 从机数量、MAC 地址和默认信道都仍然是代码内配置，不支持运行时修改
- UDP 模块虽然存在，但默认未接入主流程
- [`main/SERIAL_README.md`](./main/SERIAL_README.md) 中的部分引脚描述与当前代码实现不一致，实际应以 `main/Serial/Serial.h` 为准
- 在线状态判断目前依赖从机及时回包，网络抖动时可能出现短暂误判
- 项目更偏联调与演示用途，不适合作为未经整理的量产版本

## 建议的下一步

如果你准备继续把这个工程做成可复用项目，优先建议补这几项：

1. 把从机 MAC、信道、串口参数改成 `menuconfig` 可配置项
2. 给 README 增加接线照片或 UI 截图
3. 把 UDP 模块接入主流程，或者明确移除未使用代码
4. 增加主机 / 从机协议说明，统一状态字定义

## 联系方式

- QQ：`2275012286`
