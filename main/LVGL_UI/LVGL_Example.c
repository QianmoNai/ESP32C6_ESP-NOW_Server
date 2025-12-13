#include "LVGL_Example.h"
#include "UDP.h"

// WiFi状态显示UI相关变量
lv_obj_t *wifi_status_label;
lv_obj_t *wifi_ssid_label;
lv_obj_t *wifi_ip_label;

// UDP状态显示UI相关变量
lv_obj_t *slave1_label;
lv_obj_t *slave2_label;
lv_obj_t *slave3_label;
lv_obj_t *slave4_label;

// UDP统计变量
static char slave1_data[64] = "--";
static char slave2_data[64] = "--";
static char slave3_data[64] = "--";
static char slave4_data[64] = "--";

// 状态跟踪变量
static bool slave1_status = false;
static bool slave2_status = false;
static bool slave3_status = false;
static bool slave4_status = false;
static uint32_t slave1_last_send_time = 0;
static uint32_t slave2_last_send_time = 0;
static uint32_t slave3_last_send_time = 0;
static uint32_t slave4_last_send_time = 0;
static uint32_t slave1_last_recv_time = 0;
static uint32_t slave2_last_recv_time = 0;
static uint32_t slave3_last_recv_time = 0;
static uint32_t slave4_last_recv_time = 0;

// 函数声明
static void update_wifi_status_timer_cb(lv_timer_t * t);
static void update_udp_status_timer_cb(lv_timer_t * t);

void Lvgl_Example1(void){
  // 创建WiFi和UDP状态显示界面
  wifi_status_ui_create(lv_scr_act());
  udp_status_ui_create(lv_scr_act());
}

// 简单的WiFi状态显示UI实现 - 添加颜色美化
void wifi_status_ui_create(lv_obj_t *parent)
{
    // 创建WiFi区域标题
    lv_obj_t *wifi_title = lv_label_create(parent);
    lv_label_set_text(wifi_title, "WiFi Status");
    lv_obj_set_style_text_font(wifi_title, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(wifi_title, lv_color_hex(0x2E7D32), 0);  // 深绿色
    lv_obj_align(wifi_title, LV_ALIGN_TOP_MID, 0, 10);
    
    // 创建WiFi状态标签
    wifi_status_label = lv_label_create(parent);
    lv_label_set_text(wifi_status_label, "Status: Initializing...");
    lv_obj_set_style_text_color(wifi_status_label, lv_color_hex(0x1B5E20), 0);  // 深绿色
    lv_obj_align(wifi_status_label, LV_ALIGN_TOP_MID, 0, 40);
    
    // 创建SSID标签
    wifi_ssid_label = lv_label_create(parent);
    lv_label_set_text(wifi_ssid_label, "SSID: --");
    lv_obj_set_style_text_color(wifi_ssid_label, lv_color_hex(0x33691E), 0);  // 中绿色
    lv_obj_align(wifi_ssid_label, LV_ALIGN_TOP_MID, 0, 65);
    
    // 创建IP地址标签
    wifi_ip_label = lv_label_create(parent);
    lv_label_set_text(wifi_ip_label, "IP: --.--.--.--");
    lv_obj_set_style_text_color(wifi_ip_label, lv_color_hex(0x33691E), 0);  // 中绿色
    lv_obj_align(wifi_ip_label, LV_ALIGN_TOP_MID, 0, 90);
    
    // 创建定时器更新状态
    lv_timer_create(update_wifi_status_timer_cb, 2000, NULL);
}

// UDP状态显示UI实现 - 添加颜色美化
void udp_status_ui_create(lv_obj_t *parent)
{
    // 创建从机1标签
    slave1_label = lv_label_create(parent);
    lv_label_set_text(slave1_label, "D1: --");
    lv_obj_set_style_text_font(slave1_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave1_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave1_label, LV_ALIGN_TOP_MID, 0, 150);
    
    // 创建从机2标签
    slave2_label = lv_label_create(parent);
    lv_label_set_text(slave2_label, "D2: --");
    lv_obj_set_style_text_font(slave2_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave2_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave2_label, LV_ALIGN_TOP_MID, 0, 175);
    
    // 创建从机3标签
    slave3_label = lv_label_create(parent);
    lv_label_set_text(slave3_label, "D3: --");
    lv_obj_set_style_text_font(slave3_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave3_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave3_label, LV_ALIGN_TOP_MID, 0, 200);
    
    // 创建从机4标签
    slave4_label = lv_label_create(parent);
    lv_label_set_text(slave4_label, "D4: --");
    lv_obj_set_style_text_font(slave4_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(slave4_label, lv_color_hex(0x1976D2), 0);  // 深蓝色
    lv_obj_align(slave4_label, LV_ALIGN_TOP_MID, 0, 225);
    
    // 创建定时器更新UDP状态 - 提高刷新率
    lv_timer_create(update_udp_status_timer_cb, 100, NULL);
}

static void update_wifi_status_timer_cb(lv_timer_t * t)
{
    wifi_connection_status_t status = get_wifi_status();
    char status_text[50];
    char ssid_text[50];
    char ip_text[50];
    
    // 更新状态
    switch (status) {
        case WIFI_STATUS_CONNECTED:
            strcpy(status_text, "Status: Connected");
            break;
        case WIFI_STATUS_CONNECTING:
            strcpy(status_text, "Status: Connecting...");
            break;
        case WIFI_STATUS_DISCONNECTED:
            strcpy(status_text, "Status: Disconnected");
            break;
        case WIFI_STATUS_FAILED:
            strcpy(status_text, "Status: Connection Failed");
            break;
        default:
            strcpy(status_text, "Status: Unknown");
            break;
    }
    
    // 更新SSID
    char current_ssid[33];
    get_connected_ssid(current_ssid, sizeof(current_ssid));
    if (strlen(current_ssid) > 0) {
        snprintf(ssid_text, sizeof(ssid_text), "SSID: %s", current_ssid);
    } else {
        strcpy(ssid_text, "SSID: --");
    }
    
    // 更新IP地址
    esp_netif_ip_info_t ip_info;
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (netif && esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
        snprintf(ip_text, sizeof(ip_text), "IP: " IPSTR, IP2STR(&ip_info.ip));
    } else {
        strcpy(ip_text, "IP: --.--.--.--");
    }
    
    // 更新显示
    lv_label_set_text(wifi_status_label, status_text);
    lv_label_set_text(wifi_ssid_label, ssid_text);
    lv_label_set_text(wifi_ip_label, ip_text);
}

// 更新UDP状态定时器回调
static void update_udp_status_timer_cb(lv_timer_t * t)
{
    char slave1_text[80];
    char slave2_text[80];
    char slave3_text[80];
    char slave4_text[80];
    
    // 获取当前时间
    uint32_t current_time = xTaskGetTickCount();
    uint32_t current_time_sec = current_time / configTICK_RATE_HZ;
    
    // 判断从机1状态：一发一收都在最近2秒内
    uint32_t slave1_send_sec = slave1_last_send_time / configTICK_RATE_HZ;
    uint32_t slave1_recv_sec = slave1_last_recv_time / configTICK_RATE_HZ;
    if ((current_time_sec - slave1_send_sec) <= 2 && (current_time_sec - slave1_recv_sec) <= 2 && 
        slave1_last_send_time > 0 && slave1_last_recv_time > 0) {
        slave1_status = true;
    } else {
        slave1_status = false;
    }
    
    // 判断从机2状态：一发一收都在最近2秒内
    uint32_t slave2_send_sec = slave2_last_send_time / configTICK_RATE_HZ;
    uint32_t slave2_recv_sec = slave2_last_recv_time / configTICK_RATE_HZ;
    if ((current_time_sec - slave2_send_sec) <= 2 && (current_time_sec - slave2_recv_sec) <= 2 && 
        slave2_last_send_time > 0 && slave2_last_recv_time > 0) {
        slave2_status = true;
    } else {
        slave2_status = false;
    }
    
    // 判断从机3状态：一发一收都在最近2秒内
    uint32_t slave3_send_sec = slave3_last_send_time / configTICK_RATE_HZ;
    uint32_t slave3_recv_sec = slave3_last_recv_time / configTICK_RATE_HZ;
    if ((current_time_sec - slave3_send_sec) <= 2 && (current_time_sec - slave3_recv_sec) <= 2 && 
        slave3_last_send_time > 0 && slave3_last_recv_time > 0) {
        slave3_status = true;
    } else {
        slave3_status = false;
    }
    
    // 判断从机4状态：一发一收都在最近2秒内
    uint32_t slave4_send_sec = slave4_last_send_time / configTICK_RATE_HZ;
    uint32_t slave4_recv_sec = slave4_last_recv_time / configTICK_RATE_HZ;
    if ((current_time_sec - slave4_send_sec) <= 2 && (current_time_sec - slave4_recv_sec) <= 2 && 
        slave4_last_send_time > 0 && slave4_last_recv_time > 0) {
        slave4_status = true;
    } else {
        slave4_status = false;
    }
    
    // 更新从机1显示，包含状态
    if (slave1_status) {
        snprintf(slave1_text, sizeof(slave1_text), "D1: %.30s on", slave1_data);
        lv_obj_set_style_text_color(slave1_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave1_text, sizeof(slave1_text), "D1: %.30s off", slave1_data);
        lv_obj_set_style_text_color(slave1_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新从机2显示，包含状态
    if (slave2_status) {
        snprintf(slave2_text, sizeof(slave2_text), "D2: %.30s on", slave2_data);
        lv_obj_set_style_text_color(slave2_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave2_text, sizeof(slave2_text), "D2: %.30s off", slave2_data);
        lv_obj_set_style_text_color(slave2_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新从机3显示，包含状态
    if (slave3_status) {
        snprintf(slave3_text, sizeof(slave3_text), "D3: %.30s on", slave3_data);
        lv_obj_set_style_text_color(slave3_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave3_text, sizeof(slave3_text), "D3: %.30s off", slave3_data);
        lv_obj_set_style_text_color(slave3_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新从机4显示，包含状态
    if (slave4_status) {
        snprintf(slave4_text, sizeof(slave4_text), "D4: %.30s on", slave4_data);
        lv_obj_set_style_text_color(slave4_label, lv_color_hex(0x388E3C), 0);  // 绿色表示在线
    } else {
        snprintf(slave4_text, sizeof(slave4_text), "D4: %.30s off", slave4_data);
        lv_obj_set_style_text_color(slave4_label, lv_color_hex(0xD32F2F), 0);  // 红色表示离线
    }
    
    // 更新显示
    lv_label_set_text(slave1_label, slave1_text);
    lv_label_set_text(slave2_label, slave2_text);
    lv_label_set_text(slave3_label, slave3_text);
    lv_label_set_text(slave4_label, slave4_text);
}

// 更新UDP接收数据显示
void update_udp_status_display(const char *source_ip, uint16_t source_port, const char *data, size_t data_len)
{
    // 判断是从机1还是从机2
    if (strcmp(source_ip, "192.168.185.239") == 0) {
        // 从机1数据
        size_t copy_len = (data_len < sizeof(slave1_data) - 1) ? data_len : sizeof(slave1_data) - 1;
        memcpy(slave1_data, data, copy_len);
        slave1_data[copy_len] = '\0';
        
        // 记录接收时间
        slave1_last_recv_time = xTaskGetTickCount();
    } else if (strcmp(source_ip, "192.168.185.215") == 0) {
        // 从机2数据
        size_t copy_len = (data_len < sizeof(slave2_data) - 1) ? data_len : sizeof(slave2_data) - 1;
        memcpy(slave2_data, data, copy_len);
        slave2_data[copy_len] = '\0';
        
        // 记录接收时间
        slave2_last_recv_time = xTaskGetTickCount();
    } else if (strcmp(source_ip, "192.168.185.26") == 0) {
        // 从机3数据
        size_t copy_len = (data_len < sizeof(slave3_data) - 1) ? data_len : sizeof(slave3_data) - 1;
        memcpy(slave3_data, data, copy_len);
        slave3_data[copy_len] = '\0';
        
        // 记录接收时间
        slave3_last_recv_time = xTaskGetTickCount();
    } else if (strcmp(source_ip, "192.168.185.122") == 0) {
        // 从机4数据
        size_t copy_len = (data_len < sizeof(slave4_data) - 1) ? data_len : sizeof(slave4_data) - 1;
        memcpy(slave4_data, data, copy_len);
        slave4_data[copy_len] = '\0';
        
        // 记录接收时间
        slave4_last_recv_time = xTaskGetTickCount();
    }
    // 其他IP地址的数据不显示在从机区域
}

// 更新UDP发送时间
void update_udp_send_time(void)
{
    // 每次发送时更新所有从机的发送时间
    // 因为我们是广播发送，所以所有从机都应该收到
    uint32_t current_time = xTaskGetTickCount();
    slave1_last_send_time = current_time;
    slave2_last_send_time = current_time;
    slave3_last_send_time = current_time;
    slave4_last_send_time = current_time;
}