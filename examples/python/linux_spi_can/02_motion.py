"""Check status and optionally run a short linear/angular velocity command."""

from _socketcan import open_robot, parser


def main():
    cli = parser(__doc__)
    cli.add_argument("--drive", action="store_true", help="Opt in after lifting the drive wheels")
    cli.add_argument("--linear", type=float, default=0.03, help="Linear speed in m/s")
    cli.add_argument("--angular", type=float, default=0.0, help="Yaw rate in rad/s")
    cli.add_argument("--seconds", type=float, default=1.0, help="Duration in seconds (0.1 to 5)")
    args = cli.parse_args()
    if not 0.1 <= args.seconds <= 5:
        cli.error("--seconds must be 0.1 to 5")

    with open_robot(args.channel, args.node) as robot:
        status = robot.status()
        wheels = status["wheels"]
        print(f"Ready: {status['ready']}; enabled: {status['enabled']}; wheels: {wheels}")
        if not args.drive:
            return
        if not status["ready"] or not all(w["valid"] and abs(w["mps"]) <= 0.005 for w in wheels):
            raise SystemExit("Motion requires a ready chassis and valid, stationary wheels")
        robot.drive_for(args.linear, args.angular, 0.2, args.seconds)
        print("Hard stop requested. Verify that both wheels have stopped.")
        print(robot.status())


if __name__ == "__main__":
    main()
