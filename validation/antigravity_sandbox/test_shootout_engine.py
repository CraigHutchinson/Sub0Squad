#!/usr/bin/env python3
"""Model-free tests for shared agent-process execution."""

import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

from engine_adapter_schema import validate_agent_outcome
from shootout_engine import run_process


@unittest.skipUnless(os.name == "posix", "POSIX process-group backend")
class ProcessTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.stdout = self.root / "stdout"
        self.stderr = self.root / "stderr"

    def run_child(self, argv, timeout=3):
        return run_process(argv, cwd=self.root, stdout_path=self.stdout,
                           stderr_path=self.stderr, timeout=timeout, env=os.environ)

    def test_streams_and_exit_are_preserved(self):
        result = self.run_child([sys.executable, "-c", "import sys; print('out'); print('err', file=sys.stderr); sys.exit(7)"])
        outcome = json.loads(self.stdout.with_suffix(".outcome.json").read_text())
        self.assertEqual(validate_agent_outcome(outcome), [])
        self.assertEqual(outcome["status"], "failed")
        self.assertIsNone(outcome["usage"]["promptTokens"])
        self.assertEqual(result["exit_code"], 7)
        self.assertFalse(result["timed_out"])
        self.assertEqual(self.stdout.read_text(), "out\n")
        self.assertEqual(self.stderr.read_text(), "err\n")

    def test_timeout_kills_process_group(self):
        marker = self.root / "late-write"
        child = "import pathlib,time; time.sleep(0.5); pathlib.Path(%r).write_text('bad')" % str(marker)
        parent = "import subprocess,sys,time; subprocess.Popen([sys.executable, '-c', %r]); time.sleep(10)" % child
        result = self.run_child([sys.executable, "-c", parent], timeout=0.1)
        self.assertTrue(result["timed_out"])
        self.assertIsNotNone(result["exit_code"])
        import time
        time.sleep(0.7)
        self.assertFalse(marker.exists())

    def test_launch_error_is_reported(self):
        result = self.run_child([str(self.root / "not-found")])
        self.assertIsNone(result["exit_code"])
        self.assertTrue(result["launch_error"])
        self.assertFalse(result["timed_out"])


if __name__ == "__main__":
    unittest.main()
