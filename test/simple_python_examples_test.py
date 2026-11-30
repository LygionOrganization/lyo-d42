"""Check that user-facing JSON examples stay independent of the SDK."""
import ast
from pathlib import Path
import unittest

class Clock:
    def __init__(self, interrupt=False):
        self.now = 0
        self.sleeps = 0
        self.interrupt = interrupt

    def monotonic(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds
        self.sleeps += 1
        if self.interrupt and self.sleeps == 4:
            raise KeyboardInterrupt


class ExampleTests(unittest.TestCase):
    def test_json_examples_have_no_sdk_imports(self):
        root = Path(__file__).resolve().parents[1] / "examples/python"
        for path in root.rglob("*.py"):
            if path.is_relative_to(root / "linux_spi_can"):
                continue
            tree = ast.parse(path.read_text(encoding="utf-8"))
            for node in ast.walk(tree):
                if isinstance(node, ast.ImportFrom):
                    self.assertFalse((node.module or "").startswith("lyo_d42"), str(path))
                elif isinstance(node, ast.Import):
                    self.assertFalse(any(n.name.startswith("lyo_d42") for n in node.names), str(path))

if __name__ == "__main__":
    unittest.main()
