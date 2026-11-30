# Run standalone Arduino sketches

For full chassis control, keep the Lyo-D42 firmware installed and use the [host examples](examples.md). Uploading one of these `.ino` sketches replaces the current application on the controller. [Download the recovery firmware](host.md) and back up settings before uploading.

## Prepare Arduino IDE

1. Install Arduino IDE 2 and **esp32 by Espressif Systems 3.3.0** from Boards Manager. The board menu should show **ESP32S3 Dev Module**. Select it with 8 MB flash and OPI PSRAM.
2. [Download and extract the examples](assets/lyo-d42-examples.zip). Look for separate sketch folders under `arduino_example/`. Open the matching `.ino` and follow its dependency instructions. For `lygion_devs`, use the copy under `lib/lygion_devs`.
3. For most sketches, disable **USB CDC On Boot**, upload through Type-C UART, and open the serial monitor at `115200`. For `USB_CDC_JSON`, use Type-C USB with **USB-OTG (TinyUSB)** and **USB CDC On Boot** enabled. The serial monitor should show the startup message after uploading.

## Verify a sensor or bus

| Sketch folder | How to verify it |
| --- | --- |
| `QMI8658A` | No extra library is required. Look for `QMI-FINAL-1` and `IMU ready`. Acceleration magnitude should be near 1 g at rest. Angular velocity should change when the board turns |
| `CAN_Communication` | Select CAN and connect a second device at 500 kbit/s. Enter `t` and check the peer for standard frame `0x100` with data `12 34` |
| `Bus_Scan` | Scan at the peripheral's baud rate and check the reported IDs |
| `LyoD42_SBUS` | Use the teaching setup with a TTL Node (A) at ID30 and its matching receiver. With the wheels raised, check disable, neutral, enable, and loss-of-signal stopping |

### Verify the S.BUS teaching setup {#sbus}

1. Use `arduino_example/LyoD42_SBUS/LyoD42_SBUS.ino`. The teaching setup requires a TTL Node (A) at ID30, a matching S.BUS receiver, left wheel ID1, and right wheel ID2. The devices use UART1 (TX4/RX5, 1 Mbps). Stock wheel IDs are 42 and 41. Check the device IDs before using this sketch.
2. Install `lib/lygion_devs` from the archive and upload through Type-C UART. Raise both drive wheels. Keep CH5 low and confirm the wheels are stopped. Center the sticks before switching CH5 high to enable. CH2 drives forward and reverse. CH1 steers. CH7 controls PWM1 on the external Node.
3. Set the receiver's failsafe to output low CH5. With the drive wheels raised, disconnect the radio signal and observe the stop. The sketch disables output after 200 ms without a valid Node read. A Node that keeps supplying old channels can hide signal loss, so verify the receiver's failsafe on the bench.

The original transmitter uses endpoints `282 / 1002 / 1722`. Remeasure endpoints and directions after changing the transmitter. The maximum raw speed is `500`, about 0.327 m/s. Current `200`, acceleration `15`, and braking `50` are register values.

### Read QMI8658A samples {#qmi8658a}

1. Open `arduino_example/QMI8658A/QMI8658A.ino` and upload through Type-C UART. `Wire` comes with the Arduino core. Look for `QMI-FINAL-1` and `IMU ready` in the serial monitor at 115200.
2. At rest, acceleration magnitude should be near 1 g. Turn the board and check the angular-velocity axes. The sensor outputs 112.1 Hz with ranges of ±8 g and ±512 °/s. The sketch attempts a read about every 2 ms and prints every 200 ms. If it reports a 100 ms sample gap, check I²C and sensor power.
3. Process a sample only when `readImu(sample)` returns true. `count` is the sensor's 24-bit counter. `receivedUs` is the controller's receive time. Estimate elapsed seconds as `((newCount - oldCount) & 0xFFFFFF) / 112.1`. Use the first sample to initialize the counter.

Set `PRINT_IMU` to `false` to suppress periodic output. The sketch reads synchronously at 400 kHz with a 20 ms I²C timeout. A control program must account for missing or stale samples.

The archive also contains standalone servo, stepper, encoder, OLED, RS485, and ESP-NOW sketches. The [RoboCore S3 Arduino guides](../../bus-devices/robocore-s3/arduino.md) cover wiring, dependencies, and expected results. The standalone HTTP, WebSocket, and USB JSON sketches use `T=1/2` to read and write a demo value. See the [Lyo-D42 JSON interface](api.md) for production commands.

## Troubleshoot and restore the firmware

- **The serial monitor is blank after upload.** Check the sketch's required Type-C connector, detected port, USB CDC setting, and monitor baud rate.
- **The IMU is missing.** `QMI8658A` probes `0x6A` and `0x6B`. Verify the sensor is fitted, then check `SDA=GPIO6` and `SCL=GPIO7`.
- **The CAN peer receives nothing.** Check the selector, H/L wiring, termination at both ends, and both bitrates. Use the [CAN host guide](can.md) for production status queries.

When finished, [restore the chassis firmware](development.md#restore-firmware). Verify the version and read status before testing motion.
