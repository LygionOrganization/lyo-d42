# Lyo-D42 双驱移动底盘

二次开发推荐从 [直接 JSON 通信](host.md) 开始：USB CDC 只需 Python + pyserial，WS 例程无需安装底盘 SDK；CAN 控制及 Web 外设通信统一使用 CAN 2.0A 标准帧。


Lyo-D42 基于 ESP32-S3，配备 ID42、ID41 两个步进驱动器，支持手机网页、USB CDC、HTTP、WebSocket 和 CAN 控制。标准底盘无需外接遥控接收机或 TTL Node。

| 使用目标 | 阅读入口 |
| --- | --- |
| 新手，让底盘动起来 | [快速开始与网页控制](quickstart.md) |
| 接线、扩展设备 | [硬件与供电](hardware.md) |
| 产品模型、URDF 与开源下载 | [3D 模型与 URDF 素材](models.md) |
| 复制完整指令、选择高频槽或可靠槽 | [JSON 接口](api.md) · [完整功能指令](json-reference.md) |
| ESP-NOW 对端、聊天与 JSON 控制 | [ESP-NOW 通信](esp-now.md) |
| CAN 接线与协议帧 | [CAN 总线通信](can.md) |
| Python / Rust / ROS2 集成 | [上位机开发](host.md) |
| 修改固件与网页 | [进阶二次开发](development.md) |
| 无法运动、OLED、驻坡 | [故障排查](faq.md) |

本文对应 Lyo-D42 1.0.0 固件。几何参数与默认电流来自项目配置，负载、停车距离和坡面保持能力需按实机验证。

速度硬上限 **0.50 m/s**，默认心跳3秒。新增独立教程：[USB CDC / UART](usb-cdc.md)、[CAN 总线通信](can.md)。下载及 SDK 例程见[上位机开发](host.md)。


[Wi-Fi 辅助调试、关闭无线及会话协议](wifi.md)。
