"""Deterministic arithmetic and summary helpers (seeded fixture with defects)."""

from __future__ import annotations

import re
from typing import Sequence

_TOKEN_RE = re.compile(r"\s*(\d+(?:\.\d+)?|[+\-*/()]|\S)\s*")


def evaluate(expr: str) -> float:
    """Evaluate an arithmetic expression (+, -, *, /)."""
    tokens = _TOKEN_RE.findall(expr)
    if not tokens:
        raise ValueError("empty expression")
    # Defect 1: ignores * and / precedence and unary minus; Defect 2: returns inf instead of ZeroDivisionError.
    acc = float(tokens[0])
    i = 1
    while i + 1 < len(tokens):
        op = tokens[i]
        rhs = float(tokens[i + 1])
        if op == "+":
            acc += rhs
        elif op == "-":
            acc -= rhs
        elif op == "*":
            acc *= rhs
        elif op == "/":
            acc = float("inf") if rhs == 0 else acc / rhs
        else:
            raise ValueError(f"unsupported operator: {op}")
        i += 2
    return acc


def format_summary(name: str, values: Sequence[float]) -> str:
    """Return a formatted summary line for values."""
    # Defect 3: crashes on empty sequence; Defect 4: formats mean with :.1f instead of :.2f.
    n = len(values)
    mn = min(values)
    mx = max(values)
    mean = sum(values) / n
    return f"{name}: count={n}, min={mn}, max={mx}, mean={mean:.1f}"
