# 用上位机开发与下载

有 USB 数据线时，先接底盘的 Type-C USB 口。已有 Linux CAN 接口时，从 CAN 状态查询开始。收到回复后，再按任务运行[上位机例程](examples.md)。[AI 开发提示词](ai.md)也以只读查询为起点。

| 你想做什么 | 从这里开始 |
| --- | --- |
| 给电脑接一根线、试第一条状态查询 | [用 USB 读状态和试车](usb-cdc.md) |
| 已有 SocketCAN，判断 CAN 上是否真的有底盘 | [用通用 CAN 接口控制底盘](can.md) |
| 把树莓派装到车上，用一条线束取电和通信 | [树莓派 + 微雪 2-CH CAN HAT+](pi-can.md) |
| 写自己的上位机网页 | [让 AI 生成本地 Web GUI](ai.md#local-gui) |
| 新建 Python 脚本或排查导入失败 | [安装和使用 Python 库](python-libraries.md) |
| 自行组包、使用其他语言 | [JSON 接口](api.md) · [CAN 字节表](can.md#can-frame-reference) |

## 下载哪个包？

- **想直接运行例程**，下载[例程与 SDK](assets/lyo-d42-examples.zip)。按[例程指南](examples.md)选择脚本。包内有 USB CDC、WebSocket、Linux SocketCAN、外设 JSON、ESP-NOW 和 Arduino 示例。
- **只用 Python SDK**，下载[独立 Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)。在含 `pyproject.toml` 的解压目录安装 `.[serial]` 或 `.[can]`，该目录下的 `examples/control.py` 是 SDK 自带例程。[USB 教程](usb-cdc.md)从此目录运行。Linux SPI CAN 单元脚本、运动和反馈示例见上方例程包。
- **阅读或构建发布版固件**，下载[完整源码](assets/Lyo-D42-1.0.0-source.zip)，打开含 `platformio.ini` 的目录。需要 `linux_spi_can` 脚本时，请下载上方的例程包，或使用当前源码检出目录。完整源码中的独立 Python SDK 位于 `sdk/python/`。
- **使用 Rust**，取[独立 Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip)，从含 `Cargo.toml` 的目录运行 `cargo test --locked`。自带例程默认读状态，如 `cargo run --example control -- usb COM5`；将 COM5 换成自己的端口。
- **维护固件**，见[固件开发](development.md)。另有[固件镜像](assets/Lyo-D42-1.0.0-firmware.zip)、[Windows 下载工具](assets/Lyo-D42-1.0.0-download-tool-windows.zip)与[文件校验值](assets/SHA256SUMS.txt)。已安装对应固件的设备可直接做通信测试。

1.0.0 独立 SDK 包内 README 的 `sdk/python/` 和 `sdk/rust/` 路径以完整源码为起点。解压独立 SDK 后，直接从 `pyproject.toml` 或 `Cargo.toml` 所在目录按上面的命令运行。

使用与固件匹配的 **1.0.0 SDK**。同一时刻用一个程序控制底盘；打开 USB 或 CAN 教程前，先松开网页摇杆并退出驾驶控制。
