#pragma once

#include "lvgl.h"
#include "demos/lv_demos.h"

#include "LVGL_Driver.h"
#include "Wireless.h"

#define EXAMPLE1_LVGL_TICK_PERIOD_MS  1000

// WiFi状态显示UI相关变量
extern lv_obj_t *wifi_status_label;
extern lv_obj_t *wifi_ssid_label;
extern lv_obj_t *wifi_ip_label;

// UDP状态显示UI相关变量
extern lv_obj_t *slave1_label;
extern lv_obj_t *slave2_label;
extern lv_obj_t *slave3_label;
extern lv_obj_t *slave4_label;

void Lvgl_Example1(void);
void wifi_status_ui_create(lv_obj_t *parent);
void udp_status_ui_create(lv_obj_t *parent);
void update_udp_status_display(const char *source_ip, uint16_t source_port, const char *data, size_t data_len);
void update_udp_send_time(void);