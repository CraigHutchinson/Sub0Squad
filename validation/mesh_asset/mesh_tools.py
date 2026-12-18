"""Locate the built-in mesh instruments for standalone proving scripts."""
from pathlib import Path
import sys

KIT = Path(__file__).resolve().parents[2] / "registry" / "kits" / "3d" / "mesh@1"
INSTRUMENTS = KIT / "files" / "tests" / "helpers" / "mesh"
sys.path.insert(0, str(INSTRUMENTS))
