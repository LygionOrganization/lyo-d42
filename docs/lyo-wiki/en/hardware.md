# Hardware and wiring

Before connecting an onboard computer, check the battery's full voltage range. The chassis power contacts expose battery voltage. A 5S pack with cells charged to 4.2 V reaches **21.0 V**. If the computer needs a regulated supply, choose a DC–DC converter for its startup and sustained loads. Verify polarity with power off, then verify the output under load.

| Resource | Configuration |
|---|---|
| Chassis | 214.5 × 197.6 × 86.5 mm, two top 1020 profiles |
| Track / wheel diameter | 159 mm / 69 mm |
| Motor / gearbox | 3,200 steps per motor revolution / ratio 3.7 |
| Wheels | ID42 left, ID41 right. Positive speed means forward for both |
| Motor bus | UART1 TX4/RX5 at 1 Mbps. TTL and device RS485 share this port |
| Host UART | UART0 through Type-C UART at 1 Mbps |
| Native USB | Type-C USB, USB CDC JSON lines |
| CAN | TX14/RX13 at 500 kbit/s. Set the physical selector to CAN |
| OLED | 128 × 32, I²C SDA6/SCL7, address `0x3C` |
| Light | GPIO21, 20 kHz PWM |

Use a compatible battery and check the connector markings. Matching 5S tool batteries are commonly marked 18 V or 20 V. Lower-voltage 3S operation reduces available torque. Keep the logic voltage within the rating of the attached interface.

TTL uses 5264-3P. RS485 uses XH2.54-4P with A/B and power. The CAN 2+2 connection carries both signals and battery power. Identify each contact before wiring and insulate unused power contacts. Use a CAN controller and transceiver, and terminate each end of the bus. See [Raspberry Pi setup](pi-can.md) for a worked power and CAN example.

Expansion devices need unique IDs1–253 excluding 41/42. Standard operation requires ID42/ID41, not ID30 TTL Node. See [USB/UART](usb-cdc.md) and [CAN wiring](can.md).
