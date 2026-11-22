"""Use a bounded queue to stream fresh application input to the chassis."""
import queue
import threading
import time

from json_link import JsonLink

TRANSPORT = "usb"  # Or "ws" for a local WebSocket.
ADDRESS = "COM10"  # Linux: "/dev/ttyACM0". WS: "ws://192.168.4.1/ws".
RUN_MOTION = False
INPUT_TIMEOUT = 0.25  # Stop locally if the producer stalls.


def produce(targets, stopped):
    # Replace this sequence with joystick or navigation input.
    # Each row gives duration (s), forward speed (m/s), and turn rate (rad/s).
    sequence = [(1.0, 0.03, 0), (1.0, -0.03, 0),
                (0.5, 0, 0.3), (0.5, 0, -0.3), (0.4, 0, 0)]
    try:
        for seconds, v, w in sequence:
            end = time.monotonic() + seconds
            while time.monotonic() < end:
                targets.put((time.monotonic(), v, w), timeout=INPUT_TIMEOUT)
                if stopped.wait(0.1):
                    return
        targets.put(None, timeout=INPUT_TIMEOUT)  # Sequence finished.
    except queue.Full:
        return  # The sender will stop when input expires.


def stream(link, targets):
    while True:
        try:
            target = targets.get(timeout=INPUT_TIMEOUT)
        except queue.Empty:
            raise TimeoutError("Velocity input stopped") from None
        if target is None:
            return
        timestamp, v, w = target
        if time.monotonic() - timestamp >= INPUT_TIMEOUT:
            raise TimeoutError("Velocity input expired")
        link.send({"T": 804, "v": v, "w": w, "accel_mps2": 0.2,
                   "soft_stop": True, "reliable": False})


def main():
    with JsonLink(TRANSPORT, ADDRESS) as link:
        print(link.request({"T": 808, "brief": True, "reliable": True}))
        if not RUN_MOTION:
            print("Set RUN_MOTION = True to run the short movement sequence.")
            return
        targets = queue.Queue(maxsize=1)
        stopped = threading.Event()
        producer = threading.Thread(target=produce, args=(targets, stopped))
        producer.start()
        try:
            stream(link, targets)  # Only this thread writes to the chassis.
        finally:
            stopped.set()
            try:
                link.send({"T": 800})
            finally:
                producer.join()


if __name__ == "__main__":
    main()
