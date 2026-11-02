# Lyo-D42 1.0.0 Windows Firmware Download Tool

English | [简体中文](README.zh-CN.md)

Portable Windows tool for the Lyo-D42 ESP32-S3 board with 8 MB flash. No Python or PlatformIO installation is required. This is not generic RoboCore firmware. The interface supports Chinese and English.

1. Fully extract the ZIP; keep the executable, _internal and bin folders together.
2. Disconnect motor power and connect a USB data cable. Close serial monitors.
3. Open Start_Download_Tool.bat or Lyo-D42-Download-Tool.exe. Package verification is automatic; connection and flashing are never automatic.
4. Select the actual device port. Start with 115200 baud; 460800 and 921600 are optional.
5. Click Start flashing and wait for success. If connection fails, hold BOOT, press RESET, release BOOT, select the newly enumerated port and retry.
6. Press RESET if the board does not restart. Default AP: Robot / 12345678, http://192.168.4.1. Saved mission settings take precedence.

The default writes only the four images below, preserving boot.mission and user missions when the partition layout matches. Application settings never read or migrate old NVS. Factory reset explicitly confirms erasing ALL flash, including settings and missions; export needed settings first.

| Image | Offset |
| --- | --- |
| bin/bootloader.bin | 0x0 |
| bin/partitions.bin | 0x8000 |
| bin/boot_app0.bin | 0xE000 |
| bin/firmware.bin | 0x10000 |

Never flash application-only firmware.bin at 0x0. Startup stays stopped. Read state and verify direction and stopping with the wheels raised before operation.

manifest.json and SHA256SUMS.txt bind images, executable, runtime files, source hashes and offsets. Checksums provide integrity, not publisher authentication. Run Verify_Package.ps1 or the read-only command below; it never opens a serial port:

```powershell
.\Lyo-D42-Download-Tool.exe --verify --report verify.json
```

Offline package checks and runtime self-tests are performed. Physical USB flashing, power-cut recovery and chassis operation remain unverified on hardware. Building and packaging never flashes a device.

The matching source archive includes tools/download_tool and pinned requirements-build.txt. licenses retains actual project, esptool, Python and dependency notices. Its inventory.json lists the build environment; some listed packages are build-only dependencies.
