#include "event_handler.h"
#include "wifi_manager.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"

static const char *TAG = "event_handler";

extern EventGroupHandle_t s_wifi_event_group;

static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                             int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "WiFi station started");
                break;
                
            case WIFI_EVENT_STA_DISCONNECTED:
                ESP_LOGI(TAG, "WiFi disconnected");
                wifi_manager_set_disconnected();
                break;
                
            default:
                ESP_LOGD(TAG, "Unhandled WiFi event: %ld", event_id);
                break;
        }
    } else if (event_base == IP_EVENT) {
        switch (event_id) {
            case IP_EVENT_STA_GOT_IP:
                {
                    ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
                    ESP_LOGI(TAG, "Got IP address: " IPSTR, IP2STR(&event->ip_info.ip));
                    wifi_manager_set_connected();
                }
                break;
                
            default:
                ESP_LOGD(TAG, "Unhandled IP event: %ld", event_id);
                break;
        }
    }
}

esp_err_t event_handler_register(void)
{
    ESP_LOGI(TAG, "Registering event handlers");
    
    esp_err_t ret = esp_event_handler_register(WIFI_EVENT,
                                             ESP_EVENT_ANY_ID,
                                             &wifi_event_handler,
                                             NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register WiFi event handler: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ret = esp_event_handler_register(IP_EVENT,
                                    IP_EVENT_STA_GOT_IP,
                                    &wifi_event_handler,
                                    NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register IP event handler: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "Event handlers registered successfully");
    return ESP_OK;
}

esp_err_t event_handler_unregister(void)
{
    ESP_LOGI(TAG, "Unregistering event handlers");
    
    esp_err_t ret = esp_event_handler_unregister(WIFI_EVENT,
                                               ESP_EVENT_ANY_ID,
                                               &wifi_event_handler);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to unregister WiFi event handler: %s", esp_err_to_name(ret));
    }
    
    ret = esp_event_handler_unregister(IP_EVENT,
                                      IP_EVENT_STA_GOT_IP,
                                      &wifi_event_handler);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to unregister IP event handler: %s", esp_err_to_name(ret));
    }
    
    ESP_LOGI(TAG, "Event handlers unregistered");
    return ESP_OK;
}