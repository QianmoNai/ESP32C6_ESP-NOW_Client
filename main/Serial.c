/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "Serial.h"

static const char *TAG = "SERIAL";

/**
 * @brief 初始化串口通信
 */
esp_err_t serial_comm_init(void)
{
    esp_err_t ret;
    
    // 配置 UART 参数
    uart_config_t uart_config = {
        .baud_rate = SERIAL_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    
    // 安装 UART 驱动
    // 注意：TX 和 RX 缓冲区大小均不能为 0，否则会导致发送或接收功能异常
    ret = uart_driver_install(SERIAL_UART_NUM, 
                              SERIAL_RX_BUF_SIZE,  // RX 缓冲区
                              SERIAL_TX_BUF_SIZE,  // TX 缓冲区
                              SERIAL_EVENT_QUEUE_SIZE,  // 事件队列大小
                              NULL,  // 不使用事件队列
                              0);    // 标志位
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to install UART driver: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // 配置 UART 参数
    ret = uart_param_config(SERIAL_UART_NUM, &uart_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure UART parameters: %s", esp_err_to_name(ret));
        uart_driver_delete(SERIAL_UART_NUM);
        return ret;
    }
    
    // 设置 GPIO 引脚
    ret = uart_set_pin(SERIAL_UART_NUM, 
                       SERIAL_TX_PIN,   // TXD
                       SERIAL_RX_PIN,   // RXD
                       SERIAL_RTS_PIN,  // RTS
                       SERIAL_CTS_PIN); // CTS
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set UART pins: %s", esp_err_to_name(ret));
        uart_driver_delete(SERIAL_UART_NUM);
        return ret;
    }
    
    ESP_LOGI(TAG, "UART initialized on GPIO%d(TX) and GPIO%d(RX)", 
             SERIAL_TX_PIN, SERIAL_RX_PIN);
    ESP_LOGI(TAG, "Baud rate: %d", SERIAL_BAUD_RATE);
    
    return ESP_OK;
}

/**
 * @brief 发送字符串
 */
int serial_send_string(const char *str)
{
    if (str == NULL) {
        return -1;
    }
    
    size_t len = strlen(str);
    if (len == 0) {
        return 0;
    }
    
    int tx_bytes = uart_write_bytes(SERIAL_UART_NUM, str, len);
    
    if (tx_bytes < 0) {
        ESP_LOGE(TAG, "Failed to send string: %s", esp_err_to_name(tx_bytes));
        return -1;
    }
    
    return tx_bytes;
}

/**
 * @brief 发送数据
 */
int serial_send_data(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0) {
        return -1;
    }
    
    int tx_bytes = uart_write_bytes(SERIAL_UART_NUM, data, len);
    
    if (tx_bytes < 0) {
        ESP_LOGE(TAG, "Failed to send data: %s", esp_err_to_name(tx_bytes));
        return -1;
    }
    
    return tx_bytes;
}

/**
 * @brief 读取串口数据（非阻塞）
 */
int serial_read_data(uint8_t *buffer, size_t max_len)
{
    if (buffer == NULL || max_len == 0) {
        return -1;
    }
    
    // 查询可用的数据长度
    size_t available = 0;
    uart_get_buffered_data_len(SERIAL_UART_NUM, &available);
    
    if (available == 0) {
        return 0;  // 没有数据可读
    }
    
    // 读取实际长度的数据（不超过 max_len）
    size_t read_len = (available < max_len) ? available : max_len;
    int rx_bytes = uart_read_bytes(SERIAL_UART_NUM, buffer, read_len, 0);
    
    if (rx_bytes < 0) {
        ESP_LOGE(TAG, "Failed to read data: %s", esp_err_to_name(rx_bytes));
        return -1;
    }
    
    return rx_bytes;
}

/**
 * @brief 读取一行数据（以\n 结尾）
 */
int serial_read_line(char *buffer, size_t max_len, uint32_t timeout_ms)
{
    if (buffer == NULL || max_len == 0) {
        return -1;
    }
    
    memset(buffer, 0, max_len);
    size_t index = 0;
    uint8_t byte;
    TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    TickType_t start_time = xTaskGetTickCount();
    
    while (index < max_len - 1) {
        // 检查是否超时
        if ((xTaskGetTickCount() - start_time) > timeout_ticks) {
            if (index == 0) {
                return -1;  // 超时且没有读到数据
            }
            break;  // 超时但已读到部分数据，返回已读数据
        }
        
        // 读取一个字节
        int rx_bytes = uart_read_bytes(SERIAL_UART_NUM, &byte, 1, pdMS_TO_TICKS(10));
        
        if (rx_bytes > 0) {
            if (byte == '\n') {
                buffer[index] = '\0';
                return index;  // 成功读取一行
            } else if (byte != '\r') {
                // 忽略回车符，只保留换行符作为结束标志
                buffer[index++] = byte;
            }
        }
    }
    
    buffer[index] = '\0';
    return index;
}
