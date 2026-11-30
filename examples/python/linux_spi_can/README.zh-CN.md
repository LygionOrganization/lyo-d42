# Linux SPI CAN 单元例程

[English](README.md) · [Wiki 操作指南](https://wiki.lygion.ai/reference/robots/lyo-d42/linux-spi-can-examples/)

适用于树莓派等使用 SocketCAN 的 Linux 主机。先确认对应的 `canX`，并设为 **500 kbit/s**。微雪 2-CH CAN HAT+ 的 `CAN_0` 对应 `spi1.1`，系统分配的 `canX` 以本机为准。以下命令从源码根目录执行，示例使用 `can1` 和底盘节点 `1`。

```sh
python3 -m venv .venv
.venv/bin/python -m pip install './sdk/python[can]'
sudo ip link set can1 up type can bitrate 500000
.venv/bin/python examples/python/linux_spi_can/01_status.py can1
```

| 脚本 | 行为 |
| --- | --- |
| [01_status.py](01_status.py) | 读取就绪、使能、轮速、电压和电流等基本状态 |
| [02_motion.py](02_motion.py) | 默认只读。架空车轮后可加 `--drive`，用 `--linear`、`--angular`、`--seconds` 设置短时动作，退出时请求硬停 |
| [03_feedback.py](03_feedback.py) | 读取轮速、驱动供电电压、原始电流和可选 IMU 的三轴加速度、三轴角速度及温度。可加 `--samples 10` 连读，旧固件用 `--status-only` |
| [04_disable_wireless.py](04_disable_wireless.py) | 确认 CAN 通信后，提交本次上电期间的 Wi-Fi 和 ESP-NOW 关闭请求 |
| [05_hard_stop.py](05_hard_stop.py) | 立即发出硬停请求，再读回轮速和使能状态 |
| [06_spotlight.py](06_spotlight.py) | 查询射灯设置，或用 `--brightness` 设置 0 到 1 的亮度 |

## 试车、反馈与硬停

先确认 `ready` 和两轮 `valid` 为真，且两轮静止。退出其他驾驶程序并架空驱动轮，才执行含 `--drive` 的命令。要使用其他节点时，替换 `--node 1`。

```sh
.venv/bin/python examples/python/linux_spi_can/02_motion.py can1 --node 1 --drive
```

试车默认以 0.03 m/s 直行一秒，加速度为 0.2 m/s²。运动段退出时请求硬停。确认两轮实际停稳后，再读取状态。

连续读取十次反馈：

```sh
.venv/bin/python examples/python/linux_spi_can/03_feedback.py can1 --node 1 --samples 10
```

反馈每次输出一行 JSON。车体线速度和偏航角速度由两轮轮速估算。`battery_voltage_v` 取自左轮驱动器 ID42 的供电电压，分辨率为 0.1 V。无有效读数的字段显示 `null`。只读基础反馈时给 `03_feedback.py` 加 `--status-only`。收到 IMU 数据时，用 `imu.valid` 和 `imu.present` 检查样本和传感器。

单独请求硬停并读取一条状态：

```sh
.venv/bin/python examples/python/linux_spi_can/05_hard_stop.py can1 --node 1
```

## 调整射灯

从源码根目录运行。省略 `--brightness` 时只读回设置。下面两条命令分别设置 20% 和关闭射灯，按需执行其中一条。

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0.2
```

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0
```

例程通过 CAN op7 设置射灯，随后查询状态中的 `led`。观察射灯确认变化。

## 上位机启动后关闭底盘无线

在已启用的接口上手动试一次：

```sh
.venv/bin/python examples/python/linux_spi_can/04_disable_wireless.py can1
```

无线关闭请求只在底盘当前这次上电期间生效。底盘每次启动仍读取原有 Wi-Fi 配置，因此请保留底盘启动配置中的 Wi-Fi 开启状态。上位机未能启动并发送请求时，底盘仍会提供无线入口。上位机在关闭成功后掉线，底盘重启后才按启动配置恢复无线。应答只确认请求已提交给无线任务。当前固件的无线控制通道是 Wi-Fi 和 ESP-NOW。

在使用 systemd 的上位机上，可把下列配置放到 `/etc/systemd/system/lyo-d42-wireless-off.service`。将 `/opt/lyo-d42` 换成实际源码和虚拟环境的位置。使用底盘所接的 SPI 地址，示例为 `spi1.1`，即使 `can0` 和 `can1` 重新编号也能找到该通道。脚本在启动阶段等待底盘响应，再发一次关闭请求。`--configure-link` 会启用尚未启用的 CAN 接口。

如果还需要等待上位机控制程序完成自检，请由控制程序在自检通过后调用脚本。

```ini
[Unit]
Description=Disable Lyo-D42 wireless after CAN communication is ready

[Service]
Type=oneshot
ExecStart=/opt/lyo-d42/.venv/bin/python /opt/lyo-d42/examples/python/linux_spi_can/04_disable_wireless.py spi1.1 --configure-link --wait 20

[Install]
WantedBy=multi-user.target
```

```sh
sudo systemctl daemon-reload
sudo systemctl enable --now lyo-d42-wireless-off.service
sudo journalctl -u lyo-d42-wireless-off.service -b
```

日志中的 `Chassis accepted the wireless shutdown request for this boot.` 表示请求已提交。检查底盘热点是否消失，再确认 CAN 仍能查询状态。要取消开机执行，运行 `sudo systemctl disable --now lyo-d42-wireless-off.service`。底盘重启后按保存的配置恢复无线。完整帧格式见 [CAN 协议](../../../docs/LYO_D42_API.md#can-指令集)。
