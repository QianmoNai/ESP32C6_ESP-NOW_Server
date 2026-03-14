#include "Wireless.h"

// ESP-NOW相关全局变量
static bool espnow_initialized = false;


void Wireless_Init(void)
{
    // Initialize NVS.
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK( ret );
    
    // 初始化WiFi为Station模式（但不连接网络）
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();  // 创建默认网络接口但不使用返回值
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    
    // 设置WiFi信道（ESP-NOW需要在固定信道上工作）
    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_DEFAULT_CHANNEL, WIFI_SECOND_CHAN_NONE));
    
    printf("WiFi initialized in Station mode on channel %d (no network connection)\n", ESPNOW_DEFAULT_CHANNEL);
    
    // 初始化ESP-NOW
    ret = espnow_comm_init();
    if (ret != ESP_OK) {
        printf("Failed to initialize ESP-NOW: %s\n", esp_err_to_name(ret));
    } else {
        printf("ESP-NOW initialized successfully\n");
        espnow_initialized = true;
    }
}






