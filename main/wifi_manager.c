#include "wifi_manager.h"
#include "event_handler.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "nvs_flash.h"

#define WIFI_RECONNECT_INTERVAL_MS 5000
#define MAX_RECONNECT_ATTEMPTS 10000 // 无限次重连

static const char *TAG = "wifi_manager";
static EventGroupHandle_t s_wifi_event_group;
static esp_netif_t *sta_netif = NULL;
static wifi_status_t current_status = WIFI_STATUS_DISCONNECTED;
static TaskHandle_t reconnect_task_handle = NULL;
static int reconnect_attempts = 0;
static char current_ssid[32] = {0};
static char current_password[64] = {0};

static void wifi_reconnect_task(void *pvParameters);
static esp_err_t wifi_init_sta(void);

esp_err_t wifi_manager_init(void)
{
    ESP_LOGI(TAG, "Initializing WiFi manager");
    
    // 初始化NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    s_wifi_event_group = xEventGroupCreate();
    if (s_wifi_event_group == NULL) {
        ESP_LOGE(TAG, "Failed to create event group");
        return ESP_FAIL;
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    sta_netif = esp_netif_create_default_wifi_sta();
    assert(sta_netif);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(event_handler_register());
    
    ESP_LOGI(TAG, "WiFi manager initialized successfully");
    return ESP_OK;
}

esp_err_t wifi_manager_connect(const char *ssid, const char *password)
{
    if (ssid == NULL) {
        ESP_LOGE(TAG, "SSID cannot be NULL");
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "Connecting to WiFi SSID:%s", ssid);
    
    strncpy(current_ssid, ssid, sizeof(current_ssid) - 1);
    if (password != NULL) {
        strncpy(current_password, password, sizeof(current_password) - 1);
    } else {
        memset(current_password, 0, sizeof(current_password));
    }
    
    current_status = WIFI_STATUS_CONNECTING;
    reconnect_attempts = 0;

    // 使用 ESP-IDF 定义的 wifi_config_t 结构体
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = {0},
            .password = {0}
        }
    };
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    if (password != NULL) {
        strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
    }

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_connect());

    return ESP_OK;
}

esp_err_t wifi_manager_disconnect(void)
{
    ESP_LOGI(TAG, "Disconnecting from WiFi");
    
    wifi_manager_stop_reconnect_task();
    esp_wifi_disconnect();
    current_status = WIFI_STATUS_DISCONNECTED;
    memset(current_ssid, 0, sizeof(current_ssid));
    memset(current_password, 0, sizeof(current_password));
    
    return ESP_OK;
}

wifi_status_t wifi_manager_get_status(void)
{
    return current_status;
}

bool wifi_manager_is_connected(void)
{
    EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

void wifi_manager_start_reconnect_task(void)
{
    if (reconnect_task_handle == NULL) {
        ESP_LOGI(TAG, "Starting WiFi reconnect task");
        xTaskCreate(wifi_reconnect_task, "wifi_reconnect", 4096, NULL, 5, &reconnect_task_handle);
    }
}

void wifi_manager_stop_reconnect_task(void)
{
    if (reconnect_task_handle != NULL) {
        ESP_LOGI(TAG, "Stopping WiFi reconnect task");
        vTaskDelete(reconnect_task_handle);
        reconnect_task_handle = NULL;
        reconnect_attempts = 0;
    }
}

void wifi_manager_set_connected(void)
{
    ESP_LOGI(TAG, "WiFi connected successfully");
    current_status = WIFI_STATUS_CONNECTED;
    reconnect_attempts = 0;
    xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    wifi_manager_stop_reconnect_task();
    
    // 显示网络信息
    esp_netif_ip_info_t ip_info;
    esp_err_t ret = esp_netif_get_ip_info(sta_netif, &ip_info);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "IP Address: " IPSTR, IP2STR(&ip_info.ip));
        ESP_LOGI(TAG, "Netmask: " IPSTR, IP2STR(&ip_info.netmask));
        ESP_LOGI(TAG, "Gateway: " IPSTR, IP2STR(&ip_info.gw));
        
        // 获取并显示WiFi信息
        wifi_ap_record_t ap_info;
        ret = esp_wifi_sta_get_ap_info(&ap_info);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Connected to AP: %s (Channel %d, RSSI %d)", 
                     ap_info.ssid, ap_info.primary, ap_info.rssi);
        }
    } else {
        ESP_LOGE(TAG, "Failed to get IP information");
    }
}

void wifi_manager_set_disconnected(void)
{
    ESP_LOGI(TAG, "WiFi disconnected");
    current_status = WIFI_STATUS_DISCONNECTED;
    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    
    if (strlen(current_ssid) > 0 && reconnect_attempts < MAX_RECONNECT_ATTEMPTS) {
        ESP_LOGI(TAG, "Starting reconnection attempt %d/%d", reconnect_attempts + 1, MAX_RECONNECT_ATTEMPTS);
        current_status = WIFI_STATUS_RECONNECTING;
        wifi_manager_start_reconnect_task();
    } else if (reconnect_attempts >= MAX_RECONNECT_ATTEMPTS) {
        ESP_LOGE(TAG, "Maximum reconnection attempts reached");
        xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        wifi_manager_stop_reconnect_task();
    }
}

static void wifi_reconnect_task(void *pvParameters)
{
    while (1) {
        if (!wifi_manager_is_connected() && strlen(current_ssid) > 0) {
            ESP_LOGI(TAG, "Attempting to reconnect to %s (attempt %d/%d)", 
                     current_ssid, reconnect_attempts + 1, MAX_RECONNECT_ATTEMPTS);
            
            esp_wifi_disconnect();
            vTaskDelay(pdMS_TO_TICKS(1000));
            
            esp_err_t result = esp_wifi_connect();
            if (result == ESP_OK) {
                reconnect_attempts++;
            }
            
            vTaskDelay(pdMS_TO_TICKS(WIFI_RECONNECT_INTERVAL_MS));
        } else {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
}