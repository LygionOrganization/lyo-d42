"""Local sockets and fake serial only; never open a hardware port."""
import base64
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import queue
import socket
import struct
import sys
import threading
import time
import types
import unittest
from unittest.mock import patch

FOLDER = Path(__file__).resolve().parents[1] / "examples/python/direct_json"
sys.path.insert(0, str(FOLDER))
from json_link import JsonLink
from simple_python_examples_test import Clock


def exact(sock, count):
    data = b""
    while len(data) < count:
        part = sock.recv(count-len(data))
        if not part:
            raise ConnectionError("closed")
        data += part
    return data


def read_frame(sock):
    first, second = exact(sock, 2)
    assert second & 128, "Client frame must be masked"
    size = second & 127
    if size == 126:
        size = struct.unpack("!H", exact(sock, 2))[0]
    mask = exact(sock, 4)
    data = exact(sock, size)
    return first & 15, bytes(b ^ mask[i % 4] for i, b in enumerate(data))


def frame(data, opcode=1, final=True):
    return bytes([(128 if final else 0) | opcode, len(data)]) + data


class TransportTests(unittest.TestCase):
    def test_initial_query_reopens_silent_usb_and_never_replays_motion(self):
        writes = []
        class Port:
            def __init__(self, *args, **kwargs):
                self.open_count = 1
                self.rx = queue.Queue()
            def close(self):
                pass
            def open(self):
                self.open_count += 1
            @property
            def in_waiting(self):
                return self.rx.qsize()
            def read(self, count):
                try:
                    return self.rx.get(timeout=.005)
                except queue.Empty:
                    return b""
            def write(self, data):
                command = json.loads(data)
                writes.append(command)
                if self.open_count == 2 and command["T"] == 808:
                    if len(writes) == 2:
                        self.rx.put(b'{"T":808,\n')
                    else:
                        self.rx.put(json.dumps({"T":808, "ok":True, "rid":command["rid"]}).encode()+b"\n")
                return len(data)
        with patch.dict(sys.modules, serial=types.SimpleNamespace(Serial=Port)):
            with JsonLink("usb", "FAKE", timeout=.05) as link:
                self.assertTrue(link.request({"T":808, "brief":True})["ok"])
                self.assertEqual(len(set(c["rid"] for c in writes)), 3)
                self.assertEqual(link.invalid_lines, 1)
                with self.assertRaisesRegex(TimeoutError, "after 1 request"):
                    link.request({"T":805, "distance":.05})
                with self.assertRaisesRegex(TimeoutError, "USB received 0 bytes"):
                    link.request({"T":740})
                self.assertEqual(link.io.open_count, 2)
                self.assertEqual([c["T"] for c in writes], [808,808,808,805,740,740,740])

    def server(self, handler):
        listener = socket.socket()
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        errors = []
        def run():
            try:
                conn, _ = listener.accept()
                with conn:
                    conn.settimeout(2)
                    header = b""
                    while not header.endswith(b"\r\n\r\n"):
                        header += exact(conn, 1)
                    key = next(line.split(b": ", 1)[1] for line in header.split(b"\r\n")
                               if line.startswith(b"Sec-WebSocket-Key:"))
                    accept = base64.b64encode(hashlib.sha1(key + b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").digest())
                    handler(conn, accept)
            except BaseException as error:
                errors.append(error)
            finally:
                listener.close()
        thread = threading.Thread(target=run, daemon=True)
        thread.start()
        return f"ws://127.0.0.1:{listener.getsockname()[1]}/ws", thread, errors

    def upgrade(self, conn, accept):
        conn.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                     b"Connection: keep-alive, Upgrade\r\nSec-WebSocket-Accept: " + accept + b"\r\n\r\n")

    def test_ws_masking_fragmentation_ping_session_sequence(self):
        commands = []
        def handler(conn, accept):
            self.upgrade(conn, accept)
            conn.sendall(frame(b'{"type":', final=False) + frame(b'"hello"}', opcode=0))
            conn.sendall(frame(b"ping", opcode=9))
            pong = False
            while len(commands) < 3 or not pong:
                op, data = read_frame(conn)
                if op == 10:
                    self.assertEqual(data, b"ping")
                    pong = True
                    continue
                value = json.loads(data)
                if value.get("control") == "arm":
                    reply = {"control": "armed", "nonce": value["nonce"], "session": 7, "seq": 9, "now": 1000}
                    conn.sendall(frame(json.dumps(reply).encode()))
                    continue
                commands.append(value)
                if "rid" in value:
                    conn.sendall(frame(b'{"rid":999,"ok":true}') + frame(json.dumps({"rid": value["rid"], "ok": True}).encode()))
            # Keep the connection alive until the client closes it.
            conn.recv(1)
        url, thread, errors = self.server(handler)
        with JsonLink("ws", url) as link:
            self.assertTrue(link.request({"T": 808})["ok"])
            self.assertTrue(link.request({"T": 804, "v": .03, "w": 0, "reliable": False})["ok"])
            link.send({"T": 800})
        thread.join(3)
        self.assertFalse(thread.is_alive())
        self.assertFalse(errors, errors)
        self.assertEqual(commands[1]["session"], 7)
        self.assertEqual(commands[1]["seq"], 10)
        self.assertTrue(1000 <= commands[1]["stamp"] < 1200)
        self.assertIs(commands[1]["reliable"], False)
        self.assertEqual(commands[-1], {"T": 800})

    def test_bad_upgrade_is_rejected(self):
        def handler(conn, accept):
            self.upgrade(conn, b"wrong")
        url, thread, errors = self.server(handler)
        with self.assertRaises(ConnectionError):
            JsonLink("ws", url)
        thread.join(3)
        self.assertFalse(errors, errors)

    def test_partial_frame_timeout_is_bounded(self):
        def handler(conn, accept):
            self.upgrade(conn, accept)
            conn.sendall(b"\x81\x05a")
            time.sleep(.3)
        url, thread, errors = self.server(handler)
        with JsonLink("ws", url, timeout=.1) as link:
            time.sleep(.2)
            with self.assertRaises(ConnectionError):
                link.send({"T": 808})
        thread.join(3)
        self.assertFalse(errors, errors)

    def test_usb_line_framing_and_correlated_reply(self):
        class Port:
            def __init__(self, *a, **k):
                self.rx = queue.Queue()
                self.writes = []
            def write(self, data):
                assert data.endswith(b"\n")
                self.writes.append(json.loads(data))
                command = json.loads(data)
                reply = {"ok": True}
                if command["T"] == 15:
                    reply = {"T": -15, "command_T": 15, "dispatched": True, "ps": 1, "pos": 2047}
                elif command["T"] == 11:
                    reply = {"command_T": 11, "dispatched": True}
                elif command["T"] == 13:
                    reply = {"ok": False, "error": "ID change not verified"}
                reply["rid"] = command.get("rid")
                response = b"noise\n" + json.dumps(reply).encode() + b"\n"
                for b in response:
                    self.rx.put(bytes([b]))
                return len(data)
            @property
            def in_waiting(self):
                return self.rx.qsize()
            def read(self, count):
                try:
                    first = self.rx.get(timeout=.01)
                except queue.Empty:
                    return b""
                return first + b"".join(self.rx.get_nowait() for _ in range(min(count-1, self.rx.qsize())))
            def close(self):
                pass
        with patch.dict(sys.modules, serial=types.SimpleNamespace(Serial=Port)):
            with JsonLink("usb", "FAKE") as link:
                self.assertTrue(link.request({"T": 808})["ok"])
                self.assertEqual(link.request({"T": 15, "id": 3})["pos"], 2047)
                self.assertTrue(link.request({"T": 11, "id": 4, "pos": 2047, "spd": 100, "acc": 10})["dispatched"])
                with self.assertRaisesRegex(RuntimeError, "ID change not verified"):
                    link.request({"T": 13, "old_id": 3, "new_id": 4})
                link.send({"T": 807, "brightness": .5, "reliable": False})
                self.assertNotIn("session", link.io.writes[0])
                self.assertFalse(link.io.writes[-1]["reliable"])


class ScriptTests(unittest.TestCase):
    def test_scripts_use_json_without_sdk(self):
        for path in sorted(FOLDER.parent.glob("*/0[1-4]_*.py")):
            if path.parent.name not in ("usb_cdc", "ws", "direct_json"):
                continue
            name = path.name
            spec = importlib.util.spec_from_file_location("direct_example", path)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            commands = []
            class FakeLink:
                def __init__(self, *a, **k):
                    self.state = "disabled"
                def __enter__(self):
                    return self
                def __exit__(self, *_):
                    commands.append({"closed": True})
                def send(self, c):
                    commands.append(c)
                    if name.startswith("01") and len(commands) == 4:
                        raise KeyboardInterrupt
                def request(self, c, **kwargs):
                    commands.append(c)
                    if c["T"] in (805, 806):
                        self.state = "position"
                    if c["T"] == 810:
                        self.state = "completed"
                    return {"ok": True, "state": self.state, "accel_g": [0, 0, 1], "gyro_dps": [0, 0, 0],
                            "wheels": [{"id": 42, "valid": True, "mps": .03},
                                       {"id": 41, "valid": True, "mps": .03}]}
            module.JsonLink = FakeLink
            module.time = Clock(interrupt=name.startswith(("01", "04")))
            module.RUN_MOTION = True
            with contextlib.redirect_stdout(io.StringIO()):
                try:
                    module.main()
                except KeyboardInterrupt:
                    pass
            if name.startswith("01"):
                self.assertTrue(all(c.get("reliable") is False for c in commands if "T" in c))
                self.assertEqual(commands[-2]["brightness"], 0)
            elif name.startswith(("02", "03")):
                self.assertEqual(commands[-2], {"T": 800})
                self.assertTrue(commands[0]["brief"])
                if name.startswith("02"):
                    self.assertEqual(sum(c.get("T")==800 for c in commands), 1)
                    self.assertEqual({(c["v"], c["w"]) for c in commands if c.get("T")==804},
                                     {(.03,0),(-.03,0),(0,.3),(0,-.3),(0,0)})
            else:
                self.assertEqual({c["T"] for c in commands if "T" in c}, {808, 740})

    def test_queue_rejects_stale_or_missing_input(self):
        spec = importlib.util.spec_from_file_location("velocity_queue", FOLDER/"06_velocity_queue.py")
        script = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(script)
        script.INPUT_TIMEOUT = .01
        targets = queue.Queue(maxsize=1)
        targets.put((time.monotonic()-1, .03, 0))
        with self.assertRaisesRegex(TimeoutError, "expired"):
            script.stream(None, targets)
        with self.assertRaisesRegex(TimeoutError, "stopped"):
            script.stream(None, targets)


if __name__ == "__main__":
    unittest.main()
