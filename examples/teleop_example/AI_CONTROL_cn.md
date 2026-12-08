# 用本地 AI 看画面、控制 Lyo-D42

[English](AI_CONTROL.md)

模型可以运行在局域网内的电脑上。树莓派上的 `teleop_example` 负责采集摄像头画面，通过已选中的 USB-CDC 或 CAN 接口驱动底盘。模型程序只连接树莓派的 8080 端口。

## 1. 启动服务并验证画面

1. 把新版例程和同一仓库的 `sdk/python` 同步到树莓派，在 `examples/teleop_example` 目录运行 `sudo bash setup.sh install`。首次安装 CAN HAT 时使用 `sudo bash setup.sh install --can-hat`，按安装提示重启。
2. 在模型电脑上打开树莓派的控制页面，例如 `http://192.168.1.248:8080`。先确认链路和实时画面正常。想边看网页边让 AI 驾驶时，在打开的驾驶页面勾选 **View only (allow AI control)**。需要人工中断时可直接按 **Hard stop** 或 Esc。
3. 在模型电脑上进入本例程目录，使用自己的 Python 环境执行下列命令。地址替换为实际树莓派 IP。

```bash
python -m pip install "aiohttp>=3.12.14,<4"
python ai_client.py --url http://192.168.1.248:8080 status
python ai_client.py --url http://192.168.1.248:8080 frame latest.jpg
```

`status` 输出 JSON。检查 `ready`、`camera`、两只轮子的 `valid` 均为 true，且 `owner` 为 null。打开生成的 `latest.jpg` 即可看到送给模型的图像。服务沿用例程的免登录局域网访问方式，同网段能访问端口的程序也能请求控制。

## 2. 单独验证定距和定角

底盘从静止开始执行相对动作。下面两条命令分别让底盘前进 5 cm、原地逆时针旋转 15°。每次执行一条，检查动作结果和现场画面后再执行下一条。

```bash
python ai_client.py --url http://192.168.1.248:8080 move 0.05 --speed 0.05
python ai_client.py --url http://192.168.1.248:8080 turn 15 --speed 0.05
```

负距离表示后退，负角度表示顺时针。转动时 `--speed` 指轮子的线速度，单位 m/s。两个命令都接受 `--accel`（m/s²）和 `--timeout`（秒）。运行期间按 Ctrl+C 会关闭控制连接，服务随即请求硬停车。

**结果取决于通信方式。** USB-CDC 可以返回固件的 `completed`。CAN 在驱动停用后返回 `ended_unconfirmed`，因为当前 CAN 状态帧缺少固件的完成原因。CLI 只在 `completed` 时以退出码 0 结束运动命令。收到其他状态时，读取最新画面和底盘状态再决策。轮上反馈也不能测出车轮在地面打滑造成的位置误差。

## 3. 让本地视觉模型选择动作

例程附带一个 Ollama 客户端。在模型电脑上启动 Ollama，运行 `ollama list`，选择一个已经安装、支持图像输入和结构化输出的模型。将下面的 `YOUR_VISION_MODEL` 换成它的完整名称。

```bash
python ai_vision.py --url http://192.168.1.248:8080 --model YOUR_VISION_MODEL "判断前方是否可以前进 5 厘米，看不清就等待"
```

默认单步模式读取一张 JPEG，让模型在等待、前进、后退、左转和右转之间选择，并打印 `Selected action`。默认只预览。加上 `--execute` 后，程序执行这次决定再退出。单步模式的默认直行步长为 5 cm，转角为 15°。

```bash
python ai_vision.py --url http://192.168.1.248:8080 --model YOUR_VISION_MODEL --execute "如果左侧有足够空间，原地左转一步，否则等待"
```

Ollama 默认地址为模型电脑的 `http://127.0.0.1:11434`，可用 `--ollama` 修改。示例通过 `/api/chat` 发送 base64 JPEG，并用 JSON Schema 限定动作。模型推理使用取图时的场景；有人或物体在推理期间移动时，旧画面无法反映变化。[Ollama 图像输入](https://docs.ollama.com/capabilities/vision) · [结构化输出](https://docs.ollama.com/capabilities/structured-outputs)

接入其他模型时，可以直接导入 `ai_client.RobotTools`，它只依赖 aiohttp。将下面的方法注册为模型框架的工具即可。图片工具返回 JPEG 字节，由适配层按模型所需格式传入。每个运动方法负责心跳，并等待该动作结束。

| Python 方法 | 输入或返回值 |
|---|---|
| `await robot.frame()` | 最新 JPEG 字节 |
| `await robot.status()` | 通信链路、控制者、车轮反馈、倾角和电压 |
| `await robot.move(distance_m)` | 相对直行，米 |
| `await robot.turn(degrees)` | 相对原地旋转，度 |
| `await robot.stop()` | 中断当前 AI 动作，可从另一个任务或进程调用 |

```python
import asyncio
import aiohttp
from ai_client import RobotTools

async def main():
    async with aiohttp.ClientSession() as session:
        robot = RobotTools(session, "http://192.168.1.248:8080")
        frame = await robot.frame()
        print(len(frame), await robot.status())
        # In your tool dispatcher, await robot.move(...) or robot.turn(...).

asyncio.run(main())
```

### 连续巡游和运动中观察

更新模型电脑上的 `ai_vision.py` 和 `ai_client.py` 即可使用已有的上位机服务。在驾驶页面勾选 **View only (allow AI control)**。下面的 PowerShell 命令使用本机的 `qwen3.5:4b` 巡游 10 分钟。

```powershell
python ai_vision.py --url http://192.168.1.248:8080 --model qwen3.5:4b --roam --minutes 10 --execute "在房间内探索，前方空间清楚时前进，遇到障碍先观察再转向。"
```

- 省略 `--minutes 10` 可持续巡游。在运行命令的终端按 **Ctrl+C** 可以在观察、等待或移动期间结束整个巡游。时限包括模型推理和运动时间。省略 `--execute` 则连续预览决策。
- 每轮先取当前画面。模型选择前进、后退、转向或等待。巡游默认直行 0.15 m，转向 15°；可用 `--step-m 0.10` 将直行步长改为 10 cm。`wait` 会在一秒后重新取图。每次运动得到 `completed` 后才规划下一步，因此当前 CAN 的 `ended_unconfirmed` 会结束巡游。
- 动作进入 `running` 后，电脑一边维持运动心跳，一边取新 JPEG 给模型判断是否继续。模型选择 `stop` 时，程序中断本步并退出巡游。模型返回 `continue` 后再取一帧。若动作先结束，下一步会根据重新取得的画面决定。
- 视觉判断的频率取决于本机推理耗时。短动作可能在模型看完一帧前就已完成。请在有人看护、与台阶隔开的地面试用。网页的 **Hard stop** 可中断正在执行的运动；推理间隙要停止整个程序，请用终端的 **Ctrl+C**。

### 在终端查看模型输出

在原命令加上 `--show-thinking`，可以要求支持思考输出的模型实时打印 `message.thinking`。程序会标明当前阶段：`Planning from the latest camera frame...` 表示正在规划下一步，`Checking the view during motion...` 表示正在看行驶中的画面。看到 `Model thinking:` 后，文字会随 Ollama 返回的片段逐步出现。模型没有提供思考文字时，终端仍会显示阶段和最终动作。[Ollama 思考输出](https://docs.ollama.com/capabilities/thinking)

```powershell
python ai_vision.py --url http://192.168.1.248:8080 --model qwen3.5:4b --roam --minutes 10 --execute --show-thinking "在屋内探索，前方空间清楚时前进，遇到障碍先观察再转向。"
```

底盘只执行最终回复中通过校验的动作。规划时若最终回复为空、JSON 无效或流提前结束，程序保持静止，重新取图并请求一次直接给出动作。第二次仍无有效动作会退出并打印原因。运动中遇到无效判断时会中断当前动作，结束巡游。

## 4. HTTP 与 WebSocket 接口

| 端点 | 用途 |
|---|---|
| `GET /api/ai/status` | 读取缓存状态。控制者为 `null`、`web` 或 `ai`。未知的倾角、电压或底盘状态为 null |
| `GET /api/ai/frame.jpg` | 最新 JPEG。响应头 `X-Frame-Monotonic-Ms` 是树莓派单调时钟的毫秒值，可用来识别重复帧 |
| `GET /api/ai/stream.mjpg` | 连续 multipart MJPEG，最多约 10 fps，与网页 WebRTC 共用摄像头。可用 OpenCV 的 `VideoCapture(url)` 读取 |
| `WS /api/ai/control` | 一条连接只执行一个相对动作。首次发送动作，之后发送心跳或停车 |
| `POST /api/ai/stop` | 发送 JSON 空对象 `{}`，中断当前 AI 动作。返回 `stop_requested` 或 `no_ai_action`。命令行可用 `python ai_client.py --url http://192.168.1.248:8080 stop` |

对 `ws://192.168.1.248:8080/api/ai/control` 发送以下 JSON 文本之一。

```json
{"op":"move","distance_m":0.05,"speed_mps":0.05,"accel_mps2":0.2,"timeout_s":15}
```

```json
{"op":"turn","degrees":-15,"speed_mps":0.05,"accel_mps2":0.2,"timeout_s":15}
```

接口使用 USB 与 CAN 可共同表示的范围。距离为 −32.768 到 32.767 m，最小非零幅值 0.001 m；角度为 −327.68 到 327.67°，最小非零幅值 0.01°。轮速范围为 0.005 到 0.50 m/s，仍须符合底盘配置的最高轮速。加速度为 0.01 到 2.54 m/s²。动作期限为 0.1 到 120 s。省略可选参数时，轮速默认 0.05 m/s（以已知上限为限），加速度默认 0.2 m/s²，期限默认 30 s。

1. 首次响应 `{"state":"queued","detail":""}` 表示上位机接单。约每 100 ms 发送一次 `{"op":"ping"}`，读取响应。底盘接受目标后，响应变为 `running`。很短的动作可能在两次轮询之间结束。
2. `completed`、`ended_unconfirmed` 或 `interrupted` 为终态。服务释放控制权，安排硬停车，等待停用反馈后才允许下次驾驶。客户端主动发送 `{"op":"stop"}` 或断开连接也会请求停车。运动请求和停车请求均不代表已确认机械静止。
3. 心跳中断 750 ms 或超过动作期限时，服务终止本次动作。HTTP 查询和取图不会续期。等待推理时只取图；模型作出决策后再新建控制连接。一次最多一个控制者，服务不排队积压后续动作。
4. `invalid` 表示参数或消息有误，`unavailable` 表示底盘或轮反馈尚未就绪，`busy` 表示控制权被占用或底盘正在交接。运动途中失联、ACK 超时、结果缺失时，先观察底盘。自动重发相对动作可能让底盘再走一次。

## 5. CAN 与 USB-CDC 如何执行同一个动作

| 动作 | USB-CDC 原生 JSON | Classic CAN |
|---|---|---|
| 前进 5 cm | `{"T":805,"distance":0.05,"speed":0.05,"accel_mps2":0.2}` | op 5，目标用有符号 16 位毫米数 |
| 逆时针 15° | `{"T":806,"degrees":15,"speed":0.05,"accel_mps2":0.2}` | op 6，目标用有符号 16 位的 0.01° 数 |

两种方式均由底盘固件执行位置控制。CAN 使用 500 kbit/s、11 位标准 ID、8 字节请求帧。op 5/6 的 ACK 确认命令已受理。op 8 返回使能、轮反馈等字段，缺少 `state` 和剩余距离，因此程序无法区分正常到位和其他停用原因。需要固件明确报告到位时，选择 USB-CDC。原始 USB JSON 的目标范围更大，见[仓库协议表](../../docs/LYO_D42_API.md)。上位机运行时通过上面的服务接口访问，保持一个程序独占串口或 CAN 控制链路。

## 排查

- **取图返回 HTTP 503**。查看网页的 Live video 和状态接口的 `camera`。相机断开或最近一秒内没有新帧时，图像接口报告不可用；正在读取的 MJPEG 流会结束。恢复后重新取图或连接流。
- **动作返回 busy**。检查其他手机、平板或电脑是否打开了驾驶页。把这些页面切到 View only 或关闭，待硬停车完成后发起新动作。
- **动作返回 interrupted**。先看 `detail`，再看树莓派上的 `journalctl -u lyo-d42-teleop -n 30 --no-pager`。检查 WebSocket 心跳、动作期限，以及底盘是否有有效轮反馈。默认固件看门狗为 3 秒，自定义较短的看门狗需要给总线往返留出余量。
- **模型能看到画面但底盘没有移动**。检查命令是否带 `--execute`，以及模型选择的动作是否为 `wait`。可以先用第 2 节的定距命令单独验证运动链路。
