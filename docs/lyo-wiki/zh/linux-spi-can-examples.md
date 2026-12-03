# 运行 Linux SPI CAN 例程

需要支持 SocketCAN 的 Linux 主机、Python 3.10 或更新版本，以及已接入 CAN 总线的 Lyo-D42。树莓派和微雪 HAT+ 用户先按 [SPI 地址识别通道](teleop-example.md#raspberry-pi-can)。其他适配器按 [CAN 教程](can.md)确认接口和应答。

## 安装并读取一次状态 {#setup}

1. [下载并解压例程与 SDK](assets/lyo-d42-examples.zip)，在含 `examples/` 和 `sdk/` 的目录打开终端。下列命令都从这个目录运行。
2. 将 `can1` 换成实际接口。接口尚未启用时，执行第一条命令。已启用时可直接执行第二条。输出应包含 `UP` 标志和 `bitrate 500000`。如果接口已启用但速率不对，按 [CAN 教程](can.md)重新设置。

    ```sh
    sudo ip link set can1 up type can bitrate 500000
    ip -details link show can1
    ```

3. 安装 CAN 依赖并查询节点 `1`。如果底盘改过节点号，修改 `--node`，后续命令也用同一个节点号。

    ```sh
    python3 -m venv .venv
    .venv/bin/python -m pip install './sdk/python[can]'
    .venv/bin/python examples/python/linux_spi_can/01_status.py can1 --node 1
    ```

    状态输出包含 `ready`、`enabled` 和 `wheels`。左轮是 ID42，右轮是 ID41。先确认 `ready` 和两轮的 `valid` 为真，且两轮 `mps` 接近零。

## 试车和硬停 {#motion}

1. 支稳底盘，架空驱动轮，退出其他驾驶程序。运行下面的命令后，应看到两轮短时转动，随后停稳。

    ```sh
    .venv/bin/python examples/python/linux_spi_can/02_motion.py can1 --node 1 --drive
    ```

    默认线速度为 0.03 m/s，角速度为 0 rad/s，加速度为 0.2 m/s²，持续 1 秒。用 `--linear`、`--angular`、`--seconds` 调整线速度、角速度和时长。时长范围为 0.1–5 秒，任一轮的目标速度须在 0.50 m/s 以内。省略 `--drive` 时只读状态。例程会在退出运动段时请求硬停。

2. 也可单独发一次硬停并读取状态。确认车轮实际停稳，并重新读 `01_status.py` 检查两轮 `mps`。

    ```sh
    .venv/bin/python examples/python/linux_spi_can/05_hard_stop.py can1 --node 1
    ```

## 连续读取 CAN 反馈 {#feedback}

```sh
.venv/bin/python examples/python/linux_spi_can/03_feedback.py can1 --node 1 --samples 10
```

每次读数输出一行 JSON。默认读一次，`--samples 10` 读十次，每次读完间隔 0.5 秒。

| 字段 | 含义 |
| --- | --- |
| `left_mps`、`right_mps` | 左右轮速，单位 m/s |
| `linear_mps`、`yaw_rate_rad_s` | 由两轮有效轮速估算的车体线速度和偏航角速度，单位 m/s 和 rad/s |
| `battery_voltage_v` | 左轮驱动器 ID42 的供电电压，分辨率 0.1 V |
| `left_current_raw`、`right_current_raw` | 两轮的原始电流读数，使用前需另行标定 |
| `imu` | 可选 IMU 的三轴加速度（g）、角速度（°/s）、温度（°C）和样本状态 |

轮速、电压或电流无有效读数时，对应字段为 `null`。IMU 通过 [CAN op14](can-reference.md) 查询。`imu.valid` 为真时才使用样本，`imu.present` 表示是否检测到传感器。只取基础反馈时加 `--status-only`：

```sh
.venv/bin/python examples/python/linux_spi_can/03_feedback.py can1 --node 1 --samples 10 --status-only
```

## 查询、点亮或关闭射灯 {#spotlight}

从例程包根目录运行。省略 `--brightness` 时只读取当前设置：

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1
```

用 `--brightness` 设置 0 到 1 的亮度。下面设为 20%，程序会读回底盘报告的设置值。观察射灯，确认亮度已变化：

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0.2
```

关闭射灯时设为 `0`：

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0
```

例程用 CAN op7 设置射灯，再从状态帧读取 `led`。非零亮度会映射到配置的最小 PWM 占空比与满亮度之间。射灯命令不会续期运动看门狗。API 用法见 [Python SDK 接口](python-libraries.md#sdk-usage)。

## 临时关闭底盘无线 {#wireless-off}

先保持 CAN 连接。下列命令收到状态后才提交关闭请求，关闭底盘的 Wi-Fi 和 ESP-NOW。本机树莓派的 Wi-Fi 仍可用于 SSH。

```sh
.venv/bin/python examples/python/linux_spi_can/04_disable_wireless.py can1 --node 1
```

出现 `Chassis accepted the wireless shutdown request for this boot.` 表示请求已提交给底盘的无线任务。随后检查底盘热点是否消失，并运行 `01_status.py` 确认 CAN 仍能查询状态。

关闭只在底盘本次上电期间有效。底盘再次启动时读取原有无线设置。若希望上位机故障时仍可通过无线访问底盘，请保留底盘启动配置中的 Wi-Fi 开启状态。

### 设置 Linux 开机后自动关闭 {#systemd}

1. 在已使用 systemd 的主机上确认手动命令成功。将下面两处 `/opt/lyo-d42` 替换为例程目录的绝对路径。目录内应已有上面创建的 `.venv`。
2. 将配置保存为 `/etc/systemd/system/lyo-d42-wireless-off.service`，并填写实际节点。微雪 HAT+ 的 `CAN_0` 可用 `spi1.1`，脚本会解析本次启动的 `canX`。其他适配器可填写实际接口名。

    ```ini
    [Unit]
    Description=Disable Lyo-D42 wireless after CAN communication is ready

    [Service]
    Type=oneshot
    ExecStart=/opt/lyo-d42/.venv/bin/python /opt/lyo-d42/examples/python/linux_spi_can/04_disable_wireless.py spi1.1 --node 1 --configure-link --wait 20

    [Install]
    WantedBy=multi-user.target
    ```

3. 启用服务并检查本次启动的日志。成功时，应看到与手动执行相同的接收提示。

    ```sh
    sudo systemctl daemon-reload
    sudo systemctl enable --now lyo-d42-wireless-off.service
    sudo journalctl -u lyo-d42-wireless-off.service -b
    ```

`--configure-link` 将尚未启用的 CAN 接口设为 500 kbit/s 并启用。`--wait 20` 给接口和底盘留出启动时间，收到状态后只提交一次关闭请求。如果还要等上位机控制程序完成自检，让该程序在自检通过后调用脚本即可。

要取消开机执行，运行 `sudo systemctl disable --now lyo-d42-wireless-off.service`。底盘本次上电已关闭的无线将在底盘重启后按保存的设置恢复。

## 排查 {#troubleshooting}

| 现象 | 检查 |
| --- | --- |
| 找不到 `can1` 或 `spi1.1` | 看 `ip -brief link` 并按[树莓派通道识别步骤](teleop-example.md#raspberry-pi-can)检查设备路径 |
| 查询超时 | 先从 `candump` 判断有无底盘应答，再核对所接通道、供电、CAN 档、终端、节点号和位速率 |
| 状态正常，IMU 查询超时 | 用 `--status-only` 读取基础反馈。检查 IMU，并按 [CAN 帧参考](can-reference.md)核对 op14 的应答 |
| 射灯设置读回异常 | 确认节点号及亮度在 0 到 1 之间。核对 op7 应答和 op8 状态中的 `led` |
| 服务没有提交关闭请求 | 查看 `journalctl`。检查 `ExecStart` 路径、接口和节点，确认同一命令手动运行可收到 op13 应答 |

其他连接见[上位机例程总览](examples.md)，协议字节布局见 [CAN 帧参考](can-reference.md)。
