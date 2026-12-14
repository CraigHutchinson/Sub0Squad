#!/usr/bin/env python3
"""Data-defined shootout scenarios: a fixture directory plus a ``scenario.json``, no runner code.

A new scenario is added by dropping ``scenarios/<slug>/scenario.json`` and ``scenarios/<slug>/fixture/`` (the materialised sandbox,
stubs included). Each task names the function a worker implements and the file it lives in; the design document is the file whose
sections describe the tasks. The oracle is a command run inside a copy of the finished sandbox; it must fail on the untouched
fixture and pass on a correct solution (``selftest`` checks the first half). Files no task is assigned must stay byte-identical.

``scenario.json``: slug, title, summary, layout, design_file, oracle (argv list), tasks [{worker, target, file}], task_noun.
"""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE / "scenarios"
ORACLE_TIMEOUT = 60


@dataclass(frozen=True)
class Spec:
    slug: str
    title: str
    summary: str
    layout: str
    design_file: str
    oracle: tuple[str, ...]
    tasks: tuple[tuple[str, str, str], ...]  # (worker, target, file)
    task_noun: str
    fixture_dir: Path

    @property
    def assigned_files(self) -> set[str]:
        return {file for _, _, file in self.tasks}


def load(directory: Path) -> Spec:
    raw = json.loads((directory / "scenario.json").read_text(encoding="utf-8"))
    spec = Spec(
        slug=raw["slug"], title=raw["title"], summary=raw["summary"], layout=raw["layout"], design_file=raw["design_file"],
        oracle=tuple(raw["oracle"]), tasks=tuple((t["worker"], t["target"], t["file"]) for t in raw["tasks"]),
        task_noun=raw.get("task_noun", "functions"), fixture_dir=directory / "fixture")
    if spec.slug != directory.name:
        raise ValueError(f"{directory}: slug {spec.slug!r} must equal the directory name")
    missing = [f for f in (spec.design_file, *spec.assigned_files) if not (spec.fixture_dir / f).is_file()]
    if missing:
        raise ValueError(f"{directory}: fixture lacks {missing}")
    return spec


def discover() -> dict[str, Spec]:
    return {d.name: load(d) for d in sorted(ROOT.iterdir()) if (d / "scenario.json").is_file()} if ROOT.is_dir() else {}


def setup_sandbox(spec: Spec, root: Path) -> Path:
    """Copy the fixture with LF line endings; the untouched fixture must fail its oracle."""
    root.mkdir(parents=True, exist_ok=True)
    for path in sorted(spec.fixture_dir.rglob("*")):
        if path.is_file():
            target = root / path.relative_to(spec.fixture_dir)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(path.read_bytes().replace(b"\r\n", b"\n"))
    if run_oracle(spec, root)[0]:
        raise SystemExit(f"error: {spec.slug} fixture passes its oracle before any edit")
    return root


def run_oracle(spec: Spec, root: Path) -> tuple[bool, str]:
    try:
        command = list(spec.oracle)
        if command[0] == "python":
            command[0] = sys.executable
        done = subprocess.run(command, cwd=root, capture_output=True, text=True, timeout=ORACLE_TIMEOUT, check=False,
                              env={**__import__("os").environ, "PYTHONDONTWRITEBYTECODE": "1"})
    except (OSError, subprocess.SubprocessError) as exc:
        return False, f"oracle did not run: {exc}"
    return done.returncode == 0, (done.stdout + done.stderr)[-4000:]


def verify_sandbox(spec: Spec, root: Path) -> tuple[bool, dict]:
    passed, output = run_oracle(spec, root)
    return passed, {"passed": passed, "testOutput": output, "scenario": spec.slug}


def render_assignment(spec: Spec, root: Path, target: str, file: str, *, include_workspace: bool = True) -> str:
    where = f"In workspace {root}, implement" if include_workspace else "Implement"
    count = {1: "one", 2: "two", 3: "three", 4: "four", 5: "five", 6: "six"}.get(len(spec.tasks), str(len(spec.tasks)))
    return (
        f"You are one of {count} concurrent workers on a small set of {spec.task_noun}. {where} only `{target}` in {file} "
        f"according to {spec.design_file}, preserving all other code. Other workers are editing the other assigned definitions. "
        f"Do not modify other files, the tests or {spec.design_file}. Do not run tests while the other workers are active. "
        "Work yourself without delegation. Do not inspect the reference harness or the other arm. ")


def selftest() -> int:
    specs = discover()
    if not specs:
        print("no scenario specs found")
        return 1
    failures = []
    for slug, spec in specs.items():
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "w"
            try:
                setup_sandbox(spec, root)
            except SystemExit as exc:
                failures.append(str(exc))
                continue
            solution = spec.fixture_dir.parent / "solution"
            for path in solution.glob("*") if solution.is_dir() else ():
                shutil.copyfile(path, root / path.name)
            if not solution.is_dir() or not verify_sandbox(spec, root)[0]:
                failures.append(f"{slug}: the reference solution does not pass the oracle")
    print("SCENARIO SPECS " + ("FAILED: " + "; ".join(failures) if failures else f"OK: {', '.join(specs)}"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(selftest())
