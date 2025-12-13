#pragma once

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "esp_wifi.h"
#include "nvs_flash.h" 
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "lvgl.h"

#include <stdio.h>
#include <string.h>  // For memcpy
#include "esp_system.h"
#include "UDP.h"

// WiFi连接状态枚举
typedef enum {
    WIFI_STATUS_DISCONNECTED = 0,
    WIFI_STATUS_CONNECTING,
    WIFI_STATUS_CONNECTED,
    WIFI_STATUS_FAILED
} wifi_connection_status_t;

// WiFi AP信息结构体
typedef struct {
    char ssid[33];
    char password[65];
    int8_t rssi;
    uint8_t channel;
    wifi_auth_mode_t authmode;
} wifi_ap_info_t;

extern uint16_t WIFI_NUM;
extern bool Scan_finish;
extern wifi_ap_info_t *wifi_ap_list;
extern uint16_t wifi_ap_count;
extern wifi_connection_status_t wifi_connection_status;
extern char connected_ssid[33];

void Wireless_Init(void);
void WIFI_Init(void *arg);
uint16_t WIFI_Scan(void);

// WiFi连接相关函数
esp_err_t wifi_connect(const char *ssid, const char *password);
esp_err_t wifi_disconnect(void);
wifi_connection_status_t get_wifi_status(void);
void get_connected_ssid(char *ssid, size_t max_len);
void wifi_get_ap_list(wifi_ap_info_t **ap_list, uint16_t *ap_count);
void wifi_free_ap_list(void);

// WiFi配置存储相关函数
esp_err_t wifi_config_save(const char *ssid, const char *password);
esp_err_t wifi_config_load(char *ssid, size_t ssid_len, char *password, size_t password_len);
esp_err_t wifi_config_clear(void);
bool wifi_config_exists(void);
esp_err_t wifi_auto_connect(void);

// WiFi自动重连相关函数
void wifi_auto_reconnect_enable(bool enable);
bool wifi_auto_reconnect_is_enabled(void);
void wifi_reconnect_timer_callback(lv_timer_t *timer);