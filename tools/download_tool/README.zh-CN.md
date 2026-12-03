# Lyo-D42 1.0.0 Windows 固件下载工具

[English](README.md) | 简体中文

工具自带固件和运行环境。适用于 ESP32-S3、8 MB Flash 的 Lyo-D42。工具界面支持中文和英文。

1. 双击 `Lyo-D42-Download-Tool.exe`，看到工具窗口和“校验通过”提示。分发给其他工位时，只需复制这一个文件。
2. 断开底盘动力电源，用 USB 数据线连接主板上标有 UART 的 Type-C 口。关闭占用串口的终端。
3. 点击“刷新端口”，查看插线后出现的 COM 端口。
4. 选择实际设备 COM 端口，默认波特率 115200，连接稳定后可用 460800 / 921600。
5. 点击“开始烧录”，观察日志，等待成功。连接失败时按住 BOOT、按一下 RESET、再松开 BOOT，选择重新枚举的端口后重试。
6. 完成后按 RESET（若未自动启动）。默认热点 Robot，密码 12345678，网页 http://192.168.4.1；保留已有 mission 配置时使用其网络设置。

默认只更新四个镜像，不整片擦除。相同分区布局下保留 boot.mission 和用户任务。应用程序不读取或迁移旧 NVS 设置。选择“恢复出厂状态”会在二次确认后擦除全部 Flash 数据，包括配置和任务；请先导出需要保留的配置。

| 镜像 | 地址 |
| --- | --- |
| bin/bootloader.bin | 0x0 |
| bin/partitions.bin | 0x8000 |
| bin/boot_app0.bin | 0xE000 |
| bin/firmware.bin | 0x10000 |

不要将独立 firmware.bin 烧录到 0x0。启动保持停车，不恢复旧动作。完成后先查询状态、架空检查方向和停车，再接入动力测试。

工具启动时按内置清单校验四个固件镜像及烧录地址。Wiki 下载目录的 SHA256SUMS.txt 提供整个 EXE 的校验值。校验用于检查文件完整性，不是数字签名。可运行 Verify_Package.ps1，或执行下列只读检查，不连接串口：

```powershell
.\Lyo-D42-Download-Tool.exe --verify --report verify.json
```

软件包已进行离线校验与运行库自检；真实 USB 下载、断电恢复和底盘运行尚未在硬件验收。编译及打包过程中没有烧录任何设备。

源码见配套 Lyo-D42 源码包 tools/download_tool。重建时使用 requirements-build.txt 中的固定依赖版本。licenses 保留项目、esptool、Python 运行时及依赖的原始许可文件；其中 inventory.json 是构建环境清单，部分依赖仅用于构建。
