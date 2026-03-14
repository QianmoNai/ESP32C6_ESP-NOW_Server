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

// 性能统计显示UI相关变量
extern lv_obj_t *stats_sent_label;
extern lv_obj_t *stats_recv_label;
extern lv_obj_t *stats_success_label;
extern lv_obj_t *stats_rssi_label;

void Lvgl_Example1(void);
void wifi_status_ui_create(lv_obj_t *parent);
void udp_status_ui_create(lv_obj_t *parent);
void stats_ui_create(lv_obj_t *parent);
void update_udp_status_display(const char *source_mac, const char *data, size_t data_len);
void configure_slave_mac(int slave_id, const uint8_t *mac_addr);
void update_udp_send_time(void);