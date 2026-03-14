# ESP32-C6 LCD 1.47英寸显示屏测试项目（作为ESP-NOW通信的主机）

本项目是基于ESP32-C6芯片的LCD显示屏（1.47英寸）功能测试与驱动开发示例，集成LVGL图形库实现GUI显示，并支持RGB灯带控制和无线通信（UDP）功能。



## 项目概述

该项目旨在演示在微雪1.47寸LCD屏幕ESP32-C6开发板的ESP-NOW无线通信主机功能，用于机创比赛的无线电机控制，并利用LVGL图形库创建丰富的用户界面。此外，项目还包含了RGB灯带控制和UDP无线通信功能，可用于物联网原型开发。

## 主要功能

- LCD屏幕驱动：基于ST7789T控制器实现SPI接口的LCD初始化与图像绘制
- LVGL图形界面：集成LVGL开源GUI库，运行示例UI界面
- RGB灯带控制：使用WS2812协议通过RMT或SPI驱动LED灯带
- UDP无线通信：支持通过Wi-Fi UDP协议收发数据，用于远程控制或状态同步

## 技术架构

### 系统组成

- **硬件驱动层** (`LCD_Driver`)：负责底层LCD屏幕和RGB灯带的控制
- **中间件层** (`LVGL_Driver`)：连接硬件驱动和LVGL图形库
- **应用层**：
  - `LVGL_UI`：加载并运行LVGL示例界面
  - `Wireless`：启动Wi-Fi并建立UDP服务
  - `RGB`：控制LED灯带动态效果

### 技术选型

- MCU: ESP32-C6
- GUI库: LVGL (Light and Versatile Graphics Library)
- 开发框架: ESP-IDF (Espressif IoT Development Framework)
- LED驱动库: espressif__led_strip（支持RMT/SPI）
- 通信协议: Wi-Fi + UDP

## 开发环境搭建

### 必需工具

- ESP-IDF 开发环境（推荐v5.0+，适配ESP32-C6）
- CMake ≥ 3.16
- Python ≥ 3.7（IDF依赖）
- GCC for RISC-V/ESP32-C6

### 环境配置步骤

1. 安装ESP-IDF（支持ESP32-C6的版本，如v5.1或develop分支）
2. 设置`IDF_PATH`环境变量
3. 克隆项目到ESP-IDF工程目录
4. 配置串口目标：
   ```bash
   idf.py set-target esp32c6
   ```
5. 配置项目（可选）：
   ```bash
   idf.py menuconfig
   ```

## 项目构建与部署

### 构建项目
```bash
idf.py build
```

### 本地开发（烧录并监视）
```bash
idf.py flash monitor
```

### 指定串口烧录
```bash
idf.py -p /dev/ttyUSB0 flash
```

### 清理构建
```bash
idf.py clean
```

## 目录结构

```
.
├── components              # 第三方组件
│   ├── espressif__led_strip # LED灯带驱动库
│   └── lvgl__lvgl          # LVGL图形库
├── main                    # 主应用程序
│   ├── LCD_Driver          # LCD屏幕驱动
│   ├── LVGL_Driver         # LVGL中间件
│   ├── LVGL_UI             # LVGL用户界面示例
│   ├── RGB                 # RGB灯带控制
│   ├── Wireless            # UDP无线通信
│   └── main.c              # 主程序入口
└── README.md               # 项目说明文档
```

## 已知问题与注意事项

1. 未提供Wi-Fi配置方式（SSID/Password硬编码或需手动设置）
2. RGB模块可能占用较多CPU资源（取决于刷新频率）
3. ST7789驱动可能存在初始化时序兼容性问题（依赖具体硬件连接）
4. 当前为测试项目，不适合直接用于生产环境
5. 组件版本未锁定，可能导致构建不一致

## 安全提醒

- ESP-NOW通信为明文传输，未启用TLS加密
- 默认无身份验证机制，适用于局域网测试环境
- 生产环境中应考虑增加适当的安全措施

## 技术支持和反馈

请使用以下反馈渠道：

* 技术查询，请访问[esp32.com](https://esp32.com/)论坛
* 功能请求或bug报告，请创建[GitHub issue](https://github.com/espressif/esp-idf/issues)
* QQ：2275012286
