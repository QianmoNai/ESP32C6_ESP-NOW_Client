<p align="center">
  <a href="README.md">English</a> |
  <strong>简体中文</strong>
</p>

> **English:** [README.md](README.md) is the default project overview. This file is the Chinese overview（中文总览）.

# ESP32-C6 ESP-NOW 从机

基于 ESP-IDF 的 **ESP32-C6 ESP-NOW 从机**。它从外部 MCU 的 UART1 读取单字节，把每个字节转发给一台主机，并把主机状态消息中对应的一位数字从 UART1 回传。

```text
外部 MCU --UART1--> ESP32-C6 从机 --ESP-NOW--> 主机
主机 --ESP-NOW--> ESP32-C6 从机 --UART1--> 外部 MCU
```

CMake 工程名是 `test1`。仓库里的 [`sdkconfig`](sdkconfig) 选择目标 `esp32c6`、2 MB Flash、DIO，以及单应用分区表。该文件中的 `CONFIG_IDF_INIT_VERSION` 为 `5.4.2`。

## 当前实际运行的程序

[`main/CMakeLists.txt`](main/CMakeLists.txt) 参与编译的源文件是 [`hello_world_main.c`](main/hello_world_main.c)、[`Serial.c`](main/Serial.c)、[`espnow_comm.c`](main/espnow_comm.c) 和 [`espnow_task.c`](main/espnow_task.c)。

复位后 `app_main` 依次做这些事：

1. 打印芯片信息。
2. 初始化 UART1。
3. 打印一段启动横幅。横幅里仍写着 GPIO18 / GPIO19、按行接收和回显。实际引脚和接收任务以本节后面的说明为准。
4. 创建 UART → ESP-NOW 字节队列（深度 64）。
5. 启动串口接收任务（优先级 3，栈 4096）。
6. 启动 ESP-NOW 任务（优先级 10，栈 4096）。

串口任务每次读 1 个字节并放入队列。ESP-NOW 任务以 STA 模式在固定信道上启动 Wi-Fi，接收数据帧，解析主机状态文本，把取出的数字写到 UART，向主机回复 1 字节状态，并把队列里的 UART 字节转发给主机。

[`wifi_manager.c`](main/wifi_manager.c)、[`event_handler.c`](main/event_handler.c) 和 [`udp_task.h`](main/udp_task.h) 仍在目录中，没有加入当前组件的编译列表。仓库里没有 `udp_task.c`。

## 硬件

- 1 块 ESP32-C6 开发板
- 1 台与从机同信道的 ESP-NOW 主机，MAC 与从机固件中的地址一致
- 需要联调串口桥时，再接 1 个外部 MCU 或 USB 转串口

程序同时使用两路 UART：

| 端口 | 作用 | 本仓库中的设置 |
| --- | --- | --- |
| UART0 | ESP-IDF 控制台，以及 `idf.py monitor` | 默认引脚，115200（[`sdkconfig`](sdkconfig) 中的 `CONFIG_ESP_CONSOLE_UART_DEFAULT`、`CONFIG_ESP_CONSOLE_UART_BAUDRATE`） |
| UART1 | 外部 MCU 数据 | GPIO4 为 TX，GPIO6 为 RX，115200 8N1，无流控（[`main/Serial.h`](main/Serial.h)） |

UART1 接线：

| ESP32-C6 | 外部设备 |
| --- | --- |
| GPIO4 TX | 对方 RX |
| GPIO6 RX | 对方 TX |
| GND | 对方 GND |

串口任务的日志会打印这组 GPIO。紧挨在这条日志前面的方框横幅仍写着 GPIO18 和 GPIO19。

## 串口

引脚和波特率在 [`main/Serial.h`](main/Serial.h)，接收任务在 [`main/hello_world_main.c`](main/hello_world_main.c)：

- 端口 `UART_NUM_1`
- 115200，8 数据位，无校验，1 停止位
- TX 为 GPIO4，RX 为 GPIO6，不使用 RTS / CTS
- 驱动收发缓冲区各 256 字节

接收任务调用 `serial_read_data` 读 1 字节，不等待换行。[`serial_read_line`](main/Serial.c) 已实现，当前任务没有调用它。收到的字节不会从 UART1 再写回去。

每个字节以标签 `SERIAL-RX` 记录，并进入 `uart_to_espnow_queue`。队列在 10 ms 内没有收下该字节时，任务记录丢弃并继续。大约每 10 秒，任务打印这一窗口内看到的字节数，然后把该计数清零。

## ESP-NOW

[`main/espnow_task.c`](main/espnow_task.c) 里当前编译进去的值是：

```c
static uint8_t master_mac[] = {0xAC, 0xEB, 0xE6, 0x1D, 0xD7, 0x84};

espnow_comm_config_t config = {
    .channel = 1,
    .mode = WIFI_MODE_STA
};
```

联调前把 `master_mac` 改成主机 MAC，并让主机使用同一信道。这段结构体上面的注释仍写着信道 6。真正交给 [`espnow_comm_init`](main/espnow_comm.c) 的是 `.channel = 1`，任务启动时也会把这个信道打到日志里。

[`main/espnow_comm.c`](main/espnow_comm.c) 的初始化过程：

- 初始化 NVS。若返回 `ESP_ERR_NVS_NO_FREE_PAGES` 或 `ESP_ERR_NVS_NEW_VERSION_FOUND`，会擦除 NVS 分区后再次初始化。
- 按配置的模式启动 Wi-Fi，不连接 AP，然后设置信道。
- 初始化 ESP-NOW，加密关闭。
- 在配置信道上加入广播对端 `FF:FF:FF:FF:FF:FF`。
- 用深度为 10 的队列保存收到的帧。拷贝长度最多 250 字节。

单播发送会按目标 MAC 添加或更新对端，信道填 0（当前信道），加密关闭。正在运行的任务只发送 1 字节单播。`espnow_comm_send_broadcast` 在 `espnow_comm.c` 中，任务没有调用它。

[`main/wifi_config.h`](main/wifi_config.h) 里仍有占位宏 `YOUR_WIFI_SSID` 和 `YOUR_WIFI_PASSWORD`。当前参与编译的 ESP-NOW 路径不会读取它们。[`main/hello_world_main.c`](main/hello_world_main.c) 用这两个名字定义了 `WIFI_SSID` 和 `WIFI_PASSWORD`，并且没有展开这两个宏。

## 从机编号

[`main/wifi_config.h`](main/wifi_config.h) 里当前是：

```c
#define SLAVE_NUMBER 2
```

取值用 1、2、3 或 4。任务把主机消息中的整数分别除以 1000、100、10 或 1，再取该十进制位：

| `SLAVE_NUMBER` | 数位 |
| --- | --- |
| 1 | 千位（`/ 1000 % 10`） |
| 2 | 百位（`/ 100 % 10`） |
| 3 | 十位（`/ 10 % 10`） |
| 4 | 个位（`/ 1 % 10`） |

主机整数为 3874 时：

| `SLAVE_NUMBER` | 数字 |
| --- | --- |
| 1 | 3 |
| 2 | 8 |
| 3 | 7 |
| 4 | 4 |

按当前的 `#define`，这个例子得到 8。超出 1–4 会越界访问除数表。整数超过四位时，从机 1 仍然取千位，即 `(n / 1000) % 10`。

## 消息行为

### 主机到从机

接收回调会把每一帧 ESP-NOW 数据入队。长度至少为 5，且前三个字节是 `MSG` 时，任务把它当作状态消息。做这次解析时，发送方 MAC 不必等于 `master_mac`。

`extract_message_number` 取第一个 `#` 与其后第一个 `@` 之间的文本，并用 `atoi` 转成整数。任务注释里的形式是：

```text
MSG#3874@20ms
```

没有 `#` 或 `@`，或者两者之间为空时，解析结果是 0。只要缓冲区通过了 `MSG` 判断，任务仍会写一行 UART 状态。

UART 上的内容是 ASCII 数字加回车换行，来自 `snprintf(..., "%d\r\n", status)`：

```text
8\r\n
```

### 从机到主机

任务发出两类单播：

1. **状态回复。** 源 MAC 等于 `master_mac` 时，任务向同一个 MAC 发送 1 个原始字节，取值为 0–9。该字节是本帧完成 `MSG` 解析之后的状态数字。主机发来的非 `MSG…` 帧也会收到这个回复，用的是上一次 `MSG` 解析保存的数字（初始为 0）。其他 MAC 发来的 `MSG` 帧会更新这个数字和 UART 行，本身不会发出这个回复。回复字节不是那一行 ASCII。
2. **UART 转发。** 每一轮循环最多从 `uart_to_espnow_queue` 取出 1 字节，原样单播到 `master_mac`。

循环末尾有 10 ms 延时。UART 字节会留在队列里，直到 ESP-NOW 任务取到它。

## 快速开始

1. 安装能编译 `esp32c6` 的 ESP-IDF。本仓库的 `sdkconfig` 由 ESP-IDF 5.4.2 生成。[`.devcontainer/Dockerfile`](.devcontainer/Dockerfile) 使用的 `espressif/idf` 镜像标签是 `latest`。
2. 在 [`main/espnow_task.c`](main/espnow_task.c) 中把 `master_mac` 和 `.channel` 对准主机，并在 [`main/wifi_config.h`](main/wifi_config.h) 中设置 `SLAVE_NUMBER`。
3. 在仓库根目录执行：

```bash
idf.py set-target esp32c6
idf.py build
idf.py -p <PORT> flash monitor
```

`idf.py monitor` 连接的是 UART0 控制台。外部 MCU 仍接 UART1。

## 工程结构

```text
.
├── CMakeLists.txt          # project(test1)
├── README.md               # 英文总览（GitHub 默认页）
├── README.zh-CN.md         # 中文总览
├── backup.sh               # 本机备份脚本，见注意事项
├── sdkconfig               # esp32c6、2 MB、DIO、单应用分区
├── .devcontainer/          # Espressif IDF 开发容器
└── main/
    ├── CMakeLists.txt      # 实际参与编译的源文件
    ├── hello_world_main.c  # 入口、队列、串口任务
    ├── Serial.c            # UART 初始化、读、写
    ├── Serial.h            # UART 引脚与波特率
    ├── espnow_comm.c       # ESP-NOW 初始化、对端、收发
    ├── espnow_comm.h
    ├── espnow_task.c       # 主机 MAC、信道、解析、转发
    ├── espnow_task.h
    ├── wifi_config.h       # SLAVE_NUMBER，以及未使用的 Wi-Fi 宏
    ├── wifi_manager.c      # 未编译
    ├── wifi_manager.h
    ├── event_handler.c     # 未编译
    ├── event_handler.h
    └── udp_task.h          # 仅有声明，没有 udp_task.c
```

## 已知注意事项

- UART1 以 [`main/Serial.h`](main/Serial.h) 为准。[`main/hello_world_main.c`](main/hello_world_main.c) 的横幅仍打印 GPIO18 / GPIO19、“line-based reception”和“echo mode”。串口任务会打印 `Serial.h` 中的引脚，按原始字节读取，并且不会把该字节写回 UART1。
- 信道以 [`main/espnow_task.c`](main/espnow_task.c) 里的 `.channel = 1` 为准。上一行注释仍写信道 6。[`main/espnow_comm.h`](main/espnow_comm.h) 的示例注释也写着 `.channel = 6`。
- 当前编译结果不会用 `YOUR_WIFI_SSID` 和 `YOUR_WIFI_PASSWORD` 去连接网络。
- [`backup.sh`](backup.sh) 备份的是固定目录 `/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1`，输出到同级 `backups` 目录。它不会备份这份仓库的任意克隆。
- ESP-NOW 任务大约每 10 秒打印一块统计。在 `CONFIG_FREERTOS_HZ=100` 时，打印出来的 “Uptime” 是 `(tick_delta * 1000) / CONFIG_FREERTOS_HZ`，因此约 10 秒的间隔会显示成 10000 左右。收发速率用累计计数除以这个打印值。`message_count` 从未增加，所以 “Total Processed” 一直是 0。`SERIAL-RX` 的 10 秒计数是另一套计数，这一套会清零。
- 本固件里的 ESP-NOW 对端把 `encrypt` 设为 false。
- 仓库没有 `LICENSE` 文件。[`hello_world_main.c`](main/hello_world_main.c)、[`Serial.c`](main/Serial.c) 和 [`Serial.h`](main/Serial.h) 仍带有乐鑫示例头 `SPDX-License-Identifier: CC0-1.0`。

## 故障排查

### 无法烧录

- 把开发板串口传给 `idf.py -p`。
- 降低下载波特率。
- 按住 `BOOT` 后重新开始下载。

### 没有 ESP-NOW 数据

- 主机信道与从机一致。在改赋值之前，从机使用信道 1。
- `master_mac` 等于主机 MAC。只有源 MAC 匹配时才发送状态回复。UART 字节的目标地址是 `master_mac`。
- 两端都已进入 ESP-NOW。本固件启动的是 Wi-Fi STA，不会加入 AP。
- 本仓库没有距离、供电或天线的测试记录。

### UART 没有数据

- TX 接对方 RX，RX 接对方 TX，并且共地。
- 对端使用 115200 8N1，或者同时修改 `SERIAL_BAUD_RATE` 和对端。
- 数据脚是 GPIO4 和 GPIO6。横幅中的 GPIO18 和 GPIO19 不是 `Serial.h` 里的 UART1 引脚。
- UART0 上的控制台输出与这条数据链路是分开的。`idf.py monitor` 看到的是控制台，不是 UART1 的字节流。

### 状态数字与主机不一致

- `SLAVE_NUMBER` 保持在 1–4，并与主机编码的数位一致。
- 载荷以 `MSG` 开头，长度至少 5 字节，`#` 与 `@` 之间是整数。
- UART 状态是一位 ASCII 数字加上 `\r\n`。ESP-NOW 状态回复是 1 个二进制字节，并且只在源 MAC 等于 `master_mac` 时发送。
- 其他 MAC 发来的 `MSG` 帧仍会更新 UART 上的那一行。

## 日志

| 标签 | 内容 |
| --- | --- |
| `SERIAL-RX` | 每个 UART 字节、队列丢弃，以及 10 秒字节计数 |
| `espnow_comm` | 接收长度、源 MAC、RSSI、十六进制、可打印文本，以及发送成功或失败 |
| `espnow_task` | 信道与模式、解析出的整数、从机数字、转发结果，以及周期性统计 |
| `SERIAL` | UART 驱动初始化和配置的引脚 |
| `main` | 启动与队列创建 |

`espnow_comm` 会记录每一帧。任务自己的 “RX from” 行在前 10 个计入的主机帧上打印，之后每 10 个计入的主机帧打印一次。这个计数只在源 MAC 等于 `master_mac` 时增加。

## 仓库里没有的内容

仓库中没有主机端实现、通信时序图、板卡照片，也没有多从机部署说明。从机行为以 [`main/CMakeLists.txt`](main/CMakeLists.txt) 编进固件的源文件为准。

---

<p align="center">
  <a href="README.md">English</a>
</p>
