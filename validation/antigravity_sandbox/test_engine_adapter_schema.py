#!/usr/bin/env python3
"""Unit tests for canonical engine-adapter-1 schemas and mock_adapter.py."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SANDBOX_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SANDBOX_DIR))

from engine_adapter_schema import (  # noqa: E402
    validate_adapter_probe,
    validate_agent_outcome,
    validate_agent_task,
    validate_ladder_spec,
)


class EngineAdapterSchemaTests(unittest.TestCase):
    def test_valid_and_invalid_probe(self) -> None:
        valid = {
            "schema": "adapter-probe-1",
            "vendor": "claude",
            "ready": True,
            "version": "2.1.322",
            "capabilities": {"mcp": True},
            "missingPrereqs": [],
        }
        self.assertEqual(validate_adapter_probe(valid), [])
        bad = dict(valid, schema="wrong", ready="yes", missingPrereqs=[1])
        self.assertGreaterEqual(len(validate_adapter_probe(bad)), 3)

    def test_valid_and_invalid_task(self) -> None:
        valid = {
            "schema": "agent-task-1",
            "workspaceDir": "/tmp/ws",
            "artifactsDir": "/tmp/art",
            "allowedWritePaths": ["src/main.cpp"],
            "promptText": "Implement add()",
            "timeoutSec": 60,
        }
        self.assertEqual(validate_agent_task(valid), [])
        bad = dict(valid, timeoutSec=0, allowedWritePaths="src/main.cpp")
        self.assertEqual(len(validate_agent_task(bad)), 2)

    def test_valid_and_invalid_outcome(self) -> None:
        valid = {
            "schema": "agent-outcome-1",
            "status": "failed",
            "failureClass": "quota_exhausted",
            "retryAfterSec": None,
            "identity": {"vendor": "codex", "model": "codex-medium"},
            "usage": {
                "promptTokens": None,
                "completionTokens": None,
                "cachedTokens": None,
                "reasoningTokens": None,
                "reviewerTokens": None,
                "wallMs": 100,
                "costUsd": None,
            },
            "nativeArtifacts": ["stdout.log"],
        }
        self.assertEqual(validate_agent_outcome(valid), [])
        bad = dict(valid, status="ok", failureClass="quota_exhausted")
        self.assertIn("failureClass must be null when status is 'ok'", validate_agent_outcome(bad))

    def test_valid_and_invalid_ladder(self) -> None:
        valid = {
            "schema": "ladder-1",
            "roles": {
                "developer": [
                    {"level": 0, "name": "local", "candidates": ["basalt"], "maxTaskAttempts": 2},
                    {"level": 1, "name": "mid", "candidates": ["codex", "claude"], "selection": "ordered", "maxTaskAttempts": 1},
                ]
            },
        }
        self.assertEqual(validate_ladder_spec(valid), [])
        bad = {
            "schema": "ladder-1",
            "roles": {
                "developer": [
                    {"level": 1, "candidates": ["a"]},
                    {"level": 1, "candidates": [], "selection": "random", "maxTaskAttempts": 0},
                ]
            },
        }
        self.assertGreaterEqual(len(validate_ladder_spec(bad)), 4)

    def test_mock_adapter_probe_and_outcomes(self) -> None:
        mock_py = SANDBOX_DIR / "mock_adapter.py"
        probe_res = subprocess.run(
            [sys.executable, str(mock_py), "probe"],
            check=False, capture_output=True, text=True,
        )
        self.assertEqual(probe_res.returncode, 0, probe_res.stderr)
        self.assertEqual(validate_adapter_probe(json.loads(probe_res.stdout)), [])

        cases = [
            ("ok", 0, "ok", None),
            ("unknown_telemetry", 0, "ok", None),
            ("compile_error", 1, "failed", "compile_error"),
            ("quota_exhausted", 1, "failed", "quota_exhausted"),
            ("rate_limited", 1, "failed", "rate_limited"),
            ("auth_required", 1, "failed", "auth_required"),
            ("engine_timeout", 1, "failed", "engine_timeout"),
        ]
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for mode, expected_rc, expected_status, expected_fc in cases:
                art = root / mode / "artifacts"
                task_path = root / mode / "task.json"
                out_path = root / mode / "outcome.json"
                task_path.parent.mkdir(parents=True, exist_ok=True)
                task_path.write_text(json.dumps({
                    "schema": "agent-task-1",
                    "workspaceDir": str(root / "ws"),
                    "artifactsDir": str(art),
                    "allowedWritePaths": ["app.py"],
                    "promptText": "Do work",
                    "timeoutSec": 30,
                    "model": mode,
                }), encoding="utf-8")
                res = subprocess.run(
                    [sys.executable, str(mock_py), "run", "--task", str(task_path), "--out", str(out_path)],
                    check=False, capture_output=True, text=True,
                )
                self.assertEqual(res.returncode, expected_rc, res.stderr)
                outcome = json.loads(out_path.read_text(encoding="utf-8"))
                self.assertEqual(validate_agent_outcome(outcome), [])
                self.assertEqual(outcome["status"], expected_status)
                self.assertEqual(outcome["failureClass"], expected_fc)
                self.assertTrue((art / "native.log").is_file())
                if mode == "unknown_telemetry":
                    self.assertTrue(all(v is None for v in outcome["usage"].values()))
                if mode == "rate_limited":
                    self.assertEqual(outcome["retryAfterSec"], 30)


if __name__ == "__main__":
    unittest.main()
