"""Pre-run gate: the Canvas CLI under test must be built from the checkout under test.

The CLI has no version command, so identity is evidence: the checkout's revision and dirty
state, the executable's hash, and whether any CLI source is newer than the executable.
"""
from __future__ import annotations

import hashlib
import os
import subprocess
import tempfile
from pathlib import Path

SOURCE_DIRS = ("lib", "apps", "src", "cmake")
SOURCE_SUFFIXES = {".cpp", ".hpp", ".h", ".c", ".txt", ".cmake"}


def _git(root: Path, *argv: str) -> str:
    done = subprocess.run(["git", "-C", str(root), *argv], capture_output=True, text=True, timeout=30, check=False)
    return done.stdout.strip() if done.returncode == 0 else ""


def newest_source(root: Path) -> tuple[float, str]:
    newest, name = 0.0, ""
    for top in SOURCE_DIRS:
        for path in (root / top).rglob("*") if (root / top).is_dir() else ():
            if path.suffix in SOURCE_SUFFIXES and path.is_file() and path.stat().st_mtime > newest:
                newest, name = path.stat().st_mtime, str(path.relative_to(root))
    return newest, name


def smoke(exe: Path, runtime_dir: Path | None) -> str:
    """Return an error string, or empty when the CLI folds a one-function file."""
    env = dict(os.environ)
    if runtime_dir:
        env["PATH"] = str(runtime_dir) + os.pathsep + env.get("PATH", "")
    with tempfile.TemporaryDirectory() as tmp:
        sample = Path(tmp) / "probe.py"
        sample.write_text("def probe():\n    return 1\n", newline="\n")
        done = subprocess.run([str(exe), "fold", str(sample), "names"], capture_output=True, text=True, env=env, timeout=60, check=False)
    return "" if done.returncode == 0 and "probe" in done.stdout else f"fold smoke exited {done.returncode}: {done.stderr.strip()[:200]}"


def check(canvas_exe: Path, mcp_script: Path, runtime_dir: Path | None, allow_stale: bool = False) -> dict:
    """Raise RuntimeError when the executable is stale or broken; return the identity record."""
    root = Path(_git(mcp_script.resolve().parent, "rev-parse", "--show-toplevel") or mcp_script.resolve().parents[2])
    exe_time = canvas_exe.stat().st_mtime
    src_time, src_name = newest_source(root)
    record = {
        "checkout": root.name, "revision": _git(root, "rev-parse", "--short", "HEAD"),
        "dirty": bool(_git(root, "status", "--porcelain", "--", *SOURCE_DIRS)),
        "exe_sha256": hashlib.sha256(canvas_exe.read_bytes()).hexdigest(),
        "stale": src_time > exe_time, "newest_source": src_name, "stale_override": False,
    }
    broken = smoke(canvas_exe, runtime_dir)
    if broken:
        raise RuntimeError("Canvas CLI identity gate failed: " + broken)
    if record["stale"]:
        if not allow_stale:
            raise RuntimeError(f"Canvas CLI identity gate failed: the executable is older than {src_name}; rebuild it, or pass --allow-stale-cli to record the mismatch")
        record["stale_override"] = True
    return record
