# Standalone Arduino examples for Lyo-D42 and RoboCore S3

[简体中文](README.zh-CN.md) · [Lyo-D42 Wiki](https://wiki.lygion.ai/en/reference/robots/lyo-d42/arduino-examples/)

Each folder is a separate sketch. Uploading it replaces the installed application. Download the production firmware and back up your settings first. To control the assembled chassis, keep the production firmware and use the [host examples](../examples/README.md).

## Prepare Arduino IDE

1. Install Arduino IDE 2 and **esp32 by Espressif Systems 3.3.0** in Boards Manager. Choose **ESP32S3 Dev Module**, **8 MB flash**, and **OPI PSRAM**.
2. Install the sketch's dependencies from the table. When required, copy `lib/lygion_devs` from this repository into the Arduino sketchbook's `libraries` directory and restart the IDE.
3. For most sketches, set **USB CDC On Boot** to **Disabled**. Upload through Type-C UART and use Serial Monitor at **115200**. The `USB_CDC_JSON` sketch uses Type-C USB, **USB-OTG (TinyUSB)**, and **USB CDC On Boot: Enabled**.
4. Open the matching `.ino`, compile, upload, and check its startup message. Raise or unload any connected actuator before issuing its movement command.

## Select a sketch

| Folder | What it demonstrates | Dependencies |
| --- | --- | --- |
| `Bus_Scan`, `TTL_Node`, `TTL_Stepper`, `TTL_Encoder` | Scan IDs, operate a TTL Node or stepper, or read an E02 encoder | `lygion_devs` |
| `SCS_Servo`, `HLS_Servo`, `STS_Servo`, `SMS_Servo` | Servo commands and feedback | FTServo 2.0.0 |
| `CAN_Communication` | External classic CAN at 500 kbit/s | ESP32 TWAI |
| `RS485_Communication` | External UART2 RS485 at 115200 8N1 | ESP32 HardwareSerial |
| `OLED`, `User_Interface_Module_A` | OLED or external buttons, screen, and buzzer | Adafruit SSD1306, GFX and BusIO |
| [`QMI8658A`](QMI8658A/README.md) | Six-axis IMU on I²C | ESP32 Wire |
| `HTTP_JSON`, `USB_CDC_JSON` | JSON request and response | ArduinoJson 7.4.3, ESP32 libraries |
| `WebSocket_JSON` | WebSocket JSON request and response | ArduinoJson 7.4.3, AsyncTCP 3.5.0, ESPAsyncWebServer 3.12.1 |
| `ESP_NOW_JSON` | JSON between two boards on the same channel | ArduinoJson 7.4.3, ESP32 Wi-Fi/ESP-NOW |
| `RGB_Buzzer` | External WS2812 strip and UI module buzzer | Adafruit NeoPixel 1.15.5 |
| [`LyoD42_SBUS`](LyoD42_SBUS/README.md) | S.BUS teaching setup with separate device IDs | `lygion_devs`, matching TTL Node and receiver |

Match the connected equipment's supply voltage before powering the bus. UART1 uses TX4/RX5 and is shared by the TTL and servo RS485 connectors. The external CAN/RS485 selector shares RX13/TX14 between those modes. I²C uses SDA6/SCL7. The optional OLED is at `0x3C`; the IMU probes `0x6A` and `0x6B`.

The standalone HTTP, WebSocket, and USB sketches write a RAM value with `{"T":1,"value":42}` and read it with `{"T":2}`. HTTP and WebSocket use the `RoboCoreDemo` access point (password `12345678`). For production commands, use the [Lyo-D42 protocol reference](../docs/LYO_D42_API.md). For every wiring diagram and expected result, see the [RoboCore S3 Arduino guides](https://wiki.lygion.ai/en/reference/bus-devices/robocore-s3/arduino/).

For PlatformIO, copy one sketch into a separate project's `src/main.cpp` and configure its board and dependencies. The main firmware already has its own `setup()` and `loop()`. If using the full repository's `platformio.ini`, keep its referenced tool scripts as well.
