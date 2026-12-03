# Develop on a host computer

Connect a USB data cable to the chassis port labeled **USB** and follow the [USB guide](usb-cdc.md). If your host has CAN, connect it to the CAN 2+2 port and follow the [CAN guide](can.md). For help writing or debugging a program, see the [AI development guide](ai.md).

| What do you want to do? | Start here |
| --- | --- |
| Control the chassis from a computer or host USB port | [Read status and test motion over USB](usb-cdc.md) |
| Verify a chassis reply over SocketCAN | [Control the chassis over CAN](can.md) |
| Drive with a live USB camera feed | [Run teleop_example over USB CDC or CAN](teleop-example.md) |
| Build your own browser controls | [Use AI to build a local web interface](ai.md#local-gui) |
| Start a Python script or resolve an import error | [Install and use the Python library](python-libraries.md) |
| Build frames or use another language | [JSON interface](api.md) · [CAN frame reference](can.md#can-frame-reference) |

## Which download do I need? {#downloads}

For your first connection, download the [Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip). Extract it and follow the [USB guide](usb-cdc.md) to find your port and read wheel status. For a CAN connection, start with [wiring and checking for a reply](can.md).

| I want to… | Download and next step |
| --- | --- |
| Try a host application | Extract the [examples](assets/lyo-d42-examples.zip) and choose a [walkthrough](examples.md). For a live camera feed and browser controls, follow the [visual control example](teleop-example.md). |
| Ask AI to troubleshoot or modify the firmware | Extract the [full source](assets/Lyo-D42-1.0.0-source.zip) and open the folder containing `AGENTS.md` and `platformio.ini`. Try a [sample prompt](ai.md). |
| Write a Rust application | Extract the [Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip) and follow its README to run the status example. |
| Flash the chassis firmware | On Windows, use the [downloader with firmware included](assets/Lyo-D42-1.0.0-download-tool-windows.zip) and follow the [recovery guide](development.md#restore-firmware). For another flashing tool, download the [firmware images](assets/Lyo-D42-1.0.0-firmware.zip). |

Release the web joystick and exit other driving programs before controlling the chassis.

## Start with JSON, without an SDK

A computer or SBC can send one JSON object followed by a newline over USB CDC. `T` selects the command and `rid` matches its reply. Open a terminal in a directory of your choice, such as `lyo-d42-demo/`. Install `pyserial` in a virtual environment. `json` and `time` come with Python.

Windows PowerShell:

```powershell
py -m venv .venv
.\.venv\Scripts\python.exe -m pip install pyserial
```

Linux:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install pyserial
```

Save the following as `lyo-d42-demo/read_usb_brief.py` and set `PORT` to the actual port:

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

From that directory, run `.\.venv\Scripts\python.exe read_usb_brief.py` on Windows or `.venv/bin/python read_usb_brief.py` on Linux. The brief reply should contain `rid: 1`. See the [Python library guide](python-libraries.md) for other dependencies and helper files.

Use `{"T":807,"brightness":0.2,"rid":1,"reliable":False}` as the Python request for lighting. T804 controls velocity; T805/T806 control distance/angle. T800 hard-stops without a JSON execution reply. Only fresh motion commands or explicit heartbeat should sustain motion; queries and light commands do not renew heartbeat.

`examples/python/usb_cdc/` and `ws/` each contain four SDK-free JSON scripts: breathing light, velocity, distance/angle and feedback. Edit `ADDRESS`; motion examples remain read-only until `RUN_MOTION = True`. They use0.03 m/s and small movements such as ±5 cm / ±15°. Keep the `examples/python/` layout, or copy the self-contained `direct_json/` folder including `json_link.py`.

For continuous velocity start with `examples/python/direct_json/02_velocity.py`. It uses `link.send`, switches directly between targets and sends T800 on exit. Each accepted T804 velocity target renews the motion watchdog. The examples send every 100 ms. USB defaults to 3 seconds. Read `timeout_ms` in a full T808 reply for the current setting. WS also stops after 500 ms without fresh control. Status and lighting do not renew motion. The queued example `06_velocity_queue.py` separates input from USB or WS output. It holds one pending target and stops if input is missing or at least 250 ms old.

WS uses `ws://192.168.4.1/ws`. The supplied helper handles connection, reception and motion-session fields using the standard library, while scripts show JSON commands directly. Bare T804 alone is not a complete WS motion session; use the helper's handshake. Feedback includes host wheel-speed odometry estimation and raw IMU, not fused localization.

Peripheral CAN frames can also be sent using JSON: `{"T":501,"id":291,"ext":false,"data":[1,2,3]}` sends a CAN 2.0A standard frame. See [CAN](can.md). A direct CAN adapter uses binary frames, not JSON text.

## Control an external bus device over USB

The host sends JSON to the chassis over USB CDC. The chassis handles the peripheral bus protocol and returns feedback over USB. For an external STS/SMS servo, read position with `{"T":15,"id":3}` or assign a new ID with `{"T":13,"old_id":3,"new_id":4,"reliable":true}`. Check that the old ID is unique and the new ID is unused. After confirmation, query ID 4 or send it a T11 position target. Avoid chassis wheel IDs 41 and 42 and broadcast addresses when writing to peripherals.

The [peripheral JSON example](json-examples.md#peripherals) includes commands for reading position, changing an ID, and sending a position target. It shows what to check in each reply. Choose commands for other devices in the [JSON reference](json-reference.md).

## Start with state queries

From the full source root:

```sh
python -m pip install './sdk/python[all]'
python sdk/python/examples/control.py usb COM7
python sdk/python/examples/control.py http http://192.168.4.1
python sdk/python/examples/control.py ws ws://192.168.4.1/ws
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- http http://192.168.4.1
```

For the standalone Python ZIP, run `python -m pip install '.[all]'` from the directory containing `pyproject.toml`, then run `python examples/control.py usb COM7`. For the standalone Rust ZIP, run `cargo run --locked --example control -- usb COM7` from the directory containing `Cargo.toml`. The `sdk/python/` and `sdk/rust/` prefixes in the source-root commands apply only to the complete source and examples archives. Rust requires a toolchain and the platform linker.

To use HTTP from your own Python project, [install the SDK in `lyo-d42-demo/.venv`](python-libraries.md#install-sdk). HTTP only needs the SDK itself. Save this snippet as `lyo-d42-demo/read_http.py` and use the actual chassis IP:

```python
from lyo_d42 import Client, HttpTransport

with Client(HttpTransport('http://192.168.4.1')) as robot:
    print(robot.status())
```

From `lyo-d42-demo/`, run `.\.venv\Scripts\python.exe read_http.py` on Windows or `.venv/bin/python read_http.py` on Linux. It prints chassis status and wheel feedback.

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

Use the [host examples](examples.md) to choose between direct JSON, Linux SPI CAN, and the Python or Rust SDK. Each guide identifies its download, working directory, and expected reply. For USB load testing, see [continuous USB input](usb-cdc.md#continuous-usb-input).
