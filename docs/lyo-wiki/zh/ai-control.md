# 用本地 AI 看画面、控制底盘

上一节用键盘或摇杆驾驶。这次沿用同一台摄像头和上位机，让本地模型看一眼画面，选择前进、后退、转向或等待。你也可以用自己的程序读取画面和底盘状态，直接发出定距或定角指令。

## 先看模型会怎么选

1. 按[实时视觉控制案例](teleop-example.md#start-server)启动服务，确认网页有实时画面，USB CDC 或 CAN 已就绪。将两只驱动轮架空，在打开的驾驶页勾选 **View only (allow AI control)**，把控制权留给例程。
2. 在运行模型的电脑上安装并启动 Ollama。它可以和上位机共用一台电脑，也可以在同一可信局域网内的另一台电脑上运行。下面用支持图像输入的 `qwen3.5:4b` 演示。[下载 Ollama](https://ollama.com/download) · [模型说明](https://ollama.com/library/qwen3.5:4b)

    ```sh
    ollama pull qwen3.5:4b
    ```

3. 在模型电脑上解压[例程与 SDK](assets/lyo-d42-examples.zip)，进入 `examples/teleop_example/`。用 Python 3.11 或更新版本运行下列命令。如果上位机是另一台电脑，把后续命令里的 `127.0.0.1:8080` 换成它的局域网 IP 和端口。

    ```sh
    python -m pip install "aiohttp>=3.12.14,<4"
    python ai_client.py --url http://127.0.0.1:8080 status
    python ai_client.py --url http://127.0.0.1:8080 frame latest.jpg
    ```

    确认 `ready`、`camera` 和两只轮子的 `valid` 均为 `true`，`owner` 为 `null`。打开 `latest.jpg`，可以看到摄像头刚拍的画面。

4. 让模型根据一张新画面选一个动作。终端会打印 `Selected action`，此时底盘保持静止。

    ```sh
    python ai_vision.py --url http://127.0.0.1:8080 --model qwen3.5:4b "前方有空间就前进，看不清就等待。"
    ```

## 让底盘执行一步

保持两轮架空，加上 `--execute` 再运行一次。程序会重新取图并执行新选出的动作。默认直行一步是 5 cm，原地转向一步是 15°。如果模型选择 `wait`，底盘会留在原处。

```sh
python ai_vision.py --url http://127.0.0.1:8080 --model qwen3.5:4b --execute "前方有空间就前进，看不清就等待。"
```

网页上的 **Hard stop** 可以中断正在执行的动作。USB CDC 可返回 `completed`。CAN 返回 `ended_unconfirmed` 表示驱动已停用，但 CAN 反馈没有给出结束原因。遇到这一结果，先看画面、核对底盘位置，再决定下一步。

## 接入自己的程序

`ai_client.py` 里的 `RobotTools` 提供取图、读状态、按距离移动、按角度转向和停车五种操作。自己的 Python 程序可以直接调用这些方法。使用其他语言时，可通过 HTTP 获取 JPEG、视频流或底盘状态，通过 WebSocket 请求运动。上位机服务负责与底盘通信。

下载包的 `examples/teleop_example/` 中有完整的接口、返回值和连续观察示例。默认说明为 [AI_CONTROL.md（英文）](https://github.com/LygionOrganization/lyo-d42/blob/main/examples/teleop_example/AI_CONTROL.md)，中文版为 [AI_CONTROL_cn.md](https://github.com/LygionOrganization/lyo-d42/blob/main/examples/teleop_example/AI_CONTROL_cn.md)。
