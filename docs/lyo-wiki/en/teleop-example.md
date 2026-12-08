# Real-time visual control from a host computer: complete example

`teleop_example` captures video from a USB camera on the host and streams it to a browser over WebRTC. Watch the live feed while driving with a keyboard or touch joystick. The host exchanges commands and feedback with the chassis over USB CDC or CAN.

## Before you start

- Gather a Lyo-D42, a compatible battery, a stand that lifts both drive wheels, and a USB camera. Plug the camera into the host. A computer, Jetson, RK-based SBC, or Raspberry Pi can act as the host if it can run Python 3.11 or later and install the example dependencies.
- For USB CDC, use a host USB port and a Type-C data cable. For CAN, use an onboard CAN interface with a transceiver or a compatible adapter. The CAN steps below use Linux SocketCAN.
- Connect the host and your phone or computer to the same trusted LAN. You can open the controls from the host itself or another device. Keep the service on the trusted LAN.
- Extract the [examples and SDK](assets/lyo-d42-examples.zip). If you already downloaded or cloned the full project from [GitHub](https://github.com/LygionOrganization/lyo-d42), use that copy. In either case, keep `examples/teleop_example/` and `sdk/python/` in their original locations.

## 1. Connect over USB CDC { #usb-cdc }

1. Power the host separately, fit the chassis battery, and lift both drive wheels. Connect a data cable to the chassis Type-C port marked **USB**. Unplug and reconnect it to identify the matching COM port on Windows or, typically, `/dev/ttyACM*` on Linux. See [USB CDC setup](usb-cdc.md).
2. Plug the USB camera into the host and confirm the OS detects it. [Start the service](#start-server), then choose the corresponding **USB-CDC** port under **Transport**.

The photos show a Raspberry Pi 5 setup with a separate DC–DC converter for the Pi. Check [Power and interfaces](hardware.md) before powering an onboard computer from the chassis.

![Front of the USB CDC setup, with a camera and display mounted on an extrusion frame](assets/USB_01.webp)
![Rear of the USB CDC setup, showing the camera, Raspberry Pi 5, power converter, and USB data cable](assets/USB_02.webp)

## 2. Connect over CAN { #can }

On a general-purpose Linux host, follow the [CAN guide](can.md) to connect H/L, set **500 kbit/s**, and verify a reply. [Start the service](#start-server) and select the wired CAN interface under **Transport**.

### Raspberry Pi 5 and Waveshare 2-CH CAN HAT+ { #raspberry-pi-can }

This setup uses a Raspberry Pi 5 with 64-bit Raspberry Pi OS and a Waveshare 2-CH CAN HAT+ with factory SPI and interrupt settings. The CAN 2+2 harness carries battery power and CAN signals. The display is optional. You can also operate the chassis from a phone or computer on the LAN.

![Front of the CAN setup, with a camera and display mounted on an extrusion frame](assets/CAN_01.webp)
![Rear of the CAN setup, showing the Raspberry Pi 5, CAN HAT+, and combined power and CAN harness](assets/CAN_02.webp)

1. With both devices off, mount the HAT+ on standoffs and check clearance between its underside and the Pi's metal connector housings. Set the HAT+ logic level to **3.3 V** and the chassis selector to **CAN**.
2. Check each wire against its contact label. The mating and wire-side views are mirrored. Check H/L continuity with power off. If the chassis and HAT+ are the two bus ends, fit one 120 Ω terminator at each end. On the HAT+, enable termination for the connected channel only. With all power removed, expect about 60 Ω across H/L.

    | Chassis CAN 2+2 harness | HAT+ terminal |
    | --- | --- |
    | Battery positive and negative | Wide-voltage input positive and negative |
    | CAN_H and CAN_L | H and L on the same `CAN_0` terminal |

    ![CAN 2+2 harness wiring for power and signals](figures/pi-wiring.svg)

3. Measure the supply pair with a multimeter, confirm polarity, then remove power before securing the wires. The HAT+ accepts **7–36 V DC** and can power the board and the Pi. Check that the chassis output, harness, and HAT+ can support startup peaks and sustained loads from the Pi and its peripherals. Keep battery positive off the 5 V header, USB, and CAN signal terminals. The HAT+'s `G` is on the isolated CAN side. Use it according to your bus reference design. Use a single power source for the first test. Power up and verify stable boot. If `vcgencmd get_throttled` reports undervoltage, check the supply first. [Waveshare hardware reference](https://www.waveshare.com/wiki/2-CH_CAN_HAT%2B)
4. Run the command below from `examples/teleop_example/`. It installs and starts the boot service and configures the two MCP2515 controllers on SPI1 for the HAT+ factory settings. Run `sudo reboot` after the first boot configuration change.

    ```sh
    sudo bash setup.sh install --can-hat
    ```

5. After reboot, check the interfaces and the service. The board's `CAN_0` uses the device path ending in `spi1.1`. `CAN_1` maps to `spi1.2`. Check your Pi for the assigned `can0` or `can1` name. The boot service sets those HAT+ interfaces to 500 kbit/s.

    ```sh
    ip -brief link
    for dev in /sys/class/net/can*; do [ -e "$dev" ] && echo "$dev -> $(readlink -f "$dev/device")"; done
    systemctl is-active lyo-d42-teleop
    hostname -I
    ```

    Look for the matching SPI path and an `active` service. Open `http://<host-ip>:8080/` using the Pi's LAN address from the output. Select the interface under **Transport**, wait for the chassis to be ready, and [verify video and motion](#verify).

#### Check the HAT+ boot configuration { #hat-config }

The installer adds the lines below to the active `config.txt`. If the HAT+ uses different chip selects or interrupt pins, match the settings to your board. After changing the configuration, reboot and check the SPI paths again. [Raspberry Pi boot configuration](https://www.raspberrypi.com/documentation/computers/config_txt.html)

```ini
dtparam=spi=on
dtoverlay=i2c0
dtoverlay=spi1-3cs
dtoverlay=mcp2515,spi1-1,oscillator=16000000,interrupt=22
dtoverlay=mcp2515,spi1-2,oscillator=16000000,interrupt=13
```

## 3. Start the service { #start-server }

Open a terminal in `examples/teleop_example/`. The following commands create a virtual environment, install the dependencies and local Python SDK, then start the server. If the Pi boot service is running, go directly to [verification](#verify). To run manually on that Pi, first disable the service with `sudo bash setup.sh disable`.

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

The terminal should show the server listening on port `8080`. From the host, open `http://127.0.0.1:8080/`. From another device, use the host's LAN IP.

If detection picks the wrong device, append `--usb-port COM5`, `--usb-port /dev/ttyACM0`, or `--can-channel can0` after `server.py`, substituting your actual port. Use `--camera 1` to specify a camera index, or `--camera /dev/video0` to specify a device path on Linux. Run with `--help` for all options. For a USB CDC boot service on Raspberry Pi OS, run `sudo bash setup.sh install`.

## 4. Verify video and motion { #verify }

1. Keep both drive wheels raised. Exit the chassis's built-in driving page and close other chassis control programs. Open the example's page and confirm that **WebRTC connected** appears and the camera feed updates.
2. Under **Transport**, select the wired USB-CDC or CAN interface. Wait for **Chassis ready** or **Ready to drive**. Keep the page in the foreground, clear **View only**, and set **Wheel speed** to about **0.03 m/s**.
3. Briefly press W or the up arrow, or nudge the joystick on a phone. Watch both wheels turn forward, then release the input and confirm both stop. Test a low-speed turn and **Hard stop** (Esc) while the wheels are still raised. If the wheels keep moving, cut chassis power before troubleshooting.
4. Set the chassis down in a clear, level area. Keep the chassis within sight and the power switch within reach. Drive a short distance at low speed while watching the live feed. Release the controls and stop if the video freezes, the connection becomes unreliable, or you lose sight of the chassis.

When you select a wired connection, the example attempts to temporarily disable the chassis's own Wi-Fi and ESP-NOW to prevent competing control. The chassis restores its saved wireless settings on reboot. Connect the browser to the host's LAN. See [wireless shutdown](wifi.md).

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| The page opens on the host but not on the phone, or WebRTC fails to connect | Check the host IP, firewall, and client isolation on the router. Retry on the same trusted LAN. |
| `No camera signal` | Check camera permissions and close other applications using it. Specify the camera index or device path and restart the server. |
| USB-CDC is missing or access is denied | Check the Type-C port marked **USB**, the data cable, and the OS port list. Close programs holding the port and check serial permissions for the user running the service. |
| No CAN interfaces after HAT+ installation | Check that the HAT+ is seated and the 3.3 V jumper is set. Check the active `/boot/firmware/config.txt` (or `/boot/config.txt`) and look for MCP2515 initialization in `sudo dmesg`. |
| CAN is present but the chassis is unavailable | Check the SPI device path, 500 kbit/s bit rate, chassis power, CAN selector, H/L, and termination. Confirm a read-only reply using the [CAN guide](can.md). |
| The Pi service fails to start | Run `journalctl -u lyo-d42-teleop -n 30 --no-pager`. Check for another process holding port 8080, the camera, or the serial port. |

## Build your own host application

In the [example source](https://github.com/LygionOrganization/lyo-d42/tree/main/examples/teleop_example), `server.py` serves the page and establishes WebRTC, `camera.py` captures video, `chassis.py` manages wired connections and controls, and `web/` contains the browser interface. All project code is open source. Follow the repository's licenses when modifying or distributing it.

An AI coding tool can trace browser input through the SDK and help you add a read-only dashboard or a camera view. When adding movement, retain single-controller ownership, stopping on stale input, rearming after reconnect, and the hard-stop path. Repeat the raised-wheel test after changing motion logic. See [AI-assisted development](ai.md) and the [Python SDK](python-libraries.md).

To drive from a program using the same setup, try [driving with a local vision model](ai-control.md).
