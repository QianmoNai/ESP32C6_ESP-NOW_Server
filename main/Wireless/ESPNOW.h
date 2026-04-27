#pragma once

#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_timer.h"

// ESP-NOW配置常量
#define ESPNOW_QUEUE_SIZE       20        // 接收队列大小
#define ESPNOW_DATA_MAXLEN      250       // ESP-NOW最大数据长度
#define MAX_PEERS               20        // 最大对等节点数量
#define MAX_SLAVES              4         // 最大从机数量
// 移除硬编码的ESPNOW_CHANNEL，改为动态获取当前WiFi信道

// 从机控制状态结构体
typedef struct {
    uint8_t slave_status[MAX_SLAVES];     // 四个从机的控制状态 (0-9)
} slave_control_t;

// ESP-NOW对等节点状态
typedef enum {
    ESPNOW_PEER_UNINITIALIZED = 0,
    ESPNOW_PEER_INITIALIZING,
    ESPNOW_PEER_INITIALIZED,
    ESPNOW_PEER_FAILED
} espnow_peer_status_t;

// ESP-NOW对等节点信息
typedef struct {
    uint8_t mac_addr[6];                 // MAC地址
    espnow_peer_status_t status;         // 节点状态
    uint32_t last_seen_time;             // 最后收到数据的时间(ms)
    uint32_t send_success_count;         // 发送成功计数
    uint32_t send_fail_count;            // 发送失败计数
    bool enabled;                        // 是否启用
} espnow_peer_t;

// ESP-NOW数据包结构
typedef struct {
    uint8_t src_mac[6];                  // 源MAC地址
    size_t data_len;                     // 数据长度
    uint8_t data[ESPNOW_DATA_MAXLEN];    // 数据内容
    int8_t rssi;                         // 信号强度
} espnow_packet_t;

// ESP-NOW状态枚举
typedef enum {
    ESPNOW_STATUS_UNINITIALIZED = 0,
    ESPNOW_STATUS_INITIALIZING,
    ESPNOW_STATUS_INITIALIZED,
    ESPNOW_STATUS_ERROR
} espnow_status_t;

// 全局变量声明
extern espnow_status_t espnow_status;
extern espnow_peer_t espnow_peers[MAX_PEERS];
extern QueueHandle_t espnow_receive_queue;

// ESP-NOW性能统计结构体
typedef struct {
    uint32_t total_packets_sent;
    uint32_t total_packets_recv;
    uint32_t total_bytes_sent;
    uint32_t total_bytes_recv;
    uint32_t send_success_count;
    uint32_t send_fail_count;
    uint32_t queue_full_count;
    uint32_t start_time_ms;
    int8_t min_rssi;
    int8_t max_rssi;
    float avg_rssi;
} espnow_stats_t;

// ESP-NOW功能函数声明
esp_err_t espnow_comm_init(void);
esp_err_t espnow_deinit(void);
esp_err_t espnow_send_data(const uint8_t *data, size_t len, const uint8_t *dest_mac);
esp_err_t espnow_broadcast_data(const uint8_t *data, size_t len);
esp_err_t espnow_add_peer(const uint8_t *mac_addr);
esp_err_t espnow_remove_peer(const uint8_t *mac_addr);
esp_err_t espnow_remove_all_peers(void);
esp_err_t espnow_update_peer_channels(void);
bool espnow_is_peer(const uint8_t *mac_addr);
espnow_status_t espnow_get_status(void);
size_t espnow_get_peer_count(void);
void espnow_get_peer_list(espnow_peer_t **peer_list, size_t *peer_count);

// 性能统计函数
void espnow_reset_stats(void);
void espnow_get_stats(espnow_stats_t *stats);
void espnow_print_stats(void);

// 辅助函数
void mac_to_str(const uint8_t *mac, char *str, size_t max_len);
esp_err_t str_to_mac(const char *str, uint8_t *mac);
void get_device_mac(uint8_t *mac);
uint8_t get_current_wifi_channel(void);

// 从机控制状态函数
void espnow_init_slave_control(void);                          // 初始化从机控制状态
void espnow_set_slave_status(uint8_t slave_id, uint8_t status); // 设置指定从机的状态
uint8_t espnow_get_slave_status(uint8_t slave_id);              // 获取指定从机的状态
void espnow_get_all_slave_status(char *status_str);             // 获取所有从机状态字符串
void espnow_set_all_slave_status(const char *status_str);       // 设置所有从机状态
void espnow_toggle_slave_status(uint8_t slave_id);              // 切换指定从机的状态 (0<->1)
esp_err_t espnow_set_slave_mac(uint8_t slave_id, const uint8_t *mac_addr); // 设置指定从机MAC
const uint8_t *espnow_get_slave_mac(uint8_t slave_id);          // 获取指定从机MAC
uint8_t espnow_find_slave_id_by_mac(const uint8_t *mac_addr);   // 根据MAC查找从机ID
bool espnow_are_slave1_and_slave2_online(void);                 // 判断从机1和从机2是否都在线
bool espnow_is_slave_online(uint8_t slave_id);                  // 判断指定从机是否在线
void espnow_get_all_slave_online_states(uint8_t *states, size_t len); // 获取所有从机在线状态(0x00/0x01)

// ESP-NOW回调函数
void espnow_send_cb(const uint8_t *mac_addr, esp_now_send_status_t status);
void espnow_recv_cb(const esp_now_recv_info_t *recv_info, const uint8_t *data, int data_len);

// ESP-NOW任务函数
void espnow_task(void *pvParameters);
