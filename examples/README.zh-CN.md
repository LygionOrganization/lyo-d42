# Lyo-D42 二次开发示例

**[直接 JSON 例程：无需 SDK](python/direct_json/README.zh-CN.md)**

**[简洁 USB CDC / WS 例程](python/README.zh-CN.md)**

[English](README.md)

从下表按任务选择入口，命令均在项目根目录运行。直接 JSON 例程只需 `pyserial`（USB）；SDK 多接口示例为可选入口。

| 需求 | 入口 | 运行行为 |
| --- | --- | --- |
| 通过主控操作外接总线设备 | [外设 JSON 示例](json/README.zh-CN.md) | 查询反馈、修改 ID、发送位置目标 |
| 通过 USB/UART/HTTP/WebSocket/CAN 控制底盘 | [Python SDK 示例](../sdk/python/examples/control.py) / [Rust SDK 示例](../sdk/rust/examples/control.rs) | 默认查询状态，`--drive` 执行 1 秒低速动作 |
| 最简 USB CDC 状态读取 | [serial_status.py](python/serial_status.py) | 只读，不运动 |
| 发送一条 JSON | [json_command.py](python/json_command.py) | 默认 T808 查询；在代码中修改 PORT 和 COMMAND |
| ESP-NOW 配置与聊天 | [espnow_chat.jsonl](json/espnow_chat.jsonl) | 逐行发送，涉及对端和配置保存 |

```sh
python examples/python/serial_status.py
python examples/python/json_command.py
python sdk/python/examples/control.py ws ws://192.168.4.1/ws
cargo run --locked --manifest-path sdk/rust/Cargo.toml --example control -- usb COM7
```

`sdk/` 保存可安装库、库测试和配套多通信接口示例，独立下载 SDK 后也能直接运行示例。`examples/` 保存按任务组织的集成示例与扩展设备资料。`tools/diagnostics/` 保存诊断工具，例如 USB CDC 只读压力测试。

协议细节见 [JSON API](../docs/lyo-wiki/zh/api.md)。持续运动应来自当前有效应用输入，不使用独立心跳线程持续维持过期动作。
