> **Current overview / 当前说明：** [English](README.md) · [简体中文](README.zh-CN.md) · [Index / 索引](docs/README.md)
>
> This file is an older Chinese outline. Pins, the UART command, ESP-NOW, and the boot path are in the root README. In the firmware that ships on `test`, `app_main()` does not call `udp_comm_init()`, no touch controller is registered, and the LVGL demos in `main.c` stay commented out. The repository root has no `LICENSE` file; the license sentence later in this outline is not a license file.
>
> 本文件是较早的中文提纲。引脚、串口指令、ESP-NOW 和启动路径以根目录 README 为准。`test` 分支上的固件里，`app_main()` 不会调用 `udp_comm_init()`，没有注册触摸控制器，`main.c` 中的 LVGL 演示保持注释。仓库根目录没有 `LICENSE` 文件；后文的许可句子并不是许可证文件。

# ESP32-C6-LCD-1.47-Demo 项目说明

## 项目概述

这是一个基于 ESP32-C6 开发板的 1.47 英寸 LCD 显示演示项目，集成了多种功能模块，包括 LCD 显示、图形界面、无线通信和 RGB 灯控制等。项目使用 ESP-IDF 框架开发，展示了 ESP32-C6 与 1.47 英寸 LCD 屏幕的交互能力。

## 硬件要求

- ESP32-C6 开发板
- 1.47 英寸 LCD 屏幕（ST7789 控制器）
- RGB LED（可选）
- 串口调试工具

## 软件依赖

- ESP-IDF v5.0+
- LVGL 图形库
- ESP-NOW 无线通信库

## 项目结构

```
ESP32-C6-LCD-1.47-Test/
├── build/             # 构建输出目录
├── components/        # 外部组件
│   ├── espressif__led_strip/  # LED 灯带组件
│   └── lvgl__lvgl/            # LVGL 图形库
├── main/              # 主源代码
│   ├── LCD_Driver/    # LCD 驱动
│   ├── LVGL_Driver/   # LVGL 驱动
│   ├── LVGL_UI/       # LVGL 用户界面
│   ├── RGB/           # RGB 灯控制
│   ├── Serial/        # 串口通信
│   ├── Wireless/      # 无线通信
│   ├── CMakeLists.txt # 构建配置
│   └── main.c         # 主程序
├── CMakeLists.txt     # 项目构建配置
└── README.md          # 项目说明
```

## 核心功能

### 1. LCD 显示功能

- 1.47 英寸 LCD 屏幕初始化和控制
- 背光亮度调节
- 基本图形绘制

### 2. LVGL 图形界面

- 丰富的 UI 组件
- 多种演示界面
- 触摸交互支持（如果硬件支持）

### 3. 无线通信

- ESP-NOW 低延迟通信
- UDP 网络通信
- 多设备通信支持

### 4. 其他功能

- RGB 灯控制
- 串口通信
- 系统状态监控

## 快速开始

### 1. 环境搭建

1. 安装 ESP-IDF 开发环境
2. 克隆项目到本地
3. 进入项目目录

### 2. 配置与构建

```bash
# 配置项目
idf.py menuconfig

# 构建项目
idf.py build

# 烧录到设备
idf.py flash

# 查看串口输出
idf.py monitor
```

### 3. 主要配置选项

- LCD 屏幕参数
- Wi-Fi 配置
- ESP-NOW 从机 MAC 地址
- 串口波特率

## 代码说明

### 主程序流程

1. 初始化无线通信模块
2. 初始化 RGB 灯
3. 初始化 LCD 屏幕
4. 初始化 LVGL 图形库
5. 初始化串口通信
6. 运行 LVGL 示例界面
7. 配置 ESP-NOW 从机 MAC 地址
8. 创建 ESP-NOW 发送和接收任务
9. 主循环处理 LVGL 定时器事件

### 关键函数

- `app_main()`: 主函数，初始化所有模块
- `espnow_send_task()`: ESP-NOW 数据发送任务
- `espnow_receive_task()`: ESP-NOW 数据接收任务
- `Lvgl_Example1()`: LVGL 示例界面

## 无线通信设置

### ESP-NOW 配置

项目默认配置了 4 个从机 MAC 地址示例：

```c
uint8_t example_slave1[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4B, 0xE0};
uint8_t example_slave2[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4F, 0xC4};
uint8_t example_slave3[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x4E, 0x08};
uint8_t example_slave4[6] = {0x58, 0xE6, 0xC5, 0xC1, 0x52, 0x64};
```

请根据实际设备的 MAC 地址修改这些值。

## LVGL 演示

项目包含多种 LVGL 演示程序，可通过取消注释相应代码来运行：

- `lv_demo_widgets()`: 控件演示
- `lv_demo_keypad_encoder()`: 键盘编码器演示
- `lv_demo_benchmark()`: 性能基准测试
- `lv_demo_stress()`: 压力测试
- `lv_demo_music()`: 音乐播放器演示

## 故障排除

### 常见问题

1. **LCD 屏幕无显示**
   - 检查 LCD 连接是否正确
   - 检查背光是否开启
   - 检查 LCD 驱动初始化是否成功

2. **ESP-NOW 通信失败**
   - 检查设备是否在同一 Wi-Fi 信道
   - 检查 MAC 地址配置是否正确
   - 检查 ESP-NOW 初始化是否成功

3. **LVGL 界面卡顿**
   - 检查任务优先级设置
   - 减少 UI 复杂度
   - 优化代码性能

## 性能优化

1. **任务优先级设置**
   - ESP-NOW 发送任务：优先级 4
   - ESP-NOW 接收任务：优先级 3
   - 主任务：默认优先级

2. **内存管理**
   - 合理分配任务栈大小
   - 避免内存泄漏
   - 优化缓冲区使用

3. **功耗优化**
   - 在空闲时降低系统功耗
   - 合理设置任务唤醒间隔
   - 使用深度睡眠模式（如果适用）

## 扩展建议

1. **添加触摸功能**
   - 集成触摸控制器驱动
   - 实现触摸事件处理

2. **增加传感器支持**
   - 添加环境传感器
   - 实现数据采集和显示

3. **网络功能扩展**
   - 添加 Wi-Fi 客户端模式
   - 实现 MQTT 通信
   - 集成云服务

4. **用户界面定制**
   - 根据实际需求设计专用界面
   - 添加用户交互逻辑
   - 实现多语言支持

## 许可证

本项目基于 ESP-IDF 的 MIT 许可证。

## 致谢

- ESP32-C6 开发板团队
- LVGL 图形库开发团队
- 所有为项目做出贡献的开发者

## 联系方式

如有问题或建议，请通过以下方式联系：

- GitHub: [项目仓库地址]
- Email: [联系邮箱]