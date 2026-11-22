# 上位机开发：直接 JSON 通信


适用于Lyo-D42固件 **1.0.0**。先查询状态，再明确启用低速例程。最高速度0.50m/s；所有新运动例程同时发送m/s²加速度。默认心跳3秒，同一时刻只使用一个控制源。

## 从 JSON 开始：无需 SDK

电脑或 SBC 通过 USB CDC 发送一行 JSON 即可控制底盘；每条指令以换行结束。`T` 选择功能，`rid` 用于对应回复。USB 只需 `pyserial`，`json` 是 Python 自带模块，无需 `pip install json`。

```sh
python -m venv .venv
# Windows:
.venv/Scripts/python.exe -m pip install pyserial
# Linux / SBC:
# .venv/bin/python -m pip install pyserial
```

保存下面代码，修改 `PORT` 后在该 venv 中运行：先读取状态，不产生运动。

```python
import json
import time
import serial

PORT = "COM7"  # Linux: /dev/ttyACM0
with serial.Serial(PORT, 115200, timeout=0.1, write_timeout=1) as port:
    request = {"T": 808, "rid": 1}
    port.write((json.dumps(request) + "\n").encode("utf-8"))
    deadline = time.monotonic() + 2
    buffer = bytearray()
    while time.monotonic() < deadline:
        buffer.extend(port.read(port.in_waiting or 1))
        while b"\n" in buffer:
            line, _, buffer = buffer.partition(b"\n")
            try:
                reply = json.loads(line)
            except (ValueError, UnicodeDecodeError):
                continue
            if isinstance(reply, dict) and reply.get("rid") == 1:
                print(reply)
                raise SystemExit
        if len(buffer) > 16384:
            raise RuntimeError("Reply too large")
    raise TimeoutError("No matching reply")
```

把请求改为 `{"T":807,"brightness":0.2,"rid":1,"reliable":false}` 即可调灯（Python 字典中用 `False`）。运动使用 T804 速度、T805 定距、T806 定角；T800 立即停车且无 JSON 执行回复。速度及心跳必须由仍然有效的控制任务持续更新，查询和灯光不续期运动心跳。

源码 `examples/python/usb_cdc/` 与 `ws/` 各有呼吸灯、速度、定距定角、反馈四个直接 JSON 例程，均无需 SDK。修改顶部 `ADDRESS` 即可，运动默认只查询，设置 `RUN_MOTION = True` 后才以 0.03 m/s 演示 ±5 cm / ±15° 等短动作。保留整个 `examples/python/` 目录；也可单独复制自带 `json_link.py` 的 `direct_json/` 文件夹。

连续控速可从 `examples/python/direct_json/02_velocity.py` 开始。它用 `link.send` 发送目标，动作之间直接切换，退出时发送 T800。 每条有效的 T804 速度目标都会刷新运动心跳。例程每 100 ms 发送一次。USB 默认超时为 3 秒，可在完整 T808 回复的 `timeout_ms` 中查看当前设置。WS 另有 500 ms 失联停车保护。状态查询和灯光不会续期。 队列版 `06_velocity_queue.py` 将输入和串口或 WS 发送分开，队列最多保留一条待发目标，输入中断或过期 250 ms 即停车。

WS 使用 `ws://192.168.4.1/ws`；例程辅助文件处理连接、收包和运动会话字段，业务代码仍直接写 JSON，不需要额外安装 WS 包。不要把裸 T804 JSON 当作完整 WS 运动会话；使用这些例程可完成会话握手。`04_feedback.py` 读取轮速和 IMU，并在上位机估算里程，不是融合定位。

外设 CAN 也可通过 JSON 操作：`{"T":501,"id":291,"ext":false,"data":[1,2,3]}` 发送 CAN 2.0A 标准帧，详见 [CAN 总线](can.md)。直接 CAN 适配器使用二进制帧，不发送 JSON 文本。

## 通过 USB 操作外接总线设备

上位机通过 USB CDC 将 JSON 发给主控，主控按外设协议访问总线，再通过 USB 返回结果。外接 STS/SMS 舵机可用 `{"T":15,"id":3}` 读取位置反馈，或用 `{"T":13,"old_id":3,"new_id":4,"reliable":true}` 修改 ID。改号前确认旧 ID 唯一、新 ID 空闲。成功后用 ID4 查询或发送 T11 位置指令。外设写入请避开底盘 ID41、ID42 和广播地址。

源码包 `examples/json/README.zh-CN.md` 提供每条指令和对应回复的说明，可直接在网页 JSON 控制台试用，也可在 USB 例程 `examples/python/json_command.py` 中修改端口和指令。按设备型号选择指令，见[完整指令表](json-reference.md)。

## 可选：Python / Rust SDK

需要封装的控制方法或 CAN 适配器支持时，再使用下列 SDK；直接 JSON 例程不依赖它们。

## 下载

- [完整项目源码（含两个SDK及例程）](assets/Lyo-D42-1.0.0-source.zip)
- [Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)
- [Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip)
- [Windows 下载工具（免 Python）](assets/Lyo-D42-1.0.0-download-tool-windows.zip)
- [固件包](assets/Lyo-D42-1.0.0-firmware.zip)
- [校验与构建清单](assets/manifest.json) · [SHA256SUMS](assets/SHA256SUMS.txt)

这些是本次构建的最终软件版文件，不代表已完成实机验收；具体检查见源码内docs/RELEASE_VALIDATION.md。固件包按清单地址烧录，不能将firmware.bin写到0x0。

## 按通信方式开始

| 方式 | Python | Rust | 教程 |
|---|---|---|---|
|USB CDC|SerialTransport|SerialTransport|[USB CDC教程](usb-cdc.md)|
|UART0|SerialTransport(uart=True)，1Mbps|SerialTransport(...,true)|[UART说明](usb-cdc.md)|
|HTTP|HttpTransport|HttpTransport|下文|
|WebSocket|WebSocketTransport|WebSocketTransport（ws://）|下文|
|CAN|python-can：SocketCAN/PCAN/Vector/SLCAN等|Linux SocketCAN、跨平台SLCAN、CanBus扩展|[CAN教程](can.md)|

完整 JSON 示例与结果读取见 [JSON 接口](api.md)；CAN 字节表和 ACK 见 [CAN 总线通信](can.md)。CAN不支持任意通用JSON命令，反馈也不包含完整JSON字段。

## Python最小程序

完整源码解压到Lyo-D42目录，在该目录执行：

```powershell
python -m pip install "./sdk/python[all]"
python sdk/python/examples/control.py usb COM7
python sdk/python/examples/control.py http http://192.168.4.1
python sdk/python/examples/control.py ws ws://192.168.4.1/ws
```

SDK独立包解压后在包含pyproject.toml的目录执行`python -m pip install ".[all]"`，例程路径为`examples/control.py`。

```python
from lyo_d42 import Client, HttpTransport
with Client(HttpTransport('http://192.168.4.1')) as robot:
    print(robot.status())
    # Uncomment only when motion is intended:
    # robot.drive_for(0.03, 0, 0.2, 1)
```

`drive_for`有时限并在finally请求强制停车。它不是柔性停车示例。自主控制应用应把导航输入的新鲜度与输出命令绑定；SDK没有独立永续心跳。

## Rust最小程序

安装Rust和平台C++工具链后：

```powershell
cargo test --manifest-path sdk/rust/Cargo.toml
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- usb COM7
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- http http://192.168.4.1
```

项目依赖可写 `lyo-d42 = { path = "../Lyo-D42/sdk/rust" }`，独立包直接使用其解压目录。SDK内README列出所有构造器和控制方法，AGENTS.md规定协议兼容和测试要求。

## 控制方法与生命周期

Python/Rust均提供twist、左右轮速度、定距、定角、心跳、驻坡、灯光、超时配置、强制停止和状态查询。Python定距名move，Rust为move_distance。运动目标与加速度同时传入。普通例程默认只读，添加`--drive`明确运行1秒0.03m/s。

- HTTP POST返回202表示入队，SDK再用rid轮询共享结果；多个客户端同时写会导致结果被覆盖。
- Serial/WS忽略无关消息并匹配rid；CAN匹配node、seq、ACK和完整分片。
- 无自动重发运动；错误时先读状态。关闭transport不会自动发送停止，防止只读客户端退出影响别的控制源。
- 定距、转角和柔性停止要持续heartbeat，直到完成。CAN没有JSON state名称，可结合enabled、轮速和驻坡策略处理完成，不伪造地面里程。
- `current_raw`是驱动反馈原始值，不是A；`current_valid=false`不能解读为无电流。

## 与ROS2/导航应用连接

T804的v/w分别对应Twist.linear.x/angular.z。若同时平移/转向导致任一轮超过0.50m/s，SDK拒绝；应用可先同比缩放左右轮再调用wheels。输入消息过期时发送stop，不要让旧速度被后台心跳永久续期。这里提供SDK和示例，不提供融合里程计或完整ROS2节点。

## 示例目录导航

源码包中的 `examples/README.zh-CN.md` 是二次开发统一入口：`examples/python/` 提供最简状态查询与 JSON 调用，`examples/json/` 提供发给主控的外设指令和 ESP-NOW 聊天示例。可安装库位于 `sdk/python/` 和 `sdk/rust/`，各自的 `examples/control.*` 支持多通信接口。压力测试放在 `tools/diagnostics/`。
