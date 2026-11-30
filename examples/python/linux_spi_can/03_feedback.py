"""Read wheel speed, drive supply voltage, current and optional IMU feedback."""

import json
import time

from _socketcan import open_robot, parser


def main():
    cli = parser(__doc__)
    cli.add_argument("--samples", type=int, default=1, help="Number of readings at 0.5 s intervals")
    cli.add_argument("--status-only", action="store_true", help="Read base feedback without querying the IMU")
    args = cli.parse_args()
    if args.samples < 1:
        cli.error("--samples must be positive")

    from lyo_d42 import TRACK

    with open_robot(args.channel, args.node) as robot:
        for sample in range(args.samples):
            status = robot.status()
            left, right = status["wheels"]
            left_mps = left["mps"] if left["valid"] else None
            right_mps = right["mps"] if right["valid"] else None
            both_valid = left_mps is not None and right_mps is not None
            result = {
                "left_mps": left_mps,
                "right_mps": right_mps,
                "linear_mps": (left_mps + right_mps) / 2 if both_valid else None,
                "yaw_rate_rad_s": (right_mps - left_mps) / TRACK if both_valid else None,
                "battery_voltage_v": left["voltage"] if left["valid"] and left["voltage"] > 0 else None,
                "left_current_raw": left["current_raw"] if left["current_valid"] else None,
                "right_current_raw": right["current_raw"] if right["current_valid"] else None,
            }
            if not args.status_only:
                try:
                    result["imu"] = robot.imu()
                except TimeoutError as error:
                    print(json.dumps(result), flush=True)
                    raise SystemExit("IMU query timed out. Check the IMU reply or use --status-only.") from error
            print(json.dumps(result), flush=True)
            if sample + 1 < args.samples:
                time.sleep(0.5)


if __name__ == "__main__":
    main()
