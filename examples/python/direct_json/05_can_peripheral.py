"""Send a CAN 2.0A peripheral frame through USB CDC or local WebSocket."""
from json_link import JsonLink

TRANSPORT = "usb"
ADDRESS = "COM7"  # Or ws://192.168.4.1/ws with TRANSPORT = "ws".
SEND_FRAME = False  # Enable only after setting ID and bytes for your peripheral.
CAN_ID = 0x123  # 11-bit standard ID: 0x000..0x7FF. Avoid chassis reserved IDs.
DATA = [0x01, 0x02, 0x03]  # Replace using the peripheral manual; at most 8 bytes.


def main():
    with JsonLink(TRANSPORT, ADDRESS) as link:
        if SEND_FRAME:
            print(link.request({"T": 501, "id": CAN_ID, "ext": False,
                                "data": DATA, "reliable": True}))
            # Success means local CAN driver acceptance, not device execution.
        else:
            print(link.request({"T": 808, "brief": True, "reliable": True}))


if __name__ == "__main__":
    main()
