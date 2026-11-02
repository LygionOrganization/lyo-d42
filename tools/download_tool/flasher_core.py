"""Package checks and explicit esptool arguments; importing never accesses a port."""
from pathlib import Path
import hashlib
import json
import struct

IMAGE_OFFSETS = {"bootloader.bin": 0, "partitions.bin": 0x8000,
                 "boot_app0.bin": 0xE000, "firmware.bin": 0x10000}


def partitions(data):
    if len(data) > 4096 or len(data) % 32:
        raise ValueError("Invalid partition table size")
    result = []
    for pos in range(0, len(data), 32):
        magic, kind, subtype, offset, size, label, flags = struct.unpack("<HBBII16sI", data[pos:pos+32])
        if magic != 0x50AA:
            break
        if not size or offset + size > 8 * 1024 * 1024:
            raise ValueError("Partition exceeds 8 MB flash")
        if any(offset < p["offset"] + p["size"] and p["offset"] < offset + size for p in result):
            raise ValueError("Overlapping partitions")
        result.append(dict(type=kind, subtype=subtype, offset=offset, size=size,
                           label=label.rstrip(b"\0").decode("ascii")))
    return result


def validate_images(images):
    if set(images) != set(IMAGE_OFFSETS):
        raise ValueError("Four matching firmware images are required")
    for name in ("bootloader.bin", "firmware.bin"):
        data = images[name]
        if len(data) < 24 or data[0] != 0xE9 or struct.unpack_from("<H", data, 12)[0] != 9:
            raise ValueError(f"Not an ESP32-S3 image: {name}")
    if len(images["bootloader.bin"]) > 0x8000:
        raise ValueError("Bootloader overlaps partition table")
    entries = partitions(images["partitions.bin"])
    app = next((p for p in entries if p["type"] == 0 and p["offset"] == 0x10000), None)
    ota = next((p for p in entries if p["type"] == 1 and p["subtype"] == 0), None)
    if not app or len(images["firmware.bin"]) > app["size"]:
        raise ValueError("Application does not fit its partition")
    if not ota or ota["offset"] != 0xE000 or len(images["boot_app0.bin"]) != ota["size"]:
        raise ValueError("OTA initialization image does not match partition table")
    return entries


def verify_package(root):
    root = Path(root).resolve()
    manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))
    if manifest.get("product") != "Lyo-D42" or manifest.get("chip") != "esp32s3":
        raise ValueError("This package is not for Lyo-D42 / ESP32-S3")
    expected = {f"bin/{name}": hex(offset) for name, offset in IMAGE_OFFSETS.items()}
    if manifest.get("images") != expected:
        raise ValueError("Unexpected image offsets")
    files = manifest.get("files", {})
    if not set(expected).issubset(files):
        raise ValueError("Firmware images missing from checksum manifest")
    for name, entry in files.items():
        if not isinstance(name, str) or "\\" in name or ":" in name:
            raise ValueError("Unsafe package filename")
        path = (root / name).resolve()
        if not path.is_relative_to(root) or not path.is_file():
            raise ValueError(f"Missing or unsafe file: {name}")
        data = path.read_bytes()
        if len(data) != entry["bytes"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
            raise ValueError(f"Checksum mismatch: {name}")
    validate_images({name: (root / "bin" / name).read_bytes() for name in IMAGE_OFFSETS})
    return manifest


def flash_arguments(root, port, baud=115200, erase=False):
    # esptool never searches for a device automatically: a port is mandatory.
    if not isinstance(port, str) or not port.strip() or port.startswith("-") or any(c in port for c in "\r\n"):
        raise ValueError("Select a serial port")
    if baud not in (115200, 460800, 921600):
        raise ValueError("Unsupported baud rate")
    verify_package(root)
    args = ["--chip", "esp32s3", "--port", port.strip(), "--baud", str(baud),
            "--before", "default-reset", "--after", "hard-reset", "write-flash",
            "--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "8MB"]
    if erase:
        args.append("--erase-all")
    for name, offset in IMAGE_OFFSETS.items():
        args.extend((hex(offset), str((Path(root) / "bin" / name).resolve())))
    return args
