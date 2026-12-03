# Lyo-D42 1.0.0 Windows Firmware Download Tool

English | [简体中文](README.zh-CN.md)

Portable Windows tool for the Lyo-D42 ESP32-S3 board with 8 MB flash. No Python or PlatformIO installation is required. The interface supports Chinese and English.

1. Double-click `Lyo-D42-Download-Tool.exe`. Wait for the window to show “校验通过” (package verified). To set up another workstation, copy just this file.
2. Disconnect motor power and connect a USB data cable to the Type-C port marked UART. Close serial monitors.
3. Click Refresh ports to see the COM port that appeared after connecting the cable.
4. Select the actual device port. Start with 115200 baud; 460800 and 921600 are optional.
5. Click Start flashing and wait for success. If connection fails, hold BOOT, press RESET, release BOOT, select the newly enumerated port and retry.
6. Press RESET if the board does not restart. Default AP: Robot / 12345678, http://192.168.4.1. Saved mission settings take precedence.

The default writes only the four images below, preserving boot.mission and user missions when the partition layout matches. Factory reset explicitly confirms erasing ALL flash, including settings and missions; export needed settings first.

| Image | Offset |
| --- | --- |
| bin/bootloader.bin | 0x0 |
| bin/partitions.bin | 0x8000 |
| bin/boot_app0.bin | 0xE000 |
| bin/firmware.bin | 0x10000 |

Never flash application-only firmware.bin at 0x0. Startup stays stopped. Read state and verify direction and stopping with the wheels raised before operation.

At startup the tool checks the four embedded firmware images and offsets against its manifest. SHA256SUMS.txt in the Wiki download directory lists the checksum for the entire EXE. Checksums provide integrity, not publisher authentication. Run Verify_Package.ps1 or the read-only command below; it never opens a serial port:

```powershell
.\Lyo-D42-Download-Tool.exe --verify --report verify.json
```

Offline package checks and runtime self-tests are performed. Physical USB flashing, power-cut recovery and chassis operation remain unverified on hardware. Building and packaging never flashes a device.

The matching source archive includes tools/download_tool and pinned requirements-build.txt. licenses retains actual project, esptool, Python and dependency notices. Its inventory.json lists the build environment; some listed packages are build-only dependencies.
