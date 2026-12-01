"""Explicit, bounded control of a Lyo-D42 chassis. No implicit motion or retries."""
import json
import math
import struct
import threading
import time
import urllib.request

MAX_SPEED = 0.50
TRACK = 0.159


class DeviceError(RuntimeError):
    pass


class CanReplyTimeout(TimeoutError):
    """A deadline expired before all matching CAN frames arrived."""

    def __init__(self, command, node, seq, ack, parts):
        self.received = ack or bool(parts)
        detail = f", data frames={len(parts)}/3" if command in (740, 808) else ""
        super().__init__(f"CAN reply incomplete (T{command}, node={node}, seq={seq}, "
                         f"ACK={ack}{detail}); no command was retried")


def finite(value, low, high, name):
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value) or not low <= value <= high:
        raise ValueError(f"{name} must be finite and within {low}..{high}")
    return value


def encode_json(command):
    data = json.dumps(command, separators=(",", ":"), allow_nan=False).encode()
    if len(data) > 255:
        raise ValueError("Command exceeds the firmware's 255-byte limit")
    return data


def checked(result):
    if not result.get("ok", False):
        raise DeviceError(result.get("error", "Device rejected the command"))
    return result


class SerialTransport:
    """Native USB CDC or UART0 JSON lines. UART0 uses 1 Mbps by default."""
    def __init__(self, port, baudrate=115200, uart=False):
        import serial
        self.port = serial.Serial(port, baudrate, timeout=0.05, write_timeout=0.5)
        self._pending = b""
        if uart:
            # Enable UART replies; this setting is volatile and leaves USB replies on.
            self.send({"T": 604, "echo": 0, "uart": 1, "usb": 1})

    def send(self, command):
        data = encode_json(command) + b"\n"
        if self.port.write(data) != len(data):
            raise TimeoutError("Incomplete serial write; command was not retried")

    def exchange(self, command, timeout):
        self.send(command)
        end = time.monotonic() + timeout
        buffer = bytearray()
        dropping = False
        while time.monotonic() < end:
            # Drain available CDC bytes together. Waiting for a whole chunk would
            # delay short replies, so block for only one byte when the port is empty.
            chunk = self._pending or self.port.read(max(1, min(self.port.in_waiting, 4096)))
            self._pending = b""
            for index, byte in enumerate(chunk):
                if byte == 10:
                    try:
                        result = json.loads(buffer) if not dropping else None
                    except (ValueError, UnicodeError):
                        result = None
                    buffer.clear()
                    dropping = False
                    if isinstance(result, dict) and result.get("rid") == command["rid"]:
                        self._pending = chunk[index + 1:]
                        return checked(result)
                elif not dropping:
                    buffer.append(byte)
                    if len(buffer) > 8192:
                        buffer.clear()
                        dropping = True
        raise TimeoutError("Serial reply timed out; inspect state before retrying")

    def close(self):
        self.port.close()


def _motion(command):
    return command["T"] in (801, 802, 803, 804, 805, 806, 810, 811)


class _WebSession:
    def __init__(self):
        self.token = 0
        self.seq = 0
        self.clock = 0
        self.started = 0

    def start(self, reply):
        self.token = int(reply["session"])
        self.clock = int(reply["now"])
        self.started = time.monotonic()
        self.seq = int(reply.get("seq", 0))

    def wrap(self, command):
        self.seq += 1
        return dict(command, session=self.token, seq=self.seq,
                    stamp=(self.clock + int((time.monotonic() - self.started)*1000)) & 0xffffffff)


class HttpTransport:
    def __init__(self, base_url="http://192.168.4.1"):
        self.url = base_url.rstrip("/")
        self.session = _WebSession()

    def _get(self, path, timeout):
        with urllib.request.urlopen(self.url + path, timeout=timeout) as r:
            return json.load(r)

    def send(self, command, timeout=1):
        if command["T"] == 800:
            self.session.token = 0
        if _motion(command):
            if not self.session.token:
                claim = urllib.request.Request(self.url + "/api/control/claim", b"", method="POST")
                with urllib.request.urlopen(claim, timeout=timeout) as response:
                    self.session.start(json.load(response))
            command = self.session.wrap(command)
        req = urllib.request.Request(self.url + "/api/cmd", encode_json(command), {"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                if r.status != 202:
                    raise DeviceError(f"Unexpected HTTP status {r.status}")
        except Exception:
            self.session.token = 0
            raise

    def exchange(self, command, timeout):
        if command["T"] == 808:
            return checked(self._get("/api/chassis", timeout))
        end = time.monotonic() + timeout
        self.send(command, timeout)
        while time.monotonic() < end:
            result = self._get("/api/result", max(0.01, end - time.monotonic()))
            if result.get("rid") == command["rid"]:
                return checked(result)
            time.sleep(0.02)
        raise TimeoutError("HTTP execution result missing; HTTP 202 only means accepted")

    def close(self):
        pass


class WebSocketTransport:
    def __init__(self, url="ws://192.168.4.1/ws", timeout=2):
        import websocket
        self.socket = websocket.create_connection(url, timeout=timeout)
        self.session = _WebSession()

    def send(self, command):
        if not hasattr(self, "session"):
            self.session = _WebSession()
        if command["T"] == 800:
            self.session.token = 0
        if _motion(command):
            if not self.session.token:
                started = time.monotonic()
                self.socket.send('{"control":"arm","nonce":1}')
                end = started + .5
                while time.monotonic() < end:
                    self.socket.settimeout(max(.01, end-time.monotonic()))
                    reply = json.loads(self.socket.recv())
                    if reply.get("control") == "busy":
                        raise DeviceError("Another client owns motion control; motion was not sent")
                    if reply.get("control") == "armed":
                        self.session.start(reply)
                        break
                if not self.session.token:
                    raise TimeoutError("Control session not armed; motion was not sent")
            command = self.session.wrap(command)
        self.socket.send(encode_json(command).decode())

    def exchange(self, command, timeout):
        self.send(command)
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            self.socket.settimeout(max(0.01, end - time.monotonic()))
            data = self.socket.recv()
            if not data:
                raise ConnectionError("WebSocket closed")
            if len(data) > 8192:
                continue
            try:
                result = json.loads(data)
            except (ValueError, UnicodeError):
                continue
            if isinstance(result, dict) and result.get("control") == "rejected":
                self.session.token = 0
                raise DeviceError("Control session rejected; motion was not retried")
            if isinstance(result, dict) and result.get("rid") == command["rid"]:
                return checked(result)
        raise TimeoutError("WebSocket result timed out")

    def close(self):
        self.socket.close()


def quantize(x):
    """Round half away from zero, matching the Rust and firmware encoders."""
    return math.floor(x + .5) if x >= 0 else math.ceil(x - .5)


def can_encode(command, node=1):
    """Return a CAN 2.0A standard ID and exactly eight data bytes."""
    if type(node) is not int or not 1 <= node <= 127:
        raise ValueError("CAN node must be 1..127")
    t = command["T"]
    op = t - 800
    data = bytearray([command.get("rid", 0) & 0xff, 0] + [0] * 6)
    if t == 400 and command.get("mode") == 0 and command.get("runtime") is True:
        op = 13
    elif t == 740:
        op = 14
    elif t == 809:
        if set(command) - {"T", "rid", "reliable", "timeout_ms"}:
            raise ValueError("CAN SDK configuration supports timeout_ms only; use JSON for other settings")
        op = 12
        struct.pack_into("<H", data, 2, int(finite(command["timeout_ms"], 100, 60000, "timeout_ms")))
    elif t in (801, 811):
        data[2] = int(command["enable" if t == 801 else "hold"])
    elif 802 <= t <= 806:
        if t in (802, 803):
            values = [command["left"], command["right"]]
            scale = 100 if t == 802 else 1000
            encoded = [quantize(x * scale) for x in values]
        elif t == 804:
            encoded = [quantize(command["v"] * 1000), quantize(command["w"] * 1000)]
        else:
            encoded = [quantize(command["distance" if t == 805 else "degrees"] * (1000 if t == 805 else 100)), quantize(command["speed"] * 1000)]
        if any(not -32768 <= x <= 32767 for x in encoded):
            raise ValueError("Target exceeds classic CAN field range")
        struct.pack_into("<hh", data, 2, *encoded)
        acceleration = finite(command["accel_mps2"], .01, 2.54, "CAN accel_mps2")
        data[6] = quantize(acceleration * 100)
        data[7] = 0x80 | int(command.get("soft_stop", True))
    elif t == 807:
        struct.pack_into("<H", data, 2, quantize(finite(command["brightness"], 0, 1, "brightness") * 1000))
    elif t not in (800, 808, 810):
        raise ValueError("Command has no CAN mapping")
    data[1] = op | (0x80 if command.get("reliable", True) else 0)
    return 0x600 | node, bytes(data)


class CanTransport:
    """Accept a python-can Bus: SocketCAN, PCAN, Vector, SLCAN, etc."""
    def __init__(self, bus, node=1):
        self.bus, self.node = bus, node
        can_encode({"T": 808}, node)

    def send(self, command):
        import can
        identifier, data = can_encode(command, self.node)
        self.bus.send(can.Message(arbitration_id=identifier, is_extended_id=False, data=data), timeout=.5)

    def _receive(self, timeout):
        return self.bus.recv(timeout)

    def exchange(self, command, timeout):
        _, encoded = can_encode(command, self.node)
        self.send(command)
        op = encoded[1] & 0x7f
        seq = command["rid"] & 0xff
        has_parts = command["T"] in (740, 808)
        end = time.monotonic() + timeout
        ack, parts = False, {}
        while time.monotonic() < end:
            frame = self._receive(max(0, end - time.monotonic()))
            if frame is None:
                break
            d = frame.data
            if frame.is_extended_id or getattr(frame, "is_fd", False) or frame.is_remote_frame or frame.is_error_frame or len(d) < 3 or d[0] != seq or d[1] != op:
                continue
            if frame.arbitration_id == 0x580 | self.node and len(d) == 3:
                if d[2]:
                    raise DeviceError("CAN command rejected; query chassis state")
                ack = True
            elif has_parts and len(d) == 8:
                for part in range(3):
                    if frame.arbitration_id == (0x180 + part * 0x100) | self.node:
                        parts[part] = d
            if ack and not has_parts:
                return {"T": command["T"], "ok": True}
            if ack and len(parts) == 3:
                a, b, c = (parts[i] for i in range(3))
                if command["T"] == 740:
                    age, temperature = struct.unpack_from("<Hh", a, 3)
                    valid = bool(a[2] & 2)
                    return {"T": 740, "ok": True, "present": bool(a[2] & 1), "valid": valid,
                            "sample_age_ms": None if age == 0xffff else age, "address": a[7] or None,
                            "temperature_c": temperature / 256 if valid else None,
                            "accel_g": tuple(x / 4096 for x in struct.unpack_from("<hhh", b, 2)) if valid else None,
                            "gyro_dps": tuple(x / 64 for x in struct.unpack_from("<hhh", c, 2)) if valid else None}
                return {"T": 808, "ok": True, "ready": bool(a[2]), "enabled": bool(a[3]), "led": a[7]/100,
                        "wheels": [{"id": (42, 41)[i], "valid": bool(a[4+i]), "mps": struct.unpack_from("<h", b, 2+i*2)[0]/1000,
                                    "status": b[6+i], "current_raw": struct.unpack_from("<h", c, 2+i*2)[0],
                                    "current_valid": bool(c[6+i]), **({"voltage": a[6]/10} if i == 0 else {})} for i in range(2)]}
        raise CanReplyTimeout(command["T"], self.node, seq, ack, parts)

    def close(self):
        self.bus.shutdown()


class Client:
    """One controller per chassis. Methods are serialized; no background heartbeat."""
    def __init__(self, transport, timeout=1):
        self.transport, self.timeout = transport, timeout
        self._rid = time.time_ns() & 0x7fffffff
        self._lock = threading.Lock()

    def request(self, command):
        with self._lock:
            self._rid = (self._rid + 1) & 0x7fffffff
            return self.transport.exchange({**command, "rid": self._rid, "reliable": True}, self.timeout)

    def disable_wifi(self):
        """Disable the radio until reboot, including ESP-NOW. Prefer a wired transport."""
        return self.request({"T": 400, "mode": 0, "runtime": True})

    def status(self):
        return self.request({"T": 808})

    def imu(self):
        """Read the optional IMU. On CAN, use the valid flag to check sample availability."""
        return self.request({"T": 740})

    def twist(self, v, w, accel_mps2, soft_stop=True):
        finite(v, -MAX_SPEED, MAX_SPEED, "v")
        finite(w, -2*MAX_SPEED/TRACK, 2*MAX_SPEED/TRACK, "w")
        if max(abs(v-w*TRACK/2), abs(v+w*TRACK/2)) > MAX_SPEED + 1e-9:
            raise ValueError("Combined v/w exceeds a wheel's 0.50 m/s limit")
        finite(accel_mps2, .01, 5, "accel_mps2")
        return self.request({"T": 804, "v": v, "w": w, "accel_mps2": accel_mps2, "soft_stop": bool(soft_stop)})

    def wheels(self, left, right, accel_mps2, soft_stop=True):
        finite(left, -MAX_SPEED, MAX_SPEED, "left")
        finite(right, -MAX_SPEED, MAX_SPEED, "right")
        finite(accel_mps2, .01, 5, "accel_mps2")
        return self.request({"T": 803, "left": left, "right": right, "accel_mps2": accel_mps2, "soft_stop": bool(soft_stop)})

    def move(self, distance, speed, accel_mps2):
        finite(distance, -100, 100, "distance")
        return self._position(805, "distance", distance, speed, accel_mps2)

    def turn(self, degrees, speed, accel_mps2):
        finite(degrees, -36000, 36000, "degrees")
        return self._position(806, "degrees", degrees, speed, accel_mps2)

    def _position(self, t, key, value, speed, accel):
        finite(speed, .005, MAX_SPEED, "speed")
        finite(accel, .01, 5, "accel_mps2")
        return self.request({"T": t, key: value, "speed": speed, "accel_mps2": accel})

    def heartbeat(self):
        return self.request({"T": 810})

    def hill_hold(self, enabled):
        return self.request({"T": 811, "hold": bool(enabled)})

    def light(self, brightness):
        finite(brightness, 0, 1, "brightness")
        return self.request({"T": 807, "brightness": brightness})

    def set_timeout(self, timeout_ms):
        if type(timeout_ms) is not int or not 100 <= timeout_ms <= 60000:
            raise ValueError("timeout_ms must be an integer in 100..60000")
        return self.request({"T": 809, "timeout_ms": timeout_ms})

    def stop(self):
        # T800 has no JSON execution reply. A CAN ACK confirms reception only.
        with self._lock:
            self.transport.send({"T": 800})

    def drive_for(self, v, w, accel_mps2, seconds, interval=.1):
        finite(seconds, .01, 60, "seconds")
        finite(interval, .02, .5, "interval")
        end = time.monotonic() + seconds
        try:
            while time.monotonic() < end:
                self.twist(v, w, accel_mps2)
                time.sleep(min(interval, max(0, end-time.monotonic())))
        finally:
            self.stop()

    def close(self):
        self.transport.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()
