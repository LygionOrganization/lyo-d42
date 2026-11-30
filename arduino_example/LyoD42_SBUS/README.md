# Lyo-D42 S.BUS teaching sketch

[简体中文](README.zh-CN.md)

This standalone sketch replaces the Lyo-D42 application. It requires a TTL Node (A) at ID30 and a matching S.BUS receiver. The teaching wiring uses ID1 for the left wheel and ID2 for the right wheel on UART1 TX4/RX5 at 1 Mbps. Production firmware uses different wheel IDs.

Use Arduino ESP32 3.3.0, **ESP32S3 Dev Module**, 8 MB flash, OPI PSRAM, and **USB CDC On Boot: Disabled**. Install the repository's `lib/lygion_devs` in Arduino's libraries directory. Upload through Type-C UART and open the serial monitor at 115200.

With both drive wheels raised, check CH2 forward/reverse and CH1 steering. Keep CH5 low to stop, then center the sticks before moving CH5 high to enable. CH7 controls PWM1 on the external TTL Node. The stock spotlight uses GPIO21 separately. Measure the endpoints and verify direction and failsafe flags for your transmitter. The example's original endpoint values are 282, 1002, and 1722.

The maximum raw speed is 500 (25,000 steps/s, about 0.327 m/s). The current, acceleration, and brake settings are raw registers 200, 15, and 50. A failed node read for 200 ms requests a stop and disables output. If the node keeps returning stale but plausible channel data, the sketch lacks a source timestamp to detect it. Configure the receiver to output low CH5 on signal loss. Verify the actual stop on a stand before floor testing.
