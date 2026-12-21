#!/usr/bin/env python3
"""Planner and design consistency benchmark (docs/sessions/generalised-delivery-assurance.md, section C), the offline half.

It reads what a run's planning left on disk (`plan.json`, `plan-review.json`, `design-vision.md`), turns it into a fingerprint, judges the invariants that
fail a plan outright, and compares fingerprints against pinned baselines. It never starts a model and never touches a workflow directory.

  fingerprint WORKFLOW_DIR [--request NAME] [--out fp.json]    shape of the plan and its review
  invariants FP.json                                            the failures that need no baseline; exit 1 if any
  pin NAME FP.json [FP.json ...] --kind live|recorded --reason TEXT [--replace]   pin samples as validation/plan_bench/baseline/NAME.json; an existing baseline needs --replace and keeps its old reason in `history`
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
BANDED = ["items", "edges_per_item", "max_dependents_share", "sink_direct_share", "composers", "review_rounds_recorded", "observable_lines"]
VALUE_FLAGS = {"--reason", "--kind", "--request", "--out"}
NAME_OK = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._@+-]*$")


def read(p):
    p = pathlib.Path(p)
    return p.read_text(errors="replace") if p.is_file() and p.stat().st_size <= MAX_BYTES else ""


def jload(text, default):
    try:
        v = json.loads(text) if text else default
    except json.JSONDecodeError:
        return default
    return v if isinstance(v, type(default)) else default


def num(v):
    return v if isinstance(v, (int, float)) and not isinstance(v, bool) else None


def fingerprint(wdir, request=None):
    wdir = pathlib.Path(wdir)
    plan = jload(read(wdir / "plan.json"), {})
    review = jload(read(wdir / "plan-review.json"), {})
    items = [i for i in plan.get("items", []) if isinstance(i, dict) and isinstance(i.get("id"), str)] if isinstance(plan.get("items"), list) else []
    ids = {i["id"] for i in items}
    deps = {i["id"]: [d for d in (i.get("deps") or []) if d in ids and d != i["id"]] if isinstance(i.get("deps") or [], list) else [] for i in items}
    dependents = {i: 0 for i in ids}
    for ds in deps.values():
        for d in set(ds):
            dependents[d] += 1
    edges = sum(len(set(v)) for v in deps.values())
    sinks = [i for i in ids if dependents[i] == 0]
    # A private leaf is a dependency with no dependencies whose only dependent is one item: the test written for that item, in a test-first plan. It is not a
    # module that something composes, so it is left out of the composition numbers. (G4's compose items make `composers` exact.)
    private = {i for i in ids if not deps[i] and dependents[i] == 1}
    substantive = ids - private
    composers = sum(1 for i in substantive if i not in sinks and len(set(deps[i]) & substantive) >= 2)
    sink_direct = max((len(set(deps[i]) & substantive) for i in sinks), default=0)
    rounds = [r for r in review.get("rounds", []) if isinstance(r, dict)] if isinstance(review.get("rounds"), list) else []
    # plan-review.json mixes the review loop's rounds with later plan-polish rounds (whose verdict defaults to `accept`) and does not say which is which, so
    # neither acceptance nor the state at acceptance can be read from it: the numbers below are recorded as they are, and the engine's issue store is `needs`.
    last = rounds[-1] if rounds else {}
    findings = [f for f in last.get("findings", []) if isinstance(f, dict)] if isinstance(last.get("findings"), list) else []
    open_sev = lambda sv: sum(1 for f in findings if str(f.get("severity", "")).lower() == sv)
    n = len(items)
    return {
        "schema": "plan-fingerprint-1",
        "request": request or (plan.get("task", "")[:60] if isinstance(plan.get("task"), str) else ""),
        "items": n,
        "edges": edges,
        "edges_per_item": round(edges / n, 3) if n else None,
        "max_dependents": max(dependents.values(), default=0),
        "max_dependents_share": round(max(dependents.values(), default=0) / n, 3) if n else None,
        "sinks": len(sinks),
        "sink_direct_share": round(sink_direct / (len(substantive) - 1), 3) if len(substantive) > 1 else None,   # 1.0 = the sink wires every module directly (the flat star)
        "composers": composers,
        "review_rounds_recorded": len(rounds),
        "verdict_sequence": [str(r.get("verdict")) for r in rounds],   # the file marks no polish rounds, so no acceptance is read from it
        "open_majors_last_round": open_sev("major"),
        "open_blocking_last_round": open_sev("blocking"),
        "observable_lines": len(re.findall(r"\*?Observable:\*?", read(wdir / "design-vision.md"), re.I)),
        "needs": ["module and obligation counts (G2)", "compose and contract items (G4)", "leaf size", "the engine's issue store (open findings at acceptance)"],
    }


def invariants(fp):
    """Failures that need no baseline. Only an empty plan fails offline: a single sink is the normal top-level assembler, and whether a plan went on with
    open majors cannot be read from plan-review.json (see `fingerprint`); that invariant, the flat star, orphan obligations and a branch without compose
    join when the plan-review rounds are marked (backlog), G2 and G4 make them observable."""
    return [] if num(fp.get("items")) else ["no plan items"]


def band(samples, key):
    vals = [num(s.get(key)) for s in samples if num(s.get(key)) is not None]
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


def pin(name, fps, reason, kind, replace=False):
    if not NAME_OK.match(name):
        print("refused: NAME must be letters, digits and . _ @ + - only")
        return 1
    if not reason.strip() or kind not in ("live", "recorded"):
        print("refused: --reason and --kind live|recorded are required")
        return 1
    if not fps or any(not isinstance(f, dict) or f.get("schema") != "plan-fingerprint-1" for f in fps):
        print("refused: every sample must be a plan-fingerprint-1 file and there must be at least one")
        return 1
    BASELINES.mkdir(parents=True, exist_ok=True)
    target = BASELINES / f"{name}.json"
    history = []
    if target.exists():
        if not replace:
            print(f"refused: {target.name} exists (pass --replace to supersede it; the old reason is kept in its history)")
            return 1
        try:
            old = json.loads(target.read_text())
        except json.JSONDecodeError:
            print("refused: the existing baseline is not readable JSON; remove it by hand if it is to be replaced")
            return 1
        history = old.get("history", []) + [{"reason": old.get("reason"), "kind": old.get("kind"), "samples": len(old.get("samples", []))}]
    target.write_text(json.dumps({"schema": "plan-baseline-1", "name": name, "kind": kind, "reason": reason, "history": history, "samples": fps}, indent=1) + "\n")
    print(f"pinned {target} ({len(fps)} sample(s), {kind})")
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
        (w / "plan-review.json").write_text(json.dumps({"rounds": [{"verdict": "revise", "findings": [{"severity": "major"}]}, {"verdict": "revise", "findings": [{"severity": "Major"}, {"severity": "minor"}]}]}))
        (w / "design-vision.md").write_text("*Observable:* x\n*Observable:* y\n")
        fp = fingerprint(w)
        chk(fp["items"] == 4 and fp["edges"] == 6 and fp["sinks"] == 1 and fp["max_dependents"] == 3 and fp["composers"] == 1 and fp["sink_direct_share"] == 1.0, "graph numbers (unknown dependencies ignored; one composer; the sink gathers the other 3)")
        chk(fp["review_rounds_recorded"] == 2 and fp["open_majors_last_round"] == 1 and fp["observable_lines"] == 2, "review and vision numbers; severity is case-insensitive")
        chk(invariants(fp) == [], "a single sink, and open majors in an unmarked review file, are not judged offline")
        chk(fp["verdict_sequence"] == ["revise", "revise"], "the verdict sequence is recorded as it is")
        (w / "plan.json").write_text(json.dumps({"items": [{"id": "t1", "deps": []}, {"id": "m1", "deps": ["t1"]}, {"id": "t2", "deps": []}, {"id": "m2", "deps": ["t2", "m1"]},
                                                           {"id": "t3", "deps": []}, {"id": "m3", "deps": ["t3", "m1", "m2"]}, {"id": "ts", "deps": []}, {"id": "top", "deps": ["ts", "m1", "m2", "m3"]}]}))
        f3 = fingerprint(w)
        chk(f3["composers"] == 1 and f3["sink_direct_share"] == 1.0, "private test leaves are not modules: one composer (m3), the sink wires every module (flat star 1.0)")
        chk(invariants({"items": 0}) == ["no plan items"], "an empty plan fails")
        for bad in ("[]", "not json", json.dumps({"items": 3}), json.dumps({"task": 5, "items": [{"id": "a", "deps": 7}]})):
            (w / "plan.json").write_text(bad)
            try:
                fingerprint(w)
                chk(True, f"plan.json {bad!r} is tolerated")
            except Exception as e:  # noqa
                chk(False, f"plan.json {bad!r} crashed: {e}")
        chk(invariants({"items": None}) == ["no plan items"], "a null count is tolerated")
    base = [{"items": 22}, {"items": 30}]
    chk(check(base, [{"items": 28}, {"items": 29}])["items"][0] == "ok", "overlapping ranges are in band")
    chk(check(base, [{"items": 117}, {"items": 120}])["items"][0] == "drift", "disjoint ranges drift")
    chk(check(base, [{"items": 117}])["items"][0] == "unreliable", "one sample is not a band")
    chk(check(base, [{}, {}])["items"][0] == "unknown", "a missing number is unknown, not ok")
    chk(check(base, [{"items": True}, {"items": True}])["items"][0] == "unknown", "a boolean is not a number")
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

    paths = [a for i, a in enumerate(rest) if not a.startswith("--") and (i == 0 or rest[i - 1] not in VALUE_FLAGS)]
    def sample(path):
        doc = json.loads(pathlib.Path(path).read_text())
        if not isinstance(doc, dict) or doc.get("schema") != "plan-fingerprint-1":
            sys.exit(f"{path}: not a plan-fingerprint-1 file (make one with `fingerprint`)")
        return doc

    if cmd == "selftest":
        return selftest()
    if not paths:
        sys.exit("missing argument; try --help")
    if cmd == "fingerprint":
        fp = fingerprint(paths[0], opt("--request"))
        print(json.dumps(fp, indent=1))
        if opt("--out"):
            out = pathlib.Path(opt("--out")).resolve()
            if pathlib.Path(paths[0]).resolve() in out.parents:
                sys.exit("--out must not be inside the workflow directory")
            out.write_text(json.dumps(fp, indent=1) + "\n")
        return 0
    if cmd == "invariants":
        found = invariants(sample(paths[0]))
        for f in found:
            print("FAIL " + f)
        return 1 if found else 0
    if cmd == "pin":
        return pin(paths[0], [sample(p) for p in paths[1:]], opt("--reason") or "", opt("--kind") or "", "--replace" in rest)
    if cmd == "check":
        target = BASELINES / f"{paths[0]}.json" if NAME_OK.match(paths[0]) else None
        if not target or not target.exists():
            sys.exit(f"no baseline named {paths[0]!r}")
        try:
            doc = json.loads(target.read_text())
            base = doc["samples"]
        except (json.JSONDecodeError, KeyError, TypeError):
            sys.exit(f"{target.name} is not a readable baseline")
        cand = [sample(p) for p in paths[1:]]
        wanted = {b.get("request") for b in base}
        if any(c.get("request") not in wanted for c in cand):
            print(f"no verdict: the candidate is for a different request ({sorted({str(c.get('request')) for c in cand})}) than the baseline ({sorted(map(str, wanted))})")
            return 2
        print(f"baseline {doc['name']} ({doc.get('kind')}): {doc.get('reason')}")
        if doc.get("kind") != "live":
            print("note: this baseline is recorded evidence, not a live baseline; its range may include a known-bad run, so 'ok' here is not 'good'")
        code, judged = 0, 0
        for fp in cand:
            for f in invariants(fp):
                print("FAIL " + f)
                code = 1
        for k, (verdict, b, c) in check(base, cand).items():
            print(f"{k:28} {verdict:10} baseline {b}  candidate {c}")
            judged += verdict in ("ok", "drift")
            code = 1 if verdict == "drift" else code
        if judged == 0:
            print("no verdict: nothing could be judged (too few samples or no numbers)")
            return code or 2
        return code
    sys.exit("unknown command; try --help")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
