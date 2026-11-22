"""Send JSON directly over USB CDC. Edit the port and command below."""
import json
from direct_json.json_link import JsonLink

PORT = "COM7"
COMMAND = {"T": 808}  # Read-only by default; JSON is part of Python's standard library.


def main():
    with JsonLink("usb", PORT) as link:
        if COMMAND["T"] == 800:
            link.send(COMMAND)  # Hard stop has no JSON execution reply.
        else:
            print(json.dumps(link.request(COMMAND), indent=2))


if __name__ == "__main__":
    main()
