# 安装和使用 Python 库

运行下载包自带的脚本时，先看[例程总览](examples.md)里的运行目录。如果要复制 Wiki 代码新建 `.py` 文件，按本页选依赖和保存位置。

## 先确认导入的是哪个库 {#imports}

| 代码中的导入 | 来源 | 安装或布局 |
| --- | --- | --- |
| `import json`、`import time` | Python 标准库 | 随 Python 安装 |
| `import serial` | `pyserial` | 裸 USB/UART 查询用 `pip install pyserial`。SDK 的 `.[serial]` 也会安装它 |
| `import can` | `python-can` | SDK 的 `.[can]` 会安装它。SocketCAN 接口还需要 Linux 驱动并启用到 500 kbit/s |
| `from lyo_d42 import …` | Lyo-D42 Python SDK，安装名为 `lyo-d42` | 从[例程包](assets/lyo-d42-examples.zip)的 `sdk/python/` 或[独立 SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)安装 |
| `import websocket` | `websocket-client` | SDK 的 `.[websocket]` 会安装它。直接 JSON 的 WebSocket 例程使用标准库 |
| `from json_link import JsonLink`、`from direct_json.json_link import JsonLink`、`from _socketcan import …` | 例程包内的辅助文件 | 保留原目录结构，或按下方说明放置辅助文件 |

## 在自己的目录安装 SDK {#install-sdk}

1. 安装 Python 3.10 或更新版本。解压 SDK，找到含 `pyproject.toml` 的目录。独立 SDK 是解压后的 `Lyo-D42-python-sdk/`，例程包里则是 `Lyo-D42-examples/sdk/python/`。
2. 在任意位置建一个自己的目录，例如 `lyo-d42-demo`，并在其中打开终端。下列命令会在这个目录创建 `.venv`。将 SDK 的示例绝对路径换成你的实际路径，末尾保留所需的依赖组。

    Windows PowerShell（USB/UART）：

    ```powershell
    py -m venv .venv
    .\.venv\Scripts\python.exe -m pip install "C:\Downloads\Lyo-D42-examples\sdk\python[serial]"
    .\.venv\Scripts\python.exe -c "import lyo_d42, serial; print(lyo_d42.__file__)"
    ```

    Linux（SocketCAN）：

    ```sh
    python3 -m venv .venv
    .venv/bin/python -m pip install '/home/pi/Lyo-D42-examples/sdk/python[can]'
    .venv/bin/python -c 'import lyo_d42, can; print(lyo_d42.__file__)'
    ```

    最后一条命令应打印 SDK 在当前环境中的位置。Python SDK 的 HTTP 传输只需安装 SDK 本身，可去掉方括号。用 SDK 的 WebSocket 传输时改为 `[websocket]`，需要全部可选依赖时改为 `[all]`。

3. 把自己的 `.py` 文件存到 `lyo-d42-demo/`。在同一个终端用刚才的 `.venv` 运行。若文件保存在其他目录，把脚本和虚拟环境解释器的路径都写成绝对路径。

### 用 SDK 读底盘状态 {#sdk-usage}

把下面代码保存为 `lyo-d42-demo/read_usb.py`。将 `COM7` 换成实际 USB CDC 端口，Linux 常见为 `/dev/ttyACM0`。

```python
from lyo_d42 import Client, SerialTransport

with Client(SerialTransport("COM7")) as robot:
    state = robot.status()
    print(state)
```

在 `lyo-d42-demo/` 运行 `.\.venv\Scripts\python.exe read_usb.py`（Windows）或 `.venv/bin/python read_usb.py`（Linux）。应收到 `ready`、`enabled` 和 `wheels`。上下文退出后会关闭端口。

| SDK 接口 | 具体用法 |
| --- | --- |
| `SerialTransport(port)` | 原生 USB CDC。UART0 使用 `SerialTransport(port, 1_000_000, uart=True)`，会开启 UART 回复 |
| `HttpTransport(base_url)` | 填实际底盘地址，例如 `http://192.168.4.1` |
| `WebSocketTransport(url)` | 填实际 `ws://` 地址，包含 `/ws`。SDK 会在需要时建立运动会话 |
| `CanTransport(bus, node=1)` | 传入 `can.Bus(interface="socketcan", channel="can1")` 和底盘节点。按 [CAN 指南](can.md)先启用实际通道 |
| `robot.status()`、`robot.imu()` | 读取底盘状态或 IMU。CAN 使用 op8 和 op14 |
| `robot.light(brightness)` | 设置射灯亮度，范围 0 到 1，`0` 为关闭。见 [CAN 射灯例程](linux-spi-can-examples.md#spotlight) |
| `robot.request({...})` | 在 JSON 传输上发送命令字典并等待匹配回复，如 `robot.request({"T": 740})`。CAN 仅支持已映射的命令 |
| `robot.drive_for(v, w, accel_mps2, seconds)`、`robot.stop()` | 显式试车时调用。单位依次是 m/s、rad/s、m/s² 和秒。`drive_for` 退出时尝试硬停，仍需观察车轮是否停稳 |

## 直接用 pyserial 读取 USB JSON {#pyserial}

可以在自己的目录里新建 `read_usb_json.py`。先创建 `.venv`，再用其 Python 执行 `-m pip install pyserial`。`serial.Serial(port, baudrate, timeout=...)` 打开端口，`write()` 发送以换行结尾的字节，`read()` 接收字节。用 `json` 解码并按 `rid` 匹配回复。完整代码、保存位置和执行命令见 [USB JSON 查询](usb-cdc.md#raw-usb-query)。

## 使用包内辅助文件 {#local-helpers}

按 [JSON 例程安装 USB 依赖](json-examples.md#setup)，保持终端在解压后的例程包根目录。如果要写 `from json_link import JsonLink`，把下面的代码保存为 `examples/python/direct_json/read_with_json_link.py`，与 `json_link.py` 放在同一目录。修改端口后运行。

```python
from json_link import JsonLink

with JsonLink("usb", "COM7") as link:
    print(link.request({"T": 808, "reliable": True}))
```

```sh
.venv/bin/python examples/python/direct_json/read_with_json_link.py
```

Windows 使用 `.\.venv\Scripts\python.exe`。`JsonLink.request()` 添加 `rid` 并等待对应结果。`JsonLink.send()` 可发无需等待回复的指令。WebSocket 可将构造参数改为 `JsonLink("ws", "ws://192.168.4.1/ws")`，地址按实际连接填写。

如果代码写的是 `from direct_json.json_link import JsonLink`，把新文件放在 `examples/python/`，保留其下的 `direct_json/` 目录。CAN 例程应保留 `examples/python/linux_spi_can/`，其中 `_socketcan.py` 和编号脚本放在一起。另建 CAN 应用时可直接使用已安装的 SDK 和 [CAN 状态示例](can.md#python-can-status)。

## 遇到导入错误时 {#import-errors}

- **找不到 `lyo_d42`、`serial`、`can` 或 `websocket`。** 用同一个解释器执行安装和运行。用该解释器的 `-m pip show lyo-d42 pyserial python-can websocket-client` 查看已安装的包。仅安装所用传输的依赖时，其他包显示未安装属正常现象。
- **找不到 `json_link`、`direct_json` 或 `_socketcan`。** 检查脚本是否位于上面对应的目录，以及辅助文件是否随压缩包解压。
- **导入后报 `partially initialized module` 或找不到库里的类。** 检查自己的文件或目录是否命名为 `serial.py`、`can.py`、`json.py`、`websocket.py` 或 `lyo_d42`。换成独立的名字，例如 `read_usb.py`。
