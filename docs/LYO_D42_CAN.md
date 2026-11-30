# CAN 总线控制教程

准备支持经典 CAN 的主机接口，先用 `candump` 验证底盘有应答。要在 Linux 上读反馈、试车或配置开机关闭无线，按 [Wiki 操作指南](https://wiki.lygion.ai/reference/robots/lyo-d42/linux-spi-can-examples/)运行对应脚本。

## CAN 2.0A 与外设共用总线

底盘控制和 Web「CAN」页发送外设指令均使用 **CAN 2.0A、11 位标准数据帧、500 kbit/s**。原始外设帧允许 0–8 字节；底盘控制请求固定 8 字节。拒绝扩展帧、RTR 和 CAN FD。

底盘 node 为 1–127（默认 1），与内部左轮 ID42、右轮 ID41 不同。请求 ID 为 `0x600 + node`，ACK 为 `0x580 + node`，三条状态 ID 为 `0x180 + node`、`0x280 + node`、`0x380 + node`。配置多节点或接入外设时，请为这些 ID 留出空间，避免冲突；默认占用 `601 / 581 / 181 / 281 / 381`（十六进制）。

请求 byte0 是 8 位序号，递增并在 255 后回到 0；byte1 低 7 位为 op，bit7 为可靠槽标志。响应 byte0 回显序号，byte1 回显 op（清除可靠位）。同一节点同一时间只保留一个待确认请求，按节点、序号、op 匹配响应，持续读取并丢弃无关帧；超时后先查状态，不自动重发运动。

Web 外设控制使用外设自己的 ID 和数据格式。例如在 JSON 控制台或 USB CDC 发送：

```json
{"T":501,"id":291,"ext":false,"data":[1,2,3],"reliable":true}
```

这是 ID `0x123` 的标准帧，`id` 在 JSON 中为十进制。`ext` 可省略或为 `false/0`；`true/1` 会被拒绝。请按外设文档替换 ID 和数据。成功仅表示本地 CAN 驱动接受发送，不表示外设已执行。Web 接收监视显示 `T501`、`direction:"rx"`，有 20 帧/秒显示上限，不能用作无损总线记录器。

直接 JSON 外设示例为源码 `examples/python/direct_json/05_can_peripheral.py`。Linux SocketCAN 的状态、运动、反馈、无线关闭和硬停见 [Linux SPI CAN 单元例程](../examples/python/linux_spi_can/README.zh-CN.md)。

## 硬件与接线

使用支持 **Classic CAN、500kbit/s、11 位标准帧** 的USB-CAN适配器，或带CAN控制器和收发器的Linux主机。将底盘物理通信选择开关拨到CAN，连接CAN-H到CAN-H、CAN-L到CAN-L，并建立合适的参考地。总线两端各120Ω终端电阻；断电测H/L之间通常约60Ω。不要在每个中间节点重复加终端。底盘CAN控制器TX14/RX13是主控到收发器的信号，不应直接接CAN-H/L。

CAN 2+2接口中的电源触点是电池电压。不要将电池正极接入适配器信号地或主机USB供电端。以产品接口标注核对极性。

## Linux SocketCAN

安装适配器驱动及 `can-utils` 后，将 `can0` 换成实际接口。将接口设为 500 kbit/s，再开启监听：

```sh
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
ip -details -statistics link show can0
candump can0
```

USB-CAN是否支持SocketCAN取决于型号/固件。Windows PCAN、Vector等需厂商驱动；使用python-can对应backend。普通USB串口不等于CAN适配器。SLCAN只适用于LAWICEL兼容固件。

## 先读状态，不运动

保持 `candump` 运行，在第二个终端发送下面的只读查询。底盘节点为 1，序号为 `0x2A`，帧 ID 为 `0x601`：

```sh
cansend can0 601#2A08000000000000
```

应收到ACK `581`（`2A 08 00`）以及`181/281/381`三条状态帧。核对序号、节点、valid、enabled和速度。完整字段见[CAN指令集](LYO_D42_API.md)。状态查询不会刷新运动心跳。

## Python SDK（跨适配器）

在包含 `sdk/python/` 和 `examples/python/linux_spi_can/` 的当前源码或[例程包](https://wiki.lygion.ai/reference/robots/lyo-d42/examples/)根目录运行。将 `can0` 换成实际的 SocketCAN 接口：

```sh
python -m pip install './sdk/python[can]'
python examples/python/linux_spi_can/01_status.py can0 --node 1
```

确认两轮反馈有效且车轮静止后，架空驱动轮，再显式允许短时动作：

```sh
python examples/python/linux_spi_can/02_motion.py can0 --node 1 --drive
```

如果使用 PCAN，在同一个源码或例程包根目录运行：

```powershell
python -m pip install "./sdk/python[can]"
python sdk/python/examples/control.py can PCAN_USBBUS1 --interface pcan
```

Vector、SLCAN等需在应用中按python-can该backend的参数构造Bus：

```python
import can
from lyo_d42 import Client, CanTransport
bus = can.Bus(interface='socketcan', channel='can0', bitrate=500000)
with Client(CanTransport(bus, node=1)) as robot:
    print(robot.status())
    # Explicit opt-in after checking wiring and wheel clearance:
    # robot.drive_for(0.03, 0, 0.2, 1)
```

`--drive`明确执行1秒低速运动并停车。SDK校验轮速<=0.50m/s、CAN加速度0.01..2.54m/s²，并匹配所有反馈帧的序号。SDK不自动重发。

## 手工构造运动、心跳与停车

仅在确认可运动的条件下使用：

```text
node=1, seq=42, v=0.1m/s, w=0, acceleration=0.2m/s²
ID: 601
data: 2A 84 64 00 00 00 14 81
```

- op4对应T804，byte1 的 bit7=1选择可靠槽。
- 数据中的bit7（byte7）是另一处独立标志：1代表物理加速度编码，byte6=0x14=20即0.2m/s²；byte7 bit0=1允许柔性停止。
- 每次控制使用递增seq；建议每100ms发送新目标，或者在仍希望保持目标时发op10心跳。
- 心跳示例：`601#2B0A000000000000`。
- 强制停车示例：`601#2C00000000000000`，不经过渐停。ACK仅表示接收。
- 柔性停车：保持op4但v/w设0，保留物理加速度和soft_stop标志，持续心跳至反馈enabled=false（驻坡开启时会保持使能）。

以上单帧示例不会自动循环；不要用无限发送器掩盖应用失效。默认3秒没有新有效运动/心跳，固件停用。

## 心跳与驻坡配置

停车后用op12设置3000ms：

```sh
cansend can0 601#2D8CB80B00000000
```

结果 ID 为 `581`，byte1 回显 op12。旧op9只有1字节×10ms的超时字段，最大2550ms，新程序不要用它设置3秒。驻坡使用op11，byte2=1开启、0关闭；开关开启仍可驾驶，停下后电流参数60保持。

## Rust适配器

```sh
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- can can0
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- slcan COM9
```

SocketCAN示例仅Linux；SLCAN跨平台，并将适配器设为500kbit/s。Windows厂商二进制适配器通过`CanBus` trait接入厂商SDK，或使用Python SDK，不能直接套用SLCAN。

## 排障与限制

无 ACK 时先检查终端、500 kbit/s、标准帧、DLC8、节点号和拨动开关。bus-off 时检查物理总线后再恢复。超时后先读状态，避免重复执行定距动作。CAN 定距和角度字段有独立的编码范围，SDK 会拒绝超范围的值。op8 提供轮速、ID42 驱动供电电压和电流等状态。支持 op14 的固件可另行查询可选 IMU 的加速度、角速度和温度。校准倾角和完整配置通过 JSON 读取。


网络遥控、自动信道和有线关闭无线接口见 [Wi-Fi 控制说明](LYO_D42_WIFI.md)。
