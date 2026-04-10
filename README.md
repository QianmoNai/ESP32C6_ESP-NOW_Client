# ESP32-C6 ESP-NOW 从机测试工程

这是一个基于 ESP-IDF 的 ESP32-C6 从机示例，当前实现的核心功能不是 LCD 显示，而是：

- 作为 ESP-NOW 从机与主机通信
- 通过 UART1 接收外部 MCU 的单字节数据
- 将 UART 数据转发给主机
- 解析主机下发的状态消息，并把对应从机状态通过 UART 回传

适合用于主从控制链路验证、无线状态回传、串口到 ESP-NOW 的桥接测试。

## 项目当前行为

上电后，程序会完成以下工作：

1. 初始化 UART1
2. 创建 UART -> ESP-NOW 转发队列
3. 启动串口接收任务，非阻塞读取单字节数据
4. 启动 ESP-NOW 任务，并以 `STA` 模式在固定信道上工作
5. 接收主机消息、解析状态、单播响应主机

当前数据流如下：

```text
外部 MCU --UART--> ESP32-C6 从机 --ESP-NOW--> 主机
主机 --ESP-NOW--> ESP32-C6 从机 --UART--> 外部 MCU
```

## 功能说明

- UART1 单字节接收与转发
- ESP-NOW 单播发送与接收
- 主机状态消息解析
- 根据 `SLAVE_NUMBER` 提取对应从机状态位
- 将状态值以 ASCII 数字加 `\r\n` 的形式发送到串口
- 周期性输出通信统计日志

## 硬件要求

- 1 块 ESP32-C6 开发板
- 1 个支持 ESP-NOW 的主机设备
- 1 个外部 MCU 或串口设备（可选，用于 UART 联调）

## 串口配置

当前串口配置定义在 [main/Serial.h](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/Serial.h)：

- UART 端口：`UART1`
- 波特率：`115200`
- TX 引脚：`GPIO4`
- RX 引脚：`GPIO6`
- 数据格式：`8N1`

建议按下面方式连接：

| ESP32-C6 | 外部设备 |
| --- | --- |
| `GPIO4` TX | 对方 RX |
| `GPIO6` RX | 对方 TX |
| `GND` | 对方 GND |

注意：

- 程序启动横幅里写的引脚提示与当前代码不一致时，请以 [main/Serial.h](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/Serial.h) 为准。
- UART 接收逻辑目前按“1 字节”处理，不是整包或整行协议。

## ESP-NOW 配置

当前关键配置位于 [main/espnow_task.c](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/espnow_task.c)：

- 主机 MAC 地址：`master_mac`
- 工作信道：当前代码默认 `channel = 1`
- Wi-Fi 模式：`WIFI_MODE_STA`

开始联调前，请至少检查下面两项：

1. 将 `master_mac` 改成你的主机 MAC 地址
2. 确保主从设备工作在相同信道

## 从机编号配置

在 [main/wifi_config.h](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/wifi_config.h) 中配置：

```c
#define SLAVE_NUMBER 1
```

`SLAVE_NUMBER` 取值范围为 `1-4`，用于从主机消息中提取对应位状态：

- `1`：千位
- `2`：百位
- `3`：十位
- `4`：个位

例如主机发送：

```text
MSG#3874@20ms
```

则：

- `SLAVE_NUMBER = 1` 时提取 `3`
- `SLAVE_NUMBER = 2` 时提取 `8`
- `SLAVE_NUMBER = 3` 时提取 `7`
- `SLAVE_NUMBER = 4` 时提取 `4`

提取后的状态值会通过 UART 发送为：

```text
<状态数字>\r\n
```

## 消息行为

### 主机 -> 从机

当前从机会处理来自 `master_mac` 的 ESP-NOW 消息。

其中最重要的一类是：

```text
MSG#xxx@yyyms
```

程序会提取 `#` 与 `@` 之间的数字，并按 `SLAVE_NUMBER` 取出对应状态位。

### 从机 -> 主机

从机向主机发送两类数据：

- 接收到主机消息后，回复 1 字节当前从机状态
- 当 UART 收到 1 字节数据时，立即将该字节单播转发给主机

## 快速开始

### 1. 安装 ESP-IDF

请先安装可用于 `esp32c6` 目标的 ESP-IDF 环境。

### 2. 修改配置

联调前建议检查以下文件：

- [main/espnow_task.c](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/espnow_task.c)：主机 MAC、ESP-NOW 信道
- [main/wifi_config.h](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/wifi_config.h)：`SLAVE_NUMBER`
- [main/Serial.h](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/Serial.h)：UART 引脚和波特率

### 3. 编译、烧录、查看日志

```bash
idf.py set-target esp32c6
idf.py build
idf.py -p <PORT> flash monitor
```

## 工程结构

```text
test1
├── CMakeLists.txt
├── README.md
├── backup.sh
├── sdkconfig
└── main
    ├── CMakeLists.txt
    ├── hello_world_main.c   程序入口，创建任务与队列
    ├── Serial.c             UART 初始化、发送、非阻塞接收
    ├── Serial.h             UART 引脚与参数配置
    ├── espnow_comm.c        ESP-NOW 初始化、收发、回调、队列
    ├── espnow_comm.h
    ├── espnow_task.c        主通信任务、状态解析、UART 转发
    ├── espnow_task.h
    ├── wifi_config.h        从机编号等本地配置
    ├── wifi_manager.c       预留的 Wi-Fi 管理代码
    ├── wifi_manager.h
    ├── event_handler.c      预留的事件处理代码
    └── event_handler.h
```

注意：

- 当前实际参与编译的核心源文件见 [main/CMakeLists.txt](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/CMakeLists.txt)。
- `wifi_manager.*` 和 `event_handler.*` 目前保留在目录中，但未加入当前组件编译列表。

## 已知注意事项

- [main/wifi_config.h](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/wifi_config.h) 中的 `YOUR_WIFI_SSID` 和 `YOUR_WIFI_PASSWORD` 在当前实现里没有实际参与 ESP-NOW 通信流程。
- [main/hello_world_main.c](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/hello_world_main.c) 中的启动提示文案和真实 UART 引脚定义可能不一致，联调时请以 [main/Serial.h](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/Serial.h) 为准。
- [main/espnow_task.c](/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1/main/espnow_task.c) 里关于“信道 6”的注释与当前实际配置 `channel = 1` 不一致，联调时请以代码赋值为准。

## 故障排查

### 无法烧录

- 确认开发板串口号正确
- 尝试降低烧录波特率
- 长按 `BOOT` 后重新下载

### 收不到 ESP-NOW 数据

- 主从设备信道是否一致
- `master_mac` 是否填写正确
- 双方是否都已启动并进入 ESP-NOW 工作状态
- 距离、供电、天线环境是否正常

### UART 无数据

- 交叉连接是否正确：`TX -> RX`、`RX -> TX`
- 双方波特率是否一致
- 是否共地
- 是否误按了启动横幅中的旧引脚说明接线

### 状态值不对

- 检查 `SLAVE_NUMBER` 是否设置正确
- 检查主机消息是否符合 `MSG#xxx@yyyms` 格式
- 检查主机编码的四位状态数字顺序是否和本工程约定一致

## 日志观察建议

串口监视器中可以重点关注以下几类日志：

- `SERIAL-RX`：串口收到的原始字节
- `espnow_comm`：ESP-NOW 收发详情和发送结果
- `espnow_task`：状态提取、转发、统计信息

如果需要继续完善，可以下一步补上：

- 主从通信时序图
- 实际测试截图
- 主机端协议文档
- 多从机部署说明
