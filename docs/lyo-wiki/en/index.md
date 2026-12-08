# Lyo-D42 mobile chassis guide

![Lyo-D42 mobile chassis with two top mounting rails](assets/MAIN.webp)

For your first test, connect your phone to the chassis access point. Raise the drive wheels, open the driving page, and check that both wheels turn slowly and stop. [Test chassis movement with your phone](quickstart.md)

To write your own control program, use a computer or onboard SBC as the host. Connect over USB CDC or CAN and start with the [host examples](examples.md).

## Get help with troubleshooting or development

Download the [full project source](assets/Lyo-D42-1.0.0-source.zip), extract it, and open the folder containing `AGENTS.md` in your AI coding tool. Try asking, “Read AGENTS.md first. I connected the chassis over USB. How can I tell whether my computer is receiving status from both wheels?” For an error, include your operating system, connection, command, and error message. To extend an example, try the browser controller in the [AI development guide](ai.md).

## What equipment do I have?

| Equipment and goal | Connection | What you can do |
| --- | --- | --- |
| Phone or laptop for the first test | Join the chassis Wi-Fi access point (AP) | [Open the driving page and test movement and stopping](quickstart.md) |
| A nearby router for LAN testing | Join its 2.4 GHz Wi-Fi in station mode (STA) | [Drive the chassis from a device on the same LAN](wifi.md) |
| Computer or SBC with a USB port | Connect a data cable to the chassis USB port | [Read status and control the chassis in Python](usb-cdc.md) |
| Linux host with a CAN interface | Connect a CAN adapter or onboard transceiver to the chassis | [Verify a reply and test movement](can.md) |
| Host and USB camera for driving with video | Connect the camera to the host, then connect the host to the chassis over USB CDC or CAN | [Run teleop_example to drive from a browser with live video](teleop-example.md) |

Connect directly to the chassis access point for a bench test. If you have a router, put the chassis and your phone or computer on the same LAN to reach the driving page. The two 20-series rails accept mounts for a host, cameras, sensors, or LiDAR. With the chassis battery installed, equipment rated for the full 15–21 V range can draw power from the top power contacts. If the host needs a regulated supply, size a DC–DC converter for its input voltage and peak load. To switch the chassis on and off remotely, remove the battery and connect a remotely controlled supply to the top power contacts. See [Switch the chassis on and off with an external supply](hardware.md#external-power).

For chassis dimensions, mounting drawings, and downloads, see [Mechanical integration](mechanical.md). To write a program or find the SDKs, see [Host development](host.md). For help with faults, see [Troubleshooting](faq.md).
