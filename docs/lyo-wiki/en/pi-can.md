# Connect a Raspberry Pi with a CAN 2+2 harness

This example uses a Raspberry Pi 4B, Raspberry Pi OS Bookworm, and a Waveshare 2-CH CAN HAT+ with factory SPI and interrupt settings. Other SPI CAN modules can use the same [SocketCAN workflow](can.md). Use the wiring, power supply, and device-tree settings for your module.

## Connect power and CAN

Gather the chassis, its 5S battery, a compatible CAN 2+2 harness with identified contacts, mounting hardware, and a multimeter. With both devices off, seat the HAT+ on the 40-pin header and set the logic jumper to **3.3 V**.

| Chassis harness signal | HAT+ connection |
| --- | --- |
| Battery positive | Positive wide-voltage input |
| Battery negative | Negative wide-voltage input |
| CAN_H | H on `CAN_0` |
| CAN_L | L on `CAN_0` |

Check the pinout against the connector view for your harness. Plug and wire-side views are mirrored. Check H/L continuity with power off. If the chassis and HAT+ are the two ends of the bus, fit one 120 Ω terminator at each end and check for about 60 Ω across H/L with all power removed. Set the chassis selector to CAN.

The HAT+ accepts 7–36 V DC at its wide-voltage input and can power the Pi. Confirm polarity, the battery's full voltage range, and current capacity under load before power-up. Keep battery voltage off the 5 V header, USB, and CAN_H/CAN_L. Where an isolated bus requires a reference ground, use the HAT+ bus-side ground according to the isolation design. [Waveshare hardware reference](https://www.waveshare.com/wiki/2-CH_CAN_HAT%2B)

## Make Linux detect the controller

1. Run `sudo raspi-config`, open **Interface Options → SPI**, and select **Yes**. On Bookworm, check these lines under `[all]` in `/boot/firmware/config.txt`. Keep one copy of each setting. Match the chip selects and interrupt pins to the board if you changed its solder pads.

    ```ini
    dtparam=spi=on
    dtoverlay=i2c0
    dtoverlay=spi1-3cs
    dtoverlay=mcp2515,spi1-1,oscillator=16000000,interrupt=22
    dtoverlay=mcp2515,spi1-2,oscillator=16000000,interrupt=13
    ```

2. Run `sudo reboot`, log in again, and check for both CAN interfaces and successful MCP2515 initialization.

    ```sh
    ip -brief link
    sudo dmesg | grep -Ei 'mcp251|spi1'
    for dev in /sys/class/net/can*; do [ -e "$dev" ] && echo "$dev -> $(readlink -f "$dev/device")"; done
    ```

3. Use the interface whose device path ends in **`spi1.1`** for the board's **`CAN_0`** terminal. `spi1.2` is `CAN_1`. Linux assigns the `can0` and `can1` names at registration. In one tested setup, `CAN_0` appeared as `can1`. An interface can show `DOWN` until you configure and enable it.

## Verify the chassis replies

Follow the [CAN guide](can.md) using the name that maps to `spi1.1`. With node `1`, expect an ACK at `581` and status fragments at `181`, `281`, and `381`. Once the query works, use the [Linux SPI CAN examples](linux-spi-can-examples.md) to read feedback. Support the chassis and lift the drive wheels before running the motion example.

| Symptom | What to check |
| --- | --- |
| No CAN interfaces after reboot | Check the active `config.txt`, HAT+ seating and 3.3 V jumper. `raspi-config` alone does not register the two MCP2515 controllers |
| `candump` or `cansend` is missing | Install `can-utils` |
| Only `601` appears in the capture | Confirm the listener and sender use the same `canX` in separate terminals. Check chassis power, the CAN selector, and continuity through the chassis-side CAN cable |

A full bench check also includes stable Pi power under load and an observed stop after an opt-in motion test.
