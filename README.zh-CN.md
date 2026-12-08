# Lyo-D42

[English](README.md) | **简体中文**

Lyo-D42 是基于 ESP32-S3 的双步进差速移动底盘，提供网页驾驶、USB CDC、UART、HTTP、WebSocket、CAN 和 Python / Rust SDK。

**固件 1.0.0** · **最高速度 0.50 m/s** · **减速比 3.7**


第一次验机请看[手机 AP 首测](docs/lyo-wiki/zh/quickstart.md)，局域网测试见[STA 设置](docs/lyo-wiki/zh/wifi.md)。标准上位机通过 [USB](docs/lyo-wiki/zh/usb-cdc.md) 或 [CAN](docs/lyo-wiki/zh/can.md) 有线控制；[客户指南](docs/lyo-wiki/zh/index.md)也提供树莓派接线和 [AI 辅助开发](docs/lyo-wiki/zh/ai.md)。

## 功能

- 网页支持中英文切换、摇杆和键盘驾驶；加速度范围 0.01–1 m/s²，射灯亮度每档 20%。
- 支持左右轮速度、车体线速度/角速度、定距和定角控制。
- 柔性停止按设定加速度减速；T800、故障和通信超时直接停车。
- 自动驻坡允许正常驾驶，停止后保持位置；关闭驻坡后停车释放输出。
- 提供轮速、电压、驱动器温度、可选原始电流以及横滚/俯仰反馈。
- ESP-NOW 支持对端管理、文字消息及按 MAC 授权的 JSON 控制。
- 参数保存在 boot.mission，可从网页导入、导出。升级保留已保存的限速等配置。

默认及最高轮速为 **0.50 m/s**，可用 T809 设置更低限速。通用运动心跳默认 3 秒，可配置；网页实时控制另有独立的 500 ms 失联停车保护。查询状态不会续期运动心跳，上电和故障恢复不会自动运动。

## 快速开始

1. 核对供电极性与电机接线，首次调试时架空驱动轮。USB 供电不能驱动电机。
2. 连接默认 Wi-Fi **Robot**，密码 **12345678**；已有网络配置以保存值为准。
3. 浏览器打开 **http://192.168.4.1**，检查左轮 **ID42**、右轮 **ID41** 的反馈。
4. 选择较低速度和加速度，按住摇杆、W/A/S/D 或方向键驾驶，松开停止。F 键开关射灯，空格键急刹。松开空格后重新操作即可继续驾驶。
5. 确认方向、停车与失联保护后，在地面使用。

自动驻坡打开时，停车后保持位置；关闭时释放电机输出。关闭或离开控制页面会释放控制权。可选 OLED 在空闲时读取缓存电压并刷新，不占用实时控制循环。

## 硬件与接口

| 项目 | 参数 |
| --- | --- |
| 控制器 | ESP32-S3，8 MB Flash / 8 MB OPI PSRAM |
| 轮径 / 轮距 | 69 mm / 159 mm |
| 静态承载 | 底盘静止时可达 50 kg |
| 行驶负载参考 | 平整硬地上参考值为 15 kg。实际可用负载取决于坡度、地面材质和平整度。软地毯受压下陷，会增大滚动阻力。 |
| 电机 / 减速器 | 3200 微步/电机圈，减速比 3.7 |
| 驱动器 | 左 ID42，正值前进；右 ID41，负值前进 |
| 电机总线 | UART1 TX4 / RX5，1 Mbps |
| USB CDC | 原生 Type-C USB 上位机接口 |
| 主机 UART | Type-C UART，UART0 JSON，1 Mbps；T604 开启回复 |
| CAN | TX14 / RX13，CAN 2.0A 标准帧，500 kbit/s，物理开关置于 CAN |
| OLED | 可选 128×32，SDA6 / SCL7 |
| 射灯 | GPIO21 PWM |

公开 API 中左右轮均以前进为正，固件完成安装方向换算。总线电源触点输出电池电压，扩展设备需匹配电源与接口标注。

## 上位机 SDK

[简洁 Python 例程：USB CDC / WS](examples/python/README.zh-CN.md)

[仓库例程](examples/README.zh-CN.md) · [Wiki 操作指南](https://wiki.lygion.ai/reference/robots/lyo-d42/examples/)

```sh
python -m pip install "./sdk/python[all]"
python sdk/python/examples/control.py usb COM7
cargo run --locked --manifest-path sdk/rust/Cargo.toml --example control -- http http://192.168.4.1
```

将 COM7 换成实际端口。示例默认只查询状态；添加 `--drive` 才执行 0.03 m/s、1 秒的运动演示并停车。保持一个活动控制源，运动更新应来自当前有效输入；定距、减速和驻坡也需要心跳。

## 文档

- [JSON / CAN API](docs/lyo-wiki/zh/api.md) · [完整指令参考](docs/lyo-wiki/zh/json-reference.md)
- [USB CDC / UART](docs/LYO_D42_USB_CDC.md) · [CAN](docs/LYO_D42_CAN.md) · [Wi-Fi](docs/LYO_D42_WIFI.md)
- [Python SDK](sdk/python/README.md) · [Rust SDK](sdk/rust/README.md)
- [构建与发布](docs/RELEASING.md) · [验证记录](docs/RELEASE_VALIDATION.md)

HTTP 202 表示指令已入队，执行结果按 `rid` 匹配；JSON T800 没有执行 ACK。电流反馈为寄存器原始值，不是校准后的安培。定距/定角依据电机步数，地面精度需要标定。

## 构建与固件下载

在 PlatformIO 打开项目，使用 `esp32-s3-devkitc-1-n8r8` 环境：

```sh
python tools/embed_web.py
pio run
```

修改网页源文件后先重新生成嵌入页面。发行包使用 `python tools/package_download_tool.py` 和 `python tools/package_release.py` 构建，包含固件、源码、Windows 下载工具、两个 SDK 及 SHA256 校验清单。

下载 [Windows 工具](https://wiki.lygion.ai/reference/robots/lyo-d42/assets/Lyo-D42-Download-Tool.exe)，双击 EXE，无需安装 Python。工具校验镜像并由用户选择端口、启动烧录。分区一致时普通更新保留配置，恢复出厂选项擦除全部 Flash。[下载工具说明](tools/download_tool/README.zh-CN.md)。独立应用镜像 `firmware.bin` 的写入地址为 **0x10000**。

## 许可

许可与版权声明见 [LICENSE](LICENSE)、[LICENSE-AGPL](LICENSE-AGPL) 和各依赖随附文件。第三方来源记录见 [UPSTREAM](docs/UPSTREAM.md)。
