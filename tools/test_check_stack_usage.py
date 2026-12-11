#!/usr/bin/env python3
"""Fixture tests for check_stack_usage.py (CI-18)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "check_stack_usage.py"

UNDER = (
    "src/Core.cpp:42:6:void DomoticsCore::Core::begin()\t512\tstatic\n"
    "src/Storage.cpp:10:5:bool Storage::open()\t1024\tstatic\n"
)
OVER = UNDER + "src/Log.cpp:77:13:void logPromotedRecord(const Record&)\t1168\tstatic\n"


def run(su_text, *extra):
    with tempfile.TemporaryDirectory() as d:
        f = Path(d) / "obj" / "Log.cpp.su"
        f.parent.mkdir()
        f.write_text(su_text)
        return subprocess.run([sys.executable, str(SCRIPT), *extra, d],
                              capture_output=True, text=True)


class CheckStackUsage(unittest.TestCase):
    def test_frame_too_big_warns_and_passes(self):
        r = run(OVER)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        lines = r.stdout.splitlines()
        self.assertEqual(len(lines), 1, r.stdout)
        self.assertIn("warning", lines[0])
        self.assertIn("void logPromotedRecord(const Record&)", lines[0])
        self.assertIn("1168 B", lines[0])
        self.assertIn("src/Log.cpp:77", lines[0])

    def test_within_limits_no_warning(self):
        r = run(UNDER)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(r.stdout, "")
        self.assertNotIn("warning", r.stderr)

    def test_limit_argument(self):
        r = run(UNDER, "--limit", "500")
        self.assertEqual(r.returncode, 0)
        self.assertIn("DomoticsCore::Core::begin()", r.stdout)
        self.assertIn("Storage::open()", r.stdout)


if __name__ == "__main__":
    unittest.main()
