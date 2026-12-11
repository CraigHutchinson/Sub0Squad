# Sandbox Calculator & Summary Spec

Foldable API specification for deterministic sandbox validation. Zoom into each heading on demand.

## Overview

Tiny deterministic arithmetic evaluator and numeric summary helper library (`calc.py`).

## evaluate(expr)

Evaluate a whitespace-tolerant arithmetic expression string using standard operator precedence.

- Supports `+`, `-`, `*`, `/` with `*` and `/` evaluated before `+` and `-` (left-to-right within the same precedence level).
- Supports integer and floating-point numbers (including leading unary `-`, e.g. `-3 + 5 * 2`).
- Raises `ZeroDivisionError("division by zero")` when dividing by `0`.
- Returns a `float`.

## clamp(value, lo, hi)

Clamp a numeric `value` into `[lo, hi]`.

- Returns `lo` if `value < lo`, `hi` if `value > hi`, otherwise `value`.
- Raises `ValueError("lo must be <= hi")` when `lo > hi`.

## format_summary(name, values)

Format summary statistics for a sequence of numbers `values`.

- When `values` is empty, returns `f"{name}: empty"`.
- Otherwise computes `n = len(values)`, `mn = min(values)`, `mx = max(values)`, `mean = sum(values) / n`, and returns `f"{name}: count={n}, min={mn}, max={mx}, mean={mean:.2f}"`.

## Constraints

- Python standard library only; pure functions with no file or network I/O.
- Do not modify `test_sandbox.py` or `api-spec.md`.
