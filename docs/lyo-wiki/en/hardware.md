# Power and interfaces

## Choose a chassis battery

Lyo-D42 uses the standard DEWALT slide-on battery interface. Use a genuine or third-party pack with matching dimensions, polarity, and voltage. The chassis takes a 5S lithium-ion pack with a **15–21 V** operating range. Packs that fit the bay can be marked 18 V nominal, commonly in Europe and Australia, or 20 V MAX, commonly in the US. [DEWALT battery and charger manual](https://www.dewalt.com/GLOBALBOM/QU/DCW200B/2/Instruction_Manual/EN/N736731_DCW200.pdf#page=44)

| Supported case | Example models |
| --- | --- |
| Slim, single-layer 5-cell pack (5S1P) | DCB201 (1.5 Ah), DCB203 (2.0 Ah) |
| Standard, two-layer 10-cell pack (5S2P) | DCB200 (3.0 Ah), DCB204 (4.0 Ah), DCB205 (5.0 Ah) |

Check third-party packs against the physical case dimensions. Oversized packs such as DCB206, DCB208, and DCB209, thicker 15-cell packs, and extended 60 V FLEXVOLT packs do not fit the bay.

![Comparison of DEWALT-style slide-on battery cases](assets/BATTERY.webp)

![Rear of the chassis with a slim 5-cell battery](assets/BACK_5S1P.webp)
![Rear of the chassis with a standard 10-cell battery](assets/BACK_5S2P.webp)

### Purchase and charging examples

- [Third-party Tmall listing](https://detail.tmall.com/item.htm?id=1045270972819). Choose the DEWALT-compatible 10-cell 4.0 Ah or 5-cell 2.0 Ah option.
- [DEWALT DCB205 on Amazon](https://www.amazon.com/dp/B00KWRM5Z4). Choose the 20V MAX 5 Ah option.
- [Third-party slide-on pack on Amazon](https://www.amazon.com/dp/B0HGKKDXRW). This pack fits the chassis and supplies the required voltage.
- [Third-party USB-C rechargeable pack on Taobao](https://item.taobao.com/item.htm?id=945850278960&skuId=6018592118631). Look for the 10-cell DEWALT DCB200 Type-C option labeled `6.0A`.

Supply a charger rated for the battery model you purchase. If the pack has a USB-C charging input, you can use a phone or laptop charger that meets the battery maker's charging protocol and power requirements. Confirm the listing specifications and option before ordering.

If the pack supports charging through its positive and negative terminals with a **21 V charger**, you can leave it in the chassis. Connect a charger specified for that pack to the power contacts on the top CAN 2+2 connector, matching polarity. These contacts connect to the battery bay, so the chassis also turns on when the charger supplies power.

## Power equipment mounted on the chassis

The top CAN 2+2, TTL, and RS485 connectors share a power rail. When the chassis runs on its battery, their positive and negative power contacts supply battery voltage directly (**15–21 V**). Equipment that accepts this full range can draw power directly from the contacts. Use a suitable DC–DC converter for equipment that needs a regulated input. Allow for the startup peak and sustained load of the equipment and its peripherals, then verify operation under load.

| Setup | Power | Data |
| --- | --- | --- |
| Computer with its own supply | Power the computer separately and fit a chassis battery | Connect a data cable to the native Type-C USB port |
| Onboard computer with a regulated input | Connect the top power contacts to a suitable DC–DC converter and then to the host's power input | USB CDC or CAN |
| Onboard computer with a wide-voltage input | Check voltage range, current capacity, and polarity before using its designated wide-voltage input | USB CDC or CAN |
| Raspberry Pi 5 and Waveshare 2-CH CAN HAT+ | Connect the CAN 2+2 power contacts to the HAT+ wide-voltage input. The HAT+ powers the Pi. | Connect H/L from the same harness to one HAT+ CAN channel. See the [wiring example](teleop-example.md#raspberry-pi-can). |

With both devices off, identify the supply and signal contacts and check the harness for continuity and polarity. Insulate unused power contacts individually when connecting only the data signals. Keep battery positive off the Pi's 5 V/GPIO, USB 5 V, and CAN signal terminals.

## Switch the chassis on and off with an external supply { #external-power }

1. **Remove the chassis battery and switch off the external supply output.** The top power contacts connect directly to the battery bay. Leave the bay empty when using external power.
2. **Check the voltage.** Use a **9–26 V DC supply**. The top CAN 2+2, TTL and RS485 connectors share one power rail. Choose a voltage within the input range of every peripheral on that rail.
3. **Connect the power leads.** Check polarity against the [top connector diagram](#top-interfaces). Connect positive to positive and negative to negative. Prefer the **XT30 power contacts on the CAN 2+2 connector**. The TTL and RS485 power contacts can also supply the chassis, but the XT30 contacts can carry more current.
4. **Switch the supply output on or off.** Turning the output on starts the chassis automatically, without pressing its power button. Turning the output off cuts chassis power. A DC supply with a remotely switched output lets you do both remotely.

![External battery wired to the top power contacts with the chassis battery bay empty](figures/external-power.webp)

## Identify the top interfaces { #top-interfaces }

![Lyo-D42 top TTL, RS485, CAN, UART, and USB CDC ports](assets/TOP_INTERFACES.webp)

| Label | Connector and use |
| --- | --- |
| **TTL** | Two 5264-3P connectors. Each carries single-wire TTL and power for bus devices. |
| **RS485** | XH2.54-4P with RS485 A/B and power. RS485 and TTL share the same UART pins on the control board. |
| **CAN** | CAN 2+2 with CAN_H / CAN_L and XT30 power contacts. Use it to control the chassis from a host over CAN. |
| **UART** | Type-C connector for UART0 firmware flashing. |
| **USB** | Native ESP32-S3 Type-C USB port for USB CDC communication and chassis control. |

Feetech SMS and HLS servos connected over TTL share the bus with the drive wheels. For a longer cable run, connect an `RS485-TTL_Power_Bridge` over RS485 and attach the TTL devices to the bridge. Check each device's supply voltage before connecting it.

After wiring, [read status over USB](usb-cdc.md) or [read status over CAN](can.md). The internal left and right wheel IDs are 42 and 41. A CAN host queries the chassis node, which defaults to 1.

## Control board resources

| Resource | Configuration |
| --- | --- |
| Motor bus | UART1, TX4 / RX5, 1 Mbit/s. Shared by TTL and RS485. |
| Flashing port | UART0 through Type-C UART. |
| CAN | TX14 / RX13, 500 kbit/s. |
| OLED | 128 × 32, I²C SDA6 / SCL7, address `0x3C`. |
| IMU | QMI8658A six-axis accelerometer and gyroscope, I²C SDA6 / SCL7. The driver probes `0x6A` then `0x6B`. |
| Spotlight | GPIO21, 20 kHz PWM. |

To test the control board's IMU, CAN, or other peripherals, use the [standalone Arduino examples](arduino-examples.md). Have the [firmware recovery package](development.md#restore-firmware) ready before uploading a standalone example.
