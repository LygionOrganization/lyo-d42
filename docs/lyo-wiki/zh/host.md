# 用上位机开发与下载

上位机如果有 USB 接口，可以用 USB 数据线连接底盘的 Type-C USB 口，参考[用 USB 读状态和控制底盘](usb-cdc.md)进行二次开发。

上位机有 CAN 接口，可以连接底盘的 CAN 2+2 接口，参考[用通用 CAN 接口控制底盘](can.md)进行二次开发。

在 AI 的协助下进行开发，可参考[AI 开发提示词](ai.md)。

| 你想做什么 | 从这里开始 |
| --- | --- |
| 通过电脑或上位机的USB接口控制底盘 | [用 USB 读状态和控制底盘](usb-cdc.md) |
| 已有 SocketCAN，判断 CAN 上是否真的有底盘 | [用通用 CAN 接口控制底盘](can.md) |
| 看着 USB 摄像头实时画面遥控底盘 | [运行 teleop_example，选择 USB CDC 或 CAN](teleop-example.md) |
| 写自己的上位机网页 | [让 AI 生成本地 Web GUI](ai.md#local-gui) |
| 新建 Python 脚本或排查导入失败 | [安装和使用 Python 库](python-libraries.md) |
| 自行组包、使用其他语言 | [JSON 接口](api.md) · [CAN 字节表](can.md#can-frame-reference) |

## 下载哪个包？

第一次用电脑控制底盘，先下载 [Python SDK](assets/Lyo-D42-1.0.0-python-sdk.zip)。解压后，按 [USB 教程](usb-cdc.md)找到电脑上的端口，运行示例读取左右轮状态。如果你用的是 CAN 接口，从 [CAN 接线与状态查询](can.md)开始。

| 我想做什么 | 下载后怎么用 |
| --- | --- |
| 跟着案例做上位机程序 | 下载[例程包](assets/lyo-d42-examples.zip)，解压后按[例程指南](examples.md)选择示例。想用浏览器看画面、开底盘，可直接跟做[上位机实时视觉控制完整案例](teleop-example.md)。 |
| 请 AI 帮我排错，或修改底盘固件 | 下载[完整源码](assets/Lyo-D42-1.0.0-source.zip)，在开发工具里打开含 `AGENTS.md` 和 `platformio.ini` 的文件夹。[AI 提问示例](ai.md) |
| 用 Rust 写控制程序 | 下载 [Rust SDK](assets/Lyo-D42-1.0.0-rust-sdk.zip)，解压后按包内 README 运行状态查询示例。 |
| 重新刷写底盘固件 | Windows 用户下载[自带固件的下载工具](assets/Lyo-D42-1.0.0-download-tool-windows.zip)，按[固件恢复步骤](development.md#restore-firmware)操作。使用其他刷写工具时，下载[固件镜像](assets/Lyo-D42-1.0.0-firmware.zip)。 |

开始控制底盘前，先松开网页摇杆并退出其他驾驶程序。
