# Lyo-D42 development examples

**[Direct JSON examples — no SDK](python/direct_json/README.md)**

**[Simple USB CDC / WS scripts](python/README.md)**

[简体中文](README.zh-CN.md)

Choose a starting point by task. Run commands from the repository root. Direct JSON examples need only `pyserial` for USB; SDK transport examples are optional.

| Task | Entry point | Behavior |
| --- | --- | --- |
| Control bus devices through the chassis | [Peripheral JSON examples](json/README.md) | Read feedback, change an ID or send a position target |
| Chassis control over USB, UART, HTTP, WebSocket or CAN | [Python SDK example](../sdk/python/examples/control.py) / [Rust SDK example](../sdk/rust/examples/control.rs) | Reads state by default; `--drive` requests a bounded 1-second motion |
| Minimal USB CDC feedback | [serial_status.py](python/serial_status.py) | Read-only |
| One JSON command | [json_command.py](python/json_command.py) | T808 state query by default; edit PORT and COMMAND in the file |
| ESP-NOW setup and chat | [espnow_chat.jsonl](json/espnow_chat.jsonl) | Send one line at a time; peer/settings commands persist |

```sh
python examples/python/serial_status.py
python examples/python/json_command.py
python sdk/python/examples/control.py ws ws://192.168.4.1/ws
cargo run --locked --manifest-path sdk/rust/Cargo.toml --example control -- usb COM7
```

`sdk/` contains the installable libraries, their tests and transport examples. These examples stay inside each SDK so standalone SDK packages remain complete. `examples/` contains task-oriented integration examples and device-specific material. `tools/diagnostics/` contains diagnostic utilities, including the read-only USB CDC load test.

Use [the JSON API](../docs/lyo-wiki/en/api.md) for protocol details. Update motion only from fresh application input; do not keep stale movement alive with an independent heartbeat thread.
