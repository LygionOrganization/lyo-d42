"""Request a hard stop and read back wheel feedback."""

from _socketcan import open_robot, parser


def main():
    args = parser(__doc__).parse_args()
    with open_robot(args.channel, args.node) as robot:
        robot.stop()
        print("Hard stop requested. Verify that both wheels have stopped.", flush=True)
        print(robot.status())


if __name__ == "__main__":
    main()
