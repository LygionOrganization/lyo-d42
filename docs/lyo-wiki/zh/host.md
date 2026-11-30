# 用上位机开发与下载

先选一条线：电脑接底盘原生 USB 口最省配件；已有 Linux CAN 总线，或打算让树莓派随车运行，就接 CAN。两种连接都可从状态查询开始，再用同一段 Python 程序让底盘短时低速运动。**想让 AI 帮忙？** [打开哪个目录、把哪句话发给 AI](ai.md)。

| 你想做什么 | 从这里开始 |
| --- | --- |
| 给电脑接一根线、试第一条状态查询 | [用 USB 读状态和试车](usb-cdc.md) |
| 已有 SocketCAN，判断 CAN 上是否真的有底盘 | [用通用 CAN 接口控制底盘](can.md) |
| 把树莓派装到车上，用一条线束取电和通信 | [树莓派 + 微雪 2-CH CAN HAT+](pi-can.md) |
| 写自己的上位机网页 | [让 AI 生成本地 Web GUI](ai.md#local-gui) |
| 自行组包、使用其他语言 | [JSON 接口](api.md) · [CAN 字节表](can.md#can-frame-reference) |

## 下载哪个包？

- **第一次用 Python**，取[独立 Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)。解压后打开含 `pyproject.toml` 的 `Lyo-D42-python-sdk` 文件夹。这里能找到 `AGENTS.md`、`README.md`、`examples/control.py` 和 `tests/`。后续 USB、CAN 教程的命令都从这个目录运行。
- **想读固件或使用更多例程**，取[完整源码](assets/Lyo-D42-1.0.0-source.zip)。打开含 `platformio.ini` 的 `Lyo-D42` 目录；跟随 Python 教程时，先进入 `sdk/python` 即可使用相同命令。直接发送 JSON 的例子在 `examples/python/direct_json/`。
- **使用 Rust**，取[独立 Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip)，从含 `Cargo.toml` 的目录运行 `cargo test --locked`。自带例程默认读状态，如 `cargo run --example control -- usb COM5`；将 COM5 换成自己的端口。
- **维护固件**，见[固件开发](development.md)。另有[固件镜像](assets/Lyo-D42-1.0.0-firmware.zip)、[Windows 下载工具](assets/Lyo-D42-1.0.0-download-tool-windows.zip)与[文件校验值](assets/SHA256SUMS.txt)。已安装对应固件的设备可直接做通信测试。

使用与固件匹配的 **1.0.0 SDK**。同一时刻用一个程序控制底盘；打开 USB 或 CAN 教程前，先松开网页摇杆并退出驾驶控制。
