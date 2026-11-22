# Wi-Fi / realtime control validation — 2026-11-16

## Code and behavior

- Wireless settings queue into one low-priority worker after wired/peripheral initialization. No synchronous scan or connection wait in setup/command processing. STA budget 8 s, total scan decision budget 15 s. Candidate scores include RSSI, per-BSS cost and adjacent-channel overlap. AP follows a successful STA; no runtime rescan/reconnect. New settings apply after reboot; radio off is queued immediately.
- Boot configuration ignores the former channel field, including malformed values. Runtime settings remain in boot.mission; no new NVS settings or migration.
- Cached OLED network state updates only in idle windows. Identical frames are skipped; battery-only updates remain at most once per minute.
- Browser motion uses WS, up to 20 Hz changing targets / 10 Hz steady targets; independent 1 Hz telemetry. Input release is immediate. No success broadcasts for high-rate motion. HTTP debugging retained, with explicit network motion sessions shared by the updated Python/Rust SDKs.
- Session, sequence, 200 ms age and execution-time epoch checks prevent old network targets from being executed. The chassis task enforces the 500 ms wireless watchdog. Wired takeover clears wireless ownership. T800 and T801 disable clear pending commands and request hard stop. Velocity T802–T804 always uses the latest-target slot.
- CAN op 13 adds temporary radio shutdown without changing existing frame layouts. Wi-Fi off also disables ESP-NOW.

## Automated evidence

Passed: `python test/run_chassis_tests.py`, `--can`, `--screen`; `python test/run_robocore_tests.py`; `node test/chassis_ui_test.cjs`; Playwright `test/web_lyo_d42.cjs` and `test/chassis_language_test.cjs` with local preview fixture and mocked WS. Screenshots: `.pio/lyo_d42-desktop.png`, `.pio/lyo_d42-mobile.png`, `.pio/chassis-zh-desktop.png`.

Passed: Python SDK 11 unit/integration tests including HTTP claim, WS arm, sequence and CAN radio-off encoding. Rust SDK 5 unit tests + 3 transport tests, including HTTP/WS handshake and radio-off CAN layout; example target compiled. Python examples compile.

PlatformIO firmware build succeeds. The existing ArduinoJson deprecation warning and environment esp-idf-size `--ng` warning do not prevent ELF/BIN generation or PlatformIO size checking. Firmware artifacts remain under `.pio/build/esp32-s3-devkitc-1-n8r8/`. No flash/release/deployment performed.

Local bilingual wiki pages synchronized: wifi, index, usb-cdc, can, api, esp-now, json-reference. Release downloads were not repackaged.

## Required physical acceptance

Not tested on hardware: actual STA authentication/DHCP, AP and STA channel tracking, AP retention after router loss, scan driver failures, crowded environments, runtime Wi-Fi disable under active USB/CAN traffic, ESP-NOW peers/LR coexistence, OLED missing/I2C failures, 30 s startup limit, physical direction/latency, acceleration and braking distance. Host policy tests do not measure RF congestion, task scheduling latency or motor response. The 500 ms threshold is the software timeout; actual stopping includes task/bus/driver latency.

The pre-existing motor transaction turnaround and acceleration ramps remain. Removing HTTP serialization addresses an identified software bottleneck; no measured end-to-end latency claim is made.

Final firmware: RAM 71,372 / 327,680 bytes; flash 1,539,336 / 3,342,336 bytes. SHA256: `c9cedc6abf2171b1c41ad5401675c68dba0ae5d71c15b1f61f8ffc2950120d36`.


## Subsequent hardware boot failure

The preceding software-only validation missed an ESP-NOW initialization-order defect found on hardware. The original ELF prefix `51d43d6fe` crashes while restoring T414 peers before ESP-NOW init. See [root cause, fix and required hardware retest](LYO_D42_BOOT_PANIC_FIX.md). The corrected build passes host tests and compilation; successful hardware startup is still unverified.
