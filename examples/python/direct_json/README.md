# Direct JSON examples — no SDK

[简体中文](README.zh-CN.md) · [Wiki guide](https://wiki.lygion.ai/en/reference/robots/lyo-d42/json-examples/)

USB CDC requires only `pyserial`. JSON, sockets, threading and the other utilities are included in Python; do not install a third-party package named `json`. Local WebSocket mode uses only the standard library and does not import pyserial.

## Verify wheel feedback first

Run from the directory containing `examples/`. Set `ADDRESS` in `04_feedback.py` to the detected port. The script prints estimated odometry when wheel feedback is valid and IMU readings when a sensor is present. Press `Ctrl+C` to exit.

Windows:

```powershell
python -m venv .venv
.venv\Scripts\python.exe -m pip install pyserial
.venv\Scripts\python.exe examples/python/direct_json/04_feedback.py
```

Linux / SBC:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install pyserial
.venv/bin/python examples/python/direct_json/04_feedback.py
```

Edit `TRANSPORT` and `ADDRESS` in the selected script. USB: `"usb"`, `"COM7"` or `"/dev/ttyACM0"`. WS: `"ws"`, `"ws://192.168.4.1/ws"`. No command-line arguments are used. Keep `json_link.py` alongside the scripts when copying them. It handles transport, JSON encoding, matching replies and WS motion-session fields, without importing a chassis SDK. It supports the device's local `ws://` interface, not `wss://`.

| Script | Behavior |
| --- | --- |
| [01_led_breathe.py](01_led_breathe.py) | Continuous T807 without a fixed send interval; 3-second breathing cycle; latest-command slot, no execution wait |
| [02_velocity.py](02_velocity.py) | Stream T804 every 100 ms through forward, reverse, left and right targets |
| [06_velocity_queue.py](06_velocity_queue.py) | Continuous velocity from a one-item queue with an input deadline |
| [03_distance_turn.py](03_distance_turn.py) | T805/T806: ±5 cm, ±15 degrees; heartbeat and completion checks with an 8-second deadline |
| [04_feedback.py](04_feedback.py) | Read-only T808 wheel feedback/host odometry estimate and T740 raw IMU |

Motion scripts start with a brief read-only T808 health query. Set `RUN_MOTION = True` to run the short sequence. Both velocity examples switch directly between targets, ramp to zero at the end and send T800 on exit or Ctrl+C.

Each accepted T804 velocity target renews the motion watchdog. The examples send every 100 ms. USB defaults to 3 seconds. Read `timeout_ms` in a full T808 reply for the current setting. WS also stops after 500 ms without fresh control. Status and lighting do not renew motion. The queued example `06_velocity_queue.py` separates input from USB or WS output. It holds one pending target and stops if input is missing or at least 250 ms old.

`link.send({...})` sends without waiting, including T800 which has no execution reply. `link.request({...})` adds `rid` and waits for the matching result. Each script explicitly chooses `reliable`: lighting, velocity and heartbeat use the latest-command slot; position commands use the reliable FIFO. WS session/sequence/timestamps are attached by the transport file. Failed motion is never retried. The receive thread drains responses and answers ping/pong; it never sends motion heartbeat.

The feedback script integrates wheel speeds on the host to estimate x/y/yaw. Timing, slip and cached samples affect accuracy. IMU acceleration is in g and angular velocity is in degrees/s. Invalid wheel feedback or a sampling gap pauses integration.

Both velocity examples were exercised on a raised chassis over USB CDC and local Wi-Fi WebSocket. If the first USB query receives zero bytes, the helper reopens the port once during that read-only check. USB timeout messages show received bytes and invalid lines to help distinguish a silent port from incomplete JSON.

[05_can_peripheral.py](05_can_peripheral.py) sends T501 JSON through USB or WS for an external CAN 2.0A device. Edit CAN_ID / DATA from its manual and set SEND_FRAME = True; otherwise it only reads chassis state. Standard IDs only (0..0x7FF), up to8 bytes at500 kbit/s.
