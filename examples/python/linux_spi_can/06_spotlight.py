"""Read or set the chassis spotlight over Linux SocketCAN."""

from _socketcan import open_robot, parser


def main():
    cli = parser(__doc__)
    cli.add_argument("--brightness", type=float, help="Set brightness from 0 (off) to 1 (full)")
    args = cli.parse_args()
    if args.brightness is not None and not 0 <= args.brightness <= 1:
        cli.error("--brightness must be between 0 and 1")

    with open_robot(args.channel, args.node) as robot:
        if args.brightness is not None:
            robot.light(args.brightness)
        print(f"Spotlight setting: {robot.status()['led']:.0%}")


if __name__ == "__main__":
    main()
