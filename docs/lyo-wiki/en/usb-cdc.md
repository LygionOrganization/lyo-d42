# Read status and control the chassis over USB

Use a computer, a USB data cable, and a chassis with its battery connected. Start with a read-only query. See [USB CDC and WebSocket examples](json-examples.md) for direct JSON commands, feedback, and opt-in motion.

## Select the correct port

The **Type-C USB** port carries native USB CDC. **Type-C UART** connects to UART0 through a bridge and is also used for firmware downloads. The motor bus uses UART1 at 1 Mbps. Compare your computer's port list before and after plugging in the selected cable. Close any serial monitor using that port.

```sh
python -m pip install pyserial
python -m serial.tools.list_ports -v
```

Look for a new `COM` port on Windows. Linux commonly uses `/dev/ttyACM*` for native CDC and `/dev/ttyUSB*` for a bridge. macOS uses `/dev/cu.*`. Use the port you detected. On Linux, check your user's permission to open it.

USB CDC does not use a physical UART baud clock; SDK examples select115200. UART0 uses1000000baud,8N1, no flow control. In UART mode enable replies first with T604; SDK UART mode does this automatically. Never connect a host UART directly to the motor TTL bus.

## Minimal raw USB query {#raw-usb-query}

Create `lyo-d42-demo/` and open a terminal there. On Windows, run `py -m venv .venv` and `.\.venv\Scripts\python.exe -m pip install pyserial`. On Linux, run `python3 -m venv .venv` and `.venv/bin/python -m pip install pyserial`. If the SDK's `[serial]` extra is already installed, you can use that environment.

Save the snippet as `lyo-d42-demo/read_usb_json.py` and replace `COM7` with the actual USB CDC port. `json` and `time` come with Python.

```python
import json
import time
import serial

with serial.Serial('COM7', 115200, timeout=0.1, write_timeout=0.5) as port:
    port.write(b'{"T":808,"rid":42,"reliable":true}\n')
    deadline = time.monotonic() + 2
    buffer = bytearray()
    while time.monotonic() < deadline:
        buffer.extend(port.read(1))
        if len(buffer) > 8192:
            raise RuntimeError('Reply too large')
        if buffer.endswith(b'\n'):
            try:
                reply = json.loads(buffer)
            except (ValueError, UnicodeError):
                reply = None
            buffer.clear()
            if isinstance(reply, dict) and reply.get('rid') == 42:
                print(reply)
                break
    else:
        raise TimeoutError('No matching reply')
```

From `lyo-d42-demo/`, run `.\.venv\Scripts\python.exe read_usb_json.py` on Windows or `.venv/bin/python read_usb_json.py` on Linux. Expect a reply with `rid` equal to `42`.

For UART, use 1,000,000 baud and send `{"T":604,"echo":0,"uart":1,"usb":1}` followed by a newline before querying. Keep requests within 255 bytes excluding the newline. Logs and other replies may appear between the request and result. Match `rid` and check `ok`.

## Read-only SDK examples

Download the source or standalone SDK from [Direct JSON and optional SDKs](host.md). From the source root:

```powershell
python -m pip install "./sdk/python[all]"
python sdk/python/examples/control.py usb COM7
python sdk/python/examples/control.py uart COM8
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- usb COM7
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- uart COM8
```

For the standalone Python ZIP, open the directory containing `pyproject.toml` and `examples/control.py`. From there, run `python -m pip install '.[serial]'` and `python examples/control.py usb COM7`. For the standalone Rust ZIP, run `cargo run --locked --example control -- usb COM7` from the directory containing `Cargo.toml`. Replace `COM7` with the detected port.


## Explicit motion

Only after verifying feedback and raising the wheels, add `--drive` to run0.03m/s for1second then request T800. SDK drive_for uses explicit acceleration0.2m/s² and a100ms command period. It does not run a background heartbeat. No query or status monitor renews motion. For your application send a target plus accel_mps2 each cycle; send a zero target with soft_stop=true to decelerate and continue heartbeat until stopped. T800 always requests immediate disable and has no JSON execution ACK.

No response: check connector, cable, port ownership, UART baud/reply setting, newline and rid. A reset/re-enumeration can change the native port. Reopen and query state before issuing new motion. The SDK never blindly retries a position move.


[Wi-Fi diagnostics, wired radio shutdown and session protocol](wifi.md).

## Continuous USB input

Send newline-delimited commands. The fast slot keeps the latest pending target across command types. Use a reliable request with a unique rid when you need an execution reply. T808 includes boot_id (changes on restart), uptime_ms, reset_reason and usb_rx_lost_bytes (CDC driver overflow since boot). From the [full source](host.md) root, the read-only diagnostic `python tools/diagnostics/usb_cdc_stress.py COM10 --seconds 180 --rate 0` sends unpaced mixed queries and compares boot IDs before and after the run.

The diagnostic prints interval rates every second and a final average. TX counts complete commands written by the host per second. RX counts complete T604 (reply to T603) and T740 JSON records received per second. It also counts malformed lines. The fast slot can replace pending requests. Send `{"T":808,"brief":true,"rid":1}` for a compact health query. It reports the boot ID and USB receive health.
