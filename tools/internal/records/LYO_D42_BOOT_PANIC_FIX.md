# Boot panic fix — 2026-11-16

## Evidence

The supplied boot panic reports ELF SHA256 prefix `51d43d6fe`. The preserved local ELF has SHA256 `51d43d6fe179b0333f234bd8f4b7d5c3afcf991dd0abe7e8d2be27b5a7341dfb`, so this is the exact crashing build.

The ELF symbol table places `esp_now_is_peer_exist` at `0x4209ddc0`; panic PC `0x4209ddd4` is inside that function. Caller `0x42022aed` resolves to the T414 branch of `Wireless::command`, followed by `restoreBootSettings`, `setup`, `loopTask`, and `vPortTaskWrapper`. Some optimized DWARF frames misleadingly name ArduinoJson; the actual function address is confirmed with the ELF symbol table. EXCVADDR `0x4c` is consistent with access through an uninitialized internal driver pointer.

The previous async startup change deferred ESP-NOW init but still queried native peer existence during boot T414 restoration. The crash occurs before the wireless worker starts; it is not evidence of a dual-core scheduling failure. No baud-rate change can repair this pointer access.

## Changes

- Centralize native peer queries behind both radio-ready and successful ESP-NOW-init checks. T414/T422 and failed-save rollback do not touch uninitialized radio state. Boot peers remain cached until registration is possible.
- Skip radio peer registration when ESP-NOW init fails; reject sends when unavailable. A failed deferred peer registration disables remote JSON control.
- Serialize radio shutdown and ESP-NOW lifetime with the peer-operation mutex. Deinitialize ESP-NOW before Wi-Fi off; publish the receive queue atomically and discard queued receive work when radio is unavailable.
- Check WiFi.mode success before publishing radio readiness. Start HTTP via a worker callback only after successful network-stack initialization, not unconditionally from setup. This fixes a second ordering hazard, not a second observed panic.
- Keep USB/CAN startup independent, preserve boot.mission and peer settings, and retain the existing cores/tasks.

## Validation

Passed: production chassis host tests (including the shared native-query guard for radio-off, uninitialized, failed-init and ready states), CAN host tests, OLED host tests, and PlatformIO build. RAM 71,380 bytes; flash 1,540,624 bytes. These tests do not execute the ESP-IDF binary on hardware.

Required hardware acceptance: cold boot with the original saved T414 entries; boot with Wi-Fi disabled; boot without a router; USB/CAN control during wireless startup; temporary radio shutdown, T420 query, and saved-peer deletion while off; repeated power cycles. Keep the original configuration for the first test. No device was flashed by this task.

Old diagnostic ELF/BIN retained under `.pio/diagnostics/boot-panic-51d43d6fe/`. Fixed artifacts are under `.pio/build/esp32-s3-devkitc-1-n8r8/`.

Fixed ELF SHA256: `7cbe128dad95a0718c23f5941ee0264da828372af8053dde7532989ddcee6284`.
