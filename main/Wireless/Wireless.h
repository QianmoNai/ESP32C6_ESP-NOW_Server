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
#include "ESPNOW.h"

// ESP-NOW默认信道（不连接WiFi时使用）
#define ESPNOW_DEFAULT_CHANNEL  1

void Wireless_Init(void);