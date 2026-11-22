# Host development with direct JSON


Firmware1.0.0 supports USB CDC, UART0, HTTP, WebSocket and CAN. SDKs use explicit acceleration in m/s² and enforce a0.50m/s wheel speed limit. They never start movement or an independent background heartbeat on connection.

## Start with JSON, without an SDK

A computer or SBC can control the chassis by writing one JSON object followed by a newline to USB CDC. `T` selects the command and `rid` matches its reply. Install only `pyserial` in a venv; `json` is part of Python.

```sh
python -m venv .venv
.venv/Scripts/python.exe -m pip install pyserial
# Linux / SBC: .venv/bin/python -m pip install pyserial
```

Edit `PORT` and run this read-only example in that venv:

```python
import json
import time
import serial

PORT = "COM7"  # Linux: /dev/ttyACM0
with serial.Serial(PORT, 115200, timeout=0.1, write_timeout=1) as port:
    port.write((json.dumps({"T": 808, "brief": True, "reliable": True, "rid": 1}) + "\n").encode())
    deadline = time.monotonic() + 2
    buffer = bytearray()
    while time.monotonic() < deadline:
        buffer.extend(port.read(port.in_waiting or 1))
        while b"\n" in buffer:
            line, _, buffer = buffer.partition(b"\n")
            try:
                reply = json.loads(line)
            except (ValueError, UnicodeDecodeError):
                continue
            if isinstance(reply, dict) and reply.get("rid") == 1:
                print(reply)
                raise SystemExit
        if len(buffer) > 16384:
            raise RuntimeError("Reply too large")
    raise TimeoutError("No matching reply")
```

Use `{"T":807,"brightness":0.2,"rid":1,"reliable":False}` as the Python request for lighting. T804 controls velocity; T805/T806 control distance/angle. T800 hard-stops without a JSON execution reply. Only fresh motion commands or explicit heartbeat should sustain motion; queries and light commands do not renew heartbeat.

`examples/python/usb_cdc/` and `ws/` each contain four SDK-free JSON scripts: breathing light, velocity, distance/angle and feedback. Edit `ADDRESS`; motion examples remain read-only until `RUN_MOTION = True`. They use0.03 m/s and small movements such as ±5 cm / ±15°. Keep the `examples/python/` layout, or copy the self-contained `direct_json/` folder including `json_link.py`.

For continuous velocity start with `examples/python/direct_json/02_velocity.py`. It uses `link.send`, switches directly between targets and sends T800 on exit. Each accepted T804 velocity target renews the motion watchdog. The examples send every 100 ms. USB defaults to 3 seconds. Read `timeout_ms` in a full T808 reply for the current setting. WS also stops after 500 ms without fresh control. Status and lighting do not renew motion. The queued example `06_velocity_queue.py` separates input from USB or WS output. It holds one pending target and stops if input is missing or at least 250 ms old.

WS uses `ws://192.168.4.1/ws`. The supplied helper handles connection, reception and motion-session fields using the standard library, while scripts show JSON commands directly. Bare T804 alone is not a complete WS motion session; use the helper's handshake. Feedback includes host wheel-speed odometry estimation and raw IMU, not fused localization.

Peripheral CAN frames can also be sent using JSON: `{"T":501,"id":291,"ext":false,"data":[1,2,3]}` sends a CAN 2.0A standard frame. See [CAN](can.md). A direct CAN adapter uses binary frames, not JSON text.

## Control an external bus device over USB

The host sends JSON to the chassis over USB CDC. The chassis handles the peripheral bus protocol and returns feedback over USB. For an external STS/SMS servo, read position with `{"T":15,"id":3}` or assign a new ID with `{"T":13,"old_id":3,"new_id":4,"reliable":true}`. Check that the old ID is unique and the new ID is unused. After confirmation, query ID 4 or send it a T11 position target. Avoid chassis wheel IDs 41 and 42 and broadcast addresses when writing to peripherals.

See `examples/json/README.md` in the source package for individual requests and their replies. Paste a command into the Web JSON console or edit the port and command in `examples/python/json_command.py`. Choose commands for the connected device in the [JSON reference](json-reference.md).

## Optional Python / Rust SDKs

Use the SDKs below when you want high-level methods or CAN adapter support. They are not required for the direct JSON examples.

## Downloads

- [Complete source, SDKs and examples](assets/Lyo-D42-1.0.0-source.zip)
- [Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)
- [Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip)
- [Portable Windows downloader](assets/Lyo-D42-1.0.0-download-tool-windows.zip)
- [Firmware](assets/Lyo-D42-1.0.0-firmware.zip)
- [Build and SHA256 manifest](assets/manifest.json)
- [SHA256SUMS](assets/SHA256SUMS.txt)

These are final software release artifacts, not hardware qualification. See docs/RELEASE_VALIDATION.md in the source. Firmware offsets are in the package; never flash application-only firmware.bin at0x0.

## Start with state queries

From the full source root:

```sh
python -m pip install './sdk/python[all]'
python sdk/python/examples/control.py usb COM7
python sdk/python/examples/control.py http http://192.168.4.1
python sdk/python/examples/control.py ws ws://192.168.4.1/ws
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- http http://192.168.4.1
```

Standalone Python ZIP: install `.[all]` in its root and run examples/control.py. Standalone Rust ZIP: use its Cargo.toml. Rust requires a Rust toolchain and the platform linker/C++ build tools. Both SDKs include English README, comments and AGENTS.md.

```python
from lyo_d42 import Client, HttpTransport

with Client(HttpTransport('http://192.168.4.1')) as robot:
    print(robot.status())
    # Explicit opt-in only:
    # robot.drive_for(0.03, 0, 0.2, 1)
```

Add --drive to the CLI only to request a bounded1second0.03m/s demo. drive_for requests a hard stop on completion/error; it is not a soft-stop example.

|Interface|Python|Rust|Guide|
|---|---|---|---|
|USB/UART|SerialTransport|SerialTransport|[USB/UART](usb-cdc.md)|
|HTTP|HttpTransport|HttpTransport|POST/api/cmd, then rid-based result polling|
|WebSocket|WebSocketTransport|WebSocketTransport, ws://|ws://192.168.4.1/ws|
|CAN|python-can backends|Linux SocketCAN, SLCAN, custom CanBus|[CAN](can.md)|

## Lifecycle

Both clients offer status, twist, wheels, relative distance, turn, heartbeat, hill_hold, light, set_timeout, stop and request. Python distance method is move; Rust uses move_distance. Pass acceleration with every target. CAN encoding supports less acceleration/range and fewer feedback fields; see the [protocol reference](api.md).

HTTP202 means queued, not executed. Its result slot is shared, so one writer should own the chassis. Serial and WS match rid; CAN matches node/sequence and all required fragments. Exceptions are not automatically retried. stop confirms sending, not mechanical stopping. Closing a read-only client does not stop another controller.

Default watchdog is3s. Position tasks, deceleration and hold need updates. Tie output updates to fresh application input; if navigation stops updating, send stop rather than keeping the last target alive forever. In ROS2, T804 v/w correspond to Twist.linear.x/angular.z. Combined wheel targets beyond0.50 are rejected by the SDK; scale both wheels proportionally before calling wheels if needed. No fused odometry or full ROS2 node is implied.

Current is optional raw register data. Check current_valid and do not label it calibrated amperes.

## Example directory guide

Start at `examples/README.md` in the source package. `examples/python/` provides minimal state and JSON clients, `examples/json/` contains peripheral control and ESP-NOW chat commands to send to the chassis. Installable libraries live in `sdk/python/` and `sdk/rust/`; each includes its multi-transport `examples/control.*`. Load-testing utilities live in `tools/diagnostics/`.
