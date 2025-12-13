#ifndef UDP_COMM_H
#define UDP_COMM_H

#include "esp_err.h"
#include "lwip/ip_addr.h"

/**
 * @brief UDP通信配置结构体
 * 
 * 该结构体用于配置UDP通信的基本参数，包括本地端口、远程IP地址和远程端口。
 * 使用示例：
 * udp_comm_config_t config = {
 *     .local_port = 8080,
 *     .remote_port = 8080,
 *     .remote_ip = "192.168.1.100"
 * };
 */
typedef struct {
    uint16_t local_port;     // 本地监听端口，范围1-65535，建议使用大于1024的端口以避免权限问题
    char remote_ip[16];      // 远程设备IP地址，格式为"xxx.xxx.xxx.xxx"的字符串，最大支持IPv4地址
    uint16_t remote_port;    // 远程设备端口，范围1-65535
} udp_comm_config_t;

/**
 * @brief 初始化UDP通信
 * 
 * 该函数初始化UDP通信模块，创建UDP套接字并绑定到指定的本地端口。
 * 如果指定了远程IP和端口，则建立连接；否则工作在无连接模式。
 * 
 * @param config 指向udp_comm_config_t结构体的指针，包含通信配置参数
 * @return esp_err_t 返回ESP_OK表示初始化成功，其他值表示失败
 *         可能的错误码：
 *         - ESP_ERR_INVALID_ARG: 参数无效（如端口为0）
 *         - ESP_FAIL: 套接字创建或绑定失败
 *         - ESP_ERR_NO_MEM: 内存分配失败
 */
esp_err_t udp_comm_init(const udp_comm_config_t* config);

/**
 * @brief 发送UDP数据包
 * 
 * 通过已初始化的UDP连接发送数据。如果在init时指定了远程地址，
 * 则数据将发送到该地址；否则需要在调用前确保已建立连接。
 * 
 * @param data 要发送的数据缓冲区指针，不能为NULL
 * @param len 要发送的数据长度，以字节为单位，最大支持UDP数据报大小（通常65507字节）
 * @return esp_err_t 返回ESP_OK表示数据已成功提交到网络栈，其他值表示失败
 *         注意：返回成功仅表示数据已交给底层协议栈，不保证对方已收到
 */
esp_err_t udp_comm_send(const char* data, size_t len);
esp_err_t udp_comm_send_to(const char* data, size_t len, const char* ip, uint16_t port);

/**
 * @brief 接收UDP数据包
 * 
 * 从UDP套接字接收数据。此函数会阻塞直到接收到数据或超时。
 * 可以获取发送方的IP地址和端口号，便于回复消息。
 * 
 * @param buffer 接收缓冲区，用于存储接收到的数据，不能为NULL
 * @param len 缓冲区的最大长度，函数不会写入超过此长度的数据以避免溢出
 * @param timeout_ms 超时时间（毫秒），-1表示无限等待，0表示非阻塞检查
 * @param remote_ip 输出参数，用于返回发送方的IP地址字符串，可为NULL（若不需要）
 * @param remote_port 输出参数，用于返回发送方的端口号，可为NULL（若不需要）
 * @return esp_err_t 返回ESP_OK表示成功接收到数据，其他值表示失败
 *         可能的错误码：
 *         - ESP_ERR_TIMEOUT: 接收超时
 *         - ESP_ERR_NO_MEM: 内存不足
 *         - ESP_FAIL: 接收过程中发生错误
 */
esp_err_t udp_comm_receive(char* buffer, size_t len, int timeout_ms, 
                          char* remote_ip, uint16_t* remote_port);

/**
 * @brief 检查网络连通性
 * 
 * 向指定IP和端口发送测试数据包以检查网络连通性。
 * 此函数不会影响现有的UDP连接，使用临时socket进行测试。
 * 
 * @param target_ip 目标IP地址字符串，格式为"xxx.xxx.xxx.xxx"
 * @param target_port 目标端口号
 * @return esp_err_t 返回ESP_OK表示连通性测试通过，其他值表示失败
 *         可能的错误码：
 *         - ESP_ERR_INVALID_ARG: 参数无效
 *         - ESP_FAIL: 网络不可达或目标不可达
 */
esp_err_t udp_comm_check_network_connectivity(const char* target_ip, uint16_t target_port);

/**
 * @brief 停止UDP通信
 * 
 * 关闭UDP套接字，释放相关资源。调用此函数后，必须重新调用init
 * 才能进行UDP通信。
 * 
 * @return esp_err_t 返回ESP_OK表示成功停止，其他值表示停止过程中发生错误
 *         即使返回错误，UDP通信也会被终止，只是可能有资源未完全释放
 */
esp_err_t udp_comm_stop(void);

#endif // UDP_COMM_H