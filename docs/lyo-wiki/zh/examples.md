# 运行 Lyo-D42 上位机例程

[下载例程与 SDK](assets/lyo-d42-examples.zip)。解压后打开含 `examples/`、`sdk/` 和 `arduino_example/` 的目录。固件和发布版源码见[开发与下载](host.md)。

先通过 [USB](usb-cdc.md)、[CAN](can.md) 或 [局域网](wifi.md) 确认底盘能返回状态。测试运动时，支稳底盘并架空驱动轮。同一时间只保留一个驾驶程序。

| 想做什么 | 运行指南 |
| --- | --- |
| 用 USB 或局域网写自己的 JSON 指令 | [USB CDC 和 WebSocket 例程](json-examples.md) |
| 看实时摄像头画面，用浏览器遥控底盘 | [teleop_example（USB CDC 或 CAN）](teleop-example.md) |
| 在树莓派或 Linux 上通过 CAN 读反馈、调灯、试车或临时关闭无线 | [Linux SPI CAN 例程](linux-spi-can-examples.md) |
| 从 Python 或 Rust 调用底盘接口 | [SDK 安装和运行](#sdk-examples) |
| 新建自己的 `.py` 文件或排查导入失败 | [安装和使用 Python 库](python-libraries.md) |
| 操作外接舵机或发送 ESP-NOW 消息 | [外设 JSON](json-examples.md#peripherals) · [ESP-NOW 实例](esp-now.md#chat-example) |
| 在控制板上单独测试 CAN、S.BUS 或 IMU | [Arduino 独立例程](arduino-examples.md) |

## 用 Linux SocketCAN 读反馈和试车 {#linux-socketcan}

在[完整操作页](linux-spi-can-examples.md)逐步执行，可读取状态、试车、连续读取 IMU 或基础反馈、单独硬停。需要开机关闭底盘无线时，直接复制页面上的 [systemd 服务](linux-spi-can-examples.md#systemd)。

## 运行 Python SDK {#sdk-examples}

1. 安装 Python 3.10 或更新版本。使用例程包时打开 `sdk/python/`，使用[独立 Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)时打开解压后的 SDK 目录。确认能同时看到 `pyproject.toml` 和 `examples/control.py`。
2. 从该目录安装所需依赖。只用 USB 或 UART 选 `.[serial]`，只用 CAN 选 `.[can]`，只用 WebSocket 选 `.[websocket]`。以下命令安装全部可选依赖。

    ```sh
    python -m pip install '.[all]'
    ```

3. 根据实际连接，从同一目录运行一条只读命令。Windows 将 `COM7`、`COM8` 换成实际端口。Linux 原生 USB 端口通常是 `/dev/ttyACM0`。如果使用虚拟环境，请用环境中的 Python 安装和运行。

    | 连接 | 命令 |
    | --- | --- |
    | USB CDC | `python examples/control.py usb COM7` |
    | UART0 | `python examples/control.py uart COM8` |
    | HTTP | `python examples/control.py http http://192.168.4.1` |
    | WebSocket | `python examples/control.py ws ws://192.168.4.1/ws` |
    | Linux SocketCAN | `python examples/control.py can can1 --interface socketcan --node 1` |
    | Windows PCAN | `python examples/control.py can PCAN_USBBUS1 --interface pcan --node 1` |

    IP 地址、CAN 通道、节点号及 PCAN 通道均应使用实际值。CAN 接口先按 [CAN 教程](can.md)启用。看到 `ready`、`enabled` 和两轮反馈即说明收到了底盘状态。

## 运行 Rust SDK {#rust-sdk}

安装 Rust 工具链和系统链接器。使用例程包时进入 `sdk/rust/`，使用[独立 Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip)时进入解压后的 SDK 目录。确认该目录含 `Cargo.toml` 和 `examples/control.rs`。选择一条实际连接，从这个目录运行。

| 连接 | 命令 |
| --- | --- |
| USB CDC | `cargo run --locked --example control -- usb COM7` |
| UART0 | `cargo run --locked --example control -- uart COM8` |
| HTTP | `cargo run --locked --example control -- http http://192.168.4.1` |
| WebSocket | `cargo run --locked --example control -- ws ws://192.168.4.1/ws` |
| Linux SocketCAN | `cargo run --locked --example control -- can can1` |
| LAWICEL/SLCAN | `cargo run --locked --example control -- slcan COM9` |

Rust CAN 例程使用默认节点 `1`。SLCAN 需要 LAWICEL 兼容适配器。两种 SDK 默认只读状态。架空驱动轮并确认两轮反馈有效后，才在所选命令末尾加 `--drive`，以 0.03 m/s 运行一秒并请求硬停。观察两轮实际停稳后，再读一次状态。

## 把状态查询放进自己的程序 {#sdk-api}

按[独立目录安装 SDK](python-libraries.md#install-sdk)在 `lyo-d42-demo/` 创建 `.venv` 并安装 `[serial]`。把下面代码保存为该目录下的 `read_usb.py`，将 `COM7` 换成实际 USB CDC 端口。

```python
from lyo_d42 import Client, SerialTransport

with Client(SerialTransport("COM7")) as robot:
    print(robot.status())
```

在 `lyo-d42-demo/` 运行 `.\.venv\Scripts\python.exe read_usb.py`（Windows）或 `.venv/bin/python read_usb.py`（Linux）。

速度和加速度分别使用 m/s 和 m/s²。运动只由当前有效的输入驱动，状态查询不会续期看门狗。程序异常或失去输入时应尝试停车。定距和定角也需要在任务有效期间更新心跳。完整接口见 [JSON 指令](api.md)、[CAN 帧](can-reference.md)和 [WebSocket 会话](wifi.md)。
