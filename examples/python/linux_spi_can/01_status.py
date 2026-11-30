"""Read one chassis status reply over Linux SocketCAN."""

import json

from _socketcan import open_robot, parser


def main():
    args = parser(__doc__).parse_args()
    with open_robot(args.channel, args.node) as robot:
        print(json.dumps(robot.status(), indent=2))


if __name__ == "__main__":
    main()
