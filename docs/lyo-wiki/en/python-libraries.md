# Install and use the Python libraries

Use the working directory specified in the [example guide](examples.md) for downloaded scripts. If you copy a Wiki snippet into a new `.py` file, use this page to choose dependencies and save the file where its imports work.

## Identify each import {#imports}

| Import | Comes from | Installation or layout |
| --- | --- | --- |
| `import json`, `import time` | Python standard library | Included with Python |
| `import serial` | `pyserial` | Install `pyserial` for raw USB or UART queries. The SDK's `.[serial]` also installs it |
| `import can` | `python-can` | The SDK's `.[can]` installs it. SocketCAN also needs a Linux driver and an interface configured at 500 kbit/s |
| `from lyo_d42 import …` | Lyo-D42 Python SDK, install name `lyo-d42` | Install from `sdk/python/` in the [examples archive](assets/lyo-d42-examples.zip), or from the [standalone SDK](assets/Lyo-D42-1.0.0-python-sdk.zip) |
| `import websocket` | `websocket-client` | The SDK's `.[websocket]` installs it. The direct JSON WebSocket examples use the standard library |
| `from json_link import JsonLink`, `from direct_json.json_link import JsonLink`, `from _socketcan import …` | Helpers in the examples archive | Keep the original directory layout or place your file as shown below |

## Install the SDK in your own project {#install-sdk}

1. Install Python 3.10 or later. Extract the SDK and locate `pyproject.toml`. It is in `Lyo-D42-python-sdk/` for the standalone download and in `Lyo-D42-examples/sdk/python/` for the examples archive.
2. Create your own directory, for example `lyo-d42-demo`, and open a terminal there. The commands create `.venv` in that directory. Replace the absolute SDK path with the actual path, keeping the dependency extra you need.

    Windows PowerShell (USB or UART):

    ```powershell
    py -m venv .venv
    .\.venv\Scripts\python.exe -m pip install "C:\Downloads\Lyo-D42-examples\sdk\python[serial]"
    .\.venv\Scripts\python.exe -c "import lyo_d42, serial; print(lyo_d42.__file__)"
    ```

    Linux (SocketCAN):

    ```sh
    python3 -m venv .venv
    .venv/bin/python -m pip install '/home/pi/Lyo-D42-examples/sdk/python[can]'
    .venv/bin/python -c 'import lyo_d42, can; print(lyo_d42.__file__)'
    ```

    The final command should print the SDK's location in this environment. For HTTP, install the SDK without an extra. For the SDK's WebSocket transport, use `[websocket]`. Use `[all]` for all optional dependencies.

3. Save your `.py` file in `lyo-d42-demo/` and run it with the same `.venv` interpreter. If the script lives elsewhere, you can pass absolute paths to both the interpreter and the script.

### Read chassis status with the SDK {#sdk-usage}

Save this snippet as `lyo-d42-demo/read_usb.py`. Replace `COM7` with the actual USB CDC port. On Linux, it is often `/dev/ttyACM0`.

```python
from lyo_d42 import Client, SerialTransport

with Client(SerialTransport("COM7")) as robot:
    state = robot.status()
    print(state)
```

From `lyo-d42-demo/`, run `.\.venv\Scripts\python.exe read_usb.py` on Windows or `.venv/bin/python read_usb.py` on Linux. The reply contains `ready`, `enabled`, and `wheels`. Leaving the context closes the port.

| SDK interface | How to use it |
| --- | --- |
| `SerialTransport(port)` | Native USB CDC. For UART0, use `SerialTransport(port, 1_000_000, uart=True)` to enable UART replies |
| `HttpTransport(base_url)` | Use the chassis address, for example `http://192.168.4.1` |
| `WebSocketTransport(url)` | Use the actual `ws://` address, including `/ws`. The SDK establishes a motion session when needed |
| `CanTransport(bus, node=1)` | Pass `can.Bus(interface="socketcan", channel="can1")` and the chassis node. First [configure the actual CAN interface](can.md) |
| `robot.status()`, `robot.imu()` | Read chassis state or IMU feedback. CAN uses op8 and op14 |
| `robot.light(brightness)` | Set spotlight brightness from 0 to 1. Use `0` to switch it off. See the [CAN spotlight example](linux-spi-can-examples.md#spotlight) |
| `robot.request({...})` | Send a command dictionary over a JSON transport and wait for the matching result, for example `robot.request({"T": 740})`. CAN accepts the commands with a CAN mapping |
| `robot.drive_for(v, w, accel_mps2, seconds)`, `robot.stop()` | Use when opting in to motion testing. The units are m/s, rad/s, m/s², and seconds. `drive_for` attempts a hard stop on exit. Observe the wheels to verify the stop |

## Read raw USB JSON with pyserial {#pyserial}

Create `read_usb_json.py` in your own directory. Create a `.venv` and install `pyserial` with that interpreter's `-m pip install pyserial`. Use `serial.Serial(port, baudrate, timeout=...)` to open the port, `write()` to send newline-terminated bytes, and `read()` to collect the response. Decode with `json` and match the reply using `rid`. See the [USB JSON query](usb-cdc.md#raw-usb-query) for the complete snippet, file location, and run command.

## Use the helpers included with the examples {#local-helpers}

Follow the [JSON example setup](json-examples.md#setup) to install the USB dependency. Stay in the root of the extracted examples. To use `from json_link import JsonLink`, save the following as `examples/python/direct_json/read_with_json_link.py`, next to `json_link.py`. Replace the port before running.

```python
from json_link import JsonLink

with JsonLink("usb", "COM7") as link:
    print(link.request({"T": 808, "reliable": True}))
```

```sh
.venv/bin/python examples/python/direct_json/read_with_json_link.py
```

On Windows, use `.\.venv\Scripts\python.exe`. `JsonLink.request()` adds `rid` and waits for a matching result. Use `JsonLink.send()` when no reply is expected. For WebSocket, use `JsonLink("ws", "ws://192.168.4.1/ws")` with the actual address.

For `from direct_json.json_link import JsonLink`, put the new file in `examples/python/` and keep its `direct_json/` subdirectory. Keep numbered CAN scripts beside `_socketcan.py` in `examples/python/linux_spi_can/`. A separate CAN application can use the installed SDK and the [CAN status snippet](can.md#python-can-status).

## Troubleshoot imports {#import-errors}

- **`lyo_d42`, `serial`, `can`, or `websocket` is missing.** Use the same Python interpreter to install and run. Use that interpreter's `-m pip show lyo-d42 pyserial python-can websocket-client` to check installed packages. Packages for unused transports may be absent.
- **`json_link`, `direct_json`, or `_socketcan` is missing.** Check the script's directory and confirm its helper was extracted.
- **Python reports a partially initialized module or a missing SDK class.** Check for files or directories named `serial.py`, `can.py`, `json.py`, `websocket.py`, or `lyo_d42`. Choose a name such as `read_usb.py`.
