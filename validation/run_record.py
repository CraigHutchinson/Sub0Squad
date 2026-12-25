"""How the Python tools read a run's record: through `sub0squad project items|accepted --json`, never the store's segments, bodies or lists on disk.

Every reader that knew the layout itself drifted from it once (docs/sessions/canvas-file-path-audit-2026-12-24.md, section 1); the program is the one
reader, and this module the one way Python asks it. The run is named by its workflow directory, live or recorded.
"""
import json
import os
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent


def program(workflow=None):
    """The `sub0squad` to ask: SUB0SQUAD_EXE; for a live run the daemon's own (its state's run-info.json); else this checkout's newest build."""
    named = os.environ.get("SUB0SQUAD_EXE")
    if named:
        return named
    if workflow is not None:
        try:
            exe = pathlib.Path(json.loads((pathlib.Path(workflow).resolve().parent.parent / "run-info.json").read_text())["exe"])
            if exe.is_file():
                return str(exe)
        except (OSError, ValueError, KeyError, TypeError):
            pass
    built = [p for p in ROOT.glob("out/build/*/sub0squad*") if p.stem == "sub0squad" and p.suffix in ("", ".exe") and p.is_file()]
    if not built:
        raise RuntimeError("no sub0squad to read the run with: build this checkout, or name one in SUB0SQUAD_EXE")
    return str(max(built, key=lambda p: p.stat().st_mtime))


def ask(workflow, *command):
    """One `project` command's JSON about the run in `workflow`. The caller's own installation is not opened: the run is named by its directory."""
    words = [program(workflow), "project", command[0], str(pathlib.Path(workflow).resolve()), *command[1:], "--json"]
    with tempfile.TemporaryDirectory() as home:
        done = subprocess.run(words, capture_output=True, text=True, encoding="utf-8", timeout=120, env=dict(os.environ, SUB0SQUAD_HOME=home))
    if done.returncode != 0:
        raise RuntimeError(f"`project {command[0]}` could not read {workflow}: {(done.stderr or done.stdout).strip()}")
    return json.loads(done.stdout)


def items(workflow, *layers, node=None, texts=False):
    """The items of the named layers (all when none is named): dicts with key, kind, state, data, links; with `texts`, the text each names."""
    words = [word for layer in layers for word in ("--layer", layer)]
    if node is not None:
        words += ["--node", node]
    return ask(workflow, "items", *words, *(["--texts"] if texts else []), "--private")["items"]


def accepted(workflow, node=None):
    """What each node has had accepted: node to {path: text}."""
    return ask(workflow, "accepted", *([node] if node else []))["nodes"]
