# Read status and test motion over CAN

Use a Linux host with a supported SocketCAN interface. Verify a reply before enabling motion. To identify the interface connected to a dual-channel HAT+, see [Raspberry Pi setup](teleop-example.md#raspberry-pi-can).

## Sharing CAN 2.0A with peripherals

Both chassis control and the Web CAN peripheral panel use **CAN 2.0A, 11-bit standard data frames, 500 kbit/s**. Raw peripheral frames carry 0–8 bytes; chassis requests carry exactly 8. Extended frames, RTR and CAN FD are rejected.

Chassis node is 1–127 (default 1), separate from internal wheel IDs42/41. Reserve request `0x600 + node`, ACK `0x580 + node`, and status `0x180 + node`, `0x280 + node`, `0x380 + node`. Default IDs are `601 / 581 / 181 / 281 / 381` in hex. Assign peripheral IDs without collisions.

Request byte0 is an incrementing 8-bit sequence, wrapping after255. Byte1 contains op in bits0–6 and reliable FIFO in bit7. Responses echo sequence and op with the reliable bit cleared. Keep one pending transaction per node, match node/sequence/op, drain incoming frames and discard unrelated replies. Query state after uncertainty; never retry motion automatically.

Send a peripheral frame from the JSON console or USB CDC:

```json
{"T":501,"id":291,"ext":false,"data":[1,2,3],"reliable":true}
```

This is standard ID `0x123`; JSON uses decimal IDs. Omit `ext` or use `false/0`; `true/1` is rejected. Replace ID and bytes using the peripheral manual. Success means local driver acceptance, not peripheral execution. Web reception uses `T501`, `direction:"rx"`, with a20-frame/s display limit; it is not a lossless bus logger.

Source example `examples/python/direct_json/05_can_peripheral.py` uses JSON without the chassis SDK. The `examples/python/linux_spi_can/` directory contains SocketCAN examples for status, motion, feedback, temporary wireless shutdown and hard stop. Those examples use the Python SDK and `python-can`.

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

Expect ACK `581` with sequence `0x2A` and status `0`, plus `181`, `281`, and `381` with the same sequence. Frames can arrive in any order. Use three hex digits for standard IDs with `can-utils`. The request has eight bytes, the ACK has three, and each status fragment has eight. On timeout, check the node, bitrate, termination, and CAN selector. Verify state before issuing another motion command.

## Read status and test motion with Python {#python-sdk}

Use the current source checkout or extract the [examples and SDKs archive](assets/lyo-d42-examples.zip). Run the commands from the directory containing `examples/python/linux_spi_can/` and `sdk/python/`. Use Python 3.10 or later. Replace `can0` with the interface verified above and set the actual chassis node.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install './sdk/python[can]'
.venv/bin/python examples/python/linux_spi_can/01_status.py can0 --node 1
```

Check that `ready` and both wheel `valid` flags are true and that the wheel speeds are near zero. Support the chassis, raise both drive wheels, and opt in to motion:

```sh
.venv/bin/python examples/python/linux_spi_can/02_motion.py can0 --node 1 --drive
```

The motion example requests 0.03 m/s for one second at 0.2 m/s² and requests a hard stop on exit. Watch both wheels stop and run `01_status.py` again to check `mps`. See the [Linux SPI CAN examples](linux-spi-can-examples.md) for motion options, feedback, and wireless shutdown.

### Read CAN status from your own Python file {#python-can-status}

[Install the SDK with the `[can]` extra](python-libraries.md#install-sdk) in `.venv` under `lyo-d42-demo/`. This provides both `lyo_d42` and `python-can`. Save this code as `lyo-d42-demo/read_can.py` and use the actual interface and chassis node.

```python
import can
from lyo_d42 import Client, CanTransport

bus = can.Bus(interface='socketcan', channel='can0')
with Client(CanTransport(bus, node=1)) as robot:
    print(robot.status())
```

From `lyo-d42-demo/`, run `.venv/bin/python read_can.py`. SocketCAN uses the bitrate set with `ip link` above. The reply should contain `ready` and wheel feedback. The SDK closes the supplied bus handle on leaving the `with` block.

The multi-transport Python SDK example also supports other adapters. From the repository or examples archive root, with the SDK and vendor driver installed, run `python sdk/python/examples/control.py can PCAN_USBBUS1 --interface pcan --node 1` for PCAN. Vector and SLCAN need their matching backends. The SDK owns and closes the bus instance you pass it.

## Rust SDK

```sh
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- can can0
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- slcan COM9
```

Native SocketCan is Linux-only. Slcan works over a serial adapter on supported desktop OSes, uses115200 serial baud by default in the CLI, and sends C/S6/O to close/configure500kbit/s/open. This requires LAWICEL-compatible firmware, not an arbitrary vendor binary protocol. Adapt other hardware through the CanBus trait. Examples read state unless --drive is supplied.

## Encode control and heartbeat

See the [CAN frame reference](can-reference.md) for opcodes, units, ranges, and feedback layouts.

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

See the [complete CAN frame and byte reference](can-reference.md) for operation codes, fields, and response layouts.

The PlatformIO project identifier is `lyo-d42`; the display name is Lyo-D42. Current settings are saved to boot.mission; NVS settings and migration are not supported.


[Wi-Fi diagnostics, wired radio shutdown and session protocol](wifi.md).
