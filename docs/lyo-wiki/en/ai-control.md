# Drive with a local vision model

The previous example lets you drive with a keyboard or joystick. The same camera and host can give a local model a view of the scene and let it choose one action: move forward, reverse, turn, or wait. Your own program can also read the camera and chassis status and request a move by distance or a turn by angle.

## Preview the model's choice

1. [Start the visual control service](teleop-example.md#start-server). Check that the browser shows live video and the USB CDC or CAN connection is ready. Raise both drive wheels. Select **View only (allow AI control)** in any open driving page to release control to the example.
2. Install and start Ollama on the computer that will run the model. You can use the chassis host or another computer on the same trusted LAN. Download the vision model used in this example. [Download Ollama](https://ollama.com/download) · [Model details](https://ollama.com/library/qwen3.5:4b)

    ```sh
    ollama pull qwen3.5:4b
    ```

3. Extract the [examples and SDK](assets/lyo-d42-examples.zip) on the model computer and open a terminal in `examples/teleop_example/`. Use Python 3.11 or later for the following commands. If the chassis host is a separate computer, replace `127.0.0.1:8080` throughout with its LAN address and port.

    ```sh
    python -m pip install "aiohttp>=3.12.14,<4"
    python ai_client.py --url http://127.0.0.1:8080 status
    python ai_client.py --url http://127.0.0.1:8080 frame latest.jpg
    ```

    Check that `ready`, `camera`, and each wheel's `valid` field are `true`, with `owner` set to `null`. Open `latest.jpg` to see a recent camera frame.

4. Ask the model to choose an action from a fresh frame. The terminal prints `Selected action` while the chassis stays still.

    ```sh
    python ai_vision.py --url http://127.0.0.1:8080 --model qwen3.5:4b "Move forward if there is room ahead. Wait if the view is unclear."
    ```

## Execute one step

Keep the wheels raised and run the command again with `--execute`. The program takes a new picture and executes the newly selected action. A forward or backward step defaults to 5 cm and a turn to 15°. If the model selects `wait`, the chassis stays still.

```sh
python ai_vision.py --url http://127.0.0.1:8080 --model qwen3.5:4b --execute "Move forward if there is room ahead. Wait if the view is unclear."
```

Use **Hard stop** in the browser to interrupt an active move. USB CDC can report `completed`. Over CAN, `ended_unconfirmed` means the drive has been disabled, but the feedback does not include the reason. Check the scene and chassis position before deciding on another move.

## Connect your own program

Import `RobotTools` from `ai_client.py` to get a frame, read status, move by distance, turn by angle, or stop. Other languages can use HTTP to fetch a JPEG, a video stream, or chassis status, and WebSocket to request motion. The host service handles the wired connection to the chassis.

In the download, open `examples/teleop_example/` for the full API, return values, and continuous observation example. [AI_CONTROL.md (English)](https://github.com/LygionOrganization/lyo-d42/blob/main/examples/teleop_example/AI_CONTROL.md) · [AI_CONTROL_cn.md (Chinese)](https://github.com/LygionOrganization/lyo-d42/blob/main/examples/teleop_example/AI_CONTROL_cn.md)
