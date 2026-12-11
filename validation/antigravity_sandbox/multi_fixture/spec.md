# Multi-Part Pipeline Specification

Foldable specification for a deterministic 3-stage pipeline. Zoom into your assigned heading via `canvas_zoom` and implement only your assigned function via `canvas_edit_section`.

## Overview

A 3-stage deterministic data pipeline composed by `run_pipeline(raw_records)`:
`normalize_records` -> `compute_stats` -> `render_report`.

## normalize_records(raw)

Normalize a list of raw record dicts (`raw: list[dict[str, object]] -> list[dict[str, object]]`).

- Each input dict may contain `"name"`, `"category"`, `"amount"`.
- Keep only records where `"name"` (stripped) is non-empty, `"category"` (stripped) is non-empty, `"amount"` is an `int` or `float` (not `bool`), and `amount >= 0`.
- Normalize each kept record to `{"name": str(name).strip(), "category": str(category).strip().lower(), "amount": round(float(amount), 2)}`.
- Return the kept records sorted by `(record["category"], record["name"], record["amount"])`.

## compute_stats(records)

Aggregate normalized records (`records: list[dict[str, object]] -> dict[str, dict[str, object]]`).

- Group records by `record["category"]`.
- For each category (sorted alphabetically by category key), compute:
  - `"count"`: integer number of records in that category
  - `"total"`: `round(sum(r["amount"] for r in items), 2)`
  - `"avg"`: `round(total / count, 2)`
- Return `{category: {"count": count, "total": total, "avg": avg}, ...}`.

## render_report(stats)

Render a deterministic multi-line text report (`stats: dict[str, dict[str, object]] -> str`).

- If `stats` is empty, return `"EMPTY"`.
- Otherwise, sort categories alphabetically and format each as:
  `f"{cat}: count={entry['count']} total={entry['total']:.2f} avg={entry['avg']:.2f}"`
- Join formatted lines with `"\n"`.

## Constraints

- Python standard library only; pure functions with no file or network I/O.
- Do not modify `test_pipeline.py` or `spec.md`.
- Preserve function signatures and docstrings cleanly.
