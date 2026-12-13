#!/usr/bin/env python3
"""Deterministic mock adapter implementing ``engine-adapter-1`` for M0 tests."""

from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path

from engine_adapter_schema import (
    validate_adapter_probe,
    validate_agent_outcome,
    validate_agent_task,
)


def _cmd_probe() -> int:
    payload = {
        "schema": "adapter-probe-1",
        "vendor": "mock",
        "ready": True,
        "version": "1.0.0",
        "capabilities": {
            "mcp": True,
            "workspaceContainment": True,
            "structuredTelemetry": True,
        },
        "missingPrereqs": [],
    }
    errors = validate_adapter_probe(payload)
    if errors:
        sys.stderr.write("\n".join(errors) + "\n")
        return 2
    sys.stdout.write(json.dumps(payload, indent=2) + "\n")
    return 0


def _build_outcome(mode: str, artifact_rel: str) -> dict[str, object]:
    base_identity = {
        "vendor": "mock",
        "adapterVersion": "1.0.0",
        "cliVersion": "mock-1.0",
        "model": mode,
        "settingsFingerprint": f"mock:{mode}",
    }
    null_usage = {
        "promptTokens": None,
        "completionTokens": None,
        "cachedTokens": None,
        "reasoningTokens": None,
        "reviewerTokens": None,
        "wallMs": 5,
        "costUsd": None,
    }
    if mode == "ok":
        return {
            "schema": "agent-outcome-1",
            "status": "ok",
            "failureClass": None,
            "retryAfterSec": None,
            "identity": base_identity,
            "usage": {
                "promptTokens": 120,
                "completionTokens": 48,
                "cachedTokens": 32,
                "reasoningTokens": None,
                "reviewerTokens": None,
                "wallMs": 12,
                "costUsd": 0.0,
            },
            "toolCalls": [{"kind": "mcp", "name": "canvas_edit_section", "target": "app.py", "ok": True}],
            "nativeArtifacts": [artifact_rel],
        }
    if mode == "unknown_telemetry":
        return {
            "schema": "agent-outcome-1",
            "status": "ok",
            "failureClass": None,
            "retryAfterSec": None,
            "identity": base_identity,
            "usage": {k: None for k in null_usage},
            "toolCalls": [],
            "nativeArtifacts": [artifact_rel],
        }
    if mode in ("compile_error", "quota_exhausted", "rate_limited", "auth_required", "engine_timeout"):
        return {
            "schema": "agent-outcome-1",
            "status": "failed",
            "failureClass": mode,
            "retryAfterSec": 30 if mode == "rate_limited" else None,
            "identity": base_identity,
            "usage": null_usage,
            "toolCalls": [],
            "nativeArtifacts": [artifact_rel],
        }
    raise ValueError(f"unsupported mock outcome mode: {mode}")


def _cmd_run(task_path: Path, out_path: Path) -> int:
    task = json.loads(task_path.read_text(encoding="utf-8"))
    task_errors = validate_agent_task(task)
    if task_errors:
        sys.stderr.write("invalid task: " + "; ".join(task_errors) + "\n")
        return 2

    artifacts_dir = Path(task["artifactsDir"])
    artifacts_dir.mkdir(parents=True, exist_ok=True)
    log_name = "native.log"
    mode = os.environ.get("SUB0SQUAD_MOCK_OUTCOME") or str(task.get("model") or "ok")
    (artifacts_dir / log_name).write_text(f"mock-adapter mode={mode}\n", encoding="utf-8")

    outcome = _build_outcome(mode, log_name)
    out_errors = validate_agent_outcome(outcome)
    if out_errors:
        sys.stderr.write("invalid outcome: " + "; ".join(out_errors) + "\n")
        return 2

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(outcome, indent=2) + "\n", encoding="utf-8")
    return 0 if outcome["status"] == "ok" else 1


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Mock engine-adapter-1 runner")
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("probe")
    run_p = sub.add_parser("run")
    run_p.add_argument("--task", required=True, type=Path)
    run_p.add_argument("--out", required=True, type=Path)
    args = parser.parse_args(argv)
    if args.cmd == "probe":
        return _cmd_probe()
    return _cmd_run(args.task, args.out)


if __name__ == "__main__":
    raise SystemExit(main())
