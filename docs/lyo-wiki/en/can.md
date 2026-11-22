# CAN bus host tutorial

## Sharing CAN 2.0A with peripherals

Both chassis control and the Web CAN peripheral panel use **CAN 2.0A, 11-bit standard data frames, 500 kbit/s**. Raw peripheral frames carry 0–8 bytes; chassis requests carry exactly 8. Extended frames, RTR and CAN FD are rejected.

Chassis node is 1–127 (default 1), separate from internal wheel IDs42/41. Reserve request `0x600 + node`, ACK `0x580 + node`, and status `0x180 + node`, `0x280 + node`, `0x380 + node`. Default IDs are `601 / 581 / 181 / 281 / 381` in hex. Assign peripheral IDs without collisions.

Request byte0 is an incrementing 8-bit sequence, wrapping after255. Byte1 contains op in bits0–6 and reliable FIFO in bit7. Responses echo sequence and op with the reliable bit cleared. Keep one pending transaction per node, match node/sequence/op, drain incoming frames and discard unrelated replies. Query state after uncertainty; never retry motion automatically.

Send a peripheral frame from the JSON console or USB CDC:

```json
{"T":501,"id":291,"ext":false,"data":[1,2,3],"reliable":true}
```

This is standard ID `0x123`; JSON uses decimal IDs. Omit `ext` or use `false/0`; `true/1` is rejected. Replace ID and bytes using the peripheral manual. Success means local driver acceptance, not peripheral execution. Web reception uses `T501`, `direction:"rx"`, with a20-frame/s display limit; it is not a lossless bus logger.

Source example `examples/python/direct_json/05_can_peripheral.py` uses JSON without the chassis SDK. `examples/python/can/01_status.py` queries chassis state through a CAN adapter and needs `python-can` plus the adapter driver.

## Physical connection

Use a host CAN interface supported by your OS: Linux SocketCAN, a USB CAN adapter with a vendor driver, or a LAWICEL/SLCAN serial adapter. A USB/UART converter alone is not a CAN adapter. Set the chassis physical switch to CAN. Connect CAN-H to CAN-H, CAN-L to CAN-L and the reference ground according to the adapter's isolation requirements. Verify power contacts separately; do not connect battery voltage to signal pins.

Use twisted-pair wiring, a line topology, short stubs and120Ω termination at each of the two physical ends. With power off, two120Ω terminators normally measure about60Ω across H/L. Avoid extra terminators. Host and chassis must both use500kbit/s classic CAN with11-bit standard IDs. The chassis uses TX14/RX13 internally. Do not use CAN FD or remote requests.

## SocketCAN read-only check

After installing the adapter driver and can-utils on Linux, replace can0 if needed:

```sh
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000
sudo ip link set can0 up
ip -details -statistics link show can0
candump can0
```

In another terminal query node1 with sequence42:

```sh
cansend can0 601#2A88000000000000
```

Expect ACK581 with sequence42/code0 plus181,281 and381, each with sequence42. All four can arrive in any order. Use three hex digits for standard IDs in can-utils. Request DLC must be8; ACK DLC is3 and status DLC8. A timeout can mean wrong node, baud, termination, switch selection or older firmware; it is not permission to replay a motion command.

## Python SDK

```sh
python -m pip install './sdk/python[all]'
python sdk/python/examples/control.py can can0 --interface socketcan --node 1
python sdk/python/examples/control.py can PCAN_USBBUS1 --interface pcan --node 1
```

```python
import can
from lyo_d42 import Client, CanTransport

bus = can.Bus(interface='socketcan', channel='can0', bitrate=500000)
with Client(CanTransport(bus, node=1)) as robot:
    print(robot.status())
    # robot.drive_for(0.03, 0, 0.2, 1)
```

python-can also supports Vector and SLCAN when the appropriate backend/driver is available. Device channel names and driver installation depend on the adapter. The SDK owns and closes the supplied bus; use a dedicated bus instance.

## Rust SDK

```sh
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- can can0
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- slcan COM9
```

Native SocketCan is Linux-only. Slcan works over a serial adapter on supported desktop OSes, uses115200 serial baud by default in the CLI, and sends C/S6/O to close/configure500kbit/s/open. This requires LAWICEL-compatible firmware, not an arbitrary vendor binary protocol. Adapt other hardware through the CanBus trait. Examples read state unless --drive is supplied.

## Encode control and heartbeat

Full op0–13 table, byte scales, bounds and feedback layout: [CAN frame reference](#can-frame-reference).

```text
ID = 0x600 | node
op bit7 = reliable FIFO
byte0 = uint8 sequence (0..255, wraps)
byte1 = op | (reliable ? 0x80 : 0)
```

Node1/seq42, v0.1m/s,w0,a0.2m/s², soft stop: ID601 and `2A 84 64 00 00 00 14 81`. This is a motion command; do not send it merely to check wiring. op2–6 byte7bit7 selects physical acceleration, byte6 is acceleration×100, byte7bit0 is soft stop. CAN acceleration range0.01–2.54m/s²; JSON supports up to5. CAN fields quantize distance to mm and angle to0.01degrees.

While disabled, set3s timeout with ID601, data `2B 8C B8 0B 00 00 00 00`. For heartbeat use op10 (e.g.601) with a new sequence, byte1=0x0A, and bytes2..7 zero. Default timeout3s; use a bounded control loop, typically100ms. Position tasks/soft stop/hold need updates too. Queries do not renew it. Do not keep stale navigation targets alive using an independent heartbeat thread.

A hard stop uses op0 with byte1=0 and bytes2..7 zero. ACK only means received; confirm state and actual stopping. The SDK does not retry uncertain motion. CAN status omits temperatures, tilt and full JSON state; use USB/HTTP/WS when those fields are needed. current_raw is not amperes and current_valid must be checked.

## CAN frame and byte reference {#can-frame-reference}

Classic CAN 2.0A,500kbit/s,11-bit standard data frames, DLC exactly8; no RTR or CAN FD. Request ID=`0x600 | node`. op bit7 selects reliable FIFO. byte0 is uint8 sequence (0..255); byte1 is op with reliable in bit7. All multi-byte fields below are little endian.

|op low7bits|T|bytes2..7|
|---|---|---|
|0|800|zero|
|1|801|byte2 enable bool, rest0|
|2|802|i16 left×100rpm, i16 right×100rpm, u8 acceleration, u8 flags|
|3|803|i16 left mm/s, i16 right mm/s, acceleration, flags|
|4|804|i16 v mm/s, i16 w mrad/s, acceleration, flags|
|5|805|i16 distance mm, i16 speed mm/s, acceleration, flags|
|6|806|i16 angle×100degrees, i16 speed mm/s, acceleration, flags|
|7|807|u16 brightness0..1000, rest0|
|8|808|zero; status|
|9|809|u8 node, u8 max_speed in0.002m/s, u8 min_duty%, u8 timeout in10ms, u16 current|
|10|810|zero; heartbeat|
|11|811|byte2 hold bool, rest0|
|12|809|u16 timeout_ms, rest0; supports100..60000ms|
|13|400|bytes2..7 = 0; mode=0, runtime=true|

For op2–6, flags bit7=1 selects physical acceleration in0.01m/s² (byte6=1..254), bit0 selects soft stopping; bits1–6 must be0. flags0 preserves legacy register acceleration. Distance range is−32.768..32.767m; angle−327.68..327.67degrees. Legacy op9 timeout cannot exceed2550ms; use op12 for3seconds. Its byte layout is unchanged.

ACK ID=`0x580 | node`, DLC3: seq u8, op u8 (without reliable bit), code u8 (0 success,1 reject). op0 only acknowledges receipt. op12 replies as12.

op8 also returns three DLC8 fragments, each starting with seq u8 and op8 u8:

|ID|bytes2..7|
|---|---|
|0x180 + node|ready,enabled,ID42 valid,ID41 valid,ID42 voltage×10,light%|
|0x280 + node|i16 ID42 mm/s,i16 ID41 mm/s,ID42 status,ID41 status|
|0x380 + node|i16 ID42 current_raw,i16 ID41 current_raw,ID42 current_valid,ID41 current_valid|

Collect matching node/seq ACK and all fragments in any order. CAN does not include JSON temperature, tilt, configuration or state name. SDK1.0.0 requires the third fragment and times out against older firmware. Ignore unrelated frames.

Example node1/seq42/v0.1/w0/a0.2/soft/reliable: ID601, data `2A 84 64 00 00 00 14 81`. Set3000ms while disabled: ID601, data `2B 8C B8 0B 00 00 00 00`.

The PlatformIO project identifier is `lyo-d42`; the display name is Lyo-D42. Current settings are saved to boot.mission; NVS settings and migration are not supported.


[Wi-Fi diagnostics, wired radio shutdown and session protocol](wifi.md).
