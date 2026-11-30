# 用通用 CAN 接口读状态和试车

这里使用 Linux 和支持 SocketCAN 的 CAN 接口。如需 AI 协助，先复制[状态查询提示词](ai.md)。若用微雪双通道板，请先按[树莓派接线与系统配置](pi-can.md)识别通道。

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

## 3. 用同一个 Python 例程控制

解压[独立 Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)，在含 `pyproject.toml` 的目录运行。完整源码用户先进入 `sdk/python`。需要 Python 3.10 以上。

```sh
python3 -m venv .venv
.venv/bin/python -m pip install ".[can]"
.venv/bin/python examples/control.py can can0 --interface socketcan --node 1
```

确认 `ready`、两轮 `valid` 为真且车轮静止，再**显式**允许一次低速动作：

```sh
.venv/bin/python examples/control.py can can0 --interface socketcan --node 1 --drive
```

与 USB 篇相同，`Client.status()` 先查询，`Client.drive_for(0.03, 0, 0.2, 1)` 按 0.03 m/s、0 rad/s、0.2 m/s² 直行 1 秒，退出时尝试强制停车。底盘在收到有效运动目标时自动使能。两种程序中只需更换传输：

```python
import can
from lyo_d42 import CanTransport, Client

bus = can.Bus(interface="socketcan", channel="can0", bitrate=500000)
with Client(CanTransport(bus, node=1)) as robot:
    print(robot.status())
```

确认车轮停稳，再执行一次只读命令查看左右轮 `mps`。运动中拔线时由底盘本地看门狗停用，默认 3 秒。运动超时后先读状态，避免将已执行的动作再做一次。

## 查询其他操作 {#can-frame-reference}

[完整 CAN 帧与字节表](can-reference.md)包含节点、多字节字段、速度和加速度单位、心跳、驻坡与反馈格式。
