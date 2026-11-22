"""Send continuous spotlight brightness through the high-frequency slot."""
import math
import time
from json_link import JsonLink

TRANSPORT = "usb"  # "usb" for USB CDC, or "ws" for WebSocket.
ADDRESS = "COM10"   # Linux/SBC: "/dev/ttyACM0". WS: "ws://192.168.4.1/ws".
PERIOD_S = 3.0


def main():
    with JsonLink(TRANSPORT, ADDRESS) as link:
        started = time.monotonic()
        try:
            while True:
                phase = (time.monotonic() - started) * 2 * math.pi / PERIOD_S
                brightness = (1 - math.cos(phase)) / 2
                # Send only; latest brightness replaces an unexecuted older target.
                link.send({"T": 807, "brightness": brightness, "reliable": False, "reply": False})
                print(brightness)
        except KeyboardInterrupt:
            pass
        finally:
            link.send({"T": 807, "brightness": 0, "reliable": False})


if __name__ == "__main__":
    main()
