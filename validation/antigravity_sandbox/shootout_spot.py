#!/usr/bin/env python3
"""Spot check: Canvas against its Control over a selection of arms, with the tool-call evidence and pass/fail gates.

Usage: ``shootout_spot.py --where series=kpi-iter2 [--where profile=neutral]`` (filters on any column of ``arms.csv``; several
``--where`` are ANDed). Pass ``--compare series=kpi-iter1`` to print the previous selection beside it. The exit status is the
number of failed gates, so an iteration loop can stop on it.

Gates are per cell (scenario, layout, params, profile) over the valid arms, medians of per-pair ratios:

- outcome: every Canvas arm passes its oracle.                                   (``oracle``)
- KPI: input incl. cache is at most the Control's, and so is cost.              (``input``, ``cost``)
- mechanism, which explains a KPI miss before the next run is made:
  no wasted calls (``waste``), no more requests than the Control (``requests``), no more calls per worker (``calls``),
  fixed floor of the first request at most FLOOR_TOKENS above the Control's (``floor``),
  tool results no larger than the Control's (``results``).
"""

from __future__ import annotations

import argparse
import statistics
import sys
from collections import defaultdict

import shootout_store as store

FLOOR_TOKENS = 1000
GATES = ("oracle", "input", "cost", "waste", "requests", "calls", "floor", "results")


def ratio(new, ref):
    return None if new is None or not ref else 100.0 * (new - ref) / ref


def median(values):
    values = [v for v in values if v is not None]
    return statistics.median(values) if values else None


def select(rows, filters):
    def keep(r):
        return all(str(r.get(k) if r.get(k) is not None else "") == v for k, v in filters)
    return [r for r in rows if r["role"] == "canvas" and r["validity"] == "valid" and keep(r)]


def evaluate(rows, filters):
    by_id = {r["id"]: r for r in rows}
    cells = defaultdict(list)
    for arm in select(rows, filters):
        cells[(arm["scenario"], arm["layout"], arm["params"] or "", arm["profile"])].append((arm, by_id[arm["control_ref"]]))
    out = {}
    for key, pairs in sorted(cells.items()):
        d = lambda col: median([ratio(a[col], c[col]) for a, c in pairs])
        per_worker = lambda r, col: None if r[col] is None or not r["workers"] else r[col] / r["workers"]
        out[key] = {
            "n": len(pairs), "input": d("input_total"), "uncached": d("input_uncached"), "cost": d("cost_usd"), "requests": d("requests"),
            "calls": median([ratio(per_worker(a, "tool_calls"), per_worker(c, "tool_calls")) for a, c in pairs]),
            "results": d("result_chars"),
            "floor": median([None if a["turn1_input"] is None or c["turn1_input"] is None else a["turn1_input"] - c["turn1_input"] for a, c in pairs]),
            "wasted": sum(a["wasted_calls"] or 0 for a, _ in pairs),
            "oracle": sum(1 for a, _ in pairs if a["tests_passed"]), "ctrl_calls": median([per_worker(c, "tool_calls") for _, c in pairs]),
            "canvas_calls": median([per_worker(a, "tool_calls") for a, _ in pairs]),
        }
        m = out[key]
        m["gates"] = {
            "oracle": m["oracle"] == m["n"], "input": m["input"] is not None and m["input"] <= 0, "cost": m["cost"] is not None and m["cost"] <= 0,
            "waste": m["wasted"] == 0, "requests": m["requests"] is not None and m["requests"] <= 0,
            "calls": m["calls"] is not None and m["calls"] <= 0, "floor": m["floor"] is not None and m["floor"] <= FLOOR_TOKENS,
            "results": m["results"] is not None and m["results"] <= 0,
        }
    return out


def fmt1(v):
    return "n/a" if v is None else f"{v:.1f}"


def fmt(v, unit="%"):
    return "  n/a" if v is None else f"{v:+5.0f}{unit}"


def report(title, result):
    print(f"### {title}")
    print(f"{'cell':<46} {'n':>2} {'input':>7} {'uncach':>7} {'cost':>7} | {'req':>6} {'calls':>6} {'floor':>8} {'result':>7} {'waste':>5} | gates failed")
    failed = 0
    for key, m in result.items():
        cell = f"{key[0][:18]} {key[1][:9]} {key[2].replace('scale=', 's').replace(';seed=1', '')[:7]} {key[3][:13]}"
        bad = [g for g in GATES if not m["gates"][g]]
        failed += len(bad)
        print(f"{cell:<46} {m['n']:>2} {fmt(m['input'])} {fmt(m['uncached'])} {fmt(m['cost'])} | {fmt(m['requests'])} {fmt(m['calls'])} {fmt(m['floor'], 't')} {fmt(m['results'])} {m['wasted']:>5} | "
              f"{','.join(bad) or 'none'}  (oracle {m['oracle']}/{m['n']}, calls/worker {fmt1(m['canvas_calls'])} vs {fmt1(m['ctrl_calls'])})")
    return failed


def parse(pairs):
    return [tuple(p.split("=", 1)) for p in pairs]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--where", action="append", default=[], metavar="COLUMN=VALUE")
    parser.add_argument("--compare", action="append", default=[], metavar="COLUMN=VALUE", help="a second selection printed first, for before/after")
    args = parser.parse_args()
    rows = store.load()
    if args.compare:
        report("compare: " + " ".join(args.compare), evaluate(rows, parse(args.compare)))
    failed = report("selection: " + " ".join(args.where), evaluate(rows, parse(args.where)))
    print(f"\n{failed} gate(s) failed")
    return min(failed, 125)


if __name__ == "__main__":
    sys.exit(main())
