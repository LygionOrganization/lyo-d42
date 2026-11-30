# 直接 JSON 控制：不依赖 SDK

[English](README.md) · [Wiki 操作指南](https://wiki.lygion.ai/reference/robots/lyo-d42/json-examples/)

这套例程无需安装 Lyo-D42 SDK。USB CDC 只需要 `pyserial`；`json`、`socket` 等属于 Python 标准库，不要安装名为 `json` 的第三方包。本地 WS 通信同样不需要安装第三方 WebSocket 库。

## 先读取轮组反馈

以下命令从含 `examples/` 的目录运行。先将 `04_feedback.py` 的 `ADDRESS` 改为实际串口。连接成功后，脚本会显示有效轮速的积分结果，装有 IMU 时还会显示加速度和角速度。按 `Ctrl+C` 可结束读取。

电脑 Windows：

```powershell
python -m venv .venv
.venv\Scripts\python.exe -m pip install pyserial
.venv\Scripts\python.exe examples/python/direct_json/04_feedback.py
```

Linux / SBC：

```sh
python3 -m venv .venv
.venv/bin/python -m pip install pyserial
.venv/bin/python examples/python/direct_json/04_feedback.py
```

也可使用该 venv 作为编辑器解释器，直接运行脚本。纯 WS 模式不导入 pyserial，无需安装它。

## 直接修改文件顶部

USB CDC：

```python
TRANSPORT = "usb"
ADDRESS = "COM7"  # Linux / SBC: "/dev/ttyACM0"
```

WebSocket：

```python
TRANSPORT = "ws"
ADDRESS = "ws://192.168.4.1/ws"
```

无需命令行参数。复制例程时保留同目录的 `json_link.py`。该文件负责串口/WS 收发、JSON 编解码、回复匹配及 WS 运动会话，示例正文直接展示发送的 JSON；它不依赖或导入任何 SDK。WS 实现面向底盘本地 `ws://` 接口，不支持 `wss://`。

| 脚本 | 内容 |
| --- | --- |
| [01_led_breathe.py](01_led_breathe.py) | T807，连续发送，无固定间隔，3 秒呼吸周期，`reliable:false` 高频槽，不等待执行回复 |
| [02_velocity.py](02_velocity.py) | 每 100 ms 发送 T804，连续切换前进、后退、左转、右转 |
| [06_velocity_queue.py](06_velocity_queue.py) | 单槽消息队列连续控速，输入过期即停车 |
| [03_distance_turn.py](03_distance_turn.py) | T805/T806，前后各 5 cm、左右各 15°；T810 心跳、完成检测、每步 8 秒超时 |
| [04_feedback.py](04_feedback.py) | T808 轮速与里程积分估算，T740 IMU 加速度/角速度，只读 |

运动脚本默认发送简短的只读 T808 健康查询。在代码中设置 `RUN_MOTION = True` 可运行短程动作。两个速度例程在段间直接切换目标，末段减速到零，退出或 Ctrl+C 时发送 T800。

每条有效的 T804 速度目标都会刷新运动心跳。例程每 100 ms 发送一次。USB 默认超时为 3 秒，可在完整 T808 回复的 `timeout_ms` 中查看当前设置。WS 另有 500 ms 失联停车保护。状态查询和灯光不会续期。 队列版 `06_velocity_queue.py` 将输入和串口或 WS 发送分开，队列最多保留一条待发目标，输入中断或过期 250 ms 即停车。

`link.send({...})` 仅发送，适合高频灯光和无执行回复的 T800；`link.request({...})` 自动附加 `rid` 并等待匹配的执行结果。脚本显式设置 `reliable`：灯光/速度/心跳使用高频槽，定距定角使用可靠槽。WS 的 `session/seq/stamp` 由通信文件自动处理，断线不自动重试运动。接收线程只处理回复及 WS ping/pong，不发送运动心跳。

当前固件不直接返回累计 x/y/yaw。反馈例程用左右轮反馈速度进行电脑端积分，属于有漂移的里程估算，不是融合定位；IMU 的 `accel_g` 和 `gyro_dps` 分别为 g 和度/秒。轮速无效或采样中断时暂停积分。反馈例程不会使底盘运动。

两个速度例程已通过 USB CDC 和局域网 WS 在架空底盘上实测。COM 口首次打开后若读不到任何字节，通信文件会在首次只读查询期间重开一次串口。超时信息中的字节数和无效行数可用于区分无回包和不完整的 JSON 回复。

[05_can_peripheral.py](05_can_peripheral.py) 通过 USB / WS 的 T501 JSON 发送外设 CAN 2.0A 标准帧。按外设手册修改 CAN_ID / DATA 并设置 SEND_FRAME = True，否则只查询底盘状态。ID 范围 0..0x7FF，最多 8 字节，500 kbit/s。
