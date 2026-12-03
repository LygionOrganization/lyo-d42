# Run the Lyo-D42 host examples

[Download and extract the examples and SDKs](assets/lyo-d42-examples.zip). Open the directory containing `examples/`, `sdk/`, and `arduino_example/`. Find firmware and released source on the [downloads page](host.md).

First, verify a reply over [USB](usb-cdc.md), [CAN](can.md), or the [local network](wifi.md). Support the chassis with its drive wheels off the ground before a motion test. Run one motion controller at a time.

| Goal | Guide |
| --- | --- |
| Send JSON over USB or a local network | [USB CDC and WebSocket examples](json-examples.md) |
| Drive from a browser with live camera video | [teleop_example over USB CDC or CAN](teleop-example.md) |
| Use Linux or a Raspberry Pi to read CAN feedback, set the spotlight, test motion, or disable chassis wireless | [Linux SPI CAN examples](linux-spi-can-examples.md) |
| Use the Python or Rust client library | [Install and run the SDKs](#sdk-examples) |
| Create a `.py` file or troubleshoot an import | [Install and use the Python libraries](python-libraries.md) |
| Control a peripheral or send ESP-NOW chat | [Peripheral JSON](json-examples.md#peripherals) · [ESP-NOW example](esp-now.md#chat-example) |
| Test CAN, S.BUS, or IMU on the controller board | [Standalone Arduino sketches](arduino-examples.md) |

## Read feedback and test motion over Linux SocketCAN {#linux-socketcan}

The [Linux SPI CAN guide](linux-spi-can-examples.md) includes commands to read status, test motion, read feedback with or without an IMU, and request a hard stop. It also includes the [systemd service](linux-spi-can-examples.md#systemd) for shutting down chassis wireless at host startup.

## Run the Python SDK {#sdk-examples}

1. Install Python 3.10 or later. Open `sdk/python/` in the examples archive or open the extracted [standalone Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip). Verify that the directory contains `pyproject.toml` and `examples/control.py`.
2. Install the dependencies from that directory. Use `.[serial]` for USB or UART, `.[can]` for CAN, and `.[websocket]` for WebSocket. This command installs all optional Python dependencies.

    ```sh
    python -m pip install '.[all]'
    ```

3. Run one read-only command from the same directory. Use the detected serial port. On Linux the native USB port is often `/dev/ttyACM0`. If using a virtual environment, use its Python for both installation and execution.

    | Connection | Command |
    | --- | --- |
    | USB CDC | `python examples/control.py usb COM7` |
    | UART0 | `python examples/control.py uart COM8` |
    | HTTP | `python examples/control.py http http://192.168.4.1` |
    | WebSocket | `python examples/control.py ws ws://192.168.4.1/ws` |
    | Linux SocketCAN | `python examples/control.py can can1 --interface socketcan --node 1` |
    | Windows PCAN | `python examples/control.py can PCAN_USBBUS1 --interface pcan --node 1` |

    Use the actual IP address, CAN channel, chassis node ID, and PCAN channel. [Configure the CAN interface](can.md) before querying. Look for `ready`, `enabled`, and feedback from both wheels.

## Run the Rust SDK {#rust-sdk}

Install the Rust toolchain and platform linker. Open `sdk/rust/` in the examples archive or open the extracted [standalone Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip). Verify that the directory contains `Cargo.toml` and `examples/control.rs`. Choose the applicable read-only command and run it from that directory.

| Connection | Command |
| --- | --- |
| USB CDC | `cargo run --locked --example control -- usb COM7` |
| UART0 | `cargo run --locked --example control -- uart COM8` |
| HTTP | `cargo run --locked --example control -- http http://192.168.4.1` |
| WebSocket | `cargo run --locked --example control -- ws ws://192.168.4.1/ws` |
| Linux SocketCAN | `cargo run --locked --example control -- can can1` |
| LAWICEL/SLCAN | `cargo run --locked --example control -- slcan COM9` |

The Rust CAN example uses node `1`. SLCAN requires a LAWICEL-compatible adapter. Both SDKs read status by default. With valid feedback and the drive wheels raised, append `--drive` to request one second at 0.03 m/s followed by a hard stop. Watch the wheels stop, then read status again.

## Read status from your own program {#sdk-api}

[Install the SDK with the `[serial]` extra](python-libraries.md#install-sdk) in `.venv` under `lyo-d42-demo/`. Save the snippet there as `read_usb.py`. Replace `COM7` with the actual native USB port.

```python
from lyo_d42 import Client, SerialTransport

with Client(SerialTransport("COM7")) as robot:
    print(robot.status())
```

From `lyo-d42-demo/`, run `.\.venv\Scripts\python.exe read_usb.py` on Windows or `.venv/bin/python read_usb.py` on Linux.

Use m/s for linear speed and m/s² for acceleration. Renew motion only while fresh input is available. Status reads leave the motion watchdog unchanged. Attempt a stop when input expires or an error occurs. Distance and turn targets also require heartbeat while the task is active. See the [JSON interface](api.md), [CAN frame reference](can-reference.md), and [WebSocket session protocol](wifi.md).
