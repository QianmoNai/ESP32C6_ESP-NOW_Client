#include "espnow_task.h"
#include "espnow_comm.h"
#include "wifi_manager.h"
#include "wifi_config.h"
#include "Serial.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <string.h>
#include <stdio.h>

// 引用 hello_world_main.c 中定义的转发队列
extern QueueHandle_t uart_to_espnow_queue;

static const char *TAG = "espnow_task";

static TaskHandle_t espnow_task_handle = NULL;
static bool espnow_task_running = false;
static uint32_t message_count = 0;

/**
 * @brief 从 MSG#xxx@yyyms 格式的消息中提取#和@之间的数字
 * @param data 接收到的原始数据
 * @param len 数据长度
 * @return 提取的数字（如 387），如果未找到则返回 0
 */
static uint32_t extract_message_number(const uint8_t* data, uint8_t len)
{
    if (!data || len < 5) {
        return 0;
    }
    
    // 查找 '#' 字符位置
    int hash_pos = -1;
    for (int i = 0; i < len; i++) {
        if (data[i] == '#') {
            hash_pos = i;
            break;
        }
    }
    
    if (hash_pos < 0) {
        return 0;
    }
    
    // 查找 '@' 字符位置
    int at_pos = -1;
    for (int i = hash_pos + 1; i < len; i++) {
        if (data[i] == '@') {
            at_pos = i;
            break;
        }
    }
    
    if (at_pos < 0 || at_pos <= hash_pos + 1) {
        return 0;
    }
    
    // 提取#和@之间的数字字符串
    char num_str[16] = {0};
    int num_len = at_pos - hash_pos - 1;
    if (num_len >= sizeof(num_str)) {
        num_len = sizeof(num_str) - 1;
    }
    
    memcpy(num_str, &data[hash_pos + 1], num_len);
    num_str[num_len] = '\0';
    
    // 转换为数字
    uint32_t number = atoi(num_str);
    
    ESP_LOGI(TAG, "Extracted number from MSG: %s -> %lu", num_str, number);
    
    return number;
}

static void espnow_communication_task(void *pvParameters);

static uint8_t master_mac[] = {0xAC, 0xEB, 0xE6, 0x1D, 0xD7, 0x84};

esp_err_t espnow_task_start(void)
{
    if (espnow_task_handle != NULL) {
        ESP_LOGW(TAG, "ESP-NOW task already running");
        return ESP_OK;
    }

    espnow_task_running = true;
    
    BaseType_t result = xTaskCreate(
        espnow_communication_task,
        "espnow_task",
        4096,  // 堆栈大小
        NULL,
        10,    // 最高优先级，确保最快响应
        &espnow_task_handle
    );

    if (result != pdPASS) {
        ESP_LOGE(TAG, "Failed to create ESP-NOW task");
        espnow_task_running = false;
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "ESP-NOW task started");
    return ESP_OK;
}

esp_err_t espnow_task_stop(void)
{
    if (espnow_task_handle == NULL) {
        ESP_LOGW(TAG, "ESP-NOW task not running");
        return ESP_OK;
    }

    espnow_task_running = false;
    
    vTaskDelete(espnow_task_handle);
    espnow_task_handle = NULL;
    
    ESP_LOGI(TAG, "ESP-NOW task stopped");
    return ESP_OK;
}

static void espnow_communication_task(void *pvParameters)
{
    // ESP-NOW配置 - 使用信道6与主机匹配
    espnow_comm_config_t config = {
        .channel = 1,
        .mode = WIFI_MODE_STA
    };
    
    ESP_LOGI(TAG, "ESP-NOW Configuration:");
    ESP_LOGI(TAG, "  WiFi Channel: %d", config.channel);
    ESP_LOGI(TAG, "  WiFi Mode: %s", (config.mode == WIFI_MODE_STA) ? "STA" : "AP");

    // 初始化ESP-NOW通信
    esp_err_t ret = espnow_comm_init(&config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize ESP-NOW communication: %s", esp_err_to_name(ret));
        espnow_task_running = false;
        vTaskDelete(NULL);
    }

    ESP_LOGI(TAG, "ESP-NOW communication initialized successfully");

    espnow_message_t recv_msg;
    uint32_t last_heartbeat_time = xTaskGetTickCount();
    uint32_t messages_received = 0;

    uint32_t messages_sent = 0;
    char send_value = (char)(messages_received & 0xFF);

    uint8_t send_data_flag = 0;
    uint8_t slave1_status = 0;  // 从机1的状态

    while (espnow_task_running) {
        // ESP-NOW通信应该始终就绪
        // 尝试接收消息
        ret = espnow_comm_receive(&recv_msg);
        if (ret == ESP_OK) {
            if (memcmp(recv_msg.mac_addr, master_mac, 6) == 0)
            {messages_received++;send_data_flag=1;}

            // 分析接收到的消息类型
            char msg_type[32] = "UNKNOWN";
            if (recv_msg.len >= 4) {
                if (recv_msg.data[0] == 0xAA && recv_msg.data[1] == 0xBB && 
                    recv_msg.data[2] == 0xCC && recv_msg.data[3] == 0xDD) {
                    strcpy(msg_type, "BROADCAST_TEST");
                } else if (recv_msg.len == 4) {
                    strcpy(msg_type, "4_BYTE_DATA");
                } else if (recv_msg.len == 1) {
                    strcpy(msg_type, "COMMAND");
                } else {
                    snprintf(msg_type, sizeof(msg_type), "DATA_%d_BYTES", recv_msg.len);
                }
            }
            
            if (messages_received % 10 == 0 || messages_received < 10) {
            ESP_LOGI(TAG, "MSG: [%lu] RX from %02X:%02X:%02X:%02X:%02X:%02X - Type: %s, Len: %d", 
                     messages_received,
                     recv_msg.mac_addr[0], recv_msg.mac_addr[1], recv_msg.mac_addr[2], 
                     recv_msg.mac_addr[3], recv_msg.mac_addr[4], recv_msg.mac_addr[5],
                     msg_type, recv_msg.len);
            }
            
            // 如果是 MSG#xxx@yyyms 格式的消息，提取数字并获取从机状态
            if (recv_msg.len >= 5 && recv_msg.data[0] == 'M' && recv_msg.data[1] == 'S' && recv_msg.data[2] == 'G') {
                uint32_t msg_number = extract_message_number(recv_msg.data, recv_msg.len);
                // 根据从机编号提取对应位的状态
                // SLAVE_NUMBER=1 取千位, =2 取百位, =3 取十位, =4 取个位
                static const uint32_t divisors[] = {1000, 100, 10, 1};
                slave1_status = (uint8_t)((msg_number / divisors[SLAVE_NUMBER - 1]) % 10);
                
                // 格式化要发送的字符串（发送从机状态）
                char uart_send_buf[32];
                snprintf(uart_send_buf, sizeof(uart_send_buf), "%d\r\n", slave1_status);
                
                // 通过串口发送从机状态
                serial_send_data((const uint8_t*)uart_send_buf, strlen(uart_send_buf));
                
                ESP_LOGI(TAG, "Slave%d status: %d (from %lu), sent via UART", SLAVE_NUMBER, slave1_status, msg_number);
            }

            // 回复接收到的消息（一收一发模式）
            // 发送当前从机状态给主机
            if(send_data_flag)
            {
                uint8_t response_data[1] = {slave1_status};
                ret = espnow_comm_send_unicast(recv_msg.mac_addr, response_data, 1);send_data_flag=0;
                if (ret == ESP_OK) {
                    messages_sent++;
                    if (messages_sent % 50 == 0) {
                        ESP_LOGI(TAG, "MSG: Sent slave%d status=%d to master (Sent: %lu, Received: %lu)", 
                                SLAVE_NUMBER, slave1_status, messages_sent, messages_received);
                    }
                } else {
                    ESP_LOGE(TAG, "MSG: Failed to send response: %s", esp_err_to_name(ret));
                }
            }

        } else if (ret != ESP_ERR_TIMEOUT) {
            ESP_LOGW(TAG, "MSG: Error receiving ESP-NOW message: %s", esp_err_to_name(ret));
        }

        // 检查 UART → ESP-NOW 转发队列，将单字节数据发给主机
        uint8_t fwd_byte;
        if (uart_to_espnow_queue != NULL &&
            xQueueReceive(uart_to_espnow_queue, &fwd_byte, 0) == pdTRUE) {
            esp_err_t fwd_ret = espnow_comm_send_unicast(master_mac, &fwd_byte, 1);
            if (fwd_ret == ESP_OK) {
                ESP_LOGI(TAG, "FWD: UART byte 0x%02X sent to master via ESP-NOW", fwd_byte);
            } else {
                ESP_LOGE(TAG, "FWD: Failed to send 0x%02X: %s", fwd_byte, esp_err_to_name(fwd_ret));
            }
        }

        // 心跳检测 - 每10秒输出一次状态
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_heartbeat_time) >= pdMS_TO_TICKS(10000)) {
            float uptime_seconds = (current_time - last_heartbeat_time) * 1000.0 / configTICK_RATE_HZ;
            float recv_rate = messages_received / uptime_seconds;
            float send_rate = messages_sent / uptime_seconds;
            float success_rate = (messages_received > 0) ? 
                                (float)messages_sent / messages_received * 100 : 0;
            
            ESP_LOGI(TAG, "=== ESP-NOW STATISTICS (Uptime: %.1fs) ===", uptime_seconds);
            ESP_LOGI(TAG, "Messages: Received %lu (%.2f msg/s), Sent %lu (%.2f msg/s)", 
                     messages_received, recv_rate, messages_sent, send_rate);
            ESP_LOGI(TAG, "Success Rate: %.1f%%, Total Processed: %lu", 
                     success_rate, message_count);
            
            // 通信质量评估
            if (recv_rate > 10) {
                ESP_LOGI(TAG, "Quality: EXCELLENT (High message rate)");
            } else if (recv_rate > 5) {
                ESP_LOGI(TAG, "Quality: GOOD (Moderate message rate)");
            } else if (recv_rate > 1) {
                ESP_LOGI(TAG, "Quality: FAIR (Low message rate)");
            } else if (messages_received > 0) {
                ESP_LOGI(TAG, "Quality: POOR (Very low message rate)");
            } else {
                ESP_LOGW(TAG, "Quality: NO COMMUNICATION (No messages received)");
            }
            
            last_heartbeat_time = current_time;
        }

        // 增加延迟，防止看门狗超时
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    // 清理资源
    espnow_comm_stop();
    ESP_LOGI(TAG, "ESP-NOW task completed - Total received: %lu, Total sent: %lu", 
             messages_received, messages_sent);
    vTaskDelete(NULL);
}
