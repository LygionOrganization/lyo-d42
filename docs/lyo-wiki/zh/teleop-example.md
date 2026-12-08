# 上位机实时视觉控制完整案例

`teleop_example` 在上位机采集 USB 摄像头画面，通过 WebRTC 传给浏览器。操作者看着实时画面，用键盘或触屏摇杆控制底盘。上位机通过 USB CDC 或 CAN 收发指令与反馈。

## 开始前

- 准备 Lyo-D42、匹配的电池、两轮架空用的支架和一只 USB 摄像头。摄像头接上位机。电脑、Jetson、RK 单板电脑或树莓派均可作为上位机，前提是系统能运行 Python 3.11 或更新版本并安装所需依赖。
- USB CDC 只需上位机有 USB 接口，并准备能传数据的 Type-C 线。走 CAN 时需有带收发器的板载 CAN 接口或兼容的 CAN 适配器。以下以 Linux SocketCAN 为例。
- 将上位机和操作用电脑或手机连到同一个可信的局域网。可以在上位机本机操作，也可从另一台设备打开控制页。将服务留在可信局域网内。
- 下载并解压[例程与 SDK](assets/lyo-d42-examples.zip)。如果已从 [GitHub](https://github.com/LygionOrganization/lyo-d42) 下载或克隆完整项目，可以直接使用其中的例程。两种方式都请保留 `examples/teleop_example/` 和 `sdk/python/` 的原有目录结构。

## 1. 用 USB CDC 连接 { #usb-cdc }

1. 先让上位机使用自身电源，底盘装电池，两轮架空。用数据线连接上位机与底盘上标为 **USB** 的 Type-C 口。插拔后，Windows 应出现对应的 COM 口，Linux 通常出现 `/dev/ttyACM*`。端口识别见 [USB CDC 教程](usb-cdc.md)。
2. 把 USB 摄像头插入上位机，确认系统能识别它。按[启动服务](#start-server)运行例程。底盘有应答时，**Transport** 会列出 **USB-CDC** 端口。

下图是树莓派 5 的 USB 实装参考。图中的树莓派用独立的降压模块供电。随车安装时按[供电与接口](hardware.md)选择供电方案。

![USB CDC 案例正面，摄像头与显示屏装在型材支架上](assets/USB_01.webp)
![USB CDC 案例背面，标出摄像头、树莓派 5、降压模块及 USB 数据线](assets/USB_02.webp)

## 2. 用 CAN 连接 { #can }

通用 Linux 上位机按 [CAN 教程](can.md)接好 H/L、设置 **500 kbit/s** 并确认底盘应答。然后[启动服务](#start-server)。在 **Transport** 里选择接线对应的 CAN 接口。

### 树莓派 5 与微雪 2-CH CAN HAT+ { #raspberry-pi-can }

本例使用 Raspberry Pi 5、64 位 Raspberry Pi OS 和采用出厂 SPI / 中断配置的微雪 2-CH CAN HAT+。CAN 2+2 线束同时引出电池电源和 CAN 信号。屏幕用于就地查看，也可用局域网内的手机或电脑操作。

![CAN 案例正面，摄像头与显示屏装在型材支架上](assets/CAN_01.webp)
![CAN 案例背面，标出树莓派 5、CAN HAT+ 和供电及 CAN 线束](assets/CAN_02.webp)

1. 两端断电，在树莓派上装好 HAT+ 和铜柱，确认板背与接口金属壳有间隙。按板上标识选择 **3.3 V** 逻辑电平，底盘通信选择开关置于 **CAN**。
2. 按触点标识逐线核对。插头对接面与焊线面互为镜像。断电检查 H/L 连续性。底盘与 HAT+ 为总线两端时，各端保留一个 120 Ω 终端，HAT+ 只打开所用通道的终端跳线。全线断电测量 H/L 间应约为 60 Ω。

    | 底盘 CAN 2+2 线束 | HAT+ 接线端 |
    | --- | --- |
    | 电池正极、负极 | 宽压输入正、负端 |
    | CAN_H、CAN_L | 同一个 `CAN_0` 端子的 H、L |

    ![CAN 2+2 线束的电源和信号接线示意](figures/pi-wiring.svg)

3. 用万用表测量电源对，核对极性后断电接线。HAT+ 宽压输入为 **7–36 V DC**，可同时供电给板和树莓派。还需核对底盘接口、线束和 HAT+ 能否承受树莓派及外设的启动峰值和持续负载。电池正极不得接入 5 V 排针、USB 或 CAN 信号端。HAT+ 上的 `G` 属于隔离总线侧，按总线参考地设计使用。首次测试只用一路电源。上电后应看到树莓派稳定启动。若 `vcgencmd get_throttled` 显示欠压，先检查供电。[微雪硬件说明](https://www.waveshare.com/wiki/2-CH_CAN_HAT%2B)
4. 在 `examples/teleop_example/` 目录执行下列命令。脚本安装并启动开机服务，按 HAT+ 的出厂配置启用 SPI1 上的两路 MCP2515。首次修改启动配置后执行 `sudo reboot`。

    ```sh
    sudo bash setup.sh install --can-hat
    ```

5. 重启后核对接口与服务。板上 `CAN_0` 对应以 `spi1.1` 结尾的设备路径，`CAN_1` 对应 `spi1.2`。Linux 分配的 `can0` 或 `can1` 名称以本机结果为准。服务会将 HAT+ 的接口配置为 500 kbit/s。

    ```sh
    ip -brief link
    for dev in /sys/class/net/can*; do [ -e "$dev" ] && echo "$dev -> $(readlink -f "$dev/device")"; done
    systemctl is-active lyo-d42-teleop
    hostname -I
    ```

    预期能看到对应 SPI 路径和服务状态 `active`。用输出中的树莓派局域网 IP 打开 `http://<上位机IP>:8080/`。在 **Transport** 选择刚识别的接口，等底盘就绪，再[测试画面和动作](#verify)。

#### 核对 HAT+ 启动配置 { #hat-config }

安装脚本会在生效的 `config.txt` 中添加以下设置。HAT+ 若改过片选或中断引脚，应按实际硬件调整。修改后重启，再核对 SPI 路径。[树莓派启动配置说明](https://www.raspberrypi.com/documentation/computers/config_txt.html)

```ini
dtparam=spi=on
dtoverlay=i2c0
dtoverlay=spi1-3cs
dtoverlay=mcp2515,spi1-1,oscillator=16000000,interrupt=22
dtoverlay=mcp2515,spi1-2,oscillator=16000000,interrupt=13
```

## 3. 启动服务 { #start-server }

在 `examples/teleop_example/` 打开终端。下列命令创建虚拟环境，安装例程依赖和本地 Python SDK，随后启动服务。开机服务已启动时，可直接[验证画面和动作](#verify)。手动运行前，先用 `sudo bash setup.sh disable` 停用开机服务。

**Windows PowerShell**

```powershell
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt opencv-python-headless "../../sdk/python[serial,can]"
.\.venv\Scripts\python.exe server.py
```

**Linux / macOS**

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt opencv-python-headless "../../sdk/python[serial,can]"
.venv/bin/python server.py
```

启动后终端应显示服务监听在端口 `8080`。上位机本机打开 `http://127.0.0.1:8080/`。另一台设备使用上位机的局域网 IP。

如果自动识别选错设备，可在 `server.py` 后追加 `--usb-port COM5`、`--usb-port /dev/ttyACM0` 或 `--can-channel can0`，以实际端口替换。也可加 `--camera 1` 指定摄像头编号，或在 Linux 用 `--camera /dev/video0` 指定设备路径。用 `--help` 查看全部参数。树莓派 OS 上只用 USB CDC 时，也可执行 `sudo bash setup.sh install` 安装开机服务。

## 4. 验证画面和动作 { #verify }

1. 保持两只驱动轮架空，退出底盘自带网页的驾驶控制，关闭其他底盘控制程序。打开例程网页，确认显示 **WebRTC connected** 且摄像头画面持续更新。
2. 在 **Transport** 选择实际接线的 USB-CDC 或 CAN，选择后，应看到 **Chassis ready** 或 **Ready to drive**。保持网页在前台，取消勾选 **View only**，将 **Wheel speed** 调到约 **0.03 m/s**。
3. 短按 W 或上方向键，手机端可短推摇杆。确认两轮向前转动，松开后确认两轮停稳。再低速试一次转向和 **Hard stop**（键盘 Esc）。如果停不住，切断底盘动力后排查。
4. 把底盘放到空旷的平地上。保持能直接看到并切断底盘电源，边看浏览器画面边短距离低速行驶。若画面冻结、通信异常或失去现场视野，立即松开输入并停车。

选定有线链路后，例程会尝试临时关闭底盘自身的 Wi-Fi 和 ESP-NOW，避免另一条无线链路同时控制底盘。底盘重启后恢复保存的无线设置。操作浏览器应连接上位机所在的局域网。见[无线停用说明](wifi.md)。

## 故障排查

| 现象 | 检查与恢复 |
| --- | --- |
| 本机能开网页，手机打不开或 WebRTC 未连上 | 核对上位机 IP、系统防火墙和路由器的客户端隔离。用同一可信局域网重试。 |
| 显示 `No camera signal` | 检查摄像头是否被其他程序占用、用户是否有权限。指定摄像头编号或设备路径后重启服务。 |
| 找不到 USB-CDC 或提示无权限 | 核对 Type-C **USB** 口、数据线与系统串口列表。关闭占用该端口的程序，检查运行用户的串口权限。 |
| 安装 HAT+ 后没有 CAN 接口 | 核对 HAT+ 插合和 3.3 V 跳线。检查实际生效的 `/boot/firmware/config.txt`（部分系统为 `/boot/config.txt`）和 `sudo dmesg` 的 MCP2515 初始化信息。 |
| CAN 接口存在但底盘未就绪 | 确认选中的接口与 SPI 路径一致、位速率是 500 kbit/s，检查底盘动力、CAN 档、H/L 与终端电阻。按[通用 CAN 教程](can.md)先验证只读应答。 |
| 树莓派服务启动失败 | 看 `journalctl -u lyo-d42-teleop -n 30 --no-pager`，核对是否已有另一实例占用 8080、摄像头或串口。 |

## 用开源代码做自己的上位机程序

从[例程源码](https://github.com/LygionOrganization/lyo-d42/tree/main/examples/teleop_example)入手。`server.py` 提供网页与 WebRTC 连接，`camera.py` 采集视频。`chassis.py` 管理有线接口和控制会话，`web/` 提供浏览器界面。项目代码全部开源，可按仓库的许可说明修改和分发。

用 AI 工具修改例程时，可以先让它解释从网页输入到 SDK 的调用路径，再添加只读状态或摄像头界面。加入运动前，保留单一控制者、过期输入停车、重连后重新授权和硬停流程。用同一套架空步骤回归验证。参见 [AI 开发提示词](ai_cn.md)和 [Python SDK](python-libraries.md)。

想用程序代替键盘驾驶，可以接着试[用本地 AI 看画面、控制底盘](ai-control.md)。
