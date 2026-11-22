"""Query chassis status with python-can; this example never commands motion."""
import time
import can

INTERFACE = "socketcan"  # Windows example: "pcan".
CHANNEL = "can0"  # Windows PCAN example: "PCAN_USBBUS1".
NODE = 1  # Chassis address, not a wheel ID.
SEQUENCE = 42


def main():
    if not 1 <= NODE <= 127:
        raise ValueError("NODE must be 1..127")
    with can.Bus(interface=INTERFACE, channel=CHANNEL, bitrate=500000) as bus:
        bus.send(can.Message(arbitration_id=0x600 + NODE, is_extended_id=False,
                             data=[SEQUENCE, 0x88, 0, 0, 0, 0, 0, 0]), timeout=0.5)
        expected = {0x580 + NODE: 3, 0x180 + NODE: 8, 0x280 + NODE: 8, 0x380 + NODE: 8}
        deadline = time.monotonic() + 1
        while expected and time.monotonic() < deadline:
            frame = bus.recv(max(0, deadline - time.monotonic()))
            if frame is None:
                break
            if frame.is_extended_id or frame.is_remote_frame or frame.is_error_frame or frame.is_fd:
                continue
            data = frame.data
            if len(data) != expected.get(frame.arbitration_id) or data[:2] != bytes([SEQUENCE, 8]):
                continue
            if frame.arbitration_id == 0x580 + NODE and data[2]:
                raise RuntimeError("Chassis rejected the query")
            print(f"{frame.arbitration_id:03X}: {data.hex(' ')}")
            del expected[frame.arbitration_id]
        if expected:
            raise TimeoutError("Incomplete response; check node, 500 kbit/s and termination")


if __name__ == "__main__":
    main()
