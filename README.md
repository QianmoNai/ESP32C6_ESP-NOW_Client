# ESP32-C6 LCD 1.47英寸显示屏测试项目（作为ESP-NOW通信的从机）

本项目是基于ESP32-C6-mini开发板ESP-NOW通信功能测试与驱动开发的从机示例。

## 项目概述

该项目旨在实现在ESP32-C6平台上的ESP-NOW无线通信功能，用于机创比赛的无线电机控制，也可用于物联网原型开发。ESP-NOW是一种基于WiFi的直接通信协议，具有低延迟、高吞吐量的特点，适合设备间直接通信。

## 功能特点

- 自动连接到预设的WiFi网络
- WiFi状态监控和自动重连
- ESP-NOW数据发送和接收（支持广播和单播）
- 与主机设备进行双向通信
- 自动回复接收到的消息

## 如何使用示例

### 硬件要求

要运行此示例，您需要一块ESP32-C6-mini开发板（从机）和微雪1.47英寸LCD显示屏ESP32-C6开发板（主机）。

### 配置项目

1. 在[main/wifi_config.h](main/wifi_config.h)文件中设置您的WiFi SSID和密码：
   ```c
   #define WIFI_SSID "your_wifi_ssid"
   #define WIFI_PASSWORD "your_wifi_password"
   ```

2. （可选）在[main/espnow_task.c](main/espnow_task.c)中修改ESP-NOW通信配置：
   - 修改WiFi信道（默认为6，与主机保持一致）
   - 调整发送数据的频率
   - 修改广播消息的内容和间隔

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
├── RELEASE_V1.0.md            版本发布说明
├── pytest_hello_world.py      用于自动化测试的Python脚本
├── main
│   ├── CMakeLists.txt
│   ├── hello_world_main.c     主程序入口
│   ├── wifi_manager.c         WiFi连接管理
│   ├── wifi_manager.h         WiFi连接管理头文件
│   ├── wifi_config.h          WiFi配置文件（需要修改）
│   ├── espnow_task.c          ESP-NOW任务管理
│   ├── espnow_task.h          ESP-NOW任务管理头文件
│   ├── espnow_comm.c          ESP-NOW通信实现
│   ├── espnow_comm.h          ESP-NOW通信头文件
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

* ESP-NOW通信问题
    * 确保主机和从机在同一WiFi信道上（默认为信道6）
    * 检查设备间的距离和信号强度
    * 验证MAC地址配置是否正确
    * 确保WiFi已正常连接

* LCD显示问题
    * 检查LCD连线是否正确
    * 确认使用的GPIO引脚配置是否匹配硬件连接

## 技术支持和反馈

请使用以下反馈渠道：

* 技术查询，请访问[esp32.com](https://esp32.com/)论坛
* 功能请求或bug报告，请创建[GitHub issue](https://github.com/espressif/esp-idf/issues)
* QQ：2275012286