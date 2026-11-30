# 运行 Arduino 独立例程

先确定你要测试哪一层。如果要操作整台 Lyo-D42，保留产品固件，使用[上位机例程](examples.md)。本页的 `.ino` 是独立程序，上传后会替换控制板上的当前应用固件。先准备[恢复包](host.md)，并保存需要保留的设置。

## 准备 Arduino IDE

1. 安装 Arduino IDE 2，在开发板管理器安装 **esp32 by Espressif Systems 3.3.0**。开发板菜单应出现 **ESP32S3 Dev Module**。选中它，再选 8 MB Flash 和 OPI PSRAM。
2. [下载并解压例程包](assets/lyo-d42-examples.zip)。展开 `arduino_example/`，应看到各例程目录。打开同名 `.ino`，按其说明安装依赖。需要 `lygion_devs` 的例程使用包内 `lib/lygion_devs`。
3. 普通例程关闭 **USB CDC On Boot**，从 Type-C UART 上传，监视器设为 `115200`。运行 `USB_CDC_JSON` 时使用 Type-C USB。选择 **USB-OTG (TinyUSB)**，并开启 **USB CDC On Boot**。上传后，串口监视器应显示启动提示。

## 先验证传感器或总线

| 例程目录 | 验证方法 |
| --- | --- |
| `QMI8658A` | 无需额外库。打开串口监视器，确认 `QMI-FINAL-1` 和 `IMU ready`。静止时加速度合量应接近 1 g，转动时对应轴的角速度应变化 |
| `CAN_Communication` | 将外部通信开关拨到 CAN，接另一台 500 kbit/s 设备。输入 `t`，在对端查看标准帧 `0x100` 和数据 `12 34` |
| `Bus_Scan` | 在实际设备波特率下扫描外接设备，核对返回的 ID |
| `LyoD42_SBUS` | 仅用于配套教学接线。需要 ID30 的 TTL Node (A) 和匹配的接收机。先在支架上验证禁用、回中、使能和失联停车 |

### 验证 S.BUS 教学接线 {#sbus}

1. 使用 `arduino_example/LyoD42_SBUS/LyoD42_SBUS.ino`。教学接线需要 ID30 的 TTL Node (A)、匹配的 S.BUS 接收机、左轮 ID1 和右轮 ID2。电机和 Node 在 UART1（TX4/RX5，1 Mbps）通信。原装底盘的轮组是 ID42、ID41，先核对实际接线和 ID 是否符合例程。
2. 安装包内 `lib/lygion_devs`，按本页的 Type-C UART 步骤上传。架空驱动轮，CH5 先拨到低位。两轮应停稳。将摇杆回中后再把 CH5 拨高使能。CH2 控制前后，CH1 控制转向。CH7 控制外接 Node 的 PWM1。
3. 在接收机中把 CH5 低位设为失控输出。在架空状态下断开遥控信号，观察两轮停稳。例程在 Node 读数失联 200 ms 后停用输出。如果 Node 持续返回旧通道值，例程无法用时间戳识别，因此须验证接收机的实际失控行为。

原配遥控器的端点为 `282 / 1002 / 1722`。更换遥控器后重新测量端点和方向。例程最大原始速度为 `500`，约合 0.327 m/s。电流 `200`、加速度 `15`、制动 `50` 使用寄存器单位。

### 读取 QMI8658A 样本 {#qmi8658a}

1. 打开 `arduino_example/QMI8658A/QMI8658A.ino`，按本页的 Type-C UART 步骤上传。Arduino 核心自带 `Wire`，无需额外安装库。在 115200 串口监视器查看 `QMI-FINAL-1` 和 `IMU ready`。
2. 静置时，加速度合量应接近 1 g。转动板子时，查看各轴角速度变化。传感器输出率为 112.1 Hz，量程为 ±8 g、±512 °/s。例程约每 2 ms 尝试读一次，每 200 ms 打印一次。若出现 100 ms 数据间断提示，先查 I²C 与传感器供电。
3. 集成时只在 `readImu(sample)` 返回真后处理样本。`count` 是 24 位传感器计数，`receivedUs` 是主控接收时间。可用 `((newCount - oldCount) & 0xFFFFFF) / 112.1` 估算两次样本间隔，单位为秒。首次样本只用于建立起点。

将 `PRINT_IMU` 设为 `false` 可关闭周期输出。I²C 以 400 kHz 同步读数，超时设置为 20 ms。控制程序应处理样本丢失和缓存过期。

外接舵机、步进驱动器、编码器、OLED、RS485、ESP-NOW 等例程仍在包内的 `arduino_example/`。接线、安装依赖以及各例程的预期结果见 [RoboCore S3 Arduino 例程](../../bus-devices/robocore-s3/arduino.md)。其中 HTTP、WebSocket 和 USB JSON 独立例程用 `T=1/2` 读写演示数值。产品固件的命令见 [Lyo-D42 JSON 接口](api.md)。

## 排查与恢复

- **上传后串口没有输出。** 重新选择目标例程使用的 Type-C 接口及对应端口，检查 USB CDC 选项和波特率。
- **IMU 未识别。** `QMI8658A` 会尝试地址 `0x6A`、`0x6B`。确认板上装有该传感器，再检查 `SDA=GPIO6`、`SCL=GPIO7`。
- **CAN 没有对端应答。** 检查开关位置、H/L、两端终端电阻和两台设备的位速率。独立例程发送的是测试帧，Lyo-D42 产品状态查询见 [CAN 教程](can.md)。

结束独立测试后，按[固件恢复步骤](development.md#restore-firmware)装回产品固件。先复查版本并读取状态，再试车。
