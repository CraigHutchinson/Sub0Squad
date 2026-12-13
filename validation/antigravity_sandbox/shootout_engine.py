"""Shared process and adapter contracts for agentic benchmark engines.

Adapters own engine-specific command construction, tool-event interpretation,
and telemetry. Scenario harnesses own fixtures, prompts, correctness, and
comparison. Engines should preserve native logs and return unavailable metrics
as unknown, never as fabricated zeroes. An adapter must expose its identity and
all behavior-affecting settings for conservative baseline matching.
"""

from __future__ import annotations

import os
import signal
import subprocess
import time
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
) -> ProcessResult:
    """Run one POSIX agent process and retain unmodified output streams.

    A timed-out process group is killed and reaped so its children cannot keep
    mutating the fixture. No shell is used, and execution is explicitly limited
    to POSIX until an equivalent safe Windows job-object backend is implemented.
    """
    if os.name != "posix":
        raise NotImplementedError("process-group execution requires POSIX")
    started = time.monotonic()
    exit_code = None
    timed_out = False
    launch_error = None
    with stdout_path.open("wb") as stdout, stderr_path.open("wb") as stderr:
        try:
            process = subprocess.Popen(
                list(argv), cwd=cwd, stdin=subprocess.DEVNULL, stdout=stdout,
                stderr=stderr, env=dict(env), start_new_session=True,
            )
        except OSError as exc:
            launch_error = str(exc)
        else:
            try:
                exit_code = process.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                timed_out = True
                # The child is not reaped, so its process group ID is reserved.
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                exit_code = process.wait()
    return {
        "exit_code": exit_code,
        "timed_out": timed_out,
        "launch_error": launch_error,
        "wall_seconds": round(time.monotonic() - started, 3),
    }
