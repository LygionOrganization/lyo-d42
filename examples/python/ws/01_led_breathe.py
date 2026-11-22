"""Send continuous spotlight brightness through the high-frequency slot."""
import math
import time
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "direct_json"))

from json_link import JsonLink

TRANSPORT = "ws"  # "usb" for USB CDC, or "ws" for WebSocket.
ADDRESS = "ws://192.168.4.1/ws"   # Linux/SBC: "/dev/ttyACM0". WS: "ws://192.168.4.1/ws".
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
                time.sleep(0.02)  # Target rate: 50 Hz. Replies drain in the background.
        except KeyboardInterrupt:
            pass
        finally:
            link.send({"T": 807, "brightness": 0, "reliable": False})
            time.sleep(0.05)


if __name__ == "__main__":
    main()
