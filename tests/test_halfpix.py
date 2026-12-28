"""Pixel shaders for passes with half the pixels across (o2n/halfpix.h)."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class HalfPix(unittest.TestCase):
    def test_code(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "halfpix"
            subprocess.run(["cc", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "include"),
                            str(ROOT / "tests/halfpix.c"), str(ROOT / "src/common/halfpix.c"),
                            "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stderr)


if __name__ == "__main__":
    unittest.main()
