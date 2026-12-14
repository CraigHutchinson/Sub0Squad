import subprocess
import sys


def run(*args, stdin=None):
    """Run the app (python -m calc ARGS) from the project root; returns (stdout and stderr together, exit code)."""
    p = subprocess.run([sys.executable, "-B", "-m", "calc", *args], input=stdin, capture_output=True, text=True, timeout=30)
    return p.stdout + p.stderr, p.returncode
