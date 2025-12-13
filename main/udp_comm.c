#include "udp_comm.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include <string.h>

static const char *TAG = "udp_comm";

static int udp_socket = -1;
static struct sockaddr_in local_addr;
static struct sockaddr_in remote_addr;

esp_err_t udp_comm_init(const udp_comm_config_t* config)
{
    if (!config) {
        ESP_LOGE(TAG, "Invalid configuration");
        return ESP_ERR_INVALID_ARG;
    }

    // 创建UDP socket
    udp_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (udp_socket < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        return ESP_FAIL;
    }

    // 启用广播模式
    int broadcast = 1;
    if (setsockopt(udp_socket, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast)) < 0) {
        ESP_LOGE(TAG, "Failed to enable broadcast: errno %d", errno);
        close(udp_socket);
        udp_socket = -1;
        return ESP_FAIL;
    }

    // 优化socket缓冲区大小 - 增大以提高性能
    int recv_buffer_size = 8192;   // 接收缓冲区
    int send_buffer_size = 8192;   // 发送缓冲区
    setsockopt(udp_socket, SOL_SOCKET, SO_RCVBUF, &recv_buffer_size, sizeof(recv_buffer_size));
    setsockopt(udp_socket, SOL_SOCKET, SO_SNDBUF, &send_buffer_size, sizeof(send_buffer_size));

    // 配置本地地址
    memset(&local_addr, 0, sizeof(local_addr));
    local_addr.sin_family = AF_INET;
    local_addr.sin_port = htons(config->local_port);
    local_addr.sin_addr.s_addr = INADDR_ANY;

    // 绑定本地地址
    int err = bind(udp_socket, (struct sockaddr*)&local_addr, sizeof(local_addr));
    if (err < 0) {
        ESP_LOGE(TAG, "Socket unable to bind: errno %d", errno);
        close(udp_socket);
        udp_socket = -1;
        return ESP_FAIL;
    }

    // 配置远程地址为广播地址
    memset(&remote_addr, 0, sizeof(remote_addr));
    remote_addr.sin_family = AF_INET;
    remote_addr.sin_port = htons(config->remote_port);
    
    // 如果配置的IP是广播地址或特殊标记，使用广播
    if (strcmp(config->remote_ip, "255.255.255.255") == 0 || 
        strcmp(config->remote_ip, "0.0.0.0") == 0 ||
        strcmp(config->remote_ip, "BROADCAST") == 0) {
        remote_addr.sin_addr.s_addr = INADDR_BROADCAST;
        ESP_LOGI(TAG, "UDP initialized in BROADCAST mode");
    } else {
        remote_addr.sin_addr.s_addr = inet_addr(config->remote_ip);
    }

    ESP_LOGI(TAG, "UDP communication initialized. Local port: %d, Remote: %s:%d", 
             config->local_port, 
             remote_addr.sin_addr.s_addr == INADDR_BROADCAST ? "BROADCAST" : inet_ntoa(remote_addr.sin_addr),
             config->remote_port);

    return ESP_OK;
}

esp_err_t udp_comm_send(const char* data, size_t len)
{
    if (!data || len == 0 || udp_socket < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // 直接发送，无日志，无检查，性能最优
    int sent_bytes = sendto(udp_socket, data, len, 0, 
                           (struct sockaddr*)&remote_addr, sizeof(remote_addr));
    
    return (sent_bytes >= 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t udp_comm_receive(char* buffer, size_t len, int timeout_ms, 
                          char* remote_ip, uint16_t* remote_port)
{
    if (!buffer || len == 0) {
        ESP_LOGE(TAG, "Invalid buffer");
        return ESP_ERR_INVALID_ARG;
    }

    if (udp_socket < 0) {
        ESP_LOGE(TAG, "Socket not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // 设置接收超时
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    setsockopt(udp_socket, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    struct sockaddr_in source_addr;
    socklen_t source_addr_len = sizeof(source_addr);
    
    int recv_len = recvfrom(udp_socket, buffer, len - 1, 0, 
                           (struct sockaddr*)&source_addr, &source_addr_len);
    if (recv_len < 0) {
        if (errno == EAGAIN || errno == ETIMEDOUT) {
            ESP_LOGD(TAG, "Receive timeout");
            return ESP_ERR_TIMEOUT;
        } else {
            ESP_LOGE(TAG, "Error occurred during receiving: errno %d", errno);
            return ESP_FAIL;
        }
    }

    // 确保字符串以null结尾
    buffer[recv_len] = '\0';

    // 返回发送方信息
    if (remote_ip) {
        strcpy(remote_ip, inet_ntoa(source_addr.sin_addr));
    }
    if (remote_port) {
        *remote_port = ntohs(source_addr.sin_port);
    }

    // 接收所有来源的数据，只检查端口
    if (ntohs(source_addr.sin_port) != ntohs(remote_addr.sin_port)) {
        ESP_LOGD(TAG, "Received data from unexpected port: %d, expected: %d", 
                 ntohs(source_addr.sin_port), ntohs(remote_addr.sin_port));
        return ESP_ERR_INVALID_STATE; // 不是我们期望的端口
    }

    ESP_LOGD(TAG, "Received %d bytes from %s:%d", recv_len, 
             inet_ntoa(source_addr.sin_addr), ntohs(source_addr.sin_port));
    return recv_len;
}

esp_err_t udp_comm_check_network_connectivity(const char* target_ip, uint16_t target_port)
{
    if (!target_ip) {
        ESP_LOGE(TAG, "Target IP is NULL");
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "Checking network connectivity to %s:%d", target_ip, target_port);

    // 创建临时socket用于连通性测试
    int test_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (test_socket < 0) {
        ESP_LOGE(TAG, "Failed to create test socket: errno %d", errno);
        return ESP_FAIL;
    }

    // 设置超时
    struct timeval timeout;
    timeout.tv_sec = 2;
    timeout.tv_usec = 0;
    setsockopt(test_socket, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    // 配置目标地址
    struct sockaddr_in test_addr;
    memset(&test_addr, 0, sizeof(test_addr));
    test_addr.sin_family = AF_INET;
    test_addr.sin_port = htons(target_port);
    test_addr.sin_addr.s_addr = inet_addr(target_ip);

    // 发送测试数据包
    const char* test_data = "CONNECTIVITY_TEST";
    int result = sendto(test_socket, test_data, strlen(test_data), 0,
                       (struct sockaddr*)&test_addr, sizeof(test_addr));

    close(test_socket);

    if (result < 0) {
        ESP_LOGE(TAG, "Connectivity test failed: errno %d (%s)", errno, strerror(errno));
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Network connectivity test passed to %s:%d", target_ip, target_port);
    return ESP_OK;
}

esp_err_t udp_comm_send_to(const char* data, size_t len, const char* ip, uint16_t port)
{
    if (!data || len == 0 || !ip) {
        return ESP_ERR_INVALID_ARG;
    }

    if (udp_socket < 0) {
        return ESP_ERR_INVALID_STATE;
    }

    // 构造目标地址
    struct sockaddr_in dest_addr;
    memset(&dest_addr, 0, sizeof(dest_addr));
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(port);
    dest_addr.sin_addr.s_addr = inet_addr(ip);

    // 直接发送，无日志，无超时，性能最优
    int sent_bytes = sendto(udp_socket, data, len, 0, 
                           (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    return (sent_bytes >= 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t udp_comm_stop(void)
{
    if (udp_socket >= 0) {
        close(udp_socket);
        udp_socket = -1;
        ESP_LOGI(TAG, "UDP communication stopped");
    }
    return ESP_OK;
}