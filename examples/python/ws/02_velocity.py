"""Stream short velocity targets over USB CDC or WebSocket."""
import time
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "direct_json"))

from json_link import JsonLink

TRANSPORT = "ws"  # "usb" for USB CDC, or "ws" for WebSocket.
ADDRESS = "ws://192.168.4.1/ws"   # Linux/SBC: "/dev/ttyACM0". WS: "ws://192.168.4.1/ws".
RUN_MOTION = False  # Change to True after checking the surrounding space.


def main():
    with JsonLink(TRANSPORT, ADDRESS) as link:
        print(link.request({"T": 808, "brief": True, "reliable": True}))
        if not RUN_MOTION:
            print("Set RUN_MOTION = True to run the short movement sequence.")
            return
        # Each row gives duration (s), forward speed (m/s), and left turn rate (rad/s).
        sequence = [(1.0, 0.03, 0), (1.0, -0.03, 0),
                    (0.5, 0, 0.3), (0.5, 0, -0.3), (0.4, 0, 0)]
        try:
            for seconds, v, w in sequence:
                end = time.monotonic() + seconds
                while time.monotonic() < end:
                    link.send({"T": 804, "v": v, "w": w, "accel_mps2": 0.2,
                               "soft_stop": True, "reliable": False})
                    # Each target renews the watchdog (USB default 3 s, WS also 0.5 s).
                    time.sleep(0.1)
        finally:
            link.send({"T": 800})  # Stop on exit, including Ctrl+C.


if __name__ == "__main__":
    main()
