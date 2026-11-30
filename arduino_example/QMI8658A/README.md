# Standalone QMI8658A example (QMI-FINAL-1)

[简体中文](README.zh-CN.md)

1. Open `QMI8658A.ino` in Arduino IDE and install **esp32 by Espressif Systems 3.3.0**. Select **ESP32S3 Dev Module**.
2. Set **USB CDC On Boot** to **Disabled** and upload through Type-C UART. Open the serial monitor at **115200**. Uploading replaces the current application. The sketch uses the ESP32 core's Arduino and Wire libraries.
3. Check for `QMI-FINAL-1` and `IMU ready`. Acceleration magnitude should be near 1 g at rest. When you turn the board, check that angular velocity changes.

The sketch uses 400 kHz I²C, a repeated START, and a 14-byte burst read. The sensor output rate is 112.1 Hz, with ±8 g and ±512 °/s ranges. SDA is GPIO6 and SCL is GPIO7. It probes addresses `0x6A` and `0x6B`.

It polls for a fresh sample about every 2 ms and prints every 200 ms. Reads interrupted by a sensor update are discarded, and a read failure leaves the last sample intact. A gap of 100 ms triggers a message.

Use the result only when `readImu(sample)` returns true. The fields use g, °/s, and °C. `count` is the 24-bit sample counter and `receivedUs` is the microcontroller's receipt time. After the first sample, divide `(newCount - oldCount) & 0xFFFFFF` by 112.1 to estimate the interval in seconds.

Set `PRINT_IMU=false` to suppress periodic prints. I²C is synchronous with a 20 ms timeout. Measure timing on hardware before using it in a control loop and handle missing samples explicitly. A balancing controller also needs gyro bias calibration and sensor fusion.
