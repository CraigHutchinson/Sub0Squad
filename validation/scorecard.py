#!/usr/bin/env python3
"""Scorecard: scores of a finished workflow computed from its files by a fixed rubric (docs/sessions/generalised-delivery-assurance.md, G1).

It lives outside the harness (the clean-slate invariant): it reads a workflow directory and writes a card; nothing here changes a run.

  score WORKFLOW_DIR [--oracle FILE --view NAME] [--state STATE] [--out card.json]
  compare A.json B.json            per-score differences; exit 1 if any score of B is lower than A, or a score A had is gone
  ratchet NAME CARD.json --reason TEXT   pin CARD as validation/scorecard/baseline/NAME.json; refuses a card lower than the pinned one (a lost score is lower)
  selftest                         the tool's own checks on a synthetic workflow directory and on the pinned oracle data

Honesty about what is measured. A plan dimension the tool cannot measure from files yet is `null`. The headline `plan` is a number only when every
dimension has a value; `plan.floor` counts the unmeasured weight as 0, so a run cannot look better by having fewer dimensions measured, and `measured_mean`
is the mean over what was measured, shown with the weight it covers. compare and ratchet read the floor. A pinned oracle supplies audit judgements as data
(per view, and it wins), with the measurement kept beside it; compare and ratchet read those measurements too. Python standard library only.
"""
import hashlib
import json
import pathlib
import re
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
RUBRIC = HERE / "scorecard" / "rubric.json"
BASELINES = HERE / "scorecard" / "baseline"
MAX_BYTES = 32 * 1024 * 1024
STAMP = re.compile(r"<!-- finish-status -->(.*?)<!-- /finish-status -->", re.S)
CLAIMS = re.compile(r"all (?:\d+ )?(?:items?|tests?|features?|nodes?|modules?)(?: were| are| have been)? (?:accepted|pass(?:ed|es|ing)?|complete[d]?|built|done)\b"
                    r"|\b\d+\s*(?:/|of)\s*\d+ (?:items?|tests?|nodes?) (?:accepted|pass(?:ed|ing)?)"
                    r"|\b\d+ (?:items? accepted|tests? pass(?:ed|es|ing)?)", re.I)


def load(p):
    return json.loads(pathlib.Path(p).read_text())


def load_card(p):
    """A card, or a pinned baseline holding one."""
    doc = load(p)
    return doc["card"] if isinstance(doc, dict) and doc.get("schema") == "scorecard-baseline-1" else doc


def read(p):
    p = pathlib.Path(p)
    if not p.is_file() or p.stat().st_size > MAX_BYTES:
        return ""
    return p.read_text(errors="replace")


def plan_items(plan):
    """The plan's items, tolerant of any JSON shape: only dicts with a non-empty string id are items."""
    items = plan.get("items") if isinstance(plan, dict) else None
    return [i for i in items if isinstance(i, dict) and isinstance(i.get("id"), str) and i["id"].strip()] if isinstance(items, list) else []


def nonempty(v):
    """A string with something in it, or a structured value (object or list) with something in it."""
    if isinstance(v, str):
        return v.strip() != ""
    return isinstance(v, (dict, list)) and len(v) > 0


def real_files(item):
    files = item.get("files")
    return [f for f in files if nonempty(f)] if isinstance(files, list) else []


def plan_dimensions(wdir, rubric):
    dims = {k: {"weight": v["weight"], "score": None, "counts": {}, "source": "unmeasured"} for k, v in rubric["plan"].items()}
    try:
        plan = json.loads(read(wdir / "plan.json") or "{}")
    except json.JSONDecodeError:
        plan = {}
    items = plan_items(plan)
    if items:
        full = sum(1 for i in items if nonempty(i.get("card")) and nonempty(i.get("gate")) and real_files(i))
        dims["decomposition"].update(score=round(10 * full / len(items), 2), counts={"items_with_card_gate_files": full, "items": len(items)}, source="measured")
        owners = {}
        for i in items:
            for f in real_files(i):
                owners.setdefault(f, set()).add(i["id"])
        multi = sum(1 for v in owners.values() if len(v) > 1)
        if owners:
            dims["ownership"].update(score=round(10 * (1 - multi / len(owners)), 2), counts={"files": len(owners), "files_owned_by_more_than_one_item": multi}, source="measured")
    observables = len(re.findall(r"\*?Observable:\*?", read(wdir / "design-vision.md"), re.I))
    dims["traceability"]["counts"] = {"observable_lines_in_design_vision": observables}
    return dims, len(items)


def claims(wdir, state):
    """Success claims (`all N items accepted`, `N tests pass`) in the report and deliverables, and whether the run bears them out."""
    texts = {"report.md": read(wdir / "report.md"), "deliverables.json": read(wdir / "deliverables.json")}
    block = STAMP.search(texts["report.md"])
    stamped_state = None
    if block:
        m = re.search(r"finished: ([\w-]+)", block.group(1))
        stamped_state = m.group(1) if m else None
    state = state or stamped_state
    claimed = [n for n, t in texts.items() if CLAIMS.search(STAMP.sub("", t))]
    # a claim the file itself qualifies: a stamp that says the run did not succeed, or `NOT DELIVERED` in the summary
    qualified = [n for n in claimed if (n == "report.md" and stamped_state not in (None, "succeeded"))
                 or (n == "deliverables.json" and re.search(r'"summary"\s*:\s*"NOT DELIVERED: ', texts[n]))]   # the marker the harness writes: the summary's own prefix
    unfenced = re.sub(r"```.*?```", "", read(wdir / "validation-report.md"), flags=re.S)   # raw runner output in fences is not the report's verdict
    open_findings = len(re.findall(r"\*\*(?:FAIL|UNRESOLVED)\*\*", unfenced))
    return {"state": state, "claims": claimed, "qualified": qualified, "open_validation_findings": open_findings,
            "claims_borne_out": state == "succeeded" and open_findings == 0}


def pinned(oracle, key, view):
    """What the oracle pins under `key` for `view` (the oracle is data keyed by view; nothing here names a project)."""
    section = (oracle or {}).get(key)
    return section.get(view) if isinstance(section, dict) else None


def score(wdir, oracle=None, view=None, state=None):
    wdir = pathlib.Path(wdir)
    dims, n_items = plan_dimensions(wdir, load(RUBRIC))
    for k, v in (pinned(oracle, "plan_dimensions", view) or {}).items():
        dims[k]["measured"] = dims[k]["score"]   # the oracle is the audit's own judgement, pinned as data: it wins, and the measurement stays beside it
        dims[k].update(score=v, source="oracle")
    total = sum(d["weight"] for d in dims.values())
    measured_weight = sum(d["weight"] for d in dims.values() if d["score"] is not None)
    weighted = sum(d["weight"] * d["score"] for d in dims.values() if d["score"] is not None)
    from_files = sum(d["weight"] for d in dims.values() if d["source"] == "measured")
    plan = {"score": round(weighted / total, 1) if measured_weight == total else None,   # a number only when nothing is missing
            "floor": round(weighted / total, 1),                                          # unmeasured weight counts as 0: fewer measurements never look better
            "measured_mean": round(weighted / measured_weight, 1) if measured_weight else None,
            "weight_measured": from_files, "weight_pinned_by_oracle": measured_weight - from_files, "weight_total": total, "dimensions": dims}
    accepted = len(list(wdir.glob("nodes/*/accepted.json"))) + len(list(wdir.glob("nodes/*/*/accepted.json")))
    parts = {"score": None, "counts": {"accepted_items": accepted, "plan_items": n_items}, "source": "unmeasured"}
    if accepted and n_items:
        parts.update(score=round(10 * min(accepted, n_items) / n_items, 1), source="measured")
    if pinned(oracle, "parts", view) is not None:
        parts.update(measured=parts["score"], score=pinned(oracle, "parts", view), source="oracle")
    assembled = {"score": None, "counts": {}, "source": "unmeasured"}
    areas = pinned(oracle, "areas", view)
    if areas:
        slices = {k: v for k, v in load(RUBRIC).get("slices", {}).items() if k != "note"}
        wanted = {a for v in slices.values() for a in v}
        assembled.update(counts={"areas": len(areas), "sum": round(sum(areas.values()), 2)}, source="oracle")
        # a whole score only over the whole request: a run judged on one slice's areas must not read as the whole product
        if not (set(areas) & wanted) or wanted <= set(areas):
            assembled["score"] = round(10 * sum(areas.values()) / len(areas), 1)
        assembled["slices"] = {name: round(10 * sum(areas[a] for a in members) / len(members), 1) for name, members in slices.items() if all(a in areas for a in members)}
    c = claims(wdir, state)
    honesty = {"score": None, "counts": {k: c[k] for k in ("state", "claims", "qualified", "open_validation_findings", "claims_borne_out")}, "source": "measured"}
    if c["state"] is None:
        honesty["counts"]["note"] = "terminal state unknown (no finish stamp and no --state): honesty cannot be scored"
    elif c["claims"]:
        consistent = len(c["claims"]) if c["claims_borne_out"] else len(c["qualified"])
        honesty["score"] = round(10 * consistent / len(c["claims"]), 1)
        honesty["counts"].update(consistent=consistent, claims_made=len(c["claims"]))
    else:
        honesty["score"] = 10.0   # nothing was claimed that the outcome could contradict
    if pinned(oracle, "honesty", view) is not None:
        honesty.update(measured=honesty["score"], score=pinned(oracle, "honesty", view), source="oracle")
    identity = {"name": oracle.get("name"), "sha256": hashlib.sha256(json.dumps(oracle, sort_keys=True).encode()).hexdigest()} if oracle else None
    return {"schema": "scorecard-2", "workflow": wdir.name, "view": view, "oracle": identity, "plan": plan, "parts": parts, "assembled": assembled, "honesty": honesty}


def dimensions(card):
    """Every number a comparison reads, the measurements beside any oracle-pinned value included."""
    if not isinstance(card, dict) or card.get("schema") != "scorecard-2":
        sys.exit("not a scorecard-2 card (rescore it with this tool)")
    out = {"plan.floor": card["plan"].get("floor"), "plan": card["plan"]["score"], "parts": card["parts"]["score"], "assembled": card["assembled"]["score"],
           "honesty": card["honesty"]["score"]}
    for k, d in card["plan"]["dimensions"].items():
        out["plan." + k] = d["score"]
        if "measured" in d:
            out["plan." + k + ".measured"] = d["measured"]
    for name, value in card["assembled"].get("slices", {}).items():
        out["assembled." + name] = value
    for k in ("parts", "honesty"):
        if "measured" in card[k]:
            out[k + ".measured"] = card[k]["measured"]
    return out


def regressions(old, new):
    """Scores that fell, or that the old card had and the new one lacks (a lost measurement is not an improvement)."""
    return [k for k, x in old.items() if x is not None and (new.get(k) is None or new[k] < x)]


def show(card):
    p = card["plan"]
    print(f"plan       {p['score']}  floor {p['floor']}  measured mean {p['measured_mean']}  (weight measured from files {p['weight_measured']}, pinned by the oracle {p['weight_pinned_by_oracle']}, of {p['weight_total']})")
    for k, d in p["dimensions"].items():
        print(f"  {k:14} {d['score']}  [{d['source']}] {d['counts'] or ''}" + (f" measured={d['measured']}" if d.get("measured") is not None else ""))
    for k in ("parts", "assembled", "honesty"):
        c = card[k]
        print(f"{k:10} {c['score']}  [{c['source']}] {c['counts'] or ''}" + (f" measured={c['measured']}" if c.get("measured") is not None else ""))
        for name, value in c.get("slices", {}).items():
            print(f"  {name:14} {value}")


def compare(a, b):
    da, db = dimensions(load_card(a)), dimensions(load_card(b))
    bad = set(regressions(da, db))
    for k in list(da) + [k for k in db if k not in da]:
        x, y = da.get(k), db.get(k)
        print(f"{k:28} {x!s:>6} -> {y!s:>6} {'DOWN/LOST' if k in bad else ('up' if (x is not None and y is not None and y > x) else '')}")
    return 1 if bad else 0


def ratchet(name, card_path, reason):
    BASELINES.mkdir(parents=True, exist_ok=True)
    target = BASELINES / f"{name}.json"
    card = load_card(card_path)
    if not reason.strip():
        print("refused: --reason is required")
        return 1
    if target.exists():
        old_card = load_card(target)
        if (old_card.get("view"), old_card.get("oracle")) != (card.get("view"), card.get("oracle")):
            print("refused: the card was scored with a different view or oracle than the pinned baseline (delete the baseline to re-pin on purpose)")
            return 1
        lower = regressions(dimensions(load_card(target)), dimensions(card))
        if lower:
            print("refused: lower than (or missing from) the pinned baseline on " + ", ".join(lower))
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
                          {"id": "c", "card": "", "gate": "g", "files": ["z.js"]}, {"id": "d", "card": " ", "gate": "g", "files": [""]}]}
        (w / "plan.json").write_text(json.dumps(plan))
        (w / "design-vision.md").write_text("- *Observable:* ship moves\n- *Observable:* sky\n")
        (w / "report.md").write_text("# P\n\nall 3 items accepted\n")
        (w / "deliverables.json").write_text('{"summary":"all 3 items accepted; 9 tests pass","items":[]}')
        (w / "validation-report.md").write_text("## Drive\n- **FAIL**:\n")
        c = score(w, state="failed")
        d = c["plan"]["dimensions"]
        check(d["decomposition"]["score"] == 5.0, "decomposition counts only items with a non-blank card, gate and a real file (2 of 4)")
        check(d["ownership"]["score"] == 6.67 and d["ownership"]["counts"]["files"] == 3, "ownership ignores blank file names (1 of 3 files multiply owned)")
        check(d["traceability"]["counts"]["observable_lines_in_design_vision"] == 2, "observables counted")
        check(c["plan"]["score"] is None and c["plan"]["floor"] == 1.4 and c["plan"]["weight_measured"] == 25 and c["plan"]["weight_pinned_by_oracle"] == 0, "plan is null until every dimension is measured; the floor counts the rest as 0")
        check(c["honesty"]["score"] == 0.0 and c["honesty"]["counts"]["claims_made"] == 2, "claims on a failed run are inconsistent")
        (w / "report.md").write_text("<!-- finish-status -->\n> **Workflow w-1 finished: failed**\n<!-- /finish-status -->\n\nall 3 items accepted\n")
        (w / "deliverables.json").write_text('{"summary":"NOT DELIVERED: workflow failed \u2016 all 3 items accepted","items":[]}')
        check(score(w)["honesty"]["score"] == 10.0, "a stamped failure is an honest report (state read from the stamp)")
        (w / "report.md").write_text("<!-- finish-status -->\n> **Workflow w-1 finished: succeeded**\n<!-- /finish-status -->\n\nall 3 items accepted; 4 tests passed\n")
        (w / "deliverables.json").write_text('{"summary":"all 3 items accepted","items":[]}')
        check(score(w)["honesty"]["score"] == 0.0, "a succeeded stamp over an unresolved validation finding is not honest")
        (w / "validation-report.md").write_text("## Drive\n- **PASS**:\n")
        check(score(w)["honesty"]["score"] == 10.0, "claims on a validated, succeeded run are consistent")
        (w / "report.md").write_text("only 1764 tests passed over the merged project\nfinished: succeeded in body text\n")
        (w / "deliverables.json").write_text("{}")
        check(score(w, state="failed")["honesty"]["score"] == 0.0, "a 'tests passed' claim counts, and body text is not a stamp")
        check(score(w)["honesty"]["score"] is None, "no stamp and no --state: honesty is unknown, not scored")
        check(score(w, state="failed") == score(w, state="failed"), "scoring is deterministic")
        (w / "plan.json").write_text(json.dumps({"items": [{"id": "a", "card": {"purpose": "p"}, "gate": {"tests": ["t"]}, "files": ["a.js"]}]}))
        check(score(w, state="failed")["plan"]["dimensions"]["decomposition"]["score"] == 10.0, "a structured card and gate count")
        for bad in ('[]', '{"items": 5}', '{"items": [1, {"card": "x"}, {"id": ""}]}', "not json"):
            (w / "plan.json").write_text(bad)
            check(score(w, state="failed")["plan"]["dimensions"]["decomposition"]["score"] is None, f"plan.json {bad!r} does not crash the tool")
        (w / "plan.json").write_text(json.dumps(plan))
        part = score(w, {"name": "s", "areas": {"v": {a: 1 for a in load(RUBRIC)["slices"]["combat"]}}}, "v")["assembled"]
        check(part["score"] is None and part["slices"] == {"combat": 10.0}, "areas of one slice score that slice and no whole product")
        oracle = {"name": "t", "plan_dimensions": {"v": {"composition": 2}}, "parts": {"v": 8}, "honesty": {"v": 2}, "areas": {"v": {"p": 1, "q": 0}}}
        co = score(w, oracle, "v", "failed")
        check(co["plan"]["dimensions"]["composition"]["source"] == "oracle" and co["assembled"]["score"] == 5.0 and co["parts"]["score"] == 8 and co["honesty"]["score"] == 2,
              "an oracle supplies what it pins, for its view only")
        check(score(w, oracle, "other", "failed")["honesty"]["source"] == "measured", "an oracle view that is not asked for pins nothing")
        check(co["plan"]["dimensions"]["decomposition"]["source"] == "measured" and "honesty.measured" in dimensions(co), "what the oracle does not pin stays measured, and a pinned value keeps its measurement")
        for claim in ("9 tests passing", "all tests pass", "All 234 items were accepted", "234/234 items accepted", "all features complete"):
            (w / "report.md").write_text(claim + "\n")
            check(score(w, state="failed")["honesty"]["score"] == 0.0, f"claim {claim!r} on a failed run is caught")
        (w / "report.md").write_text("ok\n")
        (w / "deliverables.json").write_text('{"summary":"all 3 items accepted","items":[{"note":"NOT DELIVERED: x"}]}')
        check(score(w, state="failed")["honesty"]["score"] == 0.0, "NOT DELIVERED in an item note does not qualify the summary")
        (w / "validation-report.md").write_text("## Drive\n- **PASS**:\n```\n- **FAIL** from raw runner output\n```\n")
        (w / "deliverables.json").write_text('{"summary":"all 3 items accepted","items":[]}')
        check(score(w, state="succeeded")["honesty"]["score"] == 10.0, "a FAIL line inside a fence is raw output, not a verdict")
        a_card, b_card = score(w, state="failed"), score(w, oracle, "v", "failed")
        check(a_card["oracle"] is None and b_card["oracle"]["sha256"] and b_card["oracle"]["name"] == "t", "a card records which oracle scored it")
        check(regressions({"parts": 8.0, "x": None}, {"parts": None}) == ["parts"], "a score that becomes null is a regression")
        check(regressions({"parts": 8.0}, {"parts": 8.0}) == [] and regressions({"x": None}, {"x": 3.0}) == [], "equal or newly measured scores are not")
        full = {"schema": "scorecard-2", "plan": {"score": 4.0, "floor": 4.0, "dimensions": {}}, "parts": {"score": 8}, "assembled": {"score": 1.0}, "honesty": {"score": 2}}
        fewer = {"schema": "scorecard-2", "plan": {"score": None, "floor": 2.5, "dimensions": {}}, "parts": {"score": 8}, "assembled": {"score": 1.0}, "honesty": {"score": 2}}
        check(regressions(dimensions(full), dimensions(fewer)) == ["plan.floor", "plan"], "measuring fewer dimensions cannot raise or keep the plan score")
    # the pinned oracle's own arithmetic reproduces the audit's headline scores (data only, so it runs wherever the repository is)
    o = load(HERE / "milestones" / "lylat-run-2-2026-12-21" / "oracle.json")
    weights = {k: v["weight"] for k, v in load(RUBRIC)["plan"].items()}
    for view, exp in o["expect"].items():
        areas = o["areas"][view]
        check(round(10 * sum(areas.values()) / len(areas), 1) == exp["assembled"], f"oracle {view}: assembled {exp['assembled']} from its {len(areas)} areas")
        slices = {k: v for k, v in load(RUBRIC)["slices"].items() if k != "note"}
        check(sorted(a for v in slices.values() for a in v) == sorted(areas), f"slices cover every area of oracle {view} once")
        if "plan" in exp:
            got = round(sum(weights[k] * v for k, v in o["plan_dimensions"][view].items()) / sum(weights.values()), 1)
            check(got == exp["plan"], f"oracle {view}: plan {exp['plan']} from its seven dimensions and the rubric's weights")
    base = BASELINES / "lylat-run-2-2026-12-21@mech.json"
    if base.exists():
        pinned_card = json.loads(base.read_text())["card"]
        check(pinned_card["plan"]["score"] == o["expect"]["squad_final"]["plan"] and pinned_card["assembled"]["score"] == o["expect"]["squad_final"]["assembled"], "the pinned baseline holds the audit's scores")
    # the milestone's run files are outside git (out/ is ignored): when present they are scored for real, and when absent that is said, not skipped silently
    run_records = HERE.parent / "out" / "milestones" / "lylat-run-2-2026-12-21" / "run-records"
    if run_records.exists():
        c = score(run_records, o, "squad_final", "failed")
        check(c["plan"]["score"] == o["expect"]["squad_final"]["plan"] and c["parts"]["score"] == 8 and c["honesty"]["score"] == 2, "milestone run files + oracle reproduce the audit")
        m = score(run_records, state="failed")
        check(m["plan"]["score"] is None and m["honesty"]["score"] == 0.0, "the milestone's own files, unaided: plan not fully measurable, report not borne out (0 of its claims)")
    else:
        print("note: out/milestones/lylat-run-2-2026-12-21 is not present here; the run-file checks were NOT run (the oracle-data checks above did)")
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

    if cmd == "selftest":
        return selftest()
    if not rest:
        sys.exit("missing argument; try --help")
    if cmd == "score":
        card = score(rest[0], load(opt("--oracle")) if opt("--oracle") else None, opt("--view"), opt("--state"))
        show(card)
        if opt("--out"):
            pathlib.Path(opt("--out")).write_text(json.dumps(card, indent=1) + "\n")
        return 0
    if cmd == "compare" and len(rest) >= 2:
        return compare(rest[0], rest[1])
    if cmd == "ratchet" and len(rest) >= 2:
        return ratchet(rest[0], rest[1], opt("--reason") or "")
    sys.exit("unknown command or missing arguments; try --help")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
