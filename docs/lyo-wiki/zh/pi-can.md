# 用一条 CAN 2+2 线束连接树莓派

本例选择 **Raspberry Pi 4B、Raspberry Pi OS Bookworm 和微雪 2-CH CAN HAT+**，扩展板保持出厂 SPI/中断焊盘设置。准备 Lyo-D42、配套 5S 电池、能明确区分四个触点的 CAN 2+2 配套线束、铜柱和万用表。已有 CAN 经验可直接看[通用 CAN 测试](can.md)；想让 AI 帮写程序见[开发提示词](ai.md)。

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
for dev in /sys/class/net/can*; do echo "$dev -> $(readlink -f "$dev/device")"; done
```

找设备路径对应 **spi1.1** 的网络接口，它与本例接线的 **CAN_0** 相对应。另一片控制器在 spi1.2。Linux 分配的 can0/can1 名称可能不同。未出现接口时先检查 HAT 插合、3.3 V 跳线、SPI 与设备树设置。

## 3. 从树莓派发出第一次运动指令

回到[通用 CAN 教程](can.md)，将命令中的 can0 换成本机刚识别的接口，位速率设为 **500000**。先运行 candump 和只读请求，收到默认节点的 `581` 及 `181/281/381` 后安装 Python SDK。先运行例程的只读形式，再架空车轮加 `--drive` 完成一秒直行，确认车轮停稳，再读一次状态。

若接口存在却只有发送帧，先核对所连接的 CAN_0 与 spi1.1 是否对应，再看底盘供电、开关、终端和节点。板上 CAN_0、CAN_1 互测只能验证 HAT 两路间通信。以**收到真实底盘状态、观察到车轮动作并停稳、树莓派带载保持供电**作为整套组合的实机验收。
