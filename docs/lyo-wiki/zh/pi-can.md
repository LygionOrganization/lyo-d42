# 用一条 CAN 2+2 线束连接树莓派

本例使用 **Raspberry Pi 4B、Raspberry Pi OS Bookworm 和微雪 2-CH CAN HAT+**。扩展板采用出厂的 SPI 和中断设置。准备 Lyo-D42、配套 5S 电池、各触点定义明确的 CAN 2+2 线束、铜柱和万用表。其他 SPI CAN 模块也可沿用 [SocketCAN 流程](can.md)，接线、供电及设备树配置按模块资料核对。

## 1. 分清同一线束上的两条路径

![CAN 2+2 的四根线如何分别接到 HAT+ 的宽压输入与 CAN_0](figures/pi-wiring.svg)

| 从底盘线束出发 | 到 HAT+ 的哪个端子 | 接通前怎样确认 |
| --- | --- | --- |
| 电池正极 | 外部宽压输入正端 | 用对应版本接口标识识别，量得相对负极的正电压 |
| 电池负极 | 同一宽压输入负端 | 与该线束的电源回路对应 |
| CAN_H | CAN_0 端子的 H | 两端断电，逐线核对 H 的连续性 |
| CAN_L | 同一 CAN_0 端子的 L | 两端断电，逐线核对 L 的连续性 |

这是**按信号名接线的示意图**。插头对接面与焊线面互为镜像。对应硬件版的带视角针位图尚待实物确认；无触点标识的线束应先取得配套定义，不能用线色或本表行序推断针位。HAT+ 的 CAN 侧具有隔离，CAN 端子上的 G 是总线侧参考地。2+2 仅有 H/L 和电源正负四线时按图连接；若系统另设总线参考地，按隔离设计连接 G。勿把 G 当作宽压电源负端或另行短接隔离两侧。[微雪硬件说明](https://www.waveshare.com/wiki/2-CH_CAN_HAT%2B)

1. 断电安装 HAT+ 和铜柱，确保板背与树莓派接口金属壳有间隙。按板上标识选 **3.3 V 逻辑电平**。底盘开关置 CAN；底盘与 HAT+ 是这条总线的两端时，两端各保留一个 120 Ω，HAT+ 只打开所用通道的终端跳线。全部断电检查 H/L 间约 60 Ω。
2. HAT+ 外部输入支持 **DC 7–36 V**，可同时给板和树莓派供电。比对所用电池从最低工作电压到满充的范围；每节满充 4.2 V 的 5S 电池上限为 21 V。先让线束与 HAT+ 分离，量电源对的电压和极性，随后断电锁紧接线。电池正极不可接 5 V 排针、USB 或 H/L。[微雪供电规格](https://www.waveshare.com/product/iot-communication/wired-comm-converter/rs232-rs485-can-dali2/2-ch-can-hat-plus.htm)
3. 按树莓派型号及外设峰值负载核对底盘接口、线束与 HAT+ 板载转换器的持续供电能力。首次按本图单源供电，确认树莓派能稳定启动。接口额定电流和本组合带载数据仍待核实；验机时记录电池电压、外设和 `vcgencmd get_throttled`。若有欠压记录或重启，先处理供电再测通信。

## 2. 让系统识别所用通道

在树莓派终端执行 `sudo raspi-config`，进入 **Interface Options → SPI → Yes**。Bookworm 的启动配置为 `/boot/firmware/config.txt`。在适用于本机的 `[all]` 区域核对以下各行，已有项保留一份。此组合使用厂家默认 SPI1 片选和中断；改过焊盘的板请以实际配置为准。[微雪默认配置](https://www.waveshare.com/wiki/2-CH_CAN_HAT%2B) · [树莓派启动配置](https://www.raspberrypi.com/documentation/computers/config_txt.html)

```ini
dtparam=spi=on
dtoverlay=i2c0
dtoverlay=spi1-3cs
dtoverlay=mcp2515,spi1-1,oscillator=16000000,interrupt=22
dtoverlay=mcp2515,spi1-2,oscillator=16000000,interrupt=13
```

执行 `sudo reboot`。重新登录后运行：

```sh
ip -brief link
sudo dmesg | grep -Ei 'mcp251|spi1'
for dev in /sys/class/net/can*; do [ -e "$dev" ] && echo "$dev -> $(readlink -f "$dev/device")"; done
```

插在板上 **`CAN_0`** 时，使用设备路径以 **`spi1.1`** 结尾的 Linux 接口。`spi1.2` 对应板上 `CAN_1`。Linux 在驱动注册时分配 `can0` 和 `can1`，一次实测中 `CAN_0` 对应 `can1`。接口配置前显示 `DOWN` 属正常现象。

## 3. 从树莓派发出第一次运动指令

回到[通用 CAN 教程](can.md)，将命令中的 can0 换成本机刚识别的接口，位速率设为 **500000**。先运行 candump 和只读请求，收到默认节点的 `581` 及 `181/281/381` 后安装 Python SDK。先运行例程的只读形式，再架空车轮加 `--drive` 完成一秒直行，确认车轮停稳，再读一次状态。

| 现象 | 检查 |
| --- | --- |
| 重启后没有 CAN 接口 | 核对生效的 `config.txt`、HAT 插合和 3.3 V 跳线。仅在 `raspi-config` 启用 SPI 还需添加控制器配置 |
| 找不到 `candump` 或 `cansend` | 安装 `can-utils` |
| 监听窗口只显示 `601` | 在两个终端运行监听和发送，使用同一个 `canX`。核对底盘供电、CAN 档和底盘内部 CAN 线是否接通 |

实机验收还要观察车轮动作及停稳，并检查树莓派带载时供电是否稳定。下一步见 [Linux SPI CAN 例程](linux-spi-can-examples.md)。
