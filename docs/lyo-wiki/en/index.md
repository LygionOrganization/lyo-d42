# Lyo-D42 mobile chassis

For a first test, connect your phone to the chassis access point. Raise the drive wheels, open the driving page, and check that both wheels move slowly and stop. [Quick start](quickstart.md)

For your own program, connect a computer or onboard SBC over USB CDC or CAN. Read status before enabling motion. The [host examples](examples.md) cover both connections, plus WebSocket and peripheral control.

| Goal | Guide |
|---|---|
| First operation and web control | [Quick start](quickstart.md) |
| Wiring and board resources | [Hardware](hardware.md) |
| Product meshes, URDF and open downloads | [3D models and URDF assets](models.md) |
| Copy complete commands and choose a command slot | [JSON interface](api.md) · [Complete commands](json-reference.md) |
| ESP-NOW peers, chat and JSON control | [ESP-NOW communication](esp-now.md) |
| Python / Rust applications | [Host SDKs and downloads](host.md) |
| Wired host serial | [USB CDC / UART](usb-cdc.md) |
| CAN adapter integration | [CAN tutorial](can.md) |
| Raspberry Pi and a CAN 2+2 harness | [Raspberry Pi setup](pi-can.md) |
| Standalone sensor and bus sketches | [Arduino examples](arduino-examples.md) |
| Build or modify firmware | [Development](development.md) |
| Diagnose faults | [Troubleshooting](faq.md) |

Firmware 1.0.0 runs on ESP32-S3. It uses left wheel ID42 and right wheel ID41, with a **0.50 m/s** wheel speed limit. OLED and IMU are optional. Check braking distance, temperature, current, and hill holding on the intended hardware and load.


[Wi-Fi diagnostics, wired radio shutdown and session protocol](wifi.md).
