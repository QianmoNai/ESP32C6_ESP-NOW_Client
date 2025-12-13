/*
 * SPDX-FileCopyrightText: 2010-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "esp_log.h"
#include "wifi_manager.h"
#include "wifi_config.h"
#include "udp_task.h"

#define WIFI_SSID YOUR_WIFI_SSID
#define WIFI_PASSWORD YOUR_WIFI_PASSWORD

static const char *TAG = "main";

extern EventGroupHandle_t s_wifi_event_group;

static void print_chip_info(void)
{
    /* Print chip information */
    esp_chip_info_t chip_info;
    uint32_t flash_size;
    esp_chip_info(&chip_info);
    printf("This is %s chip with %d CPU core(s), %s%s%s%s, ",
           CONFIG_IDF_TARGET,
           chip_info.cores,
           (chip_info.features & CHIP_FEATURE_WIFI_BGN) ? "WiFi/" : "",
           (chip_info.features & CHIP_FEATURE_BT) ? "BT" : "",
           (chip_info.features & CHIP_FEATURE_BLE) ? "BLE" : "",
           (chip_info.features & CHIP_FEATURE_IEEE802154) ? ", 802.15.4 (Zigbee/Thread)" : "");

    unsigned major_rev = chip_info.revision / 100;
    unsigned minor_rev = chip_info.revision % 100;
    printf("silicon revision v%d.%d, ", major_rev, minor_rev);
    if(esp_flash_get_size(NULL, &flash_size) != ESP_OK) {
        printf("Get flash size failed");
        return;
    }

    printf("%" PRIu32 "MB %s flash\n", flash_size / (uint32_t)(1024 * 1024),
           (chip_info.features & CHIP_FEATURE_EMB_FLASH) ? "embedded" : "external");

    printf("Minimum free heap size: %" PRIu32 " bytes\n", esp_get_minimum_free_heap_size());
}

static void wifi_status_monitor_task(void *pvParameters)
{
    wifi_status_t last_status = WIFI_STATUS_DISCONNECTED;
    
    while (1) {
        wifi_status_t current_status = wifi_manager_get_status();
        
        if (current_status != last_status) {
            switch (current_status) {
                case WIFI_STATUS_DISCONNECTED:
                    ESP_LOGI(TAG, "WiFi状态: 已断开");
                    // 停止UDP任务
                    udp_task_stop();
                    break;
                case WIFI_STATUS_CONNECTING:
                    ESP_LOGI(TAG, "WiFi状态: 连接中...");
                    break;
                case WIFI_STATUS_CONNECTED:
                    ESP_LOGI(TAG, "WiFi状态: 已连接");
                    // 启动UDP任务
                    udp_task_start();
                    break;
                case WIFI_STATUS_RECONNECTING:
                    ESP_LOGI(TAG, "WiFi状态: 重连中...");
                    break;
            }
            last_status = current_status;
        }
        
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

void app_main(void)
{
    //test
    ESP_LOGI(TAG, "ESP32-C6 WiFi连接演示程序启动");
    
    print_chip_info();
    
    ESP_ERROR_CHECK(wifi_manager_init());
    
    ESP_LOGI(TAG, "正在连接到WiFi: %s", WIFI_SSID);
    esp_err_t result = wifi_manager_connect(WIFI_SSID, WIFI_PASSWORD);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "WiFi连接失败: %s", esp_err_to_name(result));
        return;
    }
    
    xTaskCreate(wifi_status_monitor_task, "wifi_status_monitor", 2048, NULL, 5, NULL);
    
    ESP_LOGI(TAG, "程序运行中，按Ctrl+C退出");
    
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        
        if (wifi_manager_is_connected()) {
            //ESP_LOGI(TAG, "WiFi连接正常");
        } else {
            ESP_LOGW(TAG, "WiFi未连接，系统正在尝试重连...");
        }
    }
}