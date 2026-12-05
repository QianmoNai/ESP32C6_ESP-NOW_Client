<p align="center">
  <strong>English</strong> |
  <a href="README.zh-CN.md">简体中文</a>
</p>

> **简体中文:** [README.zh-CN.md](README.zh-CN.md) is the full Chinese overview. This file is the default English overview.

# ESP32-C6 ESP-NOW slave

ESP-IDF firmware for an **ESP32-C6** acting as an **ESP-NOW slave**. It reads single bytes from an external microcontroller on UART1, forwards each byte to one host, and writes that host’s status digit back out UART1.

```text
External MCU --UART1--> ESP32-C6 slave --ESP-NOW--> host
Host --ESP-NOW--> ESP32-C6 slave --UART1--> external MCU
```

The CMake project name is `test1`. The checked-in [`sdkconfig`](sdkconfig) selects target `esp32c6`, 2 MB flash, DIO mode, and the single-app partition table. `CONFIG_IDF_INIT_VERSION` in that file is `5.4.2`.

## What the running firmware does

[`main/CMakeLists.txt`](main/CMakeLists.txt) compiles [`hello_world_main.c`](main/hello_world_main.c), [`Serial.c`](main/Serial.c), [`espnow_comm.c`](main/espnow_comm.c), and [`espnow_task.c`](main/espnow_task.c).

After reset, `app_main`:

1. Prints chip information.
2. Initializes UART1.
3. Prints a startup banner. That banner still lists GPIO18 / GPIO19, line reception, and echo. The pins and the receive task below are what the firmware runs.
4. Creates the UART-to-ESP-NOW byte queue (depth 64).
5. Starts the serial receive task (priority 3, stack 4096).
6. Starts the ESP-NOW task (priority 10, stack 4096).

The serial task reads one byte at a time and queues it. The ESP-NOW task starts Wi-Fi in STA mode on a fixed channel, receives frames, parses host status text, writes the selected digit to UART, replies to the host with one status byte, and forwards queued UART bytes to the host.

[`wifi_manager.c`](main/wifi_manager.c), [`event_handler.c`](main/event_handler.c), and [`udp_task.h`](main/udp_task.h) are in the tree. They are not part of this component build. There is no `udp_task.c`.

## Hardware

- One ESP32-C6 board
- One ESP-NOW host on the same channel, using the MAC compiled into the slave
- An external MCU, or a USB-UART adapter, when the UART bridge is under test

Two UARTs are in use:

| Port | Role | Settings in this tree |
| --- | --- | --- |
| UART0 | ESP-IDF console and `idf.py monitor` | Default pins, 115200 baud ([`sdkconfig`](sdkconfig): `CONFIG_ESP_CONSOLE_UART_DEFAULT`, `CONFIG_ESP_CONSOLE_UART_BAUDRATE`) |
| UART1 | External MCU data | GPIO4 TX, GPIO6 RX, 115200 8N1, no flow control ([`main/Serial.h`](main/Serial.h)) |

UART1 wiring:

| ESP32-C6 | External device |
| --- | --- |
| GPIO4 TX | Peer RX |
| GPIO6 RX | Peer TX |
| GND | Peer GND |

The serial task logs these GPIO numbers. The boxed banner printed just before that log still says GPIO18 and GPIO19.

## UART

Defined in [`main/Serial.h`](main/Serial.h) and used by the receive task in [`main/hello_world_main.c`](main/hello_world_main.c):

- Port `UART_NUM_1`
- 115200 baud, 8 data bits, no parity, 1 stop bit
- TX GPIO4, RX GPIO6, RTS and CTS left unused
- Driver buffers of 256 bytes in each direction

The receive task calls `serial_read_data` for one byte and does not wait for a newline. [`serial_read_line`](main/Serial.c) is implemented and is not called by the running tasks. Received bytes are not written back out UART1.

Each byte is logged with tag `SERIAL-RX` and queued on `uart_to_espnow_queue`. If the queue does not accept the byte within 10 ms, the task logs a drop and continues. About every 10 seconds it logs how many bytes it saw in that window, then clears that counter.

## ESP-NOW

Values compiled in [`main/espnow_task.c`](main/espnow_task.c):

```c
static uint8_t master_mac[] = {0xAC, 0xEB, 0xE6, 0x1D, 0xD7, 0x84};

espnow_comm_config_t config = {
    .channel = 1,
    .mode = WIFI_MODE_STA
};
```

Set `master_mac` to the host MAC before a link test, and keep the host on the same channel. The comment above this struct still says channel 6. The assignment `.channel = 1` is what [`espnow_comm_init`](main/espnow_comm.c) applies, and the task logs that channel at startup.

Initialization in [`main/espnow_comm.c`](main/espnow_comm.c):

- Initializes NVS. On `ESP_ERR_NVS_NO_FREE_PAGES` or `ESP_ERR_NVS_NEW_VERSION_FOUND`, it erases the NVS partition and initializes NVS again.
- Starts Wi-Fi in the configured mode without joining an access point, then sets the channel.
- Initializes ESP-NOW with encryption off.
- Adds the broadcast peer `FF:FF:FF:FF:FF:FF` on the configured channel.
- Queues received frames (depth 10). The copy keeps at most 250 bytes.

A unicast send adds or updates a peer for the destination MAC with channel 0 (the current channel) and encryption off. The running task sends 1-byte unicasts. `espnow_comm_send_broadcast` is in `espnow_comm.c` and is not called by the task.

[`main/wifi_config.h`](main/wifi_config.h) still defines `YOUR_WIFI_SSID` and `YOUR_WIFI_PASSWORD` as placeholders. The compiled ESP-NOW path does not read them. [`main/hello_world_main.c`](main/hello_world_main.c) defines `WIFI_SSID` and `WIFI_PASSWORD` from those names and does not expand them.

## Slave number

[`main/wifi_config.h`](main/wifi_config.h) currently contains:

```c
#define SLAVE_NUMBER 2
```

Use 1, 2, 3, or 4. The task divides the integer from the host message by 1000, 100, 10, or 1 and keeps that decimal digit:

| `SLAVE_NUMBER` | Place value |
| --- | --- |
| 1 | thousands (`/ 1000 % 10`) |
| 2 | hundreds (`/ 100 % 10`) |
| 3 | tens (`/ 10 % 10`) |
| 4 | ones (`/ 1 % 10`) |

For a host integer of 3874:

| `SLAVE_NUMBER` | Digit |
| --- | --- |
| 1 | 3 |
| 2 | 8 |
| 3 | 7 |
| 4 | 4 |

With the current `#define`, this example yields 8. A value outside 1–4 indexes that divisor table out of range. For an integer with more than four digits, slave 1 is still the thousands digit, `(n / 1000) % 10`.

## Messages

### Host to slave

The receive callback queues every ESP-NOW frame. The task treats a frame as a status message when its length is at least 5 and the first three bytes are `MSG`. The sender MAC does not have to equal `master_mac` for this parse.

`extract_message_number` takes the text between the first `#` and the next `@` and parses it with `atoi`. The shape used in the task comments is:

```text
MSG#3874@20ms
```

If `#` or `@` is missing, or the span between them is empty, the parsed number is 0. The task still writes a UART status line for every buffer that passed the `MSG` check.

The UART line is an ASCII digit plus CR LF, from `snprintf(..., "%d\r\n", status)`:

```text
8\r\n
```

### Slave to host

The task sends two kinds of unicast:

1. **Status reply.** When the source MAC equals `master_mac`, the task sends one raw byte, value 0–9, to that same MAC. The byte is the status digit after any `MSG` parse of this frame. A frame from the host that is not `MSG…` still gets this reply, using the digit stored by the last `MSG` parse (initially 0). A `MSG` frame from any other MAC updates that digit and the UART line, and does not by itself send this reply. The reply byte is not the ASCII line.
2. **UART forward.** Each loop takes at most one byte from `uart_to_espnow_queue` and sends that byte, unchanged, to `master_mac`.

The loop ends with a 10 ms delay, so a UART byte waits in the queue until the ESP-NOW task reaches it.

## Quick start

1. Install an ESP-IDF that can build `esp32c6`. The `sdkconfig` in this repository was generated with ESP-IDF 5.4.2. [`.devcontainer/Dockerfile`](.devcontainer/Dockerfile) uses the `espressif/idf` image tag `latest`.
2. Point `master_mac` and `.channel` in [`main/espnow_task.c`](main/espnow_task.c) at the host, and set `SLAVE_NUMBER` in [`main/wifi_config.h`](main/wifi_config.h).
3. From the repository root:

```bash
idf.py set-target esp32c6
idf.py build
idf.py -p <PORT> flash monitor
```

`idf.py monitor` attaches to the console on UART0. The external MCU stays on UART1.

## Layout

```text
.
├── CMakeLists.txt          # project(test1)
├── README.md               # English overview (GitHub default)
├── README.zh-CN.md         # Chinese overview
├── backup.sh               # local archive script, see notes
├── sdkconfig               # esp32c6, 2 MB, DIO, single-app
├── .devcontainer/          # Espressif IDF dev container
└── main/
    ├── CMakeLists.txt      # compiled sources
    ├── hello_world_main.c  # entry, queue, serial task
    ├── Serial.c            # UART init, read, write
    ├── Serial.h            # UART pins and baud
    ├── espnow_comm.c       # ESP-NOW init, peers, send, receive
    ├── espnow_comm.h
    ├── espnow_task.c       # host MAC, channel, parse, forward
    ├── espnow_task.h
    ├── wifi_config.h       # SLAVE_NUMBER and unused Wi-Fi macros
    ├── wifi_manager.c      # not compiled
    ├── wifi_manager.h
    ├── event_handler.c     # not compiled
    ├── event_handler.h
    └── udp_task.h          # declarations only; no udp_task.c
```

## Notes

- Wire UART1 from [`main/Serial.h`](main/Serial.h). The banner in [`main/hello_world_main.c`](main/hello_world_main.c) still prints GPIO18 / GPIO19, “line-based reception”, and “echo mode”. The serial task logs the `Serial.h` pins, reads one raw byte, and does not write that byte back to UART1.
- Use `.channel = 1` in [`main/espnow_task.c`](main/espnow_task.c). The comment on the previous line still says channel 6. The example in [`main/espnow_comm.h`](main/espnow_comm.h) also shows `.channel = 6`.
- `YOUR_WIFI_SSID` and `YOUR_WIFI_PASSWORD` are not used to join a network in this build.
- [`backup.sh`](backup.sh) archives the fixed directory `/root/project/ESP32-C6-LCD-1.47-Demo/ESP32-C6/test1` into a sibling `backups` folder. It does not archive an arbitrary clone of this repository.
- The ESP-NOW task prints a statistics block about every 10 seconds. With `CONFIG_FREERTOS_HZ=100`, the printed “Uptime” is `(tick_delta * 1000) / CONFIG_FREERTOS_HZ`, so a 10-second gap is shown as about 10000. The receive and send rates divide the cumulative counters by that printed value. `message_count` is never increased, so “Total Processed” stays 0. The `SERIAL-RX` 10-second line is a separate counter, and that one does reset.
- ESP-NOW peer entries in this firmware set `encrypt` to false.
- This repository has no `LICENSE` file. [`hello_world_main.c`](main/hello_world_main.c), [`Serial.c`](main/Serial.c), and [`Serial.h`](main/Serial.h) still carry the Espressif sample header `SPDX-License-Identifier: CC0-1.0`.

## Troubleshooting

### The board does not flash

- Pass the board’s serial port to `idf.py -p`.
- Lower the download baud rate.
- Hold `BOOT`, then start the download again.

### ESP-NOW stays quiet

- Put the host on the slave channel. The slave assignment is channel 1 until that line changes.
- Set `master_mac` to the host MAC. Status replies are sent only when the source MAC matches. UART bytes are addressed to `master_mac`.
- Leave both sides in ESP-NOW. This firmware starts Wi-Fi STA and does not join an access point.
- The tree does not record a range, supply, or antenna test.

### UART stays quiet

- Cross TX to RX, and tie the grounds together.
- Use 115200 8N1 on the peer, or change `SERIAL_BAUD_RATE` and the peer together.
- Use GPIO4 and GPIO6 for the data pair. The banner’s GPIO18 and GPIO19 are not the UART1 pins in `Serial.h`.
- Console output on UART0 is separate from this data link. `idf.py monitor` shows the console, not the UART1 byte stream.

### The status digit disagrees with the host

- Keep `SLAVE_NUMBER` in 1–4, on the place the host encoded.
- Send a payload that starts with `MSG`, is at least 5 bytes, and has an integer between `#` and `@`.
- The UART status is one ASCII digit plus `\r\n`. The ESP-NOW status reply is one binary byte, and only for a source MAC equal to `master_mac`.
- A `MSG` frame from another MAC still updates the UART line.

## Logs

| Tag | What it records |
| --- | --- |
| `SERIAL-RX` | Each UART byte, queue drops, and the 10-second byte count |
| `espnow_comm` | Receive length, source MAC, RSSI, hex bytes, printable text, and send success or failure |
| `espnow_task` | Channel and mode, parsed number, slave digit, forward result, and the periodic statistics block |
| `SERIAL` | UART driver init and the configured pins |
| `main` | Startup and queue creation |

`espnow_comm` logs every received frame. The task’s own “RX from” line runs for the first 10 counted host frames and then every 10th counted host frame. Those counts increase only when the source MAC equals `master_mac`.

## Not in this repository

The tree does not include a host implementation, a timing diagram, board photos, or a multi-slave deployment guide. Slave behavior is the sources that [`main/CMakeLists.txt`](main/CMakeLists.txt) compiles.

---

<p align="center">
  <a href="README.zh-CN.md">简体中文</a>
</p>
