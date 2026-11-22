"""Direct JSON: move +/-5 cm, then turn +/-15 degrees and stop."""
import time
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "direct_json"))

from json_link import DeviceError, JsonLink

TRANSPORT = "ws"  # "usb" for USB CDC, or "ws" for WebSocket.
ADDRESS = "ws://192.168.4.1/ws"   # Linux/SBC: "/dev/ttyACM0". WS: "ws://192.168.4.1/ws".
RUN_MOTION = False  # Change to True after checking the surrounding space.


def wait_until_done(link):
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        # While moving, one missing state reply ends the move within one timeout.
        state = link.request({"T": 808, "reliable": True}, retry_reads=False)["state"]
        if state == "completed":
            return
        if state != "position":
            raise RuntimeError("Movement stopped: " + state)
        try:
            link.request({"T": 810, "reliable": False})  # Queries alone do not renew motion.
        except DeviceError:
            if link.request({"T": 808, "reliable": True}, retry_reads=False)["state"] == "completed":
                return  # Completion can occur just before the heartbeat arrives.
            raise
        time.sleep(0.1)
    raise TimeoutError("Movement exceeded 8 seconds")


def main():
    with JsonLink(TRANSPORT, ADDRESS, timeout=0.3) as link:
        print(link.request({"T": 808, "brief": True, "reliable": True}))
        if not RUN_MOTION:
            print("Set RUN_MOTION = True to run the short movement sequence.")
            return
        try:
            link.send({"T": 800})
            time.sleep(0.5)
            for command in [{"T": 805, "distance": 0.05}, {"T": 805, "distance": -0.05},
                            {"T": 806, "degrees": 15}, {"T": 806, "degrees": -15}]:
                # Position tasks go to the reliable FIFO and are never retried.
                link.request({**command, "speed": 0.03, "accel_mps2": 0.2, "reliable": True})
                wait_until_done(link)
                link.send({"T": 800})
                time.sleep(0.5)
        finally:
            link.send({"T": 800})


if __name__ == "__main__":
    main()
