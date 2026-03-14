#include "espnow_comm.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <string.h>

static const char *TAG = "espnow_comm";

// 消息队列句柄
static QueueHandle_t espnow_recv_queue = NULL;
static bool espnow_initialized = false;
static uint8_t broadcast_mac[ESP_NOW_ETH_ALEN] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// ESP-NOW发送回调函数
static void espnow_send_cb(const uint8_t *mac_addr, esp_now_send_status_t status)
{
    static uint32_t send_count = 0;
    static uint32_t success_count = 0;
    static uint32_t fail_count = 0;
    
    send_count++;
    
    if (status == ESP_NOW_SEND_SUCCESS) {
        success_count++;
        ESP_LOGI(TAG, "ESPNOW: [%lu] SUCCESS - Sent to %02X:%02X:%02X:%02X:%02X:%02X", 
                 send_count, mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
        ESP_LOGI(TAG, "ESPNOW: Stats - Success: %lu/%lu (%.1f%%), Fail: %lu", 
                 success_count, send_count, (float)success_count * 100 / send_count, fail_count);
    } else {
        fail_count++;
        ESP_LOGE(TAG, "ESPNOW: [%lu] FAILED - Send to %02X:%02X:%02X:%02X:%02X:%02X (Status: %d)", 
                 send_count, mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5], status);
        ESP_LOGE(TAG, "ESPNOW: Stats - Success: %lu/%lu (%.1f%%), Fail: %lu", 
                 success_count, send_count, (float)success_count * 100 / send_count, fail_count);
    }
}

// ESP-NOW接收回调函数
static void espnow_recv_cb(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len)
{
    static uint32_t recv_count = 0;
    static uint32_t queue_full_count = 0;
    espnow_message_t msg;
    
    recv_count++;
    
    // 复制发送方MAC地址
    memcpy(msg.mac_addr, recv_info->src_addr, ESP_NOW_ETH_ALEN);
    
    // 复制数据
    msg.len = (len > 250) ? 250 : len;
    memcpy(msg.data, data, msg.len);
    
    // 获取信号强度信息
    int8_t rssi = -128; // 默认值
    if (recv_info->rx_ctrl) {
        rssi = recv_info->rx_ctrl->rssi;
    }
    
    // 打印详细的接收信息
    ESP_LOGI(TAG, "ESPNOW: [%lu] RECV - %d bytes from %02X:%02X:%02X:%02X:%02X:%02X (RSSI: %d dBm)", 
             recv_count, len, msg.mac_addr[0], msg.mac_addr[1], msg.mac_addr[2], 
             msg.mac_addr[3], msg.mac_addr[4], msg.mac_addr[5], rssi);
    
    // 打印数据内容（十六进制格式）
    if (len > 0) {
        char hex_str[64] = {0};
        int hex_len = (len > 16) ? 16 : len; // 限制显示长度
        for (int i = 0; i < hex_len; i++) {
            snprintf(hex_str + i * 3, sizeof(hex_str) - i * 3, "%02X ", data[i]);
        }
        ESP_LOGI(TAG, "ESPNOW: Data[%d]: %s%s", len, hex_str, (len > 16) ? "..." : "");
        
        // 如果是ASCII可打印字符，也显示ASCII内容
        bool is_printable = true;
        for (int i = 0; i < len && i < 32; i++) {
            if (data[i] < 32 || data[i] > 126) {
                is_printable = false;
                break;
            }
        }
        if (is_printable) {
            char ascii_str[33] = {0};
            memcpy(ascii_str, data, (len > 32) ? 32 : len);
            ESP_LOGI(TAG, "ESPNOW: ASCII: \"%s\"", ascii_str);
        }
    }
    
    // 将消息添加到队列
    if (xQueueSend(espnow_recv_queue, &msg, pdMS_TO_TICKS(10)) != pdTRUE) {
        queue_full_count++;
        ESP_LOGW(TAG, "ESPNOW: Queue full! Message dropped (Queue full count: %lu)", queue_full_count);
        ESP_LOGW(TAG, "ESPNOW: Queue stats - Received: %lu, Dropped: %lu (%.1f%% drop rate)", 
                 recv_count, queue_full_count, (float)queue_full_count * 100 / recv_count);
    } else {
        ESP_LOGD(TAG, "ESPNOW: Message queued successfully (Queue items: %d)", 
                 uxQueueMessagesWaiting(espnow_recv_queue));
    }
}

esp_err_t espnow_comm_init(const espnow_comm_config_t* config)
{
    if (!config) {
        ESP_LOGE(TAG, "Invalid configuration");
        return ESP_ERR_INVALID_ARG;
    }

    // 初始化NVS（非易失性存储）
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition error, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_LOGI(TAG, "NVS initialized successfully");

    // 初始化默认事件循环
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Failed to create event loop: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "Event loop initialized");

    // 初始化WiFi（不连接到AP）
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ret = esp_wifi_init(&cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize WiFi: %s", esp_err_to_name(ret));
        return ret;
    }

    // 设置WiFi模式
    ret = esp_wifi_set_mode(config->mode);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set WiFi mode: %s", esp_err_to_name(ret));
        return ret;
    }

    // 启动WiFi
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start WiFi: %s", esp_err_to_name(ret));
        return ret;
    }

    // 设置WiFi信道（必须在WiFi启动后）
    ret = esp_wifi_set_channel(config->channel, WIFI_SECOND_CHAN_NONE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set WiFi channel: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "WiFi initialized in standalone mode on channel %d", config->channel);

    // 初始化ESP-NOW
    ret = esp_now_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize ESP-NOW: %s", esp_err_to_name(ret));
        return ret;
    }

    // 注册发送回调函数
    ret = esp_now_register_send_cb(espnow_send_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register send callback: %s", esp_err_to_name(ret));
        esp_now_deinit();
        return ret;
    }

    // 注册接收回调函数
    ret = esp_now_register_recv_cb(espnow_recv_cb);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register receive callback: %s", esp_err_to_name(ret));
        esp_now_deinit();
        return ret;
    }

    // 添加广播对等设备
    esp_now_peer_info_t peer_info = {0};
    memcpy(peer_info.peer_addr, broadcast_mac, ESP_NOW_ETH_ALEN);
    peer_info.channel = config->channel;  // 使用配置的信道
    peer_info.ifidx = ESP_IF_WIFI_STA;
    peer_info.encrypt = false;
    
    ret = esp_now_add_peer(&peer_info);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add broadcast peer: %s", esp_err_to_name(ret));
        esp_now_deinit();
        return ret;
    }

    // 创建接收消息队列
    espnow_recv_queue = xQueueCreate(10, sizeof(espnow_message_t));
    if (espnow_recv_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create receive queue");
        esp_now_deinit();
        return ESP_ERR_NO_MEM;
    }

    espnow_initialized = true;
    ESP_LOGI(TAG, "ESP-NOW communication initialized successfully");
    ESP_LOGI(TAG, "WiFi Channel: %d, Mode: %s", config->channel, 
             (config->mode == WIFI_MODE_STA) ? "STA" : "AP");
    
    return ESP_OK;
}

esp_err_t espnow_comm_send_broadcast(const uint8_t* data, uint8_t len)
{
    static uint32_t broadcast_count = 0;
    
    if (!data || len == 0 || !espnow_initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    if (len > 250) {
        ESP_LOGE(TAG, "Data length exceeds ESP-NOW limit (250 bytes)");
        return ESP_ERR_INVALID_ARG;
    }

    broadcast_count++;
    
    // 打印发送前的详细信息
    ESP_LOGI(TAG, "ESPNOW: [%lu] BROADCAST TX - %d bytes to FF:FF:FF:FF:FF:FF", 
             broadcast_count, len);
    
    // 打印数据内容（十六进制格式）
    if (len > 0) {
        char hex_str[64] = {0};
        int hex_len = (len > 16) ? 16 : len;
        for (int i = 0; i < hex_len; i++) {
            snprintf(hex_str + i * 3, sizeof(hex_str) - i * 3, "%02X ", data[i]);
        }
        ESP_LOGI(TAG, "ESPNOW: TX Data[%d]: %s%s", len, hex_str, (len > 16) ? "..." : "");
    }

    esp_err_t ret = esp_now_send(broadcast_mac, data, len);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ESPNOW: Broadcast send failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGD(TAG, "ESPNOW: Broadcast sent successfully");
    }
    
    return ret;
}

esp_err_t espnow_comm_send_unicast(const uint8_t* mac_addr, const uint8_t* data, uint8_t len)
{
    static uint32_t unicast_count = 0;
    
    if (!mac_addr || !data || len == 0 || !espnow_initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    if (len > 250) {
        ESP_LOGE(TAG, "Data length exceeds ESP-NOW limit (250 bytes)");
        return ESP_ERR_INVALID_ARG;
    }

    unicast_count++;
    
    // 打印发送前的详细信息
    ESP_LOGI(TAG, "ESPNOW: [%lu] UNICAST TX - %d bytes to %02X:%02X:%02X:%02X:%02X:%02X", 
             unicast_count, len, mac_addr[0], mac_addr[1], mac_addr[2], 
             mac_addr[3], mac_addr[4], mac_addr[5]);
    
    // 打印数据内容（十六进制格式）
    if (len > 0) {
        char hex_str[64] = {0};
        int hex_len = (len > 16) ? 16 : len;
        for (int i = 0; i < hex_len; i++) {
            snprintf(hex_str + i * 3, sizeof(hex_str) - i * 3, "%02X ", data[i]);
        }
        ESP_LOGI(TAG, "ESPNOW: TX Data[%d]: %s%s", len, hex_str, (len > 16) ? "..." : "");
    }

    // 检查并添加/修改对等设备
    esp_now_peer_info_t peer_info = {0};
    esp_err_t peer_ret = esp_now_get_peer(mac_addr, &peer_info);
    
    if (peer_ret == ESP_ERR_ESPNOW_NOT_FOUND) {
        // 对等设备不存在，添加新的
        memset(&peer_info, 0, sizeof(peer_info));
        memcpy(peer_info.peer_addr, mac_addr, ESP_NOW_ETH_ALEN);
        peer_info.channel = 0;  // 使用当前信道
        peer_info.ifidx = ESP_IF_WIFI_STA;
        peer_info.encrypt = false;
        
        esp_err_t ret = esp_now_add_peer(&peer_info);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "ESPNOW: Failed to add peer: %s", esp_err_to_name(ret));
            return ret;
        }
        ESP_LOGD(TAG, "ESPNOW: New peer added");
    } else {
        // 对等设备已存在，使用mod_peer更新（避免警告）
        peer_info.channel = 0;
        peer_info.ifidx = ESP_IF_WIFI_STA;
        peer_info.encrypt = false;
        
        esp_err_t ret = esp_now_mod_peer(&peer_info);
        if (ret != ESP_OK) {
            ESP_LOGD(TAG, "ESPNOW: Failed to mod peer: %s", esp_err_to_name(ret));
        }
    }

    esp_err_t ret = esp_now_send(mac_addr, data, len);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ESPNOW: Unicast send failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGD(TAG, "ESPNOW: Unicast sent successfully");
    }
    
    return ret;
}

esp_err_t espnow_comm_receive(espnow_message_t* msg)
{
    if (!msg || !espnow_initialized) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xQueueReceive(espnow_recv_queue, msg, 0) == pdTRUE) {
        return ESP_OK;
    }
    
    return ESP_ERR_TIMEOUT;
}

bool espnow_comm_is_ready(void)
{
    return espnow_initialized;
}

esp_err_t espnow_comm_stop(void)
{
    if (espnow_initialized) {
        esp_now_deinit();
        esp_wifi_stop();
        esp_wifi_deinit();
        
        // 清理事件循环和NVS
        esp_event_loop_delete_default();
        nvs_flash_deinit();
        
        if (espnow_recv_queue) {
            vQueueDelete(espnow_recv_queue);
            espnow_recv_queue = NULL;
        }
        
        espnow_initialized = false;
        ESP_LOGI(TAG, "ESP-NOW communication stopped");
    }
    
    return ESP_OK;
}