import os
import tempfile
import unittest
from pathlib import Path

import cli_identity


class StaleGate(unittest.TestCase):
    def test_source_newer_than_executable_is_stale(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "lib").mkdir()
            exe = root / "cli.exe"
            exe.write_bytes(b"x")
            src = root / "lib" / "a.cpp"
            src.write_text("//\n")
            os.utime(exe, (1000, 1000))
            os.utime(src, (2000, 2000))
            self.assertEqual(cli_identity.newest_source(root), (2000.0, os.path.join("lib", "a.cpp")))
            self.assertGreater(cli_identity.newest_source(root)[0], exe.stat().st_mtime)

    def test_broken_executable_fails_smoke(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "cli.exe"
            exe.write_bytes(b"not a program")
            try:
                error = cli_identity.smoke(exe, None)
            except OSError:
                return   # the OS refused to start it, which the gate also reports as a failure
            self.assertTrue(error)


if __name__ == "__main__":
    unittest.main()
