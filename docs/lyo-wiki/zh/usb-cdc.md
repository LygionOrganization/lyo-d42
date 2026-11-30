# 用 USB 读状态和试车

有一台电脑、一根支持数据传输的 USB 线和已供电的底盘就可以开始。可以先把[只读查询提示词](ai.md)交给 AI，也可以按下面四步自己操作。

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

下面以 Windows 的 COM5 为例，把它换成自己的端口。

```powershell
.\.venv\Scripts\python.exe examples/control.py usb COM5
```

Linux 示例为 `.venv/bin/python examples/control.py usb /dev/ttyACM0`。看到本次回复中的 `T: 808`、`ok: True`、`wheels`，说明查询已到达底盘。依次找左轮 ID42、右轮 ID41 的 `valid` 和 `mps`。启动运动前两轮都应有效，车轮静止，且没有其他程序在驾驶。端口能打开却读不到这些字段时，先排查连接。

## 4. 显式运行一秒

```powershell
.\.venv\Scripts\python.exe examples/control.py usb COM5 --drive
```

Linux 在同一条状态命令末尾加 `--drive`。此选项明确允许例程发运动目标，底盘会自动使能。例程调用的核心如下，可在你自己的程序中使用：

```python
from lyo_d42 import Client, SerialTransport

with Client(SerialTransport("COM5", 115200)) as robot:
    state = robot.status()
    if state.get("ready") and len(state["wheels"]) == 2 and all(w["valid"] for w in state["wheels"]):
        robot.drive_for(0.03, 0, 0.2, 1)
```

这段代码运行即允许动作。四个参数依次为线速度 **0.03 m/s**、角速度 **0 rad/s**、加速度 **0.2 m/s²** 和时长 **1 s**。SDK 在限时内更新速度目标，并在正常结束、异常或 Ctrl+C 时通过 `finally` 尝试发送 T800 强制停车；上下文退出会关闭端口。停稳后重新运行只读命令，核对两轮有效且轮速回到零附近。拔线后主机无法送达停车指令，底盘由有线运动看门狗停用，默认 3 秒；只读查询不会延长这个时限。

**没有端口**先换支持数据传输的线并核对原生口。**端口占用**先关闭串口监视器和其他控制程序；Linux 出现权限错误时检查串口设备所属用户组。**打开成功但查询超时**重新对比插拔列表，核对底盘供电和固件版本。需要直接发送换行 JSON 时，见[接口参考](api.md)。
