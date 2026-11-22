"""Read wheel feedback and IMU; estimate odometry without commanding motion."""
import math
import time
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "direct_json"))

from json_link import DeviceError, JsonLink

TRANSPORT = "ws"  # "usb" for USB CDC, or "ws" for WebSocket.
ADDRESS = "ws://192.168.4.1/ws"   # Linux/SBC: "/dev/ttyACM0". WS: "ws://192.168.4.1/ws".
TRACK_M = 0.159


def main():
    x = y = yaw = 0.0  # Local origin: this script's starting point.
    previous_time = None
    with JsonLink(TRANSPORT, ADDRESS) as link:
        while True:
            try:
                state = link.request({"T": 808, "reliable": True})  # Wheel data needs full status.
            except TimeoutError as error:
                previous_time = None
                print("Wheel feedback paused:", error)
                time.sleep(0.1)
                continue
            now = time.monotonic()
            wheels = {wheel["id"]: wheel for wheel in state["wheels"]}
            left, right = wheels[42], wheels[41]
            if left["valid"] and right["valid"]:
                v = (left["mps"] + right["mps"]) / 2
                w = (right["mps"] - left["mps"]) / TRACK_M
                dt = 0 if previous_time is None else now - previous_time
                if 0 < dt < 0.5:  # Do not integrate across missing feedback.
                    x += v * math.cos(yaw + w * dt / 2) * dt
                    y += v * math.sin(yaw + w * dt / 2) * dt
                    yaw += w * dt
                previous_time = now
                print(f"Wheel odometry estimate: x={x:.3f} m, y={y:.3f} m, "
                      f"yaw={math.degrees(yaw):.1f} deg; v={v:.3f} m/s")
            else:
                previous_time = None
                print("Wheel feedback unavailable; odometry paused")
            try:
                imu = link.request({"T": 740, "reliable": True})
                print("IMU accel (g):", imu["accel_g"],
                      "gyro (deg/s):", imu["gyro_dps"])
            except (DeviceError, TimeoutError) as error:
                print("IMU unavailable:", error)
            # This is host-side wheel-speed integration, not fused localization.
            # Slip, cached samples and communication latency cause drift.
            time.sleep(0.1)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
