/*
 * SPDX-FileCopyrightText: 2010-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "esp_log.h"
#include "espnow_task.h"
#include "Serial.h"

#define WIFI_SSID YOUR_WIFI_SSID
#define WIFI_PASSWORD YOUR_WIFI_PASSWORD

static const char *TAG = "main";

extern EventGroupHandle_t s_wifi_event_group;

// 串口接收任务句柄
TaskHandle_t serial_receive_task_handle = NULL;

// 串口接收任务 - 持续监听串口数据
static void serial_receive_task(void *pvParameters)
{
    printf("[SERIAL-RX] Serial receive task started\n");
    
    uint8_t rx_buffer[256];
    char line_buffer[256];
    uint32_t receive_count = 0;
    uint32_t last_stats_time = xTaskGetTickCount();
    
    printf("[SERIAL-RX] Listening on UART (GPIO%d=TX, GPIO%d=RX)\n", 
           SERIAL_TX_PIN, SERIAL_RX_PIN);
    
    while (1) {
        // 方式 1: 读取一行数据（以\n 结尾，超时 100ms）
        int line_len = serial_read_line(line_buffer, sizeof(line_buffer), 100);
        
        if (line_len > 0) {
            receive_count++;
            printf("[SERIAL-RX] Received line %lu (%d bytes): %s\n", 
                   receive_count, line_len, line_buffer);
            
            // 这里可以添加数据处理逻辑
            // 例如：解析命令、更新 UI、转发数据等
            
            // 示例：回显接收到的数据（Echo 模式）
            char echo_buffer[300];
            snprintf(echo_buffer, sizeof(echo_buffer), "%s\r\n", line_buffer);
            serial_send_string(echo_buffer);
        }
        
        // 方式 2: 非阻塞读取原始数据（如果需要处理二进制数据）
        // int rx_bytes = serial_read_data(rx_buffer, sizeof(rx_buffer));
        // if (rx_bytes > 0) {
        //     printf("[SERIAL-RX] Received %d bytes of raw data\n", rx_bytes);
        //     // 处理二进制数据...
        // }
        
        // 每 10 秒输出一次统计信息
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_stats_time) >= (10 * configTICK_RATE_HZ)) {
            printf("[SERIAL-STATS] Received %lu lines in last 10 seconds\n", receive_count);
            receive_count = 0;
            last_stats_time = current_time;
        }
        
        // 短暂延时，降低 CPU 占用
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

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



void app_main(void)
{
    ESP_LOGI(TAG, "ESP32-C6 ESP-NOW 通信演示程序启动");
    
    print_chip_info();
    
    // 初始化串口通信
    esp_err_t ret = serial_comm_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "串口通信初始化失败：%s", esp_err_to_name(ret));
        return;
    }
    
    ESP_LOGI(TAG, "UART initialized successfully");

    // 打印使用说明
    printf("\n");
    printf("╔════════════════════════════════════════════════════════╗\n");
    printf("║       UART RECEIVE MODE ACTIVATED                      ║\n");
    printf("║                                                        ║\n");
    printf("║  Features:                                             ║\n");
    printf("║    1. Line-based reception (ends with \\n)             ║\n");
    printf("║    2. Echo mode enabled                               ║\n");
    printf("║    3. Real-time processing                            ║\n");
    printf("║                                                        ║\n");
    printf("║  Wiring Check:                                         ║\n");
    printf("║    ESP32-C6 TX(GPIO18) -> MCU RX                       ║\n");
    printf("║    ESP32-C6 RX(GPIO19) -> MCU TX                       ║\n");
    printf("║    ESP32-C6 GND       -> MCU GND                      ║\n");
    printf("╚════════════════════════════════════════════════════════╝\n");
    printf("\n");
    
    // 创建串口接收任务
    if (xTaskCreate(serial_receive_task, "serial_receive", 4096, NULL, 3, &serial_receive_task_handle) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create serial receive task");
    } else {
        ESP_LOGI(TAG, "Serial receive task created (priority: 3, stack: 4096)");
    }
    
    // 直接启动 ESP-NOW 任务
    esp_err_t result = espnow_task_start();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "ESP-NOW 任务启动失败：%s", esp_err_to_name(result));
        return;
    }
    
    ESP_LOGI(TAG, "ESP-NOW 任务已启动，程序运行中");
    
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
