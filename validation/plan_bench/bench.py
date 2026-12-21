#!/usr/bin/env python3
"""Planner and design consistency benchmark (docs/sessions/generalised-delivery-assurance.md, section C), the offline half.

It reads what a run's planning left on disk (`plan.json`, `plan-review.json`, `design-vision.md`), turns it into a fingerprint, judges the invariants that
fail a plan outright, and compares fingerprints against pinned baselines. It never starts a model and never touches a workflow directory.

  fingerprint WORKFLOW_DIR [--request NAME] [--out fp.json]    shape of the plan and its review
  invariants FP.json                                            the failures that need no baseline; exit 1 if any
  pin NAME FP.json [FP.json ...] --reason TEXT                  pin samples as validation/plan_bench/baseline/NAME.json (replaces; the reason is kept)
  check NAME FP.json [FP.json ...]                              candidate samples against the baseline's range; exit 1 on invariants or drift
  selftest

Bands are distribution-free: a fingerprint number drifts when the candidate samples' range does not overlap the baseline samples' range. With fewer than
two samples on either side the tool says the band is not reliable instead of reporting a pass. Live baselines (small and medium requests with a real
engine) need an authorised run: `pin` accepts them when they exist, and `baseline/` holds only what has really been recorded. Standard library only.
"""
import json
import pathlib
import re
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
BASELINES = HERE / "baseline"
MAX_BYTES = 32 * 1024 * 1024
# the numbers a band is judged on
BANDED = ["modules", "edges_per_item", "max_fan_in_share", "sinks", "review_rounds", "open_majors_at_acceptance", "observable_lines"]


def read(p):
    p = pathlib.Path(p)
    return p.read_text(errors="replace") if p.is_file() and p.stat().st_size <= MAX_BYTES else ""


def jload(text, default):
    try:
        v = json.loads(text) if text else default
    except json.JSONDecodeError:
        return default
    return v if isinstance(v, type(default)) else default


def fingerprint(wdir, request=None):
    wdir = pathlib.Path(wdir)
    plan = jload(read(wdir / "plan.json"), {})
    review = jload(read(wdir / "plan-review.json"), {})
    items = [i for i in plan.get("items", []) if isinstance(i, dict) and isinstance(i.get("id"), str)] if isinstance(plan.get("items"), list) else []
    ids = {i["id"] for i in items}
    deps = {i["id"]: [d for d in (i.get("deps") or []) if d in ids] for i in items}
    fan_in = {i: 0 for i in ids}
    for ds in deps.values():
        for d in ds:
            fan_in[d] += 1
    edges = sum(len(v) for v in deps.values())
    rounds = [r for r in review.get("rounds", []) if isinstance(r, dict)] if isinstance(review.get("rounds"), list) else []
    last = rounds[-1] if rounds else {}
    findings = [f for f in last.get("findings", []) if isinstance(f, dict)] if isinstance(last.get("findings"), list) else []
    open_sev = lambda s: sum(1 for f in findings if f.get("severity") == s)
    sinks = [i for i in ids if fan_in[i] == 0]
    return {
        "schema": "plan-fingerprint-1",
        "request": request or plan.get("task", "")[:60],
        "modules": len(items),
        "edges": edges,
        "edges_per_item": round(edges / len(items), 3) if items else None,
        "max_fan_in": max(fan_in.values(), default=0),
        "max_fan_in_share": round(max(fan_in.values(), default=0) / len(items), 3) if items else None,
        "sinks": len(sinks),
        "review_rounds": len(rounds),
        "last_verdict": last.get("verdict"),
        "open_majors_at_acceptance": open_sev("major"),
        "open_blocking_at_acceptance": open_sev("blocking"),
        "observable_lines": len(re.findall(r"\*?Observable:\*?", read(wdir / "design-vision.md"), re.I)),
        "needs": ["obligations (G2)", "compose items (G4)", "contract items (G4)", "leaf size"],   # fingerprints the benchmark gains once those exist
    }


def invariants(fp):
    """Failures that need no baseline. (Orphan obligations, a branch without compose and unowned obligations join when G2 and G4 make them observable.)"""
    out = []
    if fp.get("modules", 0) > 1 and fp.get("sinks") == 1:
        out.append("single sink: every item feeds one item, so nothing composes the parts (no top-level assembly step in the plan's graph)")
    if fp.get("open_majors_at_acceptance", 0) > 0 or fp.get("open_blocking_at_acceptance", 0) > 0:
        out.append(f"plan went on with open findings in its last review round: {fp.get('open_majors_at_acceptance')} major, {fp.get('open_blocking_at_acceptance')} blocking (verdict {fp.get('last_verdict')})")
    if fp.get("modules", 0) == 0:
        out.append("no plan items")
    return out


def band(samples, key):
    vals = [s[key] for s in samples if isinstance(s.get(key), (int, float))]
    return (min(vals), max(vals), len(vals)) if vals else None


def check(base, cand):
    """Per-key verdicts: ok | drift | unreliable (fewer than two samples on a side) | unknown."""
    out = {}
    for k in BANDED:
        b, c = band(base, k), band(cand, k)
        if b is None or c is None:
            out[k] = ("unknown", b, c)
        elif b[2] < 2 or c[2] < 2:
            out[k] = ("unreliable", b, c)
        else:
            out[k] = ("ok" if not (c[1] < b[0] or c[0] > b[1]) else "drift", b, c)
    return out


def pin(name, fps, reason):
    if not reason.strip():
        print("refused: --reason is required")
        return 1
    BASELINES.mkdir(parents=True, exist_ok=True)
    target = BASELINES / f"{name}.json"
    target.write_text(json.dumps({"schema": "plan-baseline-1", "name": name, "reason": reason, "samples": fps}, indent=1) + "\n")
    print(f"pinned {target} ({len(fps)} sample(s))")
    return 0


def selftest():
    ok = True

    def chk(cond, what):
        nonlocal ok
        print(("ok   " if cond else "FAIL ") + what)
        ok = ok and cond

    with tempfile.TemporaryDirectory() as t:
        w = pathlib.Path(t)
        (w / "plan.json").write_text(json.dumps({"task": "t", "items": [
            {"id": "a", "deps": []}, {"id": "b", "deps": ["a"]}, {"id": "c", "deps": ["a", "b"]}, {"id": "top", "deps": ["a", "b", "c", "ghost"]}]}))
        (w / "plan-review.json").write_text(json.dumps({"rounds": [{"verdict": "revise", "findings": [{"severity": "major"}]}, {"verdict": "revise", "findings": [{"severity": "major"}, {"severity": "minor"}]}]}))
        (w / "design-vision.md").write_text("*Observable:* x\n*Observable:* y\n")
        fp = fingerprint(w)
        chk(fp["modules"] == 4 and fp["edges"] == 6 and fp["sinks"] == 1 and fp["max_fan_in"] == 3, "graph numbers (unknown dependencies are ignored)")
        chk(fp["review_rounds"] == 2 and fp["open_majors_at_acceptance"] == 1 and fp["observable_lines"] == 2, "review and vision numbers are read from the last round")
        inv = invariants(fp)
        chk(len(inv) == 2 and "single sink" in inv[0] and "open findings" in inv[1], "single sink and open majors fail outright")
        (w / "plan.json").write_text(json.dumps({"items": [{"id": "a"}, {"id": "b"}]}))
        (w / "plan-review.json").write_text(json.dumps({"rounds": [{"verdict": "accept", "findings": []}]}))
        chk(invariants(fingerprint(w)) == [], "two independent items with a clean review pass")
        for bad in ("[]", "not json", json.dumps({"items": 3})):
            (w / "plan.json").write_text(bad)
            chk(fingerprint(w)["modules"] == 0 and invariants(fingerprint(w)) == ["no plan items"], f"plan.json {bad!r} is tolerated")
    base = [{"modules": 22}, {"modules": 30}]
    chk(check(base, [{"modules": 28}, {"modules": 29}])["modules"][0] == "ok", "overlapping ranges are in band")
    chk(check(base, [{"modules": 117}, {"modules": 120}])["modules"][0] == "drift", "disjoint ranges drift")
    chk(check(base, [{"modules": 117}])["modules"][0] == "unreliable", "one sample is not a band")
    chk(check(base, [{}, {}])["modules"][0] == "unknown", "a missing number is unknown, not ok")
    print("selftest " + ("passed" if ok else "FAILED"))
    return 0 if ok else 1


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    cmd, rest = argv[0], argv[1:]

    def opt(name):
        if name not in rest:
            return None
        i = rest.index(name)
        if i + 1 >= len(rest) or rest[i + 1].startswith("--"):
            sys.exit(f"{name} needs a value")
        return rest[i + 1]

    paths = [a for i, a in enumerate(rest) if not a.startswith("--") and (i == 0 or not rest[i - 1].startswith("--"))]
    if cmd == "selftest":
        return selftest()
    if not paths:
        sys.exit("missing argument; try --help")
    if cmd == "fingerprint":
        fp = fingerprint(paths[0], opt("--request"))
        print(json.dumps(fp, indent=1))
        if opt("--out"):
            pathlib.Path(opt("--out")).write_text(json.dumps(fp, indent=1) + "\n")
        return 0
    if cmd == "invariants":
        found = invariants(json.loads(pathlib.Path(paths[0]).read_text()))
        for f in found:
            print("FAIL " + f)
        return 1 if found else 0
    if cmd == "pin":
        return pin(paths[0], [json.loads(pathlib.Path(p).read_text()) for p in paths[1:]], opt("--reason") or "")
    if cmd == "check":
        target = BASELINES / f"{paths[0]}.json"
        if not target.exists():
            sys.exit(f"no baseline {target}")
        base = json.loads(target.read_text())["samples"]
        cand = [json.loads(pathlib.Path(p).read_text()) for p in paths[1:]]
        code = 0
        for fp in cand:
            for f in invariants(fp):
                print("FAIL " + f)
                code = 1
        for k, (verdict, b, c) in check(base, cand).items():
            print(f"{k:28} {verdict:10} baseline {b}  candidate {c}")
            code = 1 if verdict == "drift" else code
        return code
    sys.exit("unknown command; try --help")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
