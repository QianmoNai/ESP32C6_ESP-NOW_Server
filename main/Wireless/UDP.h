#pragma once

#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/dns.h"
#include "lwip/netdb.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_netif.h"

// UDP配置常量
#define UDP_PORT            4000      // UDP通信端口
#define UDP_BUFFER_SIZE     1024      // 接收缓冲区大小
#define MAX_TARGET_IPS      2         // 最大目标IP数量

// 目标IP地址结构
typedef struct {
    uint32_t ip_addr;                 // IP地址(网络字节序)
    uint16_t port;                    // 端口号
    bool enabled;                     // 是否启用
} udp_target_t;

// UDP数据包结构
typedef struct {
    uint32_t src_ip;                  // 源IP地址(网络字节序)
    uint16_t src_port;                // 源端口
    size_t data_len;                  // 数据长度
    uint8_t data[UDP_BUFFER_SIZE];    // 数据内容
} udp_packet_t;

// UDP状态枚举
typedef enum {
    UDP_STATUS_DISCONNECTED = 0,
    UDP_STATUS_CONNECTING,
    UDP_STATUS_CONNECTED,
    UDP_STATUS_ERROR
} udp_status_t;

// 全局变量声明
extern udp_status_t udp_status;
extern udp_target_t target_ips[MAX_TARGET_IPS];
extern QueueHandle_t udp_receive_queue;

// UDP功能函数声明
esp_err_t udp_comm_init(void);
esp_err_t udp_deinit(void);
esp_err_t udp_send_data(const uint8_t *data, size_t len, uint32_t target_ip, uint16_t target_port);
esp_err_t udp_broadcast_data(const uint8_t *data, size_t len);
esp_err_t udp_add_target_ip(const char *ip_str, uint16_t port);
esp_err_t udp_remove_target_ip(uint32_t ip_addr);
bool udp_is_target_ip(uint32_t ip_addr);
udp_status_t udp_get_status(void);
void udp_task(void *pvParameters);

// 辅助函数
uint32_t ip_str_to_addr(const char *ip_str);
void addr_to_ip_str(uint32_t ip_addr, char *ip_str, size_t max_len);