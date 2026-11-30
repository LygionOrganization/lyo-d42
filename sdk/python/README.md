# Lyo-D42 Python SDK 1.0.0

Use Python 3.10 or later. Run the commands from the directory containing `pyproject.toml` and `examples/control.py`. In a full source checkout or the examples archive, enter `sdk/python` first.

For scripts you create in another directory, see [installing the SDK and its optional dependencies](https://wiki.lygion.ai/en/reference/robots/lyo-d42/python-libraries/#install-sdk).

```sh
python -m pip install '.[all]'
python examples/control.py usb COM7
python examples/control.py uart COM8
python examples/control.py http http://192.168.4.1
python examples/control.py ws ws://192.168.4.1/ws
python examples/control.py can can0 --interface socketcan
python examples/control.py can PCAN_USBBUS1 --interface pcan
```

The CLI only reads state unless `--drive` is given. `--drive` requests 0.03 m/s for one second and then T800. Support includes USB CDC, UART0 (1 Mbps, enables UART replies), HTTP, WebSocket and python-can backends (SocketCAN/PCAN/Vector/SLCAN according to installed drivers). Do not connect a raw MCU pin directly to CAN-H/L; use a CAN interface/transceiver.

```python
from lyo_d42 import Client, SerialTransport
with Client(SerialTransport('COM7')) as robot:
    print(robot.status())
    # Explicit opt-in to bounded motion:
    # robot.drive_for(0.03, 0, 0.2, 1.0)
```

Methods: `status()`, `twist(v,w,accel_mps2,soft_stop=True)`, `wheels(left,right,accel_mps2,soft_stop=True)`, `move(distance,speed,accel_mps2)`, `turn(degrees,speed,accel_mps2)`, `heartbeat()`, `hill_hold(bool)`, `light(0..1)`, `set_timeout(ms)`, `stop()` and low-level `request(dict)`.

Wheel speed is limited to 0.50 m/s, acceleration to 0.01–5 m/s². CAN acceleration is quantized to 0.01 m/s² and limited to 2.54. Distance uses an int16 millimeter field and angle uses int16 centidegrees. `request` exposes generic JSON commands on JSON transports. The CAN SDK supports chassis commands T800–811, with T809 limited to timeout configuration, as well as `disable_wifi()` (op13) and `imu()` (op14). The latter requires firmware support. Check the CAN IMU result's `valid` flag before using the acceleration, angular rate or temperature fields. Other configuration is available through HTTP/USB/UART/WebSocket.

There is no background heartbeat. Call motion/heartbeat at a period shorter than the configured firmware timeout (default 3 s; examples use 100 ms). Position moves and soft stopping also require heartbeat. `drive_for` ends with a hard stop, not a soft stop. For a soft stop, send `twist(0,0,accel,True)` and continue heartbeat until stopped. `stop` confirms transmission, not mechanical stopping. `close` closes the transport and does not stop another controller's motion. Only one controller should own a chassis.

Serial/WS requests match rid. HTTP 202 means queued and the SDK polls the shared result slot. CAN state is assembled from ACK plus three feedback frames; it has less detail than JSON (no tilt, temperatures, config or state name). Firmware 1.0.0 is required for the current-feedback frame. Error/timeout raises; no automatic retry. Current feedback is raw, with a validity flag, not calibrated amperes.

Run `python -m unittest discover -s tests -v` from the same SDK directory.


Network transports use an explicit session handshake, sequence and 200 ms freshness limit. Wireless ownership has an independent 500 ms watchdog. Never retry failed motion automatically. Use `disable_wifi()` over USB/CAN to disable Wi-Fi and ESP-NOW until reboot (CAN op 13). See the [network protocol in the Wiki](https://wiki.lygion.ai/en/reference/robots/lyo-d42/wifi/).

The session clock is anchored when the handshake reply arrives, and the returned sequence is retained. Opening a WebSocket alone does not reserve motion control. Another active controller produces a busy error; the transport never retries motion automatically.

CAN uses CAN 2.0A standard 11-bit data frames at500 kbit/s. Request ID is0x600+node, ACK is0x580+node, status IDs are0x180/0x280/0x380+node (node1..127). Byte0 is an8-bit sequence; byte1 is op (request bit7 selects reliable). Responses clear bit7. Match node, sequence and op; keep one outstanding transaction per node. Update the CAN host and firmware together; the previous extended-ID wire format is not accepted. SLCAN uses lowercase `t` with three hex ID digits.
