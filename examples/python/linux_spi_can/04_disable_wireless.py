"""Request temporary Wi-Fi and ESP-NOW shutdown after confirming the CAN link."""

import json
from pathlib import Path
import re
import subprocess
import time

from _socketcan import open_robot, parser


def resolve_channel(channel):
    interfaces = Path("/sys/class/net")
    if not re.fullmatch(r"spi\d+\.\d+", channel):
        if channel in {interface.name for interface in interfaces.iterdir()}:
            return channel
        raise FileNotFoundError(f"Interface {channel} is unavailable")
    for device in interfaces.glob("*/device"):
        if device.resolve().name == channel:
            return device.parent.name
    raise FileNotFoundError(f"No CAN interface for {channel}")


def configure_link(channel):
    link = json.loads(subprocess.check_output(
        ["ip", "-json", "-details", "link", "show", "dev", channel]
    ))[0]
    link_info = link.get("linkinfo", {})
    if link_info.get("info_kind") != "can":
        raise SystemExit(f"{channel} is not a physical CAN interface")
    if "UP" in link["flags"]:
        info = link_info.get("info_data", {})
        bitrate = info.get("bittiming", {}).get("bitrate", info.get("bittiming_bitrate"))
        if bitrate != 500000:
            raise SystemExit(f"{channel} is already up with a different or unknown CAN bitrate")
        return
    subprocess.run(["ip", "link", "set", "dev", channel, "up", "type", "can", "bitrate", "500000"], check=True)


def main():
    cli = parser(__doc__, "Linux CAN interface or SPI address, e.g. can1 or spi1.1")
    cli.add_argument("--wait", type=float, default=0, help="Seconds to wait for startup (0 to 60)")
    cli.add_argument("--configure-link", action="store_true", help="Set a down CAN interface to 500 kbit/s and bring it up")
    args = cli.parse_args()
    if not 0 <= args.wait <= 60:
        cli.error("--wait must be 0 to 60 seconds")

    from can import CanError

    deadline = time.monotonic() + args.wait
    while True:
        try:
            channel = resolve_channel(args.channel)
            if args.configure_link:
                configure_link(channel)
            robot = open_robot(channel, args.node)
        except (OSError, CanError) as error:
            if time.monotonic() >= deadline:
                raise SystemExit(f"CAN interface unavailable: {error}") from error
        else:
            with robot:
                try:
                    robot.status()
                except (TimeoutError, CanError) as error:
                    if time.monotonic() >= deadline:
                        raise SystemExit(f"No chassis status before startup deadline: {error}") from error
                else:
                    try:
                        robot.disable_wifi()
                    except TimeoutError as error:
                        raise SystemExit("No shutdown ACK. Check the chassis radio and the CAN reply.") from error
                    print("Chassis accepted the wireless shutdown request for this boot.")
                    return
        time.sleep(min(0.25, max(0, deadline - time.monotonic())))


if __name__ == "__main__":
    main()
