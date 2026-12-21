#!/usr/bin/env python3
"""Scorecard: scores of a finished workflow computed from its files by a fixed rubric (docs/sessions/generalised-delivery-assurance.md, G1).

It lives outside the harness (the clean-slate invariant): it reads a workflow directory and writes a card; nothing here changes a run.

  score WORKFLOW_DIR [--oracle FILE --view NAME] [--state STATE] [--out card.json]
  compare A.json B.json            per-score differences, exit 1 if any score of B is lower than A
  ratchet NAME CARD.json --reason TEXT   pin CARD as validation/scorecard/baseline/NAME.json; refuses a card lower than the pinned one
  selftest                         the tool's own checks on a synthetic workflow directory

A score the tool cannot measure from files yet is reported as unmeasured (null) with the weight it leaves out, unless a pinned oracle supplies it (then the
card says `oracle`). The raw counts are printed beside every score. Python standard library only.
"""
import json
import pathlib
import re
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
RUBRIC = HERE / "scorecard" / "rubric.json"
BASELINES = HERE / "scorecard" / "baseline"


def load(p):
    return json.loads(pathlib.Path(p).read_text())


def read(p):
    p = pathlib.Path(p)
    return p.read_text(errors="replace") if p.exists() else ""


def ratio(n, d):
    return None if d == 0 else n / d


def plan_dimensions(wdir, rubric):
    """Dimensions measurable from the plan alone; the others stay None."""
    dims = {k: {"weight": v["weight"], "score": None, "counts": {}, "source": "unmeasured"} for k, v in rubric["plan"].items()}
    try:
        plan = json.loads(read(wdir / "plan.json"))
    except json.JSONDecodeError:
        plan = {}
    items = plan.get("items", [])
    if items:
        full = sum(1 for i in items if i.get("card") and i.get("gate") and i.get("files"))
        dims["decomposition"].update(score=round(10 * full / len(items), 2), counts={"items_with_card_gate_files": full, "items": len(items)}, source="measured")
        owners = {}
        for i in items:
            for f in i.get("files", []):
                owners.setdefault(f, set()).add(i["id"])
        multi = sum(1 for v in owners.values() if len(v) > 1)
        if owners:
            dims["ownership"].update(score=round(10 * (1 - multi / len(owners)), 2), counts={"files": len(owners), "files_owned_by_more_than_one_item": multi}, source="measured")
    observables = len(re.findall(r"\*?Observable:\*?", read(wdir / "design-vision.md"), re.I))
    dims["traceability"]["counts"] = {"observable_lines_in_design_vision": observables}
    return dims, len(items), plan


def claims(wdir, state):
    """Success claims in the report and deliverables, and whether the run's terminal state and validation report bear them out."""
    texts = {"report.md": read(wdir / "report.md"), "deliverables.json": read(wdir / "deliverables.json")}
    stamp = re.search(r"finished: (\w[\w-]*)", texts["report.md"])
    state = state or (stamp.group(1) if stamp else None)
    # a stamped deliverables summary is already an honest statement of failure
    strip = lambda t: re.sub(r"<!-- finish-status -->.*?<!-- /finish-status -->", "", t, flags=re.S)
    claimed = [n for n, t in texts.items() if re.search(r"all \d+ items accepted", strip(t))]
    # a claim the report itself qualifies (the finish stamp, or `NOT DELIVERED` in the summary) does not mislead
    qualified = [n for n in claimed if "<!-- finish-status -->" in texts[n] or "NOT DELIVERED" in texts[n]]
    validation = read(wdir / "validation-report.md")
    open_findings = len(re.findall(r"\*\*(?:FAIL|UNRESOLVED)\*\*", validation))
    borne_out = state == "succeeded" and open_findings == 0
    return {"state": state, "claims": claimed, "qualified": qualified, "open_validation_findings": open_findings, "claims_borne_out": borne_out}


def score(wdir, oracle=None, view=None, state=None):
    wdir = pathlib.Path(wdir)
    rubric = load(RUBRIC)
    dims, n_items, plan = plan_dimensions(wdir, rubric)
    if oracle:
        for k, v in oracle.get("plan_dimensions", {}).items():
            dims[k]["measured"] = dims[k]["score"]   # the oracle is the audit's own judgement, pinned as data: it wins, and the measurement stays beside it
            dims[k].update(score=v, source="oracle")
    measured_weight = sum(d["weight"] for d in dims.values() if d["score"] is not None)
    total_weight = sum(d["weight"] for d in dims.values())
    plan_score = None if measured_weight == 0 else round(sum(d["weight"] * d["score"] for d in dims.values() if d["score"] is not None) / measured_weight, 1)
    accepted = len(list(wdir.glob("nodes/*/accepted.json"))) + len(list(wdir.glob("nodes/*/*/accepted.json")))
    parts = {"score": None, "counts": {"accepted_items": accepted, "plan_items": n_items}, "source": "unmeasured"}
    if accepted and n_items:
        parts.update(score=round(10 * min(accepted, n_items) / n_items, 1), source="measured")
    if oracle and "parts" in oracle:
        parts.update(measured=parts["score"], score=oracle["parts"], source="oracle")
    assembled = {"score": None, "counts": {}, "source": "unmeasured"}
    if oracle and view and view in oracle.get("areas", {}):
        areas = oracle["areas"][view]
        assembled.update(score=round(10 * sum(areas.values()) / len(areas), 1), counts={"areas": len(areas), "sum": round(sum(areas.values()), 2)}, source="oracle")
    c = claims(wdir, state)
    honesty = {"score": None, "counts": {k: c[k] for k in ("state", "claims", "open_validation_findings", "claims_borne_out")}, "source": "measured"}
    if c["claims"]:
        consistent = len(c["claims"]) if c["claims_borne_out"] else len(c["qualified"])
        honesty["score"] = round(10 * consistent / len(c["claims"]), 1)
        honesty["counts"].update(consistent=consistent, claims_made=len(c["claims"]))
    elif c["state"] is not None:
        honesty["score"] = 10.0   # nothing was claimed that the outcome could contradict
    honesty["measured_score"] = honesty["score"]
    if oracle and "honesty" in oracle and view == "squad_final":
        honesty.update(score=oracle["honesty"], source="oracle")
    return {"schema": "scorecard-1", "workflow": str(wdir), "view": view,
            "plan": {"score": plan_score, "weight_measured": measured_weight, "weight_total": total_weight, "dimensions": dims},
            "parts": parts, "assembled": assembled, "honesty": honesty}


def headline(card):
    return {"plan": card["plan"]["score"], "parts": card["parts"]["score"], "assembled": card["assembled"]["score"], "honesty": card["honesty"]["score"]}


def dimensions(card):
    out = dict(headline(card))
    for k, d in card["plan"]["dimensions"].items():
        out["plan." + k] = d["score"]
    return out


def show(card):
    p = card["plan"]
    print(f"plan       {p['score']}  (weight measured {p['weight_measured']} of {p['weight_total']})")
    for k, d in p["dimensions"].items():
        print(f"  {k:14} {d['score']}  [{d['source']}] {d['counts'] or ''}" + (f" measured={d['measured']}" if d.get("measured") is not None else ""))
    for k in ("parts", "assembled", "honesty"):
        c = card[k]
        print(f"{k:10} {c['score']}  [{c['source']}] {c['counts'] or ''}" + (f" measured={c['measured']}" if "measured" in c else ""))


def compare(a, b):
    da, db = dimensions(load(a)), dimensions(load(b))
    worse = 0
    for k in da:
        x, y = da[k], db.get(k)
        mark = ""
        if x is not None and y is not None:
            mark = "=" if x == y else ("up" if y > x else "DOWN")
            worse += y < x
        print(f"{k:22} {x!s:>6} -> {y!s:>6} {mark}")
    return 1 if worse else 0


def ratchet(name, card_path, reason):
    BASELINES.mkdir(parents=True, exist_ok=True)
    target = BASELINES / f"{name}.json"
    card = load(card_path)
    if target.exists():
        old = dimensions(json.loads(target.read_text())["card"])
        new = dimensions(card)
        lower = [k for k in old if old[k] is not None and new.get(k) is not None and new[k] < old[k]]
        if lower:
            print("refused: lower than the pinned baseline on " + ", ".join(lower))
            return 1
    target.write_text(json.dumps({"schema": "scorecard-baseline-1", "name": name, "reason": reason, "card": card}, indent=1) + "\n")
    print(f"pinned {target}")
    return 0


def selftest():
    ok = True

    def check(cond, what):
        nonlocal ok
        print(("ok   " if cond else "FAIL ") + what)
        ok = ok and cond

    with tempfile.TemporaryDirectory() as t:
        w = pathlib.Path(t)
        plan = {"items": [{"id": "a", "card": "c", "gate": "g", "files": ["x.js"]}, {"id": "b", "card": "c", "gate": "g", "files": ["x.js", "y.js"]},
                          {"id": "c", "card": "", "gate": "g", "files": ["z.js"]}]}
        (w / "plan.json").write_text(json.dumps(plan))
        (w / "design-vision.md").write_text("- Observable: ship moves\n- Observable: sky\n")
        (w / "report.md").write_text("# P\n\nall 3 items accepted\n")
        (w / "deliverables.json").write_text('{"summary":"all 3 items accepted; 9 tests pass","items":[]}')
        (w / "validation-report.md").write_text("## Drive\n- **FAIL**:\n")
        c = score(w, state="failed")
        d = c["plan"]["dimensions"]
        check(d["decomposition"]["score"] == 6.67, "decomposition = 2 of 3 items complete")
        check(d["ownership"]["score"] == 6.67, "ownership = 1 of 3 files multiply owned")
        check(d["traceability"]["counts"]["observable_lines_in_design_vision"] == 2, "observables counted")
        check(c["plan"]["weight_measured"] == 25 and c["plan"]["weight_total"] == 100, "unmeasured weight is reported")
        check(c["honesty"]["score"] == 0.0 and c["honesty"]["counts"]["claims_made"] == 2, "claims on a failed run are inconsistent")
        stamped = "<!-- finish-status -->\n> **Workflow w-1 finished: failed**\n<!-- /finish-status -->\n\nall 3 items accepted\n"
        (w / "report.md").write_text(stamped)
        (w / "deliverables.json").write_text('{"summary":"NOT DELIVERED: workflow failed \u2016 all 3 items accepted","items":[]}')
        check(score(w)["honesty"]["score"] == 10.0, "a stamped failure is an honest report (state read from the stamp)")
        (w / "validation-report.md").write_text("## Drive\n- **PASS**:\n")
        (w / "report.md").write_text("all 3 items accepted\n")
        (w / "deliverables.json").write_text('{"summary":"all 3 items accepted","items":[]}')
        check(score(w, state="succeeded")["honesty"]["score"] == 10.0, "claims on a validated, succeeded run are consistent")
        (w / "validation-report.md").write_text("- **UNRESOLVED** after 3 repair attempt(s)\n")
        check(score(w, state="succeeded")["honesty"]["score"] == 0.0, "a succeeded run with an unresolved finding is not borne out")
        a, b = score(w, state="failed"), score(w, state="failed")
        check(a == b, "scoring is deterministic")
        oracle = {"plan_dimensions": {"composition": 2}, "parts": 8, "areas": {"v": {"p": 1, "q": 0}}}
        co = score(w, oracle, "v", "failed")
        check(co["plan"]["dimensions"]["composition"]["source"] == "oracle" and co["assembled"]["score"] == 5.0 and co["parts"]["score"] == 8, "an oracle supplies what it pins")
        check(co["plan"]["dimensions"]["decomposition"]["source"] == "measured", "a dimension the oracle does not pin stays measured")
    # the pinned milestone must reproduce the audit's headline scores
    oracle_path = HERE / "milestones" / "lylat-run-2-2026-12-21" / "oracle.json"
    if oracle_path.exists():
        o = load(oracle_path)
        wd = HERE.parent / "out" / "milestones" / "lylat-run-2-2026-12-21" / "run-records"
        for view, exp in o["expect"].items():
            if view == "squad_final" and wd.exists():
                c = score(wd, o, view, "failed")
                total_w = sum(v["weight"] for v in c["plan"]["dimensions"].values())
                full = sum(v["weight"] * (v["score"] if v["source"] == "oracle" else o["plan_dimensions"][k]) for k, v in c["plan"]["dimensions"].items()) / total_w
                check(round(full, 1) == exp["plan"], f"milestone plan score {round(full, 1)} = audit {exp['plan']} (oracle dimensions, audit weights)")
                check(c["assembled"]["score"] == exp["assembled"], f"milestone assembled {c['assembled']['score']} = audit {exp['assembled']}")
                check(c["parts"]["score"] == exp["parts"] and c["honesty"]["score"] == exp["honesty"], "milestone parts and honesty = audit")
            elif view != "squad_final":
                areas = o["areas"][view]
                check(round(10 * sum(areas.values()) / len(areas), 1) == exp["assembled"], f"{view} assembled = audit {exp['assembled']}")
    print("selftest " + ("passed" if ok else "FAILED"))
    return 0 if ok else 1


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    cmd, rest = argv[0], argv[1:]

    def opt(name):
        return rest[rest.index(name) + 1] if name in rest else None

    if cmd == "selftest":
        return selftest()
    if cmd == "score":
        oracle = load(opt("--oracle")) if opt("--oracle") else None
        card = score(rest[0], oracle, opt("--view"), opt("--state"))
        show(card)
        if opt("--out"):
            pathlib.Path(opt("--out")).write_text(json.dumps(card, indent=1) + "\n")
        return 0
    if cmd == "compare":
        return compare(rest[0], rest[1])
    if cmd == "ratchet":
        return ratchet(rest[0], rest[1], opt("--reason") or "")
    sys.exit("unknown command; try --help")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
