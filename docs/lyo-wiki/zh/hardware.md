# 供电与接口

## 选择底盘电池

Lyo-D42 使用得伟（DEWALT）标准滑轨式电池接口。可选用尺寸、极性和电压相符的得伟原厂或第三方电池。电池为 5S 锂电，工作电压范围 **15–21 V**。符合尺寸要求的 18 V 标称电池与 20 V MAX 电池可以通用。前者常见于欧版和澳版，后者常见于美版。[得伟电池与充电器说明](https://www.dewalt.com/GLOBALBOM/QU/DCW200B/2/Instruction_Manual/EN/N736731_DCW200.pdf#page=44)

| 电池仓支持的外壳 | 选型参考 |
| --- | --- |
| 5 芯单层薄款（5S1P） | DCB201（1.5 Ah）、DCB203（2.0 Ah） |
| 10 芯双层标准款（5S2P） | DCB200（3.0 Ah）、DCB204（4.0 Ah）、DCB205（5.0 Ah） |

按实物外壳尺寸核对第三方电池。DCB206、DCB208、DCB209 等大尺寸电池，以及加厚的 15 芯三层电池和加长的 60 V FLEXVOLT 电池无法装入。

![得伟滑轨式电池的外壳尺寸对比](assets/BATTERY.webp)

![装入 5 芯薄款电池时的底盘后部](assets/BACK_5S1P.webp)
![装入 10 芯标准款电池时的底盘后部](assets/BACK_5S2P.webp)

### 购买和充电参考

- [天猫第三方电池](https://detail.tmall.com/item.htm?id=1045270972819)，选择「10节4.0AH 适用于得伟款」或「5节2.0AH 适用于得伟款」。
- [Amazon 得伟 DCB205](https://www.amazon.com/dp/B00KWRM5Z4)，选择「20V MAX 5 Ah」。
- [Amazon 第三方滑轨电池](https://www.amazon.com/dp/B0HGKKDXRW)，结构和供电可兼容的第三方电池。
- [淘宝带 Type-C 充电口的第三方电池](https://item.taobao.com/item.htm?id=945850278960&skuId=6018592118631)，参考选项「得伟DCB200 Type-C款10芯 6.0A」。

按购买的电池型号自备匹配的充电器。若电池本身带 USB-C 充电输入，并且手机或笔记本充电器符合电池厂商标明的充电协议和功率要求，可以用现有充电器。下单前确认商品规格及对应选项。

## 给移动底盘的上装供电

底盘顶部接口的电源触点直接引出电池电压（标记为 + - 的引脚）。按 **15–21 V** 核对上位机或降压模块的输入范围，按上位机及外设的启动峰值和持续功耗选型，并验证带载供电。

| 场景 | 供电 | 通信 |
| --- | --- | --- |
| 电脑有独立电源 | 电脑用自身电源，底盘装电池 | 数据线接原生 Type-C USB |
| 随车电脑需要稳压输入 | 顶部电源触点接匹配的 DC–DC 模块，再接上位机的供电口 | USB CDC 或 CAN |
| 随车电脑支持宽压输入 | 确认电压范围、电流余量和极性后，接指定的宽压输入 | USB CDC 或 CAN |
| 树莓派 5 与微雪 2-CH CAN HAT+ | CAN 2+2 电源触点接 HAT+ 宽压输入，再由 HAT+ 给树莓派供电 | 同一线束的 H/L 接 HAT+ 同一路 CAN。见[接线案例](teleop-example.md#raspberry-pi-can)。 |

断电识别供电正负和信号触点，核对线束两端的导通和极性。只接通信时，分别绝缘未使用的供电触点。电池正极不得接树莓派 5 V/GPIO、USB 5 V 或 CAN 信号端。

## 识别顶部接口 { #top-interfaces }

![Lyo-D42 顶部 TTL、RS485、CAN、UART 和 USB CDC 接口](assets/TOP_INTERFACES.webp)

| 标识 | 接口与用途 |
| --- | --- |
| **TTL** | 两个 5264-3P，每个提供单线 TTL 信号和电源，用于扩展 TTL 总线设备。 |
| **RS485** | XH2.54-4P，提供 RS485 A/B 信号和供电。RS485 与 TTL 在控制板上共用串口引脚。 |
| **CAN** | CAN 2+2，提供 CAN_H / CAN_L 和 XT30 电源触点。上位机可通过 CAN 控制底盘。 |
| **UART** | Type-C，连接下载串口 UART0，用于下载固件。 |
| **USB** | Type-C，连接 ESP32-S3 原生 USB，用于 USB CDC 通信和控制底盘。 |

TTL 和 RS485 可以接入多种总线设备。例如，可用 TTL 接飞特 SMS 或 HLS 系列总线舵机，它们接入进来后，与底盘驱动轮公用同一路总线。需要更长走线时，可通过 RS485 接口接入 `RS485-TTL_Power_Bridge`，再连接 TTL 总线设备。连接前核对各外设的供电范围。

接好后先[读取 USB 状态](usb-cdc.md)或[读取 CAN 状态](can.md)。左右轮内部设备 ID 分别为 42 和 41。CAN 上位机查询使用底盘节点号，默认是 1。

## 控制板资源

| 资源 | 配置 |
| --- | --- |
| 电机总线 | UART1，TX4 / RX5，1 Mbit/s。TTL 和 RS485 共用。 |
| 下载串口 | UART0，经 Type-C UART 引出。 |
| CAN | TX14 / RX13，500 kbit/s。 |
| OLED | 128 × 32，I²C SDA6 / SCL7，地址 `0x3C`。 |
| IMU | QMI8658A 六轴加速度计和陀螺仪，I²C SDA6 / SCL7。驱动依次探测 `0x6A`、`0x6B`。 |
| 射灯 | GPIO21，20 kHz PWM。 |

测试控制板上的 IMU、CAN 或其他外设时，可使用 [Arduino 独立例程](arduino-examples.md)。上传独立例程前，先准备[固件恢复包](development.md#restore-firmware)。
