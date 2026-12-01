import json
import sys
import threading
import types
import unittest
from unittest.mock import patch
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from lyo_d42 import Client, CanTransport, HttpTransport, SerialTransport, WebSocketTransport, can_encode, encode_json


class Fake:
    def __init__(self):
        self.commands = []
    def send(self, command):
        self.commands.append(command)
    def exchange(self, command, timeout):
        self.send(command)
        return {"ok": True, "rid": command["rid"]}
    def close(self):
        pass


class Tests(unittest.TestCase):
    def test_session_clock_anchors_at_reply(self):
        from unittest.mock import patch
        from lyo_d42 import _WebSession
        session = _WebSession()
        with patch("lyo_d42.time.monotonic", return_value=12.5):
            session.start({"session": 7, "now": 1000, "seq": 9})
        with patch("lyo_d42.time.monotonic", return_value=12.55):
            packet = session.wrap({"T": 810})
        self.assertEqual(packet["seq"], 10)
        self.assertAlmostEqual(packet["stamp"], 1050, delta=1)

    def test_http_motion_claim(self):
        calls = []
        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                if self.path == "/api/control/claim":
                    calls.append("claim")
                    body = {"session": 23, "now": 1000}
                    self.send_response(200)
                else:
                    command = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                    calls.append(command)
                    body = {"accepted": True}
                    self.send_response(202)
                self.end_headers()
                self.wfile.write(json.dumps(body).encode())
            def log_message(self, *_):
                pass
        server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        thread = threading.Thread(target=server.serve_forever); thread.start()
        try:
            transport = HttpTransport(f"http://127.0.0.1:{server.server_port}")
            transport.send({"T":804,"v":.05,"w":0,"accel_mps2":.2})
            transport.send({"T":810})
            self.assertEqual(calls[0], "claim")
            self.assertEqual(calls[1]["session"], 23)
            self.assertEqual((calls[1]["seq"], calls[2]["seq"]), (1, 2))
        finally:
            server.shutdown(); thread.join(); server.server_close()

    def test_websocket_motion_handshake(self):
        class Socket:
            def __init__(self):
                self.sent = []
            def send(self, data):
                self.sent.append(json.loads(data))
            def settimeout(self, timeout):
                pass
            def recv(self):
                return '{"control":"armed","session":17,"now":1000}'
        transport = WebSocketTransport.__new__(WebSocketTransport)
        transport.socket = Socket()
        transport.send({"T":804,"v":.05,"w":0,"accel_mps2":.2})
        self.assertEqual(transport.socket.sent[0]["control"], "arm")
        self.assertEqual(transport.socket.sent[1]["session"], 17)
        self.assertEqual(transport.socket.sent[1]["seq"], 1)
        transport.send({"T":810})
        self.assertEqual(transport.socket.sent[-1]["seq"], 2)

    def test_network_session_and_can_radio_off(self):
        from lyo_d42 import _WebSession
        session = _WebSession()
        import time
        session.start({"session": 7, "now": 1000})
        first = session.wrap({"T": 810})
        second = session.wrap({"T": 810})
        self.assertEqual(first["session"], 7)
        self.assertEqual((first["seq"], second["seq"]), (1, 2))
        self.assertGreaterEqual(first["stamp"], 1000)
        self.assertEqual(can_encode({"T":400,"mode":0,"runtime":True,"rid":42}),
                         (0x601, bytes([42,141,0,0,0,0,0,0])))


    def test_limits_and_units(self):
        link = Fake()
        c = Client(link)
        for args in [(.501, 0, .2), (.45, 1, .2), (float("nan"), 0, .2), (0, 0, 0)]:
            with self.assertRaises(ValueError):
                c.twist(*args)
        self.assertFalse(link.commands)
        c.twist(.5, 0, .2)
        self.assertEqual(link.commands[-1]["accel_mps2"], .2)
        self.assertNotIn("acc", link.commands[-1])
        c.stop()
        self.assertEqual(link.commands[-1], {"T": 800})
        c.close()
        self.assertEqual(len(link.commands), 2)

    def test_can_wire_layout(self):
        c = {"T": 804, "v": .1, "w": 0, "accel_mps2": .2, "soft_stop": True, "rid": 42}
        self.assertEqual(can_encode(c), (0x601, bytes([42, 132, 100, 0, 0, 0, 20, 129])))
        c["v"] = -.1
        self.assertEqual(can_encode(c)[1][2:4], b"\x9c\xff")
        c["accel_mps2"] = 5
        with self.assertRaises(ValueError):
            can_encode(c)
        self.assertEqual(can_encode({"T": 809, "timeout_ms": 3000})[1][2:4], b"\xb8\x0b")
        with self.assertRaises(ValueError):
            can_encode({"T": 809, "max_speed": .2})

    def test_serial_partial_and_unrelated_lines(self):
        class Port:
            def __init__(self):
                self.data = bytearray(b'noise\n{"rid":99,"ok":true}\n{"rid":42,"ok":true}\n')
            def write(self, data):
                return len(data)
            @property
            def in_waiting(self):
                return min(17, len(self.data))
            def read(self, count):
                data = self.data[:count]
                del self.data[:count]
                return bytes(data)
        t = SerialTransport.__new__(SerialTransport)
        t.port = Port()
        t._pending = b""
        self.assertTrue(t.exchange({"T": 808, "rid": 42}, .1)["ok"])

    def test_standard_can_boundaries(self):
        for node in (1, 127):
            for seq in (0, 255, 256, 65535):
                identifier, data = can_encode({"T": 808, "rid": seq, "reliable": False}, node)
                self.assertEqual(identifier, 0x600 + node)
                self.assertEqual(data, bytes([seq & 255, 8, 0, 0, 0, 0, 0, 0]))
        for node in (0, 128):
            with self.assertRaises(ValueError):
                can_encode({"T": 808}, node)

    def test_can_status_correlation(self):
        class Bus:
            def send(self, message, timeout):
                assert not message.is_extended_id
                seq = bytes([message.data[0], message.data[1] & 0x7f])
                def frame(identifier, suffix):
                    return types.SimpleNamespace(arbitration_id=identifier, data=seq+bytes(suffix), is_extended_id=False, is_remote_frame=False, is_error_frame=False)
                self.frames = [frame(0x381, [123,0,211,255,1,1]), frame(0x181,[1,0,1,1,200,0]), frame(0x581,[0]), frame(0x281,[100,0,156,255,16,16])]
                unrelated = frame(0x581, [1])
                unrelated.is_extended_id = True
                wrong_op = frame(0x581, [1])
                wrong_op.data = bytes([seq[0], 7, 1])
                self.frames[:0] = [unrelated, wrong_op, frame(0x582, [1])]
            def recv(self, timeout):
                return self.frames.pop(0) if self.frames else None
        previous = sys.modules.get("can")
        sys.modules["can"] = types.SimpleNamespace(Message=lambda **kw: types.SimpleNamespace(**kw))
        try:
            result = CanTransport(Bus()).exchange({"T": 808, "rid": 42}, .1)
            self.assertEqual(result["wheels"][1]["current_raw"], -45)
            self.assertEqual(result["wheels"][1]["mps"], -.1)
        finally:
            if previous is None:
                del sys.modules["can"]
            else:
                sys.modules["can"] = previous

    def test_can_imu_and_missing_sample(self):
        self.assertEqual(can_encode({"T": 740, "rid": 42}, 127),
                         (0x67f, bytes([42, 0x8e, 0, 0, 0, 0, 0, 0])))

        class Bus:
            def __init__(self, metadata):
                self.metadata = metadata

            def send(self, message, timeout):
                def frame(identifier, data):
                    return types.SimpleNamespace(arbitration_id=identifier, data=bytes(data), is_extended_id=False,
                                                 is_remote_frame=False, is_error_frame=False)
                seq = message.data[0]
                self.frames = [frame(0x1ff, [seq, 8, 1, 1, 1, 1, 200, 0]),
                               frame(0x3ff, [seq, 14, 0x20, 0xff, 0, 0, 0x80, 0]),
                               frame(0x5ff, [seq, 14, 0]),
                               frame(0x1ff, [seq, 14, *self.metadata]),
                               frame(0x2ff, [seq, 14, 0, 0xfc, 0, 0, 0, 0x10])]

            def recv(self, timeout):
                return self.frames.pop(0) if self.frames else None

        with patch.dict(sys.modules, {"can": types.SimpleNamespace(Message=lambda **kw: types.SimpleNamespace(**kw))}):
            result = Client(CanTransport(Bus([3, 7, 0, 0x80, 0xfd, 107]), 127)).imu()
            self.assertEqual(result["accel_g"], (-.25, 0, 1))
            self.assertEqual(result["gyro_dps"], (-3.5, 0, 2))
            self.assertEqual(result["temperature_c"], -2.5)
            self.assertEqual(result["sample_age_ms"], 7)
            self.assertEqual(result["address"], 107)

            result = Client(CanTransport(Bus([0, 0xff, 0xff, 0, 0, 0]), 127)).imu()
            self.assertTrue(result["ok"])
            self.assertFalse(result["present"])
            self.assertFalse(result["valid"])
            self.assertIsNone(result["sample_age_ms"])
            self.assertIsNone(result["accel_g"])

    def test_http_acceptance_and_execution(self):
        class Handler(BaseHTTPRequestHandler):
            result = {}
            def do_POST(self):
                command = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                Handler.result = {"rid": command["rid"], "ok": True}
                self.send_response(202)
                self.end_headers()
            def do_GET(self):
                self.send_response(200)
                self.end_headers()
                self.wfile.write(json.dumps(Handler.result).encode())
            def log_message(self, *_):
                pass
        server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        try:
            c = Client(HttpTransport(f"http://127.0.0.1:{server.server_port}"))
            self.assertTrue(c.light(.1)["ok"])
        finally:
            server.shutdown()
            thread.join()
            server.server_close()

    def test_bounded_helper_stops_on_error(self):
        class Broken(Fake):
            def exchange(self, command, timeout):
                raise TimeoutError("simulated loss")
        link = Broken()
        with self.assertRaises(TimeoutError):
            Client(link).drive_for(.03, 0, .2, 1)
        self.assertEqual(link.commands, [{"T": 800}])

    def test_payload_limit(self):
        with self.assertRaises(ValueError):
            encode_json({"T": 1, "data": "x"*256})

    def test_websocket_correlation_and_close(self):
        class Socket:
            def __init__(self):
                self.messages = iter(['noise', '{"rid":99,"ok":false}', '{"rid":42,"ok":true}', ''])
            def send(self, data):
                self.sent = json.loads(data)
            def settimeout(self, timeout):
                self.timeout = timeout
            def recv(self):
                return next(self.messages)
        t = WebSocketTransport.__new__(WebSocketTransport)
        t.socket = Socket()
        self.assertTrue(t.exchange({"T":808,"rid":42}, .1)["ok"])
        with self.assertRaises(ConnectionError):
            t.exchange({"T":808,"rid":43}, .1)


if __name__ == "__main__":
    unittest.main()
