"""Runs the project's program for a test: `from helpers.cli import run`."""
import subprocess
import sys
from pathlib import Path


def package():
    """The project's program: the package of the project root that has a __main__.py."""
    found = sorted(p.parent.name for p in Path(__file__).resolve().parents[2].glob("*/__main__.py"))
    if not found:
        raise RuntimeError("the project has no package with a __main__.py")
    return found[0]


def run(*args, stdin=None):
    """Run the app (python -m PACKAGE, one argument per string) from the project root; returns (stdout and stderr together, exit code)."""
    p = subprocess.run([sys.executable, "-B", "-m", package(), *args], input=stdin, capture_output=True, text=True, timeout=30)
    return p.stdout + p.stderr, p.returncode
