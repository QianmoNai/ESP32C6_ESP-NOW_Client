#include "udp_task.h"
#include "udp_comm.h"
#include "wifi_manager.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "udp_task";

static TaskHandle_t udp_task_handle = NULL;
static TaskHandle_t udp_send_task_handle = NULL;
static bool udp_task_running = false;
static bool udp_send_task_running = false;

// 消息队列句柄
static QueueHandle_t udp_send_queue = NULL;

// 发送消息结构体
typedef struct {
    char data[64];
    size_t len;
} udp_send_msg_t;

static void udp_communication_task(void *pvParameters);
static void udp_send_task(void *pvParameters);

esp_err_t udp_task_start(void)
{
    if (udp_task_handle != NULL) {
        ESP_LOGW(TAG, "UDP task already running");
        return ESP_OK;
    }

    udp_task_running = true;
    
    // 只创建一个UDP任务，性能最优
    BaseType_t result = xTaskCreate(
        udp_communication_task,
        "udp_task",
        2048,  // 减少堆栈大小，节省内存
        NULL,
        10,    // 最高优先级，确保最快响应
        &udp_task_handle
    );

    if (result != pdPASS) {
        ESP_LOGE(TAG, "Failed to create UDP task");
        udp_task_running = false;
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "UDP task started");
    return ESP_OK;
}

esp_err_t udp_task_stop(void)
{
    if (udp_task_handle == NULL) {
        ESP_LOGW(TAG, "UDP task not running");
        return ESP_OK;
    }

    udp_task_running = false;
    
    vTaskDelete(udp_task_handle);
    udp_task_handle = NULL;
    
    ESP_LOGI(TAG, "UDP task stopped");
    return ESP_OK;
}

static void udp_communication_task(void *pvParameters)
{
    // UDP配置 - 使用广播模式
    udp_comm_config_t config = {
        .local_port = 4000,
        .remote_port = 4000,
        .remote_ip = "255.255.255.255"  // 广播地址，发送到网络中所有设备
    };
    
    ESP_LOGI(TAG, "UDP Configuration:");
    ESP_LOGI(TAG, "  Local Port: %d", config.local_port);
    ESP_LOGI(TAG, "  Remote IP: %s (Broadcast)", config.remote_ip);
    ESP_LOGI(TAG, "  Remote Port: %d", config.remote_port);

    // 初始化UDP通信
    esp_err_t ret = udp_comm_init(&config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize UDP communication: %s", esp_err_to_name(ret));
        udp_task_running = false;
        vTaskDelete(NULL);
    }

    ESP_LOGI(TAG, "UDP communication initialized successfully");
    
    // 测试网络连通性
    ESP_LOGI(TAG, "Testing network connectivity to remote host...");
    ret = udp_comm_check_network_connectivity(config.remote_ip, config.remote_port);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Network connectivity test failed, but continuing anyway...");
    } else {
        ESP_LOGI(TAG, "Network connectivity test passed");
    }

    // 使用静态缓冲区，避免重复分配栈空间
    static char recv_buffer[64];   // 减小缓冲区大小
    static char send_buffer[64];   // 减小缓冲区大小
    char remote_ip[16];
    int num_received=0;
    uint16_t remote_port;

    while (udp_task_running) {
        // 检查WiFi连接状态
        if (wifi_manager_is_connected()) {
            // 尝试接收消息（10ms超时，最快响应速度）
            int recv_len = udp_comm_receive(recv_buffer, sizeof(recv_buffer) - 1, 10, 
                                 remote_ip, &remote_port);
            if (recv_len > 0) {
                // 确保字符串以null结尾
                recv_buffer[recv_len] = '\0';  // 使用实际接收长度，更高效
                
                
                // 只有接收到来自192.168.185.111的数据才发送响应（一收一发）
                if (strcmp(remote_ip, "192.168.185.111") == 0) {
                    // 直接回发接收到的数据，性能最优
                    udp_comm_send_to(recv_buffer, recv_len, remote_ip, remote_port);
                }
                remote_ip[0] = '\0';
                recv_len = 0;
                // 移除else分支的调试日志，减少不必要的输出
            } else if (recv_len == ESP_ERR_INVALID_STATE) {
                ESP_LOGD(TAG, "Received data from unexpected port, ignoring");
            } else if (recv_len != ESP_ERR_TIMEOUT) {
                ESP_LOGW(TAG, "Error receiving UDP message: %s", esp_err_to_name(recv_len));
            }
        } else {
            ESP_LOGD(TAG, "WiFi not connected, skipping UDP communication");
        }

        // 等待1ms或任务被取消（最快响应速度）
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    // 清理资源
    udp_comm_stop();
    vTaskDelete(NULL);
}

static void udp_send_task(void *pvParameters)
{
    udp_send_msg_t send_msg;
    esp_err_t ret;
    uint32_t heartbeat_count = 0;
    uint32_t last_heartbeat_time = xTaskGetTickCount();
    uint32_t messages_processed = 0;
    uint32_t queue_full_count = 0;
    
    ESP_LOGI(TAG, "UDP send task started");
    
    while (udp_send_task_running) {
        // 检查队列状态
        UBaseType_t queue_items = uxQueueMessagesWaiting(udp_send_queue);
        if (queue_items >= 8) {  // 队列接近满
            queue_full_count++;
            ESP_LOGI(TAG, "Queue nearly full: %d items (full count: %lu)", queue_items, queue_full_count);
        }
        
        // 等待发送消息
        TickType_t wait_start = xTaskGetTickCount();
        BaseType_t queue_result = xQueueReceive(udp_send_queue, &send_msg, pdMS_TO_TICKS(100));
        TickType_t wait_end = xTaskGetTickCount();
        
        if (queue_result == pdTRUE) {
            TickType_t send_start = xTaskGetTickCount();
            // 发送UDP数据
            ret = udp_comm_send(send_msg.data, send_msg.len);
            TickType_t send_end = xTaskGetTickCount();
            
            messages_processed++;
            
            // 检查发送是否耗时过长
            TickType_t send_duration = send_end - send_start;
            if (send_duration > pdMS_TO_TICKS(50)) {  // 发送超过50ms
                ESP_LOGI(TAG, "Send operation took %ld ms (too slow)", send_duration * 1000 / configTICK_RATE_HZ);
            }
            
            if (ret != ESP_OK) {
                ESP_LOGI(TAG, "Failed to send UDP message: %s", esp_err_to_name(ret));
            } else {
                ESP_LOGI(TAG, "Response sent: %s", send_msg.data);
            }
        } else {
            // 队列为空，检查是否超时
            TickType_t wait_duration = wait_end - wait_start;
            if (wait_duration >= pdMS_TO_TICKS(100)) {
                // 正常超时，队列为空
            }
        }
        
        // 心跳检测 - 每10秒输出一次状态
        heartbeat_count++;
        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_heartbeat_time) >= pdMS_TO_TICKS(10000)) {
            float heartbeat_rate = (float)heartbeat_count * 1000 / ((current_time - last_heartbeat_time) * 1000 / configTICK_RATE_HZ);
            ESP_LOGI(TAG, "Send task heartbeat: %lu msgs processed, %.1f Hz, queue: %d items, full events: %lu", 
                     messages_processed, heartbeat_rate, uxQueueMessagesWaiting(udp_send_queue), queue_full_count);
            last_heartbeat_time = current_time;
            heartbeat_count = 0;
        }
    }
    
    ESP_LOGI(TAG, "UDP send task stopped - Total processed: %lu, Queue full events: %lu", messages_processed, queue_full_count);
    vTaskDelete(NULL);
}