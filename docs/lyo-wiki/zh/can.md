# CAN 总线控制教程

## CAN 2.0A 与外设共用总线

底盘控制和 Web「CAN」页发送外设指令均使用 **CAN 2.0A、11 位标准数据帧、500 kbit/s**。原始外设帧允许 0–8 字节；底盘控制请求固定 8 字节。拒绝扩展帧、RTR 和 CAN FD。

底盘 node 为 1–127（默认 1），与内部左轮 ID42、右轮 ID41 不同。请求 ID 为 `0x600 + node`，ACK 为 `0x580 + node`，三条状态 ID 为 `0x180 + node`、`0x280 + node`、`0x380 + node`。配置多节点或接入外设时，请为这些 ID 留出空间，避免冲突；默认占用 `601 / 581 / 181 / 281 / 381`（十六进制）。

请求 byte0 是 8 位序号，递增并在 255 后回到 0；byte1 低 7 位为 op，bit7 为可靠槽标志。响应 byte0 回显序号，byte1 回显 op（清除可靠位）。同一节点同一时间只保留一个待确认请求，按节点、序号、op 匹配响应，持续读取并丢弃无关帧；超时后先查状态，不自动重发运动。

Web 外设控制使用外设自己的 ID 和数据格式。例如在 JSON 控制台或 USB CDC 发送：

```json
{"T":501,"id":291,"ext":false,"data":[1,2,3],"reliable":true}
```

这是 ID `0x123` 的标准帧，`id` 在 JSON 中为十进制。`ext` 可省略或为 `false/0`；`true/1` 会被拒绝。请按外设文档替换 ID 和数据。成功仅表示本地 CAN 驱动接受发送，不表示外设已执行。Web 接收监视显示 `T501`、`direction:"rx"`，有 20 帧/秒显示上限，不能用作无损总线记录器。

直接 JSON 外设示例：源码 `examples/python/direct_json/05_can_peripheral.py`，无需安装底盘 SDK。CAN 适配器查询底盘示例：`examples/python/can/01_status.py`，需要 `python-can` 和适配器驱动。

## 硬件与接线

使用支持 **Classic CAN、500kbit/s、11 位标准帧** 的USB-CAN适配器，或带CAN控制器和收发器的Linux主机。将底盘物理通信选择开关拨到CAN，连接CAN-H到CAN-H、CAN-L到CAN-L，并建立合适的参考地。总线两端各120Ω终端电阻；断电测H/L之间通常约60Ω。不要在每个中间节点重复加终端。底盘CAN控制器TX14/RX13是主控到收发器的信号，不应直接接CAN-H/L。

CAN 2+2接口中的电源触点是电池电压。不要将电池正极接入适配器信号地或主机USB供电端。以产品接口标注核对极性。

## Linux SocketCAN

适配器驱动成功后先配置500kbit/s；替换can0为实际接口：

```sh
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
ip -details -statistics link show can0
candump can0
```

USB-CAN是否支持SocketCAN取决于型号/固件。Windows PCAN、Vector等需厂商驱动；使用python-can对应backend。普通USB串口不等于CAN适配器。SLCAN只适用于LAWICEL兼容固件。

## 先读状态，不运动

默认node=1。以下使用seq=42，标准帧ID `601`，8字节数据：

```sh
cansend can0 601#2A08000000000000
```

应收到ACK `581`（`2A 08 00`）以及`181/281/381`三条状态帧。核对序号、节点、valid、enabled和速度。完整字段见[CAN指令集](api.md)。状态查询不会刷新运动心跳。

## Python SDK（跨适配器）

解压[项目源码](host.md)后：

```powershell
python -m pip install "./sdk/python[all]"
python sdk/python/examples/control.py can can0 --interface socketcan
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

无ACK先检查终端、500kbit/s、标准帧、DLC8、node以及拨动开关。bus-off检查物理总线后再恢复。超时不等于未执行；先读状态，不盲目重发定距动作。CAN定距/角度字段较JSON窄，SDK超范围会拒绝。CAN状态是精简反馈，不含完整JSON温度、倾角和配置。固件1.0.0以前缺少第三条电流状态帧，升级后再使用本SDK。

## CAN 帧格式与字节表 {#can-frame-reference}

Classic CAN 2.0A，500kbit/s，11 位标准数据帧，DLC严格为8，不能使用RTR或CAN FD。

```text
request ID = 0x600 | node
op bit7 = reliable queue (1) / latest slot (0)
byte0 = uint8 sequence (0..255, wraps)
byte1 = op | (reliable ? 0x80 : 0)
```

| op低7位 | JSON T | bytes2..7 |
|---|---|---|
|0|800|全0；停车停用|
|1|801|byte2 bool enable，其余0|
|2|802|i16 left×100 rpm，i16 right×100 rpm，u8 acceleration，u8 flags|
|3|803|i16 left mm/s，i16 right mm/s，u8 acceleration，u8 flags|
|4|804|i16 v mm/s，i16 w mrad/s，u8 acceleration，u8 flags|
|5|805|i16 distance mm，i16 speed mm/s，u8 acceleration，u8 flags|
|6|806|i16 angle×100°，i16 speed mm/s，u8 acceleration，u8 flags|
|7|807|u16 brightness 0..1000，其余0|
|8|808|全0；状态查询|
|9|809|u8 node，u8 max_speed（单位0.002m/s），u8 min_duty（%），u8 timeout（10ms），u16 current|
|10|810|全0；心跳|
|11|811|byte2 bool hold，其余0|
|12|809|u16 timeout_ms，其余0；新超时配置，支持100..60000ms|
|13|400|bytes2..7 = 0; mode=0, runtime=true|

op2..6：flags bit7=1时acceleration单位0.01m/s²（1..254，即0.01..2.54），bit0为soft_stop，bit1..6必须0。flags=0兼容旧寄存器acc。所有多字节字段均小端。CAN定距范围−32.768..32.767m，转角−327.68..327.67°；超过编码范围用分次任务或JSON接口。op9的timeout最高2550ms，3秒超时请用op12；固件1.0.0不改变旧op9字节布局。

### CAN 反馈

ACK ID=`0x580 | node`，DLC3：seq u8、op u8（无可靠位）、code u8（0成功，1拒绝）。op0仅确认收到停车请求。op12结果使用12，不是9。

op8还返回三条DLC8状态帧，byte0 为 seq，byte1 为 op8：

| ID低字节 | bytes2..7 |
|---|---|
|`0x180 + node`|ready, enabled, ID42 valid, ID41 valid, ID42 voltage×10, light%|
|`0x280 + node`|i16 ID42 mm/s, i16 ID41 mm/s, ID42 status, ID41 status|
|`0x380 + node`|i16 ID42 current_raw, i16 ID41 current_raw, ID42 current_valid, ID41 current_valid|

只接受正确node和seq的帧，帧顺序不固定。当前CAN反馈没有完整JSON的温度、姿态、配置、state字符串。SDK需要1.0.0的第三条状态帧，旧固件会报不完整超时。收到不匹配/错误帧应忽略，不得将其当作本次结果。

例：node1、seq42、v=0.1m/s、w=0、a=0.2m/s²、柔性停止与可靠槽开启：ID `601`，数据 `2A 84 64 00 00 00 14 81`。设置3000ms超时：ID `601`，数据 `2B 8C B8 0B 00 00 00 00`（先停用）。

当前配置统一保存到 boot.mission；不保留 NVS 设置或旧版本迁移。产品显示名为Lyo-D42，PlatformIO项目标识为lyo-d42。


[Wi-Fi 辅助调试、关闭无线及会话协议](wifi.md)。
