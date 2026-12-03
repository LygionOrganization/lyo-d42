# 用通用 CAN 接口读状态和试车

准备一台带 SocketCAN 接口的 Linux 主机。先确认能收到底盘应答，再在架空状态下试车。用微雪双通道扩展板时，先按 [SPI 地址识别通道](teleop-example.md#raspberry-pi-can)。

## 1. 接好一条 CAN 总线

有 USB-CAN 适配器时，连接顺序是 **电脑 USB → 适配器 → CAN_H / CAN_L → 底盘 CAN 2+2**。带 CAN 控制器和收发器的主机可直接接总线。若数据线直接插底盘 Type-C USB，请用 [USB CDC 教程](usb-cdc.md)。

断电，将底盘通信选择开关拨到 CAN。H 接 H，L 接 L，参考地按收发器资料接。普通 USB 供电适配器只需相应信号，分别绝缘 2+2 上多出的电池触点。检查总线两个物理末端各有一个 120 Ω 终端，全部断电后测 H/L 间通常约 60 Ω。支稳车身、架空驱动轮，再给底盘上电。

## 2. 找接口并收到第一组应答

本例适用于 Debian 系、支持 SocketCAN 的适配器。运行 `ip -brief link` 找到真实接口名，将下面的 `can0` 换成该名称。

```sh
sudo apt install can-utils
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
ip -details -statistics link show can0
candump can0
```

保持监听，在第二个终端发**一次只读查询**。此例使用固件 1.0.0 的 Classic CAN 2.0A、11 位标准帧、默认底盘节点 1。若已修改节点，请按[协议表](can-reference.md)替换请求与应答 ID。

```sh
cansend can0 601#2A08000000000000
```

| 监听窗口看到的 ID | 本次请求应看到什么 |
| --- | --- |
| `601` | 本机发出的 8 字节。序号 `2A`，操作 `08`，余下 6 个字节为零。仅看到这一行说明还没有确认对端。 |
| `581` | 应答 3 字节 `2A 08 00`，最后的零表示成功。 |
| `181`、`281`、`381` | 各 8 字节，均以 `2A 08` 开头。依次承载就绪/使能与轮反馈有效位、左右轮速与状态、电流原始值与有效位。到达顺序可变。 |

轮速是有符号小端 16 位，单位 mm/s。状态应答与请求有相同序号和操作号；确认应答与三个分片齐全，再用 Ctrl+C 结束监听。若只有发送回显，按“底盘供电和 CAN 开关 → 通道和 H/L → 500000 位速率和终端电阻 → 节点号”顺序查。若错误计数增长或显示 BUS-OFF，先断电修正接线，再重新设置接口。

## 3. 用 Python 读取状态和试车 {#3-python}

用当前源码检出目录，或解压[例程与 SDK 包](assets/lyo-d42-examples.zip)。在同时包含 `examples/python/linux_spi_can/` 和 `sdk/python/` 的目录运行下列命令。需要 Python 3.10 或更新版本。将 `can0` 换成上一步验证过的接口，节点号也按实际设置填写。

```sh
python3 -m venv .venv
.venv/bin/python -m pip install './sdk/python[can]'
.venv/bin/python examples/python/linux_spi_can/01_status.py can0 --node 1
```

确认 `ready` 和两轮 `valid` 为真，轮速接近零。支稳底盘并架空驱动轮，再加 `--drive` 允许一次低速动作：

```sh
.venv/bin/python examples/python/linux_spi_can/02_motion.py can0 --node 1 --drive
```

运动例程先读状态。默认以 0.03 m/s、0.2 m/s² 直行 1 秒，退出时请求硬停。底盘在收到有效运动目标时自动使能。确认车轮停稳后，重新运行 `01_status.py` 查看左右轮的 `mps`。更多参数、反馈和临时关闭无线见 [Linux SPI CAN 例程](linux-spi-can-examples.md)。

### 在自己的 Python 程序中读 CAN 状态 {#python-can-status}

按[独立目录安装 SDK](python-libraries.md#install-sdk)在 `lyo-d42-demo/` 创建 `.venv` 并安装 `[can]`。它同时安装 `lyo_d42` 和 `python-can`。把下面代码保存为 `lyo-d42-demo/read_can.py`，替换实际接口和底盘节点号。

```python
import can
from lyo_d42 import CanTransport, Client

bus = can.Bus(interface="socketcan", channel="can0")
with Client(CanTransport(bus, node=1)) as robot:
    print(robot.status())
```

从 `lyo-d42-demo/` 运行 `.venv/bin/python read_can.py`。SocketCAN 的位速率使用前面 `ip link` 的配置。应收到 `ready` 和车轮状态。退出 `with` 时，SDK 会关闭传入的 CAN 总线句柄。

运动中拔线时由底盘本地看门狗停用，默认 3 秒。运动超时后先读状态，避免将已执行的动作再做一次。

## 查询其他操作 {#can-frame-reference}

[完整 CAN 帧与字节表](can-reference.md)包含节点、多字节字段、速度和加速度单位、心跳、驻坡与反馈格式。
