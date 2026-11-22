# Python 直接 JSON 通信例程

USB CDC 只需安装 `pyserial`；`json` 是 Python 标准库，无需安装。WS 例程使用标准库连接本地 `ws://`。所有脚本均不依赖 `lyo_d42` 或底盘 SDK。

```powershell
python -m venv .venv
.venv\Scripts\python.exe -m pip install pyserial
.venv\Scripts\python.exe examples/python/usb_cdc/01_led_breathe.py
```

Linux / SBC 使用 `.venv/bin/python`。修改脚本顶部 `ADDRESS`（COM7、/dev/ttyACM0 或 ws://192.168.4.1/ws），无需命令行参数。保留 `examples/python/` 目录结构：USB / WS 脚本共用 `direct_json/json_link.py`，它是例程通信辅助文件，不是 SDK。需要单独复制时，直接复制整个 [direct_json](direct_json/README.zh-CN.md) 文件夹。

| 功能 | USB CDC | WebSocket |
|---|---|---|
| 20 ms 高频槽呼吸灯 | [01_led_breathe.py](usb_cdc/01_led_breathe.py) | [01_led_breathe.py](ws/01_led_breathe.py) |
| 0.03 m/s 连续前后运动和小角度转向 | [02_velocity.py](usb_cdc/02_velocity.py) | [02_velocity.py](ws/02_velocity.py) |
| ±5 cm、±15° 定距定角，心跳和完成检测 | [03_distance_turn.py](usb_cdc/03_distance_turn.py) | [03_distance_turn.py](ws/03_distance_turn.py) |
| 轮速积分里程估算、IMU 原始反馈 | [04_feedback.py](usb_cdc/04_feedback.py) | [04_feedback.py](ws/04_feedback.py) |

在代码中设置 `RUN_MOTION = True` 可运行短程动作。`02_velocity.py` 直接在各段之间切换速度，最后减速到零并在退出时发送 T800。消息队列版本见 [06_velocity_queue.py](direct_json/06_velocity_queue.py)。

每条有效的 T804 速度目标都会刷新运动心跳。例程每 100 ms 发送一次。USB 默认超时为 3 秒，可在完整 T808 回复的 `timeout_ms` 中查看当前设置。WS 另有 500 ms 失联停车保护。状态查询和灯光不会续期。

外设 CAN 2.0A 标准帧通过 [05_can_peripheral.py](direct_json/05_can_peripheral.py) 的 T501 JSON 发送，先按外设手册修改 ID/数据并启用 `SEND_FRAME`。通过 CAN 适配器查询底盘使用 [can/01_status.py](can/01_status.py)，另需 `python-can` 与适配器驱动，固定 500 kbit/s、11 位标准帧。

只读入口：[serial_status.py](serial_status.py)；任意单条 JSON：[json_command.py](json_command.py)。需要封装接口时，可选用 [Python SDK](../../sdk/python/README.md)（实际项目路径 `sdk/python/`）。
