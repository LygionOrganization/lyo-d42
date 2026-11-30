# USB CDC 与 UART 控制教程

## 选择接口

- **Type-C USB**：ESP32-S3原生USB CDC，运行固件后用于上位机。Windows通常为COM口，Linux常为`/dev/ttyACM0`。SDK可填写115200；原生CDC传输不是按这个波特率输出物理UART。
- **Type-C UART**：板载USB转串口，连接UART0，固件JSON通信波特率 **1000000**。该口也用于自动下载。UART0默认不输出反馈，SDK的uart模式会先发送T604开启回复。
- 不要混淆主控USB/UART和电机TTL总线（UART1 TX4/RX5）。不要在连接上位机时占用电机总线针脚。烧录期间关闭上位机和串口监视器。

## 直接 JSON：推荐入门

在虚拟环境安装 `pyserial`。用 [最小状态查询](LYO_D42_HOST.md)发送 `{"T":808,"rid":1}`，确认回复的 `rid` 一致。再按 [USB CDC 例程指南](https://wiki.lygion.ai/reference/robots/lyo-d42/json-examples/)运行轮速反馈、灯光或低速动作。脚本顶部的端口名填写实际枚举的设备名。每条 JSON 以换行结束。

## 可选 SDK 安装与只读检查

以下命令从完整源码或例程包根目录运行。若使用独立 Python SDK，从含 `pyproject.toml` 的目录安装 `.[serial]`，再运行 `python examples/control.py usb COM7`。将 `COM7` 换成实际端口。

```powershell
python -m pip install "./sdk/python[serial]"
python -m serial.tools.list_ports
python sdk/python/examples/control.py usb COM7
# UART端口使用1Mbps并自动开启回复：
python sdk/python/examples/control.py uart COM8
```

Linux将COM7替换为`/dev/ttyACM0`，确保账号具有串口访问权限（常见为dialout组）。端口名称以实际枚举为准。状态查询应显示T808、ok:true、两轮valid及当前配置；没有驱动器也应能连接，但运动会被拒绝。SDK默认只读，不会使能电机。

## 原始JSON通信

每条指令末尾加换行`\n`；最长255字节，不含换行。输出中可能夹杂启动日志和其它结果，必须按rid匹配，不能假定下一行就是回复。

```python
import json
import time
import serial

with serial.Serial('COM7', 115200, timeout=0.1, write_timeout=0.5) as port:
    port.write(b'{"T":808,"rid":42}\n')
    end = time.monotonic() + 2
    buffer = bytearray()
    while time.monotonic() < end:
        buffer.extend(port.read(1))
        if len(buffer) > 8192:
            raise RuntimeError('Reply too large')
        if buffer.endswith(b'\n'):
            try:
                response = json.loads(buffer)
            except (ValueError, UnicodeError):
                response = None
            buffer.clear()
            if isinstance(response, dict) and response.get('rid') == 42:
                print(response)
                break
    else:
        raise TimeoutError('No matching response')
```

UART0模式将端口波特率设为1000000，并在查询前写入`{"T":604,"echo":0,"uart":1,"usb":1}\n`。此设置为运行期设置。UART电平连接仅使用兼容3.3V接口并共地，禁止接传统RS232电压。

## 有限时长运动

确认轮子可安全转动后明确添加`--drive`：

```powershell
python sdk/python/examples/control.py usb COM7 --drive
```

示例以0.03m/s、0.2m/s²运行1秒，每100ms更新，最后发送T800。T800没有JSON执行ACK；发送成功并不等于机械已停。

```python
from lyo_d42 import Client, SerialTransport
with Client(SerialTransport('COM7')) as robot:
    try:
        robot.twist(0.05, 0, 0.2)
        # The application must keep updating valid commands while motion is intended.
        # Use drive_for for a complete bounded demo.
    finally:
        robot.stop()
```

不要启动与应用输入无关的永续心跳线程。导航输入过期应主动停车；程序卡死/拔线后由固件3秒看门狗兜底。柔性停止需要继续心跳直到结束，不能发一个零速度便立即关闭进程。详细字段见[JSON/CAN协议](LYO_D42_API.md)。

## Rust

```powershell
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- usb COM7
cargo run --manifest-path sdk/rust/Cargo.toml --example control -- uart COM8
```

默认只读；明确添加`--drive`才执行同样的有限时长运动。

## 排查

- 无端口：检查数据线、USB/UART口选择、设备管理器与USB转串口驱动。
- 有日志但无回复：检查换行、rid、UART波特率和T604回复配置。
- 超时后先查询T808；不要自动重发T805/T806，以免执行两次。
- 电流原始值为空时，请检查 `current_valid`。停机后核对扭矩关闭是否已确认。输出开启时，驱动固件可能不支持电流寄存器 69–70。


网络遥控、自动信道和有线关闭无线接口见 [Wi-Fi 控制说明](LYO_D42_WIFI.md)。

## 连续发送 JSON

每条指令以换行结束。所有高频指令共用一个待执行槽，中间目标可被后来的其他类型指令覆盖。需要确认执行结果时使用带独立 rid 的可靠请求。T808 返回 boot_id（每次启动重新生成）、uptime_ms、reset_reason 及 usb_rx_lost_bytes（本次启动后 CDC 驱动报告的溢出字节数）。运行 `python tools/diagnostics/usb_cdc_stress.py COM10 --seconds 180 --rate 0` 可不限频混合发送只读查询，并在开始和结束时核对 boot_id。

压测每秒显示区间频率，结束时显示全程平均。TX 是电脑每秒写入串口的完整 JSON 指令数；RX 是每秒收到的完整 T604（T603 的回复）和 T740 JSON 条数。invalid_lines 统计无法解析的非空行。高频槽会覆盖待执行指令，因此两者可以不同。新版支持简短健康查询 `{"T":808,"brief":true,"rid":1}`。若只能收到 T603 的短回复，脚本仍测试频率，并标明无法核验重启和溢出。
