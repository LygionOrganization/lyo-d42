"""Shared SocketCAN setup for the Linux examples."""

import argparse


def parser(description, channel_help="Linux CAN interface, e.g. can1"):
    cli = argparse.ArgumentParser(description=description)
    cli.add_argument("channel", help=channel_help)
    cli.add_argument("--node", type=int, choices=range(1, 128), metavar="1..127", default=1)
    return cli


def open_robot(channel, node):
    import can
    from lyo_d42 import CanTransport, Client

    bus = can.Bus(interface="socketcan", channel=channel)
    return Client(CanTransport(bus, node=node))
