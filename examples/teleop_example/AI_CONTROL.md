# Control Lyo-D42 with a local vision model

[中文说明](AI_CONTROL_cn.md)

The Raspberry Pi runs `teleop_example`. It captures the camera image and controls the chassis over USB CDC or CAN. Your program can run on a separate computer on the same LAN. It talks to the Pi on port 8080. The example below uses Ollama on that computer.

## Start the service and check the camera

1. Copy the example and its matching `sdk/python` directory to the Pi, keeping the project layout. From `examples/teleop_example`, run `sudo bash setup.sh install`. For the first installation with the supported CAN HAT, run `sudo bash setup.sh install --can-hat` and follow the reboot prompt.
2. On the computer that will run the model, open the Pi's driving page, for example `http://192.168.1.248:8080`. Check the active chassis connection and live video. Select **View only (allow AI control)** in any open driving page. The **Hard stop** button and Esc still work.
3. In the same example directory on the model computer, run the commands below. Replace the example IP address throughout this guide with your Pi's address.

```sh
python -m pip install "aiohttp>=3.12.14,<4"
python ai_client.py --url http://192.168.1.248:8080 status
python ai_client.py --url http://192.168.1.248:8080 frame latest.jpg
```

In the status JSON, check that `ready`, `camera`, and both wheels' `valid` fields are true and `owner` is null. Open `latest.jpg` to see the image the model will receive. The service uses the example's unauthenticated LAN access. Other programs that can reach the port can also request control.

## Test a distance or turn command

Start with the chassis stationary. Run one command at a time and check the result and the camera view before sending the next. The first command moves forward 5 cm. The second turns 15° counterclockwise in place.

```sh
python ai_client.py --url http://192.168.1.248:8080 move 0.05 --speed 0.05
python ai_client.py --url http://192.168.1.248:8080 turn 15 --speed 0.05
```

A negative distance moves backward. A negative angle turns clockwise. For a turn, `--speed` sets the wheel's linear speed in m/s. Both commands also accept `--accel` in m/s² and `--timeout` in seconds. Pressing Ctrl+C closes the control connection and requests a hard stop.

USB CDC can report `completed` from the firmware. On CAN, the service reports `ended_unconfirmed` when the drive becomes disabled because the CAN status frame does not give the reason. The motion CLI exits with code 0 only for `completed`. For any other result, read the latest status and check the scene before deciding what to do. Wheel feedback cannot measure position errors caused by slip.

## Ask Ollama to choose one action

Start Ollama on the model computer. Run `ollama list` and replace `YOUR_VISION_MODEL` below with the full name of an installed model that accepts images and supports structured output.

```sh
python ai_vision.py --url http://192.168.1.248:8080 --model YOUR_VISION_MODEL "Can I move forward 5 cm? Wait if the view is unclear."
```

The program sends one JPEG and prints `Selected action`. The choices are wait, forward, backward, left, and right. The default run previews the decision. Add `--execute` to carry it out once and exit. A straight step is 5 cm by default, and each turn is 15°.

```sh
python ai_vision.py --url http://192.168.1.248:8080 --model YOUR_VISION_MODEL --execute "Turn left one step if there is room. Otherwise wait."
```

Ollama listens on `http://127.0.0.1:11434` by default. Use `--ollama` for a different address. The client posts the base64-encoded JPEG to `/api/chat` and uses a JSON Schema to specify the possible actions. Someone or something can move after the frame is captured. [Ollama vision](https://docs.ollama.com/capabilities/vision) · [Structured outputs](https://docs.ollama.com/capabilities/structured-outputs)

### Connect your own program

Import `RobotTools` from `ai_client.py` to use the same controls in another program or model framework. It depends on aiohttp. Register the methods you need as model tools. Pass the JPEG bytes to your model in the format it expects. Each motion method sends heartbeats and waits for the action to end.

| Python call | Result or action |
| --- | --- |
| `await robot.frame()` | Latest JPEG bytes |
| `await robot.status()` | Connection, owner, wheel feedback, tilt and voltage |
| `await robot.move(distance_m)` | Relative straight-line motion in meters |
| `await robot.turn(degrees)` | Relative turn in place in degrees |
| `await robot.stop()` | Interrupt the current AI action, including from a separate task or process |

```python
import asyncio
import aiohttp
from ai_client import RobotTools

async def main():
    async with aiohttp.ClientSession() as session:
        robot = RobotTools(session, "http://192.168.1.248:8080")
        frame = await robot.frame()
        print(len(frame), await robot.status())

asyncio.run(main())
```

### Observe the scene during a sequence of moves

Use the current `ai_vision.py` and `ai_client.py` on the model computer with the existing host service. Select **View only (allow AI control)** in the driving page. This example runs for up to ten minutes with the locally installed model named in the command.

```sh
python ai_vision.py --url http://192.168.1.248:8080 --model qwen3.5:4b --roam --minutes 10 --execute "Explore the room. Move forward only when the path is clear. Look before turning."
```

- Omit `--execute` to preview successive decisions. Omit `--minutes` to continue until interrupted. The time limit includes inference and movement. Press Ctrl+C in the terminal to end the entire session, including while the model is thinking.
- Each decision starts with a fresh frame. In roaming mode a straight step defaults to 0.15 m and each turn is 15°. Use `--step-m 0.10` for 10 cm steps. After `wait`, the client takes a new image one second later. It plans another move only after `completed`, so CAN's `ended_unconfirmed` ends the session.
- Once an action enters `running`, the client maintains its heartbeat and asks the model to inspect new frames. A `stop` decision interrupts the action and ends the session. After `continue`, the client takes another frame. If the move finishes first, planning resumes from a new image.
- A short move can finish before local inference completes. Try roaming on a supervised level floor away from steps. Use **Hard stop** to interrupt an active move and Ctrl+C to stop the program between moves.

### See model output in the terminal

Add `--show-thinking` to request streaming `message.thinking` output from a model that supports it. The terminal prints `Planning from the latest camera frame...` before a decision and `Checking the view during motion...` during a move. Text after `Model thinking:` arrives as Ollama streams it. Models that omit thinking output still show the phase and final action. [Ollama thinking](https://docs.ollama.com/capabilities/thinking)

Only a validated action in the final response can move the chassis. If the response is empty, invalid, or incomplete during planning, the chassis stays stationary while the client retries once with a new frame and requests a direct decision. A second invalid response ends the run with an explanation. An invalid in-motion decision interrupts the move and ends the session.

## HTTP and WebSocket reference

| Endpoint | Use |
| --- | --- |
| `GET /api/ai/status` | Cached state. The owner is null, `web`, or `ai`. Unknown tilt, voltage, and chassis state are null. |
| `GET /api/ai/frame.jpg` | Latest JPEG. The header `X-Frame-Monotonic-Ms` is a timestamp in milliseconds on the Pi's monotonic clock, useful for identifying repeated frames. |
| `GET /api/ai/stream.mjpg` | Multipart MJPEG at up to about 10 fps, sharing the camera with browser WebRTC. OpenCV can read it with `VideoCapture(url)`. |
| `WS /api/ai/control` | One relative move per connection. Send the action first, then heartbeat or stop messages. |
| `POST /api/ai/stop` | Post the JSON object `{}` to interrupt the active AI move. Returns `stop_requested` or `no_ai_action`. The CLI equivalent is `python ai_client.py --url http://192.168.1.248:8080 stop`. |

Open `ws://192.168.1.248:8080/api/ai/control` and send one of these JSON text messages.

```json
{"op":"move","distance_m":0.05,"speed_mps":0.05,"accel_mps2":0.2,"timeout_s":15}
```

```json
{"op":"turn","degrees":-15,"speed_mps":0.05,"accel_mps2":0.2,"timeout_s":15}
```

| Parameter | Accepted range | Default |
| --- | --- | --- |
| Distance | −32.768 to 32.767 m, minimum magnitude 0.001 m | Required for a move |
| Angle | −327.68 to 327.67°, minimum magnitude 0.01° | Required for a turn |
| Wheel speed | 0.005 to 0.50 m/s, subject to the configured chassis limit | 0.05 m/s or the known limit, whichever is lower |
| Acceleration | 0.01 to 2.54 m/s² | 0.2 m/s² |
| Action timeout | 0.1 to 120 s | 30 s |

1. An initial `queued` reply means the host accepted the request. Send `{"op":"ping"}` about every 100 ms and read the reply. State changes to `running` when the chassis accepts the target. A short action may finish between polls.
2. The terminal states are `completed`, `ended_unconfirmed`, and `interrupted`. The service releases control, requests a hard stop and waits for disabled feedback before allowing the next driver. Sending `{"op":"stop"}` or closing the connection also requests a stop. Verify physical standstill separately.
3. The service interrupts an action if the heartbeat lapses for 750 ms or the action deadline expires. Status and image requests do not renew the heartbeat. Read frames during inference and open the control connection after the decision. The service allows one controller at a time and does not queue subsequent moves.
4. Check the request on `invalid`, check chassis and wheel feedback on `unavailable`, and check control ownership or handover on `busy`. If the link fails or an acknowledgment or result is missing, observe the chassis. Repeating a relative move can execute it twice.

## USB CDC and CAN motion commands

| Requested motion | Native USB CDC JSON | Classic CAN |
| --- | --- | --- |
| Forward 5 cm | `{"T":805,"distance":0.05,"speed":0.05,"accel_mps2":0.2}` | Op 5, signed 16-bit target in millimeters |
| Counterclockwise 15° | `{"T":806,"degrees":15,"speed":0.05,"accel_mps2":0.2}` | Op 6, signed 16-bit target in hundredths of a degree |

The firmware runs position control on both links. CAN uses 500 kbit/s, 11-bit standard IDs, and eight-byte requests. An acknowledgment for op 5 or 6 means the chassis accepted the command. Op 8 reports drive enable and wheel feedback, but omits state and remaining distance. Use USB CDC when you need an explicit completion report. Native USB JSON also supports a wider target range. While the host service is running, use its API so that only one program owns the serial port or CAN control link. [Chassis protocol reference](../../docs/LYO_D42_API.md)

## Troubleshooting

- **Image request returns HTTP 503.** Check the live video and the `camera` field in status. If the camera is disconnected or the newest frame is at least one second old, image requests fail and an active MJPEG stream closes. Request a new frame or reconnect the stream after recovery.
- **An action returns busy.** Switch other open driving pages to **View only** or close them. Wait for the hard stop to complete before requesting a new action.
- **An action returns interrupted.** Read `detail` and check the Pi's log with `journalctl -u lyo-d42-teleop -n 30 --no-pager`. Check the heartbeat, deadline, and wheel feedback. The default firmware watchdog is three seconds. A custom shorter timeout must allow for bus round-trip time.
- **The model sees the scene but the chassis stays still.** Check whether the command includes `--execute` and whether the selected action was `wait`. Test the motion link separately with the distance command above.
