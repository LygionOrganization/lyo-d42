"""Exercise the diagnostic's CDC framing and counters without opening a serial port."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/diagnostics"))
import usb_cdc_stress as stress


class StressTests(unittest.TestCase):
    def test_fragmented_records_and_truncated_status(self):
        reader = stress.Receiver()
        reader.probe_id = 17
        chunks = iter([b'{"T":808,"rid":17,"boot', b'\n\r\n{"T":604}\r\n{"T":74',
                       b'0,"ok":false}\n{"T":808,"rid":17,"boot_id":12}\n',
                       b"x" * 8193, b'{"T":740}\n'])

        class Port:
            in_waiting = 0

            def read(self, _):
                data = next(chunks, b"")
                if not data:
                    reader.stopped.set()
                return data

        reader.read(Port())
        self.assertEqual(reader.reply["boot_id"], 12)
        self.assertEqual(reader.rx, 2)
        self.assertEqual(reader.invalid, 2)

    def test_legacy_settings_fallback(self):
        from unittest.mock import Mock
        reader = Mock()
        reader.probe.side_effect = [None, None, {"command_T": 603, "dispatched": True}]
        self.assertEqual(stress.status(None, reader), {})


if __name__ == "__main__":
    unittest.main()
