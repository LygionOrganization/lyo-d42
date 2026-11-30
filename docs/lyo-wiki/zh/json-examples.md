# 用 USB CDC 和 WebSocket 运行 JSON 例程

[下载并解压例程包](assets/lyo-d42-examples.zip)。在含 `examples/` 的目录打开终端。准备 Python 3.10 或更新版本、已上电的底盘，以及 [USB 数据线](usb-cdc.md)或[可访问底盘的网络](wifi.md)。

## 选择连接并读取反馈 {#setup}

1. 打开所用脚本，在开头填写 `TRANSPORT` 和 `ADDRESS`。USB 用 `"usb"`，地址填实际端口，例如 `"COM7"` 或 `"/dev/ttyACM0"`。WebSocket 用 `"ws"`。直连底盘热点时，默认地址为 `"ws://192.168.4.1/ws"`，局域网连接时把 IP 换成实际的 STA 地址。
2. 用下列命令安装并运行 USB 反馈脚本。USB CDC 只需 `pyserial`，其余模块由 Python 提供。

    Windows PowerShell：

    ```powershell
    py -m venv .venv
    .\.venv\Scripts\python.exe -m pip install pyserial
    .\.venv\Scripts\python.exe examples/python/usb_cdc/04_feedback.py
    ```

    Linux：

    ```sh
    python3 -m venv .venv
    .venv/bin/python -m pip install pyserial
    .venv/bin/python examples/python/usb_cdc/04_feedback.py
    ```

    WebSocket 例程使用标准库和本地 `ws://`。配置地址后可直接运行，Windows 也可用 `py`：

    ```sh
    python3 examples/python/ws/04_feedback.py
    ```

3. 检查输出。脚本用 T808 读取轮速，用 T740 读取可选 IMU。两轮有效时打印轮速积分得到的 `x`、`y` 和 `yaw`。加速度单位是 g，角速度单位是 °/s。打滑和反馈中断会影响里程估算。轮速无效时，脚本暂停积分。按 `Ctrl+C` 结束读取。

## 调灯、试车和更换脚本 {#scripts}

`examples/python/usb_cdc/` 和 `examples/python/ws/` 各有下列四个脚本。运行时替换上面的脚本路径，并修改目标脚本自己的 `ADDRESS`。单独复制 `examples/python/direct_json/` 时，保留其中的 `json_link.py`。这一组脚本通过 `TRANSPORT` 选择 USB 或 WebSocket，无需命令行参数。

| 脚本 | 操作与预期结果 |
| --- | --- |
| `01_led_breathe.py` | 运行后射灯按约 3 秒周期变亮、变暗。按 `Ctrl+C` 时例程会请求关灯 |
| `02_velocity.py` | 默认只执行启动查询。架空驱动轮并退出其他驾驶程序，再设 `RUN_MOTION = True`。观察底盘依次前进、后退、左右转，最后停稳 |
| `03_distance_turn.py` | 默认只执行启动查询。架空后设 `RUN_MOTION = True`，观察约 ±5 cm 的定距目标和 ±15° 的转角目标。每段有 8 秒完成时限 |
| `04_feedback.py` | 读取轮速和可选 IMU，打印轮速积分结果。适合先验证通信 |
| `direct_json/06_velocity_queue.py` | 同样需要显式启用动作。发送循环只保留一个待发目标。输入中断或过期 250 ms 时请求停车 |

连续运动每约 100 ms 更新一次 T804。有效运动命令续期底盘运动看门狗，查询和灯光不会续期。有线超时默认 3 秒，以 T808 的 `timeout_ms` 为准。WebSocket 另有 500 ms 失联停车保护。两个连续速度例程在末段减速到零，退出时尝试发送 T800。车轮停稳后可重新运行反馈脚本确认速度。

`json_link.py` 负责回复匹配及 WebSocket 运动会话。`link.request()` 加入 `rid` 并等待匹配回复。`link.send()` 用于无需等待执行回复的指令，例如 T800。WebSocket 的 `session`、`seq`、`stamp` 由辅助脚本处理。断线后应先读状态，再决定是否重新发出动作。

自己新建 `.py` 时，先按[辅助文件的导入方式](python-libraries.md#local-helpers)选择存放目录。`json_link` 随例程包提供。

## 发送一条 JSON 或操作外设 {#peripherals}

在网页的 JSON 控制台可逐条发送下列命令。通过 USB 时，编辑 `examples/python/json_command.py` 顶部的 `PORT` 和 `COMMAND`。`COMMAND` 是 Python 字典，其中的布尔值写成 `True` 或 `False`。

```sh
.venv/bin/python examples/python/json_command.py
```

Windows 将 `.venv/bin/python` 换成 `.\.venv\Scripts\python.exe`。默认发送只读 T808。脚本会添加 `rid` 并匹配回复。

下面以接在对应总线的外接 STS/SMS 位置舵机为例。将 `3`、`4` 换成实际外设 ID。底盘右轮 ID41、左轮 ID42 和广播地址保留给各自用途。

| 用途 | JSON | 验证 |
| --- | --- | --- |
| 读外设位置 | `{"T":15,"id":3}` | `ps` 为 `1` 时可读 `pos`。`ps` 为 `-1` 时检查供电、接线和 ID |
| 改外设 ID | `{"T":13,"old_id":3,"new_id":4,"reliable":true}` | 先确认旧 ID 唯一、新 ID 空闲。收到 `ok:true`、`new_id:4` 后，用 ID4 再查一次 |
| 下发位置目标 | `{"T":11,"id":4,"pos":2047,"spd":100,"acc":10,"reliable":true}` | 按机构行程填写参数。`dispatched:true` 表示已下发。用 T15 查询实际位置 |

要经底盘发送外设 CAN 帧，编辑 `examples/python/direct_json/05_can_peripheral.py`，按外设手册填写 `CAN_ID` 和 `DATA`。该例程支持 11 位标准 ID 和最多 8 字节数据，位速率为 500 kbit/s。确认目标后将 `SEND_FRAME` 设为 `True`。运行后在接收设备上验证帧。

```sh
.venv/bin/python examples/python/direct_json/05_can_peripheral.py
```

ESP-NOW 对端、聊天和权限设置的命令及预期结果见 [ESP-NOW 实例](esp-now.md#chat-example)。

## 排查 {#troubleshooting}

- **USB 无回复。** 确认数据线接 Type-C USB，关闭占用端口的软件。检查超时提示中的字节数和无效行数，区分没有收到字节与回复不完整。
- **WebSocket 能读状态却不能驾驶。** 关闭其他驾驶页面和程序，确认脚本地址以及 `RUN_MOTION`。用例程本身建立运动会话。
- **出现 `IMU unavailable`。** 先确认 T808 仍能读到轮组反馈。再核对底盘是否装有 IMU，以及固件是否返回 T740。

查看[完整 JSON 指令表](json-reference.md)了解字段和其他可用命令。
