# Lyo-D42 SDKs

| Language | Library | Transport example | Tests |
| --- | --- | --- | --- |
| Python | [python/lyo_d42](python/lyo_d42) | [control.py](python/examples/control.py) | [python/tests](python/tests) |
| Rust | [rust/src](rust/src) | [control.rs](rust/examples/control.rs) | [rust/tests](rust/tests) |

Install and API instructions: [Python](python/README.md), [Rust](rust/README.md). Both libraries support USB CDC, UART, HTTP, WebSocket and CAN. Examples read status by default and require `--drive` for motion. Protocol test cases live in each SDK's test directory.

Task-oriented integration examples: [English](../examples/README.md) / [中文](../examples/README.zh-CN.md).
