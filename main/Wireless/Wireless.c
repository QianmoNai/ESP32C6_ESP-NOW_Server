#include "Wireless.h"

uint16_t WIFI_NUM = 0;
bool Scan_finish = 0;

bool WiFi_Scan_Finish = 0;

// WiFi连接相关全局变量
wifi_ap_info_t *wifi_ap_list = NULL;
uint16_t wifi_ap_count = 0;
wifi_connection_status_t wifi_connection_status = WIFI_STATUS_DISCONNECTED;
char connected_ssid[33] = {0};
static esp_netif_t *sta_netif = NULL;
static EventGroupHandle_t wifi_event_group = NULL;
static const int WIFI_CONNECTED_BIT = BIT0;
static const int WIFI_FAIL_BIT = BIT1;

// WiFi自动重连相关变量
static bool auto_reconnect_enabled = true;
static lv_timer_t *reconnect_timer = NULL;
static uint8_t reconnect_attempts = 0;
static const uint8_t MAX_RECONNECT_ATTEMPTS = 0xff;
static const uint32_t RECONNECT_INTERVAL_MS = 5000; // 5秒重连间隔
// WiFi事件处理函数
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                               int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                esp_wifi_connect();
                break;
            case WIFI_EVENT_STA_DISCONNECTED:
                wifi_connection_status = WIFI_STATUS_DISCONNECTED;
                memset(connected_ssid, 0, sizeof(connected_ssid));
                xEventGroupClearBits(wifi_event_group, WIFI_CONNECTED_BIT);
                xEventGroupSetBits(wifi_event_group, WIFI_FAIL_BIT);
                printf("WiFi disconnected\n");
                
                // 如果启用了自动重连，启动重连定时器
                if (auto_reconnect_enabled) {
                    if (reconnect_timer == NULL) {
                        reconnect_timer = lv_timer_create(wifi_reconnect_timer_callback, RECONNECT_INTERVAL_MS, NULL);
                        printf("Auto reconnect enabled, will try to reconnect in %ld ms\n", (long)RECONNECT_INTERVAL_MS);
                    }
                }
                break;
            default:
                break;
        }
    } else if (event_base == IP_EVENT) {
        switch (event_id) {
            case IP_EVENT_STA_GOT_IP:
                wifi_connection_status = WIFI_STATUS_CONNECTED;
                ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
                printf("Got IP address: " IPSTR "\n", IP2STR(&event->ip_info.ip));
                xEventGroupSetBits(wifi_event_group, WIFI_CONNECTED_BIT);
                
                // 连接成功，停止重连定时器并重置重连次数
                if (reconnect_timer != NULL) {
                    lv_timer_del(reconnect_timer);
                    reconnect_timer = NULL;
                }
                reconnect_attempts = 0;
                
                // WiFi连接成功后初始化UDP
                static bool udp_initialized = false;
                if (!udp_initialized) {
                    esp_err_t ret = udp_comm_init();
                    if (ret != ESP_OK) {
                        printf("Failed to initialize UDP: %s\n", esp_err_to_name(ret));
                    } else {
                        printf("UDP initialized on port %d - broadcasting to all devices\n", UDP_PORT);
                        udp_initialized = true;
                    }
                }
                break;
            default:
                break;
        }
    }
}

void Wireless_Init(void)
{
    // Initialize NVS.
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK( ret );
    
    // 创建WiFi事件组
    wifi_event_group = xEventGroupCreate();
    
    // WiFi
    xTaskCreatePinnedToCore(
        WIFI_Init, 
        "WIFI task",
        8192, 
        NULL, 
        1, 
        NULL, 
        0);
        
    // UDP初始化将在WiFi连接成功后进行
}

void WIFI_Init(void *arg)
{
    ESP_ERROR_CHECK(esp_netif_init());                                                     
    ESP_ERROR_CHECK(esp_event_loop_create_default());                                       
    sta_netif = esp_netif_create_default_wifi_sta();                                  
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();                  
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));                                       
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));             
    ESP_ERROR_CHECK(esp_wifi_start());                             

    // 注册WiFi事件处理
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    // 启用WiFi自动重连功能
    wifi_auto_reconnect_enable(true);

    WIFI_NUM = WIFI_Scan();
    printf("WIFI:%d\r\n",WIFI_NUM);
    
    // 尝试自动连接WiFi
    if (!wifi_config_exists()) {
        // 如果没有保存的WiFi配置，使用代码中设置的默认WiFi
        printf("No saved WiFi config, using default settings\n");
        const char *default_ssid = "iQOO";  // 在这里设置您的WiFi名称
        const char *default_password = "zzh13850283016";  // 在这里设置您的WiFi密码
        wifi_connect(default_ssid, default_password);
    } else {
        wifi_auto_connect();
    }
    
    vTaskDelete(NULL);
}
uint16_t WIFI_Scan(void)
{
    uint16_t ap_count = 0;
    esp_wifi_scan_start(NULL, true);
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_count));
    
    // 分配内存存储AP信息
    if (wifi_ap_list != NULL) {
        free(wifi_ap_list);
        wifi_ap_list = NULL;
    }
    
    if (ap_count > 0) {
        wifi_ap_list = malloc(ap_count * sizeof(wifi_ap_info_t));
        if (wifi_ap_list != NULL) {
            wifi_ap_record_t *ap_records = malloc(ap_count * sizeof(wifi_ap_record_t));
            if (ap_records != NULL) {
                ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_records));
                
                for (uint16_t i = 0; i < ap_count; i++) {
                    strncpy(wifi_ap_list[i].ssid, (char *)ap_records[i].ssid, sizeof(wifi_ap_list[i].ssid) - 1);
                    wifi_ap_list[i].ssid[sizeof(wifi_ap_list[i].ssid) - 1] = '\0';
                    wifi_ap_list[i].rssi = ap_records[i].rssi;
                    wifi_ap_list[i].channel = ap_records[i].primary;
                    wifi_ap_list[i].authmode = ap_records[i].authmode;
                    wifi_ap_list[i].password[0] = '\0'; // 初始化密码为空
                }
                
                free(ap_records);
                wifi_ap_count = ap_count;
            } else {
                free(wifi_ap_list);
                wifi_ap_list = NULL;
                wifi_ap_count = 0;
            }
        }
    }
    
    esp_wifi_scan_stop();
    WiFi_Scan_Finish =1;
    Scan_finish = 1;
    return ap_count;
}




// WiFi连接功能实现
esp_err_t wifi_connect(const char *ssid, const char *password)
{
    if (wifi_connection_status == WIFI_STATUS_CONNECTING) {
        printf("WiFi is already connecting\n");
        return ESP_ERR_INVALID_STATE;
    }
    
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    wifi_config.sta.ssid[sizeof(wifi_config.sta.ssid) - 1] = '\0';
    
    if (password != NULL) {
        strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
        wifi_config.sta.password[sizeof(wifi_config.sta.password) - 1] = '\0';
    }
    
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;
    
    // 清除事件组中的所有位
    xEventGroupClearBits(wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
    
    // 设置连接状态
    wifi_connection_status = WIFI_STATUS_CONNECTING;
    strncpy(connected_ssid, ssid, sizeof(connected_ssid) - 1);
    connected_ssid[sizeof(connected_ssid) - 1] = '\0';
    
    printf("Connecting to WiFi SSID: %s\n", ssid);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_connect());
    
    // 等待连接结果
    EventBits_t bits = xEventGroupWaitBits(wifi_event_group,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdFALSE,
                                           pdFALSE,
                                           pdMS_TO_TICKS(10000));
    
    if (bits & WIFI_CONNECTED_BIT) {
        printf("Connected to WiFi SSID: %s\n", ssid);
        wifi_connection_status = WIFI_STATUS_CONNECTED;
        // 保存WiFi配置以便下次自动连接
        wifi_config_save(ssid, password && strlen(password) > 0 ? password : NULL);
        return ESP_OK;
    } else if (bits & WIFI_FAIL_BIT) {
        printf("Failed to connect to WiFi SSID: %s\n", ssid);
        wifi_connection_status = WIFI_STATUS_FAILED;
        return ESP_FAIL;
    } else {
        printf("UNEXPECTED EVENT for WiFi connection\n");
        wifi_connection_status = WIFI_STATUS_FAILED;
        return ESP_ERR_TIMEOUT;
    }
}

esp_err_t wifi_disconnect(void)
{
    esp_err_t ret = esp_wifi_disconnect();
    if (ret == ESP_OK) {
        wifi_connection_status = WIFI_STATUS_DISCONNECTED;
        memset(connected_ssid, 0, sizeof(connected_ssid));
        printf("WiFi disconnected\n");
    }
    return ret;
}

wifi_connection_status_t get_wifi_status(void)
{
    return wifi_connection_status;
}

void get_connected_ssid(char *ssid, size_t max_len)
{
    if (ssid != NULL && max_len > 0) {
        strncpy(ssid, connected_ssid, max_len - 1);
        ssid[max_len - 1] = '\0';
    }
}

void wifi_get_ap_list(wifi_ap_info_t **ap_list, uint16_t *ap_count)
{
    if (ap_list != NULL) {
        *ap_list = wifi_ap_list;
    }
    if (ap_count != NULL) {
        *ap_count = wifi_ap_count;
    }
}

void wifi_free_ap_list(void)
{
    if (wifi_ap_list != NULL) {
        free(wifi_ap_list);
        wifi_ap_list = NULL;
        wifi_ap_count = 0;
    }
}

// WiFi配置存储功能实现
#define WIFI_CONFIG_NAMESPACE "wifi_config"
#define WIFI_CONFIG_SSID_KEY "ssid"
#define WIFI_CONFIG_PASSWORD_KEY "password"

esp_err_t wifi_config_save(const char *ssid, const char *password)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    err = nvs_open(WIFI_CONFIG_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return err;
    
    err = nvs_set_str(nvs_handle, WIFI_CONFIG_SSID_KEY, ssid);
    if (err != ESP_OK) {
        nvs_close(nvs_handle);
        return err;
    }
    
    if (password != NULL && strlen(password) > 0) {
        err = nvs_set_str(nvs_handle, WIFI_CONFIG_PASSWORD_KEY, password);
        if (err != ESP_OK) {
            nvs_close(nvs_handle);
            return err;
        }
    }
    
    err = nvs_commit(nvs_handle);
    nvs_close(nvs_handle);
    
    return err;
}

esp_err_t wifi_config_load(char *ssid, size_t ssid_len, char *password, size_t password_len)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    err = nvs_open(WIFI_CONFIG_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) return err;
    
    size_t required_size = 0;
    
    // 读取SSID
    err = nvs_get_str(nvs_handle, WIFI_CONFIG_SSID_KEY, NULL, &required_size);
    if (err != ESP_OK) {
        nvs_close(nvs_handle);
        return err;
    }
    
    if (required_size > ssid_len) {
        nvs_close(nvs_handle);
        return ESP_ERR_NO_MEM;
    }
    
    err = nvs_get_str(nvs_handle, WIFI_CONFIG_SSID_KEY, ssid, &required_size);
    if (err != ESP_OK) {
        nvs_close(nvs_handle);
        return err;
    }
    
    // 读取密码
    err = nvs_get_str(nvs_handle, WIFI_CONFIG_PASSWORD_KEY, NULL, &required_size);
    if (err == ESP_OK) {
        if (required_size > password_len) {
            nvs_close(nvs_handle);
            return ESP_ERR_NO_MEM;
        }
        err = nvs_get_str(nvs_handle, WIFI_CONFIG_PASSWORD_KEY, password, &required_size);
    } else if (err == ESP_ERR_NVS_NOT_FOUND) {
        // 没有密码是正常的，设置为空字符串
        if (password_len > 0) {
            password[0] = '\0';
        }
        err = ESP_OK;
    }
    
    nvs_close(nvs_handle);
    return err;
}

esp_err_t wifi_config_clear(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    err = nvs_open(WIFI_CONFIG_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return err;
    
    err = nvs_erase_all(nvs_handle);
    if (err == ESP_OK) {
        err = nvs_commit(nvs_handle);
    }
    
    nvs_close(nvs_handle);
    return err;
}

bool wifi_config_exists(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    err = nvs_open(WIFI_CONFIG_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) return false;
    
    size_t required_size = 0;
    err = nvs_get_str(nvs_handle, WIFI_CONFIG_SSID_KEY, NULL, &required_size);
    
    nvs_close(nvs_handle);
    return (err == ESP_OK && required_size > 0);
}

esp_err_t wifi_auto_connect(void)
{
    char ssid[33] = {0};
    char password[65] = {0};
    
    if (!wifi_config_exists()) {
        printf("No WiFi configuration found\n");
        return ESP_ERR_NOT_FOUND;
    }
    
    esp_err_t err = wifi_config_load(ssid, sizeof(ssid), password, sizeof(password));
    if (err != ESP_OK) {
        printf("Failed to load WiFi configuration: %s\n", esp_err_to_name(err));
        return err;
    }
    
    printf("Auto-connecting to WiFi: %s\n", ssid);
    return wifi_connect(ssid, strlen(password) > 0 ? password : NULL);
}

// WiFi自动重连功能实现
void wifi_auto_reconnect_enable(bool enable)
{
    auto_reconnect_enabled = enable;
    printf("WiFi auto reconnect %s\n", enable ? "enabled" : "disabled");
    
    // 如果禁用自动重连，停止重连定时器
    if (!enable && reconnect_timer != NULL) {
        lv_timer_del(reconnect_timer);
        reconnect_timer = NULL;
        reconnect_attempts = 0;
    }
}

bool wifi_auto_reconnect_is_enabled(void)
{
    return auto_reconnect_enabled;
}

void wifi_reconnect_timer_callback(lv_timer_t *timer)
{
    // 检查是否已经连接
    if (wifi_connection_status == WIFI_STATUS_CONNECTED) {
        if (reconnect_timer != NULL) {
            lv_timer_del(reconnect_timer);
            reconnect_timer = NULL;
        }
        reconnect_attempts = 0;
        return;
    }
    
    // 检查重连次数
    if (reconnect_attempts >= MAX_RECONNECT_ATTEMPTS) {
        printf("Max reconnect attempts (%d) reached, stopping auto reconnect\n", MAX_RECONNECT_ATTEMPTS);
        if (reconnect_timer != NULL) {
            lv_timer_del(reconnect_timer);
            reconnect_timer = NULL;
        }
        reconnect_attempts = 0;
        return;
    }
    
    reconnect_attempts++;
    printf("Attempting to reconnect... (attempt %d/%d)\n", reconnect_attempts, MAX_RECONNECT_ATTEMPTS);
    
    // 尝试重新连接
    char ssid[33] = {0};
    char password[65] = {0};
    
    if (wifi_config_load(ssid, sizeof(ssid), password, sizeof(password)) == ESP_OK) {
        printf("Reconnecting to WiFi: %s\n", ssid);
        wifi_connect(ssid, strlen(password) > 0 ? password : NULL);
    } else {
        printf("Failed to load WiFi configuration for reconnect\n");
    }
}