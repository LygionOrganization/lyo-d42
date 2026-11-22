"""Small JSON transport for these examples; no chassis SDK is imported.

USB needs pyserial. Local ws:// uses only the Python standard library.
One caller sends requests; a receive thread drains replies but never renews motion.
"""
import base64
import hashlib
import json
import os
import queue
import select
import socket
import struct
import threading
import time
from urllib.parse import urlsplit


class DeviceError(RuntimeError):
    pass


class JsonLink:
    def __init__(self, transport="usb", address="COM7", timeout=1.0):
        self.transport, self.timeout = transport, timeout
        self.session = self.seq = 0
        self.rid = int.from_bytes(os.urandom(3), "big")
        self.rx_bytes = self.invalid_lines = 0
        self.sent_any = False
        self.running = True
        self.error = None
        self.replies = queue.Queue(maxsize=128)
        self.write_lock = threading.Lock()
        self.io = None
        try:
            if transport == "usb":
                import serial
                self.io = serial.Serial(address, 115200, timeout=0.1, write_timeout=timeout)
            elif transport == "ws":
                self._connect_ws(address)
            else:
                raise ValueError("transport must be usb or ws")
            self._start_reader()
        except BaseException:
            if self.io is not None:
                self.io.close()
            raise

    def _start_reader(self):
        self.reader = threading.Thread(target=self._receive, daemon=True)
        self.reader.start()

    def _connect_ws(self, address):
        url = urlsplit(address)
        if url.scheme != "ws" or not url.hostname or url.username or url.fragment:
            raise ValueError("Use a local ws://host/ws URL")
        self.io = socket.create_connection((url.hostname, url.port or 80), self.timeout)
        key = base64.b64encode(os.urandom(16)).decode()
        path = url.path or "/"
        if url.query:
            path += "?" + url.query
        host = url.netloc
        if any(c in path + host for c in "\r\n"):
            raise ValueError("Invalid WebSocket URL")
        request = (f"GET {path} HTTP/1.1\r\nHost: {host}\r\n"
                   f"Upgrade: websocket\r\nConnection: Upgrade\r\n"
                   f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n")
        self.io.sendall(request.encode("ascii"))
        header = bytearray()
        end = time.monotonic() + self.timeout
        while not header.endswith(b"\r\n\r\n"):
            if len(header) >= 8192:
                raise ValueError("WebSocket headers too large")
            header.extend(self._exact(1, end))
        lines = header.decode("ascii").split("\r\n")
        fields = {k.lower(): v.strip() for k, v in
                  (line.split(":", 1) for line in lines[1:] if ":" in line)}
        accept = base64.b64encode(hashlib.sha1(
            (key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        if (lines[0].split()[1] != "101" or fields.get("sec-websocket-accept") != accept
                or fields.get("upgrade", "").lower() != "websocket"
                or "upgrade" not in [v.strip() for v in fields.get("connection", "").lower().split(",")]
                or "sec-websocket-extensions" in fields):
            raise ConnectionError("WebSocket upgrade rejected")

    def _exact(self, count, end):
        data = bytearray()
        while len(data) < count:
            remaining = end - time.monotonic()
            if remaining <= 0 or not select.select([self.io], [], [], max(0, remaining))[0]:
                raise TimeoutError("Incomplete WebSocket frame")
            part = self.io.recv(count - len(data))
            if not part:
                raise ConnectionError("WebSocket closed")
            data.extend(part)
        return bytes(data)

    def _ws_send(self, data, opcode=1):
        # Browsers/clients must mask every frame; device/server frames are unmasked.
        mask = os.urandom(4)
        size = len(data)
        prefix = bytes([0x80 | opcode])
        prefix += bytes([0x80 | size]) if size < 126 else b"\xfe" + struct.pack("!H", size)
        frame = prefix + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data))
        with self.write_lock:
            self.io.sendall(frame)

    def _ws_frame(self):
        end = time.monotonic() + self.timeout
        first, second = self._exact(2, end)
        final, opcode, length = bool(first & 128), first & 15, second & 127
        if first & 112 or second & 128:
            raise ValueError("Unsupported WebSocket frame flags")
        if length == 126:
            length = struct.unpack("!H", self._exact(2, end))[0]
        elif length == 127:
            length = struct.unpack("!Q", self._exact(8, end))[0]
        if length > 8192 or (opcode >= 8 and (not final or length > 125)):
            raise ValueError("Invalid or oversized WebSocket frame")
        return final, opcode, self._exact(length, end)

    def _publish(self, raw):
        try:
            value = json.loads(raw)
        except (ValueError, UnicodeError):
            if raw.strip():
                self.invalid_lines += 1
            return
        if isinstance(value, dict):
            if self.replies.full():
                try:
                    self.replies.get_nowait()
                except queue.Empty:
                    pass
            self.replies.put_nowait(value)

    def _receive(self):
        data = bytearray()
        fragmented = dropping = False
        fragment_end = 0
        try:
            while self.running:
                if self.transport == "usb":
                    chunk = self.io.read(min(self.io.in_waiting or 1, 4096))
                    self.rx_bytes += len(chunk)
                    for byte in chunk:
                        if byte == 10:  # Newline terminates one JSON record.
                            if not dropping:
                                self._publish(data)
                            data.clear()
                            dropping = False
                        elif not dropping:
                            data.append(byte)
                            if len(data) > 8192:
                                data.clear()
                                dropping = True
                    continue
                if fragmented and time.monotonic() > fragment_end:
                    raise TimeoutError("Incomplete fragmented message")
                if not select.select([self.io], [], [], 0.1)[0]:
                    continue
                final, opcode, payload = self._ws_frame()
                if opcode == 8:
                    self._ws_send(payload, 8)
                    raise ConnectionError("Device closed WebSocket")
                if opcode == 9:
                    self._ws_send(payload, 10)  # Ping/pong never renews motion.
                    continue
                if opcode == 10:
                    continue
                if opcode == 1 and not fragmented:
                    data = bytearray(payload)
                    fragment_end = time.monotonic() + self.timeout
                elif opcode == 0 and fragmented:
                    data.extend(payload)
                else:
                    raise ValueError("Expected a text JSON message")
                if len(data) > 8192:
                    raise ValueError("JSON message too large")
                fragmented = not final
                if final:
                    self._publish(data)
                    data.clear()
        except Exception as error:
            if self.running:
                self.error = error
        finally:
            self.running = False

    def _send(self, command):
        if self.error or not self.running:
            raise ConnectionError("Connection lost; command was not retried") from self.error
        data = json.dumps(command, separators=(",", ":"), allow_nan=False).encode()
        if len(data) > 255:
            raise ValueError("JSON command exceeds 255 bytes")
        self.sent_any = True
        if self.transport == "ws":
            self._ws_send(data)
        else:
            with self.write_lock:
                if self.io.write(data + b"\n") != len(data) + 1:
                    raise TimeoutError("Incomplete USB write")

    def _wait(self, match):
        end = time.monotonic() + self.timeout
        while time.monotonic() < end:
            if self.error:
                raise ConnectionError("Connection lost") from self.error
            try:
                value = self.replies.get(timeout=min(0.1, max(0.001, end-time.monotonic())))
            except queue.Empty:
                continue
            if value.get("control") in ("busy", "rejected"):
                self.session = 0
                raise DeviceError("Control " + value["control"])
            if match(value):
                return value
        raise TimeoutError("No matching reply; command was not retried")

    def send(self, command):
        command = dict(command)
        t = command["T"]
        if t == 800:
            self.session = 0
        if self.transport == "ws" and t in (801, 802, 803, 804, 805, 806, 810, 811):
            if not self.session:
                self.rid += 1
                nonce = self.rid
                self._send({"control": "arm", "nonce": nonce})
                reply = self._wait(lambda r: r.get("control") == "armed" and r.get("nonce") == nonce)
                self.session, self.seq = reply["session"], reply.get("seq", 0)
                self.server_time, self.local_time = reply["now"], time.monotonic()
            self.seq += 1
            command.update(session=self.session, seq=self.seq,
                           stamp=(self.server_time + int((time.monotonic()-self.local_time)*1000)) & 0xffffffff)
        self._send(command)

    def request(self, command, *, retry_reads=True):
        if command.get("T") == 800:
            raise ValueError("T800 has no reply; use send()")
        # Only these USB queries are safe to repeat after a missing reply.
        attempts = 3 if retry_reads and self.transport == "usb" and command["T"] in (740, 808) else 1
        start_bytes, start_invalid = self.rx_bytes, self.invalid_lines
        first_query = not self.sent_any
        for attempt in range(attempts):
            self.rid = (self.rid + 1) & 0xffffffff
            rid = self.rid
            self.send({**command, "rid": rid})
            try:
                result = self._wait(lambda r: r.get("rid") == rid)
                break
            except TimeoutError:
                if attempt == 0 and attempts > 1 and first_query and self.rx_bytes == start_bytes:
                    # Windows CDC can open silently. Reopen only during the first
                    # read-only query, before the application has sent any control.
                    self.close()
                    time.sleep(0.1)
                    self.io.open()
                    self.running = True
                    self._start_reader()
                if attempt + 1 == attempts:
                    detail = ""
                    if self.transport == "usb":
                        detail = (f" USB received {self.rx_bytes-start_bytes} bytes, "
                                  f"{self.invalid_lines-start_invalid} invalid lines.")
                    raise TimeoutError(f"No matching T{command['T']} reply after {attempts} "
                                       f"request(s).{detail}") from None
        # Some peripheral commands report dispatch and device-specific feedback.
        dispatched = result.get("dispatched") is True and result.get("command_T") == command["T"]
        if not result.get("ok", dispatched):
            raise DeviceError(result.get("error", "Command failed"))
        return result

    def close(self):
        self.running = False
        if self.transport == "ws":
            try:
                self.io.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
        self.io.close()
        self.reader.join(timeout=1)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()
