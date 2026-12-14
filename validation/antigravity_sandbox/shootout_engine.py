"""Shared process and adapter contracts for agentic benchmark engines.

Adapters own engine-specific command construction, tool-event interpretation,
and telemetry. Scenario harnesses own fixtures, prompts, correctness, and
comparison. Engines should preserve native logs and return unavailable metrics
as unknown, never as fabricated zeroes. An adapter must expose its identity and
all behavior-affecting settings for conservative baseline matching.
"""

from __future__ import annotations

import os
import json
import shutil
import subprocess
from pathlib import Path
from typing import Mapping, Protocol, Sequence, TypedDict


class ProcessResult(TypedDict):
    exit_code: int | None
    timed_out: bool
    launch_error: str | None
    wall_seconds: float


class EngineAdapter(Protocol):
    """Extension boundary for another CLI or service-backed agent engine.

    ``identity`` must describe the engine/model/settings for provenance and
    fingerprinting without secrets. ``run_worker`` receives a scenario-built
    prompt, workspace, and new artifact directory. Its result should preserve
    native artifacts and explicitly distinguish unavailable measurements from
    zero. It must not decide whether the scenario itself passed.

    Native tools, MCP calls, and usage are normalized by the adapter, with raw
    events retained so platform-specific ambiguities remain auditable. Approval
    configuration is explicit and subject to the same policy in both arms.
    """

    def identity(self) -> Mapping[str, object]: ...

    def run_worker(self, *, prompt: str, workspace: Path, artifacts: Path) -> Mapping[str, object]: ...


def run_process(
    argv: Sequence[str],
    *,
    cwd: Path,
    stdout_path: Path,
    stderr_path: Path,
    timeout: float,
    env: Mapping[str, str],
    codex_model: str = "",
) -> ProcessResult:
    """Delegate process-tree lifetime to cli-agent and retain both native streams."""
    binary = (os.environ.get("SUB0SQUAD_EXE") or shutil.which("sub0squad")
              or Path(__file__).resolve().parents[2] / "out/build/dev/sub0squad")
    command = [str(Path(binary).resolve()), "cli-agent", "--supervise",
               str(max(1, round(timeout * 1000))), str(stdout_path.resolve()),
               str(stderr_path.resolve()), codex_model, "--", *argv]
    result = subprocess.run(command, cwd=cwd, env=dict(env), stdin=subprocess.DEVNULL,
                            capture_output=True, text=True, check=False)
    if not result.stdout:
        raise RuntimeError(f"cli-agent exited {result.returncode}: {result.stderr}")
    outcome = json.loads(result.stdout)
    if outcome.get("schema") != "agent-outcome-1":
        raise ValueError("expected agent-outcome-1 from cli-agent")
    stdout_path.with_suffix(".outcome.json").write_text(result.stdout, encoding="utf-8")
    failure = outcome["failureClass"]
    missing = failure == "adapter_missing"
    return {
        "exit_code": None if missing else result.returncode,
        "timed_out": failure == "engine_timeout",
        "launch_error": outcome.get("errorDetail") if missing else None,
        "wall_seconds": outcome["usage"]["wallMs"] / 1000,
    }
