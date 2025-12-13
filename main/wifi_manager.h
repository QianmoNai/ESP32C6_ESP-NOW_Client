#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <stdbool.h>
#include "esp_err.h"
#include "lwip/ip_addr.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

// 删除重复定义的 wifi_config_t 结构体，使用 ESP-IDF 提供的定义
// 添加对 esp_wifi.h 的引用以确保可以访问 wifi_config_t

typedef enum {
    WIFI_STATUS_DISCONNECTED,
    WIFI_STATUS_CONNECTING,
    WIFI_STATUS_CONNECTED,
    WIFI_STATUS_RECONNECTING
} wifi_status_t;

esp_err_t wifi_manager_init(void);
esp_err_t wifi_manager_connect(const char *ssid, const char *password);
esp_err_t wifi_manager_disconnect(void);
wifi_status_t wifi_manager_get_status(void);
bool wifi_manager_is_connected(void);
void wifi_manager_start_reconnect_task(void);
void wifi_manager_stop_reconnect_task(void);

// 添加缺失的函数声明
void wifi_manager_set_connected(void);
void wifi_manager_set_disconnected(void);

#endif // WIFI_MANAGER_H