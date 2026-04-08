/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#ifndef SERIAL_H
#define SERIAL_H

#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_err.h"

// 串口配置参数
#define SERIAL_UART_NUM       UART_NUM_1
#define SERIAL_TX_PIN         ((gpio_num_t)4)
#define SERIAL_RX_PIN         ((gpio_num_t)6)
#define SERIAL_BAUD_RATE      115200
#define SERIAL_RTS_PIN        UART_PIN_NO_CHANGE
#define SERIAL_CTS_PIN        UART_PIN_NO_CHANGE

// 缓冲区大小
#define SERIAL_RX_BUF_SIZE    (256)
#define SERIAL_TX_BUF_SIZE    (256)

// 串口事件队列
#define SERIAL_EVENT_QUEUE_SIZE 10

/**
 * @brief 初始化串口通信
 * 
 * @return esp_err_t 
 *         - ESP_OK: 成功
 *         - 其他：失败
 */
esp_err_t serial_comm_init(void);

/**
 * @brief 发送字符串
 * 
 * @param str 要发送的字符串
 * @return int 发送的字节数
 */
int serial_send_string(const char *str);

/**
 * @brief 发送数据
 * 
 * @param data 数据缓冲区
 * @param len 数据长度
 * @return int 发送的字节数
 */
int serial_send_data(const uint8_t *data, size_t len);

/**
 * @brief 读取串口数据（非阻塞）
 * 
 * @param buffer 接收缓冲区
 * @param max_len 最大读取长度
 * @return int 实际读取的字节数
 */
int serial_read_data(uint8_t *buffer, size_t max_len);

/**
 * @brief 读取一行数据（以\n 结尾）
 * 
 * @param buffer 接收缓冲区
 * @param max_len 最大读取长度
 * @param timeout_ms 超时时间（毫秒）
 * @return int 实际读取的字节数，-1 表示超时
 */
int serial_read_line(char *buffer, size_t max_len, uint32_t timeout_ms);

#endif // SERIAL_H
