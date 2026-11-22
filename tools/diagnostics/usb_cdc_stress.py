"""Measure mixed, read-only JSON traffic over USB CDC. Requires pyserial."""
import argparse
import json
import math
import secrets
import threading
import time

import serial


class NoInitialReply(RuntimeError):
    pass


class Receiver:
    def __init__(self):
        self.condition = threading.Condition()
        self.stopped = threading.Event()
        self.probe_id = None
        self.reply = self.error = None
        self.rx = self.invalid = self.byte_count = 0

    def read(self, port):
        tail = bytearray()
        dropping = False
        try:
            while not self.stopped.is_set():
                data = port.read(min(8192, port.in_waiting or 1))
                if not data:
                    continue
                lines = data.split(b"\n")
                with self.condition:
                    self.byte_count += len(data)
                    for i, piece in enumerate(lines):
                        if not dropping:
                            tail.extend(piece)
                            if len(tail) > 8192:
                                tail.clear()
                                dropping = True
                                self.invalid += 1
                        if i == len(lines) - 1:
                            break
                        if not dropping and tail.strip():
                            self.record(tail)
                        tail.clear()
                        dropping = False
                    self.condition.notify_all()
        except (OSError, serial.SerialException) as exc:
            with self.condition:
                self.error = exc
                self.condition.notify_all()

    def record(self, line):
        try:
            obj = json.loads(line)
        except (ValueError, UnicodeError):
            self.invalid += 1
            return
        if not isinstance(obj, dict):
            return
        if self.probe_id is not None and obj.get("rid") == self.probe_id:
            self.reply = obj
        elif obj.get("rid") is None and obj.get("T") in (604, 740):
            # Unnumbered T603 produces one T604 settings record. T740 reports as T740.
            self.rx += 1

    def counts(self):
        with self.condition:
            if self.error:
                raise self.error
            return self.rx, self.invalid, self.byte_count

    def probe(self, port, cmd, timeout=1):
        rid = secrets.randbits(30)
        with self.condition:
            self.probe_id, self.reply = rid, None
            data = (json.dumps(dict(cmd, reliable=True, rid=rid)) + "\n").encode()
            if port.write(data) != len(data):
                raise RuntimeError("Incomplete USB probe write")
            self.condition.wait_for(lambda: self.reply is not None or self.error, timeout)
            self.probe_id = None
            if self.error:
                raise self.error
            return self.reply


def status(port, reader):
    # Reopening CDC can lose the first request. Retry only these read-only probes.
    for _ in range(2):
        reply = reader.probe(port, {"T": 808, "brief": True})
        if reply and reply.get("T") == 808 and reply.get("ok"):
            return reply
    for _ in range(2):
        reply = reader.probe(port, {"T": 603})
        if reply and reply.get("command_T") == 603 and reply.get("dispatched"):
            return {}
    return None


def rates(label, elapsed, sent, received, bad, rx_bytes):
    print(f"{label}  TX {sent/elapsed:.1f} Hz  RX {received/elapsed:.1f} Hz  "
          f"sent={sent}  replies={received}  invalid_lines={bad}  RX_bytes/s={rx_bytes/elapsed:.0f}", flush=True)


def run(port, seconds, rate):
    reader = Receiver()
    worker = threading.Thread(target=reader.read, args=(port,), daemon=True)
    worker.start()
    try:
        before = status(port, reader)
        if before is None:
            _, invalid, total = reader.counts()
            raise NoInitialReply(f"No matching T808 or T603 reply (RX {total} bytes, {invalid} invalid lines). "
                               "Check that USB JSON replies are enabled and this is the native USB CDC port.")
        if "boot_id" not in before:
            print("Link ready. Boot tracking unavailable; measuring TX and RX.", flush=True)
        batch = min(32, max(1, int(rate / 100))) if rate else 32
        queries = (b'{"T":603,"reliable":false}\n', b'{"T":740,"reliable":false}\n')
        batches = [b"".join(queries[(offset+i) % 2] for i in range(batch)) for offset in range(2)]
        rx0, bad0, bytes0 = reader.counts()
        last_rx, last_bad, last_bytes = rx0, bad0, bytes0
        sent = last_sent = 0
        started = last = time.monotonic()
        end = started + seconds
        while (now := time.monotonic()) < end:
            if now - last >= 1:
                rx, bad, total_bytes = reader.counts()
                rates("interval", now-last, sent-last_sent, rx-last_rx, bad-last_bad, total_bytes-last_bytes)
                last, last_sent, last_rx, last_bad, last_bytes = now, sent, rx, bad, total_bytes
            due = started + sent/rate if rate else now
            if due > now:
                time.sleep(min(due, end, last+1)-now)
                continue
            data = batches[sent % 2]
            if port.write(data) != len(data):
                raise RuntimeError("Incomplete USB batch write")
            sent += batch
        elapsed = time.monotonic()-started
        rx, bad, total_bytes = reader.counts()
        rates("average ", elapsed, sent, rx-rx0, bad-bad0, total_bytes-bytes0)
        after = status(port, reader)
        if after is None:
            raise RuntimeError("No matching status or settings reply after load")
        if "boot_id" in before and "boot_id" in after:
            if after["boot_id"] != before["boot_id"]:
                raise RuntimeError("Boot ID changed during the test")
            print(f"boot_id={after['boot_id']}  uptime_ms={after['uptime_ms']}  "
                  f"lost_bytes_delta={after['usb_rx_lost_bytes']-before['usb_rx_lost_bytes']}")
        else:
            print("End probe passed. Restart and driver overflow checks unavailable.")
        if rx == rx0:
            raise RuntimeError("No complete load replies during the measurement")
    finally:
        reader.stopped.set()
        worker.join(timeout=2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--seconds", type=float, default=300)
    parser.add_argument("--rate", type=float, default=2000, help="commands/s; 0 = unpaced")
    args = parser.parse_args()
    if not math.isfinite(args.seconds) or args.seconds <= 0 or not math.isfinite(args.rate) or args.rate < 0:
        parser.error("Expected positive seconds and nonnegative rate")
    try:
        for attempt in range(3):
            try:
                with serial.Serial(args.port, 115200, timeout=.05, write_timeout=2) as port:
                    run(port, args.seconds, args.rate)
                break
            except NoInitialReply as exc:
                if attempt == 2:
                    raise
                print(f"{exc} Reopening {args.port} for a read-only probe.", flush=True)
                time.sleep(.3)
    except (RuntimeError, OSError, serial.SerialException) as exc:
        parser.exit(1, f"{args.port}: {exc}\n")


if __name__ == "__main__":
    main()
