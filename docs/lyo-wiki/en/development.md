# Development and release workflow

Download the [source](host.md) and open the directory containing `platformio.ini` in PlatformIO. The pinned build target is `esp32-s3-devkitc-1-n8r8` with 8 MB flash and OPI PSRAM. Read `AGENTS.md` before changing chassis code.

```sh
python tools/embed_web.py
pio run
python test/run_chassis_tests.py
python test/run_chassis_tests.py --can
python test/run_chassis_tests.py --screen
python test/run_robocore_tests.py
```

The build produces `.pio/build/esp32-s3-devkitc-1-n8r8/firmware.bin`. Host C++ tests require Windows Visual Studio Build Tools. Web tests use Playwright and `tools/preview_web.py`. Run Python SDK tests with unittest discovery and Rust tests with `cargo test --all-targets --manifest-path sdk/rust/Cargo.toml`.

## Restore the production firmware {#restore-firmware}

1. Download the [Windows firmware tool (EXE)](assets/Lyo-D42-Download-Tool.exe) and double-click it. Wait for the verification message. You can copy this one file to another workstation.
2. If the current firmware is accessible, export your startup settings and back up your missions. Disconnect drive power and connect the USB data cable to the Type-C port marked UART. Close serial monitors, click Refresh ports, and select the new COM port.
3. Keep the default settings, click Start flashing, and wait for the success message before unplugging the cable. With the same partition layout, normal updates preserve `boot.mission` and user missions. Select factory reset only when you intend to erase all flash data.
4. Restart the chassis and check `/api/info` for the product and version. Read status, then test starting and stopping with the wheels raised. If the tool cannot connect, hold BOOT, tap RESET, release BOOT, and select the newly detected port.

### Verify the Windows downloader and firmware files {#verify-firmware}

The EXE includes the firmware and runtime libraries. It defaults to 115200 baud. If your connection is stable, you can choose 460800 or 921600. The following command checks local files and writes `verify.json` from the directory containing the EXE:

```powershell
.\Lyo-D42-Download-Tool.exe --verify --report verify.json
```

If you use the [ZIP bundle](assets/Lyo-D42-1.0.0-download-tool-windows.zip), you can also run its `Verify_Package.ps1`. SHA256 checks file integrity. For manual flashing, check the offset manifest in the firmware package. The released firmware uses these addresses:

| Image | Address |
| --- | --- |
| `bootloader.bin` | `0x0` |
| `partitions.bin` | `0x8000` |
| `boot_app0.bin` | `0xE000` |
| `firmware.bin` | `0x10000` |

|Location|Responsibility|
|---|---|
|src/LyoD42.cpp|Chassis state, ramp, hold/release, feedback, watchdog|
|include/ChassisMath.h|Geometry, speed cap and conversions|
|src/main.cpp|Command ingress and idle OLED task|
|src/Can.h|CAN mapping and response fragments|
|web/lyo_d42.js,web/index.html|Drive UI and language switch|
|sdk/python,sdk/rust|Host transports and typed control|

Preserve0.50m/s throughout UI, firmware and SDK. Queries must not renew motion. Do not write motor EEPROM or change phase in normal operation. Keep bus-before-state lock ordering. OLED is optional and must never block the control path. Raw debugging transfers control out of the chassis state machine.

After tests, python tools/package_release.py creates five ZIPs and a SHA256 manifest under .pio/releases/1.0.0. tools/sync_lyo_wiki.py --wiki <checkout> copies reviewed docs/downloads locally; it does not deploy. See docs/RELEASING.md and docs/RELEASE_VALIDATION.md. Hardware flashing, registry publication and remote release are separate steps.

Application firmware.bin belongs at0x10000, not0x0. Record saved settings before recovery. After flashing, query state then test low-speed motion with wheels raised. Host mocks cannot certify current, torque, thermal behavior, braking distance or hill holding.

## Release validation scope {#validation-scope}

With the production 3.71:1 gearbox, the firmware uses about 54,767.75 microsteps per meter and a speed register unit of 50 microsteps/s. Verify actual wheel speed on the chassis. Check load capacity, hill holding, thermal behavior, stopping distance, and floor odometry in your intended application. The host regression tests, firmware build, and archive checks cover software behavior and file integrity.


For the final release, run tools/package_download_tool.py before tools/package_release.py to prepare the portable Windows runtime and five archives. See docs/RELEASING.md for the isolated build environment. Application settings are stored in boot.mission.
