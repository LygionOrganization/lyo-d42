# 用 USB 读状态和控制底盘

准备电脑、USB 数据线和配套电池。先用底盘的 Type-C USB 口读取状态，再决定是否运行低速动作。要直接发送 JSON，见 [USB CDC 和 WebSocket 例程](json-examples.md)。

## 1. 找到通信端口

架空驱动轮，接好底盘电池。先看电脑的端口列表，再将数据线插入底盘的**原生 Type-C USB**。Windows 打开设备管理器的“端口（COM 和 LPT）”，记下新出现的 COM 编号；Linux 用 `ls /dev/ttyACM*` 对比插拔前后结果。原生口承载 USB CDC；另一个 Type-C UART 是下载/UART0 口，协议和反馈设置不同。USB 线不能代替电机电源。

## 2. 安装 Python SDK

安装 Python 3.10 或更高版本，解压[独立 Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)。在含 `pyproject.toml` 的目录打开终端。使用完整源码包时，先进入 `sdk/python`。

**Windows PowerShell**

```powershell
py -m venv .venv
.\.venv\Scripts\python.exe -m pip install ".[serial]"
.\.venv\Scripts\python.exe -m serial.tools.list_ports -v
```

**Linux**

```sh
python3 -m venv .venv
.venv/bin/python -m pip install ".[serial]"
.venv/bin/python -m serial.tools.list_ports -v
```

## 3. 先读状态

留在上一步安装 SDK 的目录，确认这里能同时看到 `pyproject.toml` 和 `examples/control.py`。下面以 Windows 的 COM5 为例，把它换成自己的端口。

```powershell
.\.venv\Scripts\python.exe examples/control.py usb COM5
```

Linux 示例为 `.venv/bin/python examples/control.py usb /dev/ttyACM0`。看到本次回复中的 `T: 808`、`ok: True`、`wheels`，说明查询已到达底盘。依次找左轮 ID42、右轮 ID41 的 `valid` 和 `mps`。启动运动前两轮都应有效，车轮静止，且没有其他程序在驾驶。端口能打开却读不到这些字段时，先排查连接。

## 4. 显式运行一秒

```powershell
.\.venv\Scripts\python.exe examples/control.py usb COM5 --drive
```

Linux 在同一条状态命令末尾加 `--drive`。此选项明确允许例程发运动目标，底盘会自动使能。程序使用 `drive_for(0.03, 0, 0.2, 1)`，四个参数依次为线速度 **0.03 m/s**、角速度 **0 rad/s**、加速度 **0.2 m/s²** 和时长 **1 s**。SDK 在限时内更新速度目标，并在退出运动段时尝试发送 T800。停稳后重新运行只读命令，核对两轮有效且轮速回到零附近。拔线后由底盘有线运动看门狗停用，默认 3 秒。只读查询不会延长这个时限。自行编写程序先看 [SDK 安装和状态查询](python-libraries.md#sdk-usage)。

**没有端口**先换支持数据传输的线并核对原生口。**端口占用**先关闭串口监视器和其他控制程序。Linux 出现权限错误时检查串口设备所属用户组。**打开成功但查询超时**重新对比插拔列表，核对底盘供电及实际连接的接口。

## 直接用 pyserial 读 USB JSON {#raw-usb-query}

创建自己的目录 `lyo-d42-demo/`，在里面打开终端。Windows 运行 `py -m venv .venv` 和 `.\.venv\Scripts\python.exe -m pip install pyserial`。Linux 运行 `python3 -m venv .venv` 和 `.venv/bin/python -m pip install pyserial`。已经安装 SDK 的 `[serial]` 依赖时，可复用同一虚拟环境。

将下面代码保存为 `lyo-d42-demo/read_usb_json.py`，把 `COM7` 改成实际的 USB CDC 端口。`time` 和 `json` 可直接导入。

```python
import json
import time
import serial

with serial.Serial("COM7", 115200, timeout=0.1, write_timeout=0.5) as port:
    port.write(b'{"T":808,"rid":42,"reliable":true}\n')
    deadline = time.monotonic() + 2
    buffer = bytearray()
    while time.monotonic() < deadline:
        buffer.extend(port.read(1))
        if len(buffer) > 8192:
            raise RuntimeError("Reply too large")
        if buffer.endswith(b"\n"):
            try:
                reply = json.loads(buffer)
            except (ValueError, UnicodeError):
                reply = None
            buffer.clear()
            if isinstance(reply, dict) and reply.get("rid") == 42:
                print(reply)
                break
    else:
        raise TimeoutError("No matching reply")
```

在 `lyo-d42-demo/` 运行 `.\.venv\Scripts\python.exe read_usb_json.py`（Windows）或 `.venv/bin/python read_usb_json.py`（Linux）。应看到 `rid` 为 `42` 的回复。串口可能混有日志和其他回复，代码会跳过这些数据。发送其他命令时见 [JSON 接口](api.md)。
