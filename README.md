**English** | [简体中文](README.zh-CN.md)

# ESP32-C6 ESP-NOW host (1.47-inch LCD)

ESP-IDF host firmware for the **ESP32-C6**. UART1 accepts a 4-digit control command, ESP-NOW broadcasts that state to four slaves, and a 1.47-inch ST7789 LCD shows host status and whether each slave is online.

This page is the GitHub landing page. The same overview in Chinese is [README.zh-CN.md](README.zh-CN.md). A short index of the other notes is [docs/README.md](docs/README.md).

<p align="center">
  <a href="#what-it-is">What it is</a> ·
  <a href="#hardware">Hardware</a> ·
  <a href="#build">Build and flash</a> ·
  <a href="#uart">UART command</a> ·
  <a href="#esp-now">ESP-NOW</a> ·
  <a href="#screen">Screen</a> ·
  <a href="#layout">Layout</a> ·
  <a href="README.zh-CN.md"><strong>简体中文</strong></a>
</p>

<a id="what-it-is"></a>

## What it is

This tree is a host program for a contest or bench setup, not a generic board template. The CMake project name is `ESP32-C6-LCD-1.47-Test`. The repository default branch is `test`.

On boot the firmware does the following:

1. Start Wi-Fi in station mode and set the channel to `1`. It does not join an access point.
2. Initialize ESP-NOW, one WS2812 on GPIO8, the LCD and backlight, LVGL, and UART1.
3. Broadcast the current four-digit slave state once.
4. Wait for another 4-digit UART command before broadcasting again.
5. Show D1–D4 online state on the LCD from one-byte replies sent by the configured slave MAC addresses.

`main/Wireless/UDP.c` is compiled, and `app_main()` does not call `udp_comm_init()`, so a normal boot does not open a UDP socket. The four LVGL demos in `main/main.c` (`lv_demo_widgets` and the rest) are commented out. `Lvgl_Example1()` is the screen that runs. No touch controller is registered.

<a id="hardware"></a>

## Hardware and pins

### LCD

From [`main/LCD_Driver/ST7789.h`](main/LCD_Driver/ST7789.h). The panel driver is ST7789T on SPI2, 172×320, with an X offset of 34. `LCD_Init()` mirrors the panel on the X axis and sets the backlight to 75. `app_main()` then calls `BK_Light(50)`, so the backlight level after startup is 50 on a 0–100 scale. Backlight PWM is LEDC at 5 kHz on GPIO22.

| Function | GPIO |
| --- | --- |
| LCD SCLK | 7 |
| LCD MOSI | 6 |
| LCD MISO | 5 |
| LCD CS | 14 |
| LCD DC | 15 |
| LCD RST | 21 |
| Backlight | 22 |

### Other pins

| Function | GPIO | Source |
| --- | --- | --- |
| WS2812 data | 8 | [`main/RGB/RGB.h`](main/RGB/RGB.h) (`BLINK_GPIO`) |
| UART1 TX | 18 | [`main/Serial/Serial.h`](main/Serial/Serial.h) |
| UART1 RX | 19 | [`main/Serial/Serial.h`](main/Serial/Serial.h) |

The WS2812 path drives one LED through a color cycle (`RGB_Example`). It is not a link-status indicator. UART is 3.3 V TTL: cross TX and RX, and share ground with the other device.

<a id="software"></a>

## Software

Declared in [`main/idf_component.yml`](main/idf_component.yml), with the versions recorded in [`dependencies.lock`](dependencies.lock):

| Component | Declared | Locked in this tree |
| --- | --- | --- |
| ESP-IDF | `>=4.4` | 5.4.2 |
| `lvgl/lvgl` | `~8.3.0` | 8.3.11 |
| `espressif/led_strip` | `^2.4.1` | 2.5.5 |

The target in the committed `sdkconfig` is `esp32c6`, the CPU frequency is 160 MHz, the flash size is 4 MB, and LVGL color depth is 16. [`sdkconfig.defaults`](sdkconfig.defaults) also requests octal PSRAM at 80 MHz. The committed `sdkconfig` does not enable PSRAM, so a build that reuses this `sdkconfig` does not turn PSRAM on. [`partitions.csv`](partitions.csv) is the custom table: `nvs` at `0x9000` (24 KB), `factory` at `0x10000` (2 MB), and a `flash_test` FAT partition (528 KB).

<a id="build"></a>

## Build and flash

Install ESP-IDF with ESP32-C6 support, then from the repository root:

```bash
. $IDF_PATH/export.sh
idf.py set-target esp32c6
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

`set-target` is the first-time target selection. This tree is already set to `esp32c6`. `idf.py reconfigure` refreshes the CMake project when the environment has changed. Replace `/dev/ttyUSB0` with the serial device the board enumerates.

<a id="boot"></a>

## What happens after reset

`app_main()` in [`main/main.c`](main/main.c) runs in this order:

1. `Wireless_Init()` — NVS, Wi-Fi STA, channel 1, `espnow_comm_init()`
2. `RGB_Init()` and `RGB_Example()`
3. `LCD_Init()` and `BK_Light(50)`
4. `LVGL_Init()` and `Lvgl_Example1()`
5. `Serial_Init()` and `Serial_Set_Rx_Callback()`
6. `espnow_send_task` (priority 4, stack 4096) and `espnow_receive_task` (priority 3, stack 4096)
7. A loop that calls `lv_timer_handler()` every 10 ms

`espnow_comm_init()` also starts `espnow_task` at priority 5. Slave control state starts at `0000`. The send task broadcasts that state once, then blocks on a task notification.

<a id="uart"></a>

## UART command

The command parser is `serial_rx_callback()` in [`main/main.c`](main/main.c). UART1 is 115200 8N1, no hardware flow control. The RX task delivers each UART chunk to the callback. The callback keeps at most 15 bytes, ends the line at the first `\r` or `\n`, and accepts it only when what remains is exactly four digits. Bytes after that first line ending are not parsed as a second command. A command split across two UART events is ignored, and so is any other input. The echo and help replies in that function are commented out.

| Input | Effect |
| --- | --- |
| `0000` | Store `0 0 0 0`, then broadcast once |
| `1234` | Store those four digits (`0`–`9` each), then broadcast once |
| `9999` | Leave the four digits unchanged, write them back on UART as four characters plus `\r\n`, then broadcast once |

A command-triggered broadcast is tried up to three times, with 100 ms between failed attempts. The boot broadcast is a single attempt. The module API, separate from this command parser, is documented in [SERIAL_README.en.md](main/SERIAL_README.en.md).

<a id="esp-now"></a>

## ESP-NOW

### Channel and peers

The channel is `ESPNOW_DEFAULT_CHANNEL` (`1`) in [`main/Wireless/Wireless.h`](main/Wireless/Wireless.h). Slaves have to use that same channel. Peers are added with encryption off, on the current Wi-Fi channel. The broadcast address `FF:FF:FF:FF:FF:FF` is added at init. Other addresses are added when a packet arrives from them. The maximum payload length in this module is 250 bytes.

### Broadcast payload

The send task broadcasts an ASCII string:

```text
MSG#1234@5678ms
```

`1234` is the four stored digits. `5678` is milliseconds from `esp_timer_get_time() / 1000` (time since the esp_timer epoch, which starts at boot). The digits are the control state. They are not the on-screen online flags.

### Slave MAC addresses

The four addresses are the `slave_macs` array in [`main/Wireless/ESPNOW.c`](main/Wireless/ESPNOW.c). `app_main()` does not call `espnow_set_slave_mac()`. Replace the array, or call `espnow_set_slave_mac(slave_id, mac)` with `slave_id` from 1 to 4, before you rely on them.

| Screen label | ID | MAC in the tree |
| --- | --- | --- |
| D1 | 1 | `58:E6:C5:C1:4B:E0` |
| D2 | 2 | `58:E6:C5:C1:4F:C4` |
| D3 | 3 | `58:E6:C5:C1:4E:08` |
| D4 | 4 | `58:E6:C5:C1:52:64` |

### Reply from `60:55:F9:68:A7:80`

This address is not one of the four slaves. It is `serial_forward_mac` in `ESPNOW.c`, and the same bytes are repeated in `main.c`.

| Payload from that MAC | What the firmware does |
| --- | --- |
| One byte `0xA4` | Unicast four bytes back to that MAC. Byte *n* is `0x01` when slave *n* is online by the peer-table rule below, and `0x00` otherwise. The `0xA4` byte is not written to UART. |
| Any other payload | `Serial_Write` of that payload on UART1 |

The peer-table rule is `espnow_is_slave_online()`: the slave MAC is an enabled peer and `last_seen_time` is within `SLAVE_ONLINE_TIMEOUT_MS` (500 ms).

### Two readers on one queue

`espnow_task` (priority 5) and `espnow_receive_task` (priority 3) both call `xQueueReceive` on `espnow_receive_queue`. Each packet is taken by one of them. Both tasks implement the `60:55:F9:68:A7:80` reply and UART forward. Only `espnow_receive_task` calls `update_udp_status_display()`, which is what moves D1–D4.

<a id="screen"></a>

## Screen

`Lvgl_Example1()` builds two groups of labels.

Host, refreshed every 2 seconds from `espnow_get_status()`:

| ESP-NOW status | Label |
| --- | --- |
| `ESPNOW_STATUS_INITIALIZED` | `ESP-NOW Ready`, then `MAC:` with the local address and `Channel:` with `get_current_wifi_channel()` |
| `ESPNOW_STATUS_INITIALIZING` | `Initializing` |
| uninitialized or error | `Error` |

Slaves, refreshed every 100 ms:

- The lines are `D1` through `D4`.
- A line is green and ends in `on` when that slave’s configured MAC has delivered a **one-byte** packet to `update_udp_status_display()` within the last 500 ms.
- Otherwise the line is red and ends in `off`.
- The text before `on` / `off` stays `--` until a one-byte payload **greater than `0x0F`** arrives. That byte is shown as two hex digits, and the same byte is written to UART1.
- A one-byte payload in `0x00`–`0x0F` refreshes the 500 ms online window and leaves the hex text unchanged. It is not written to UART.
- A packet whose length is not 1 sets that line’s text back to `--` and does not refresh the online window.

`update_udp_send_time()` is empty. Sending a broadcast does not clear or restart the on-screen window.

<a id="layout"></a>

## Repository layout

```text
.
├── README.md                 English overview (GitHub landing page)
├── README.zh-CN.md           Chinese overview
├── docs/README.md            Short bilingual index
├── PROJECT-README.md         Older Chinese outline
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
    ├── SERIAL_README.md      UART module, Chinese
    ├── SERIAL_README.en.md   UART module, English
    ├── LCD_Driver            ST7789T and backlight
    ├── LVGL_Driver           LVGL flush and tick
    ├── LVGL_UI               Status screen
    ├── RGB                   WS2812
    ├── Serial                UART1
    └── Wireless              Wi-Fi, ESP-NOW, unused UDP
```

<a id="limits"></a>

## Limits

- Slave count, MAC addresses, and the channel are compile-time data. Nothing in the running UI edits them.
- UDP is linked in and left unstarted.
- D1–D4 move only for packets that `espnow_receive_task` wins from the shared queue. The higher-priority `espnow_task` can take the packet first.
- The on-screen 500 ms window and the `0xA4` peer-table window are two separate checks. A slave can disagree between the LCD and the four-byte reply.
- A late or lost reply drops the LCD line to `off` until the next one-byte packet.
- The four command digits are the broadcast payload. The screen does not print those digits.
- The tree is a bench host. It is not packaged as a production image.

<a id="next"></a>

## Possible follow-ups

These are not implemented:

1. Move the slave MACs, channel, and UART settings into `menuconfig`.
2. Add wiring photos or a photo of the status screen.
3. Call `udp_comm_init()` from the boot path, or stop compiling the unused UDP module.
4. Document the slave firmware beside this host. This repository contains the host only.

<a id="license"></a>

## Licenses

The repository root has no `LICENSE` file. These files keep their own terms:

- [`components/espressif__led_strip/LICENSE`](components/espressif__led_strip/LICENSE) — Apache License 2.0, for that component
- [`components/lvgl__lvgl/LICENCE.txt`](components/lvgl__lvgl/LICENCE.txt) — MIT licence, Copyright (c) 2021 LVGL Kft, for LVGL
- [`main/main.c`](main/main.c) begins with an Espressif SPDX header, `SPDX-License-Identifier: CC0-1.0`

## Contact

- QQ: `2275012286`

---

<p align="center">
  <a href="README.zh-CN.md">简体中文</a> ·
  <a href="docs/README.md">Doc index</a> ·
  <a href="main/SERIAL_README.en.md">UART module</a>
</p>
