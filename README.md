| Supported Targets | ESP32 | ESP32-C2 | ESP32-C3 | ESP32-C5 | ESP32-C6 | ESP32-C61 | ESP32-H2 | ESP32-P4 | ESP32-S2 | ESP32-S3 | Linux |
| ----------------- | ----- | -------- | -------- | -------- | -------- | --------- | -------- | -------- | -------- | -------- | ----- |

# ESP32 WiFi UDP通信演示程序

这是一个基于ESP-IDF开发的ESP32 WiFi和UDP通信演示程序。该程序展示了如何在ESP32平台上连接WiFi网络并通过UDP协议进行数据通信。

## 功能特点

- 自动连接到预设的WiFi网络
- WiFi状态监控和自动重连
- UDP数据发送和接收
- 网络连通性检测

## 如何使用示例

### 硬件要求

要运行此示例，您需要一块支持WiFi功能的ESP32开发板，例如ESP32-C6、ESP32、ESP32-S3等。

### 配置项目

1. 在[main/wifi_config.h](main/wifi_config.h)文件中设置您的WiFi SSID和密码：
   ```c
   #define WIFI_SSID "your_wifi_ssid"
   #define WIFI_PASSWORD "your_wifi_password"
   ```

2. （可选）在[main/udp_task.c](main/udp_task.c)中修改UDP通信配置：
   - 修改目标IP地址和端口号
   - 调整发送数据的频率

### 构建和烧录

按照针对您的开发板的详细说明进行操作：

- [ESP32 Getting Started Guide](https://docs.espressif.com/projects/esp-idf/en/stable/get-started/index.html)
- [ESP32-S2 Getting Started Guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s2/get-started/index.html)

使用以下命令构建、烧录和监控：

```bash
idf.py set-target esp32c6     # 根据您的芯片型号调整
idf.py build flash monitor
```

## 示例文件内容

该项目包含以下文件：

```
├── CMakeLists.txt
├── pytest_hello_world.py      用于自动化测试的Python脚本
├── main
│   ├── CMakeLists.txt
│   ├── hello_world_main.c     主程序入口
│   ├── wifi_manager.c         WiFi连接管理
│   ├── wifi_manager.h         WiFi连接管理头文件
│   ├── wifi_config.h          WiFi配置文件（需要修改）
│   ├── udp_task.c             UDP任务管理
│   ├── udp_task.h             UDP任务管理头文件
│   ├── udp_comm.c             UDP通信实现
│   ├── udp_comm.h             UDP通信头文件
│   ├── event_handler.c        事件处理器
│   └── event_handler.h        事件处理器头文件
└── README.md                  您当前阅读的文件
```

## 故障排除

* 程序上传失败
    * 硬件连接不正确：运行 `idf.py -p PORT monitor`，并重启开发板查看是否有输出日志。
    * 下载波特率过高：在 `menuconfig` 菜单中降低波特率，再试一次。

* WiFi连接失败
    * 检查[wifi_config.h](main/wifi_config.h)中的SSID和密码是否正确
    * 确保WiFi网络在范围内且正常工作

* UDP通信问题
    * 检查防火墙设置是否阻止了UDP流量
    * 验证目标IP地址和端口号是否正确

## 技术支持和反馈

请使用以下反馈渠道：

* 技术查询，请访问[esp32.com](https://esp32.com/)论坛
* 功能请求或bug报告，请创建[GitHub issue](https://github.com/espressif/esp-idf/issues)

我们会尽快回复您。