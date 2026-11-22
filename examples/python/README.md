# Python examples with direct JSON

USB CDC needs only `pyserial`; `json` is included in Python. Local `ws://` examples use the standard library. No script imports `lyo_d42` or requires the chassis SDK.

```sh
python -m venv .venv
.venv/Scripts/python.exe -m pip install pyserial
.venv/Scripts/python.exe examples/python/usb_cdc/01_led_breathe.py
```

On Linux / SBC use `.venv/bin/python`. Edit `ADDRESS` in the script: COM7, /dev/ttyACM0 or ws://192.168.4.1/ws. No command-line arguments. Keep the `examples/python/` layout: USB / WS scripts share `direct_json/json_link.py`, a transport helper included with the examples. For a self-contained folder, copy [direct_json](direct_json/README.md).

| Behavior | USB CDC | WebSocket |
|---|---|---|
| Breathing light, 20 ms latest-command slot | [01_led_breathe.py](usb_cdc/01_led_breathe.py) | [01_led_breathe.py](ws/01_led_breathe.py) |
| Continuous ±0.03 m/s and short turns | [02_velocity.py](usb_cdc/02_velocity.py) | [02_velocity.py](ws/02_velocity.py) |
| ±5 cm / ±15°, heartbeat and completion checks | [03_distance_turn.py](usb_cdc/03_distance_turn.py) | [03_distance_turn.py](ws/03_distance_turn.py) |
| Wheel odometry estimate and raw IMU | [04_feedback.py](usb_cdc/04_feedback.py) | [04_feedback.py](ws/04_feedback.py) |

Set `RUN_MOTION = True` in the script to run the short sequence. `02_velocity.py` switches directly between targets, ramps to zero, and sends T800 on exit. For queued input see [06_velocity_queue.py](direct_json/06_velocity_queue.py).

Each accepted T804 velocity target renews the motion watchdog. The examples send every 100 ms. USB defaults to 3 seconds. Read `timeout_ms` in a full T808 reply for the current setting. WS also stops after 500 ms without fresh control. Status and lighting do not renew motion.

[05_can_peripheral.py](direct_json/05_can_peripheral.py) sends a CAN 2.0A standard peripheral frame through T501 JSON. Set the device's ID/data and enable `SEND_FRAME`. [can/01_status.py](can/01_status.py) queries the chassis through a CAN adapter; it additionally requires `python-can` and adapter drivers, at500 kbit/s with11-bit standard IDs.

[serial_status.py](serial_status.py) is a minimal read-only entry; [json_command.py](json_command.py) sends one editable JSON command. The [Python SDK](../../sdk/python/README.md) is optional.
