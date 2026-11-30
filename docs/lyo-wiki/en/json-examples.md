# Run JSON examples over USB CDC or WebSocket

[Download and extract the examples](assets/lyo-d42-examples.zip). Open a terminal in the directory containing `examples/`. Use Python 3.10 or later, a powered chassis, and either a [USB data cable](usb-cdc.md) or [a network that can reach the chassis](wifi.md).

## Choose a connection and read feedback {#setup}

1. Set `TRANSPORT` and `ADDRESS` at the top of the script. For USB, use `"usb"` and the detected port, such as `"COM7"` or `"/dev/ttyACM0"`. For WebSocket, use `"ws"`. When connected to the chassis access point, use `"ws://192.168.4.1/ws"` unless the address changed. On a local network, substitute the chassis STA address.
2. Install and run the USB feedback script. USB CDC requires `pyserial`. The remaining modules come with Python.

    Windows PowerShell:

    ```powershell
    py -m venv .venv
    .\.venv\Scripts\python.exe -m pip install pyserial
    .\.venv\Scripts\python.exe examples/python/usb_cdc/04_feedback.py
    ```

    Linux:

    ```sh
    python3 -m venv .venv
    .venv/bin/python -m pip install pyserial
    .venv/bin/python examples/python/usb_cdc/04_feedback.py
    ```

    The local `ws://` example uses the standard library. Set its address, then run the command below. On Windows, use `py` in place of `python3`.

    ```sh
    python3 examples/python/ws/04_feedback.py
    ```

3. Check the output. The script reads wheel feedback with T808 and optional IMU feedback with T740. With valid wheel data, it prints `x`, `y`, and `yaw` estimated from wheel speeds. The IMU reports acceleration in g and angular velocity in °/s. Invalid or missing wheel readings pause integration. Slip and gaps affect the odometry estimate. Press `Ctrl+C` to exit.

## Test lighting and motion {#scripts}

The `examples/python/usb_cdc/` and `examples/python/ws/` directories contain the same four numbered examples. Replace the script path in the command above and set `ADDRESS` in the selected file. You can copy `examples/python/direct_json/` on its own if you keep `json_link.py`. Its scripts select USB or WebSocket through `TRANSPORT` and take their configuration from the file.

| Script | What to do and check |
| --- | --- |
| `01_led_breathe.py` | Watch the spotlight brighten and dim on a roughly three-second cycle. `Ctrl+C` requests that the light turn off |
| `02_velocity.py` | Reads startup status by default. Raise the drive wheels, close other controllers, and set `RUN_MOTION = True` to test forward, reverse, and both turns. Check that the wheels stop at the end |
| `03_distance_turn.py` | Reads startup status by default. Raise the wheels and set `RUN_MOTION = True` to try ±5 cm and ±15° targets. Each move has an eight-second completion deadline |
| `04_feedback.py` | Prints estimated odometry and optional IMU readings. Run it first to verify communication |
| `direct_json/06_velocity_queue.py` | Also requires explicit motion opt-in. The send loop holds one pending target and requests a stop when input is missing or 250 ms old |

The velocity examples send T804 about every 100 ms. Accepted motion renews the chassis watchdog. The wired timeout defaults to 3 seconds. Check `timeout_ms` in T808 for the active value. WebSocket has an additional 500 ms wireless watchdog. Queries and lighting leave the motion watchdog unchanged. Both velocity examples ramp to zero at the end and attempt T800 on exit. Observe the wheels and read feedback to verify the stop.

`json_link.py` matches replies and manages WebSocket motion sessions. `link.request()` adds `rid` and waits for the matching result. Use `link.send()` for commands such as T800 that have no JSON execution reply. The helper manages WebSocket `session`, `seq`, and `stamp`. After a disconnect, read status before issuing a fresh motion command.

If you create a new `.py` file, follow the [helper import layout](python-libraries.md#local-helpers). `json_link` is included in the examples archive.

## Send one JSON command or control a peripheral {#peripherals}

Send one command at a time from the chassis web JSON console. For USB, edit `PORT` and `COMMAND` in `examples/python/json_command.py`. Use `True` or `False` for booleans in the Python dictionary.

```sh
.venv/bin/python examples/python/json_command.py
```

On Windows, use `.\.venv\Scripts\python.exe` in place of `.venv/bin/python`. The default command is a read-only T808 query. The script adds `rid` and matches the result.

The examples below use an external STS/SMS position servo on the appropriate bus. Replace `3` and `4` with the actual device IDs. Reserve wheel IDs 41 and 42 and avoid broadcast addresses for these writes.

| Task | JSON | How to verify it |
| --- | --- | --- |
| Read position | `{"T":15,"id":3}` | Read `pos` when `ps` is `1`. If `ps` is `-1`, check power, wiring, and ID |
| Change the device ID | `{"T":13,"old_id":3,"new_id":4,"reliable":true}` | Verify the old ID is unique and the new ID is unused. After `ok:true` and `new_id:4`, query ID4 |
| Send a position target | `{"T":11,"id":4,"pos":2047,"spd":100,"acc":10,"reliable":true}` | Choose a target within the mechanism's travel. `dispatched:true` confirms dispatch. Use T15 to read actual position |

To send an external CAN frame through the chassis, edit `examples/python/direct_json/05_can_peripheral.py`. Set `CAN_ID` and `DATA` from the peripheral manual. The script uses 11-bit standard IDs, up to eight data bytes, and 500 kbit/s. After verifying the target, set `SEND_FRAME = True`. Verify receipt at the peripheral.

```sh
.venv/bin/python examples/python/direct_json/05_can_peripheral.py
```

For ESP-NOW peer setup, chat, and permissions, follow the [ESP-NOW example](esp-now.md#chat-example).

## Troubleshoot {#troubleshooting}

- **USB returns no reply.** Check the Type-C USB connector, data cable, and port ownership. The timeout shows byte and invalid-line counts that help distinguish a silent port from an incomplete reply.
- **WebSocket reads status but cannot drive.** Close other driving pages or programs. Confirm the address and `RUN_MOTION`. Let the supplied script establish the motion session.
- **`IMU unavailable` appears.** Confirm that T808 still returns wheel data. Check whether the chassis has an IMU and whether its firmware returns T740.

See the [complete JSON command reference](json-reference.md) for fields and other supported commands.
