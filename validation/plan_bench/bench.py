#!/usr/bin/env python3
"""Planner and design consistency benchmark (docs/sessions/generalised-delivery-assurance.md, section C), the offline half.

It reads what a run's planning left on disk (`plan.json`, `plan-review.json`, `design-vision.md`), turns it into a fingerprint, judges the invariants that
fail a plan outright, and compares fingerprints against pinned baselines. It never starts a model and never touches a workflow directory.

  fingerprint WORKFLOW_DIR [--request NAME] [--out fp.json]    shape of the plan and its review
  invariants FP.json                                            the failures that need no baseline; exit 1 if any
  pin NAME FP.json [FP.json ...] --kind live|recorded --reason TEXT [--replace]   pin samples as validation/plan_bench/baseline/NAME.json; an existing baseline needs --replace and keeps its old reason in `history`
  check NAME FP.json [FP.json ...]                              candidate samples against the baseline's range; exit 1 on invariants or drift
  churn WORKFLOW_DIR [--json]                                   how much of each plan review round is about what the last revision wrote (`churn` below)
  selftest

Bands are distribution-free: a fingerprint number drifts when the candidate samples' range does not overlap the baseline samples' range. With fewer than
two samples on either side the tool says the band is not reliable instead of reporting a pass. Live baselines (small and medium requests with a real
engine) need an authorised run: `pin` accepts them when they exist, and `baseline/` holds only what has really been recorded. Standard library only.
"""
import difflib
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


CARD_TEXTS = ("context", "contract", "acceptance", "notes", "examples")
QUOTED = re.compile(r'"([^"]{6,})"|`([^`]{6,})`')


def store_texts(wdir, kind):
    """The revisions of a planning artefact in a run's store, by key (`planning/plan@r3`)."""
    store, out = pathlib.Path(wdir) / "store", {}
    for segment in sorted((store / "segments").glob("*.ndjson")):
        for line in read(segment).splitlines():
            entry = jload(line, {})
            key, payload = entry.get("subject"), entry.get("payload")
            if not str(entry.get("kind")).startswith("item.put") or not str(key).startswith(f"planning/{kind}@r") or not isinstance(payload, dict):
                continue
            body = (payload.get("data") or {}).get("bodyId")
            if isinstance(body, str) and re.fullmatch(r"[0-9a-f]+", body):
                out[key] = read(store / ".bodies" / body)
    return out


def cards_of(plan_text):
    """The text of each item's card: a list of its paragraphs."""
    out = {}
    for item in jload(plan_text, {}).get("items", []):
        card = item.get("card") if isinstance(item.get("card"), dict) else {}
        texts = []
        for name in CARD_TEXTS:
            value = card.get(name) or []
            texts += [value] if isinstance(value, str) else [str(v) for v in value]
        out[item.get("id")] = [t for t in texts if t]
    return out


def sentences(card):
    return [s for text in card for s in re.split(r"(?<=[.;\n])\s+", text) if s]


def churn(wdir):
    """What each round of a plan review was about, from the plan revisions in the run's store.

    `on_new_words`: of the findings that quote a card, those with a quote whose words no earlier revision held in any card, first written by the revision under review. An upper bound: a
    sentence worded anew counts as new. `rewritten`: developer cards that differ from the revision before; `unasked`: those of them on which no blocking or
    major finding of the round before was filed. `gone`: the share of a rewritten card's sentences that the new one no longer has. Polish rounds are left out:
    they rewrite a plan that was accepted."""
    plans = store_texts(wdir, "plan")
    rounds = [r for r in jload(read(pathlib.Path(wdir) / "plan-review.json"), {}).get("rounds", []) if isinstance(r, dict) and not r.get("polish")]
    missing = [r.get("round") for r in rounds if not plans.get(r.get("planKey"))]
    if not rounds or missing:
        return {"schema": "plan-churn-1", "error": f"the store holds no plan for round(s) {missing}" if rounds else "no plan review rounds"}
    order = sorted((k for k in plans if plans[k]), key=lambda k: int(k.rsplit("@r", 1)[1]))   # revisions no review saw are words that were there before, too
    cards = {k: cards_of(plans[k]) for k in order}
    held = {k: ["\n".join(card) for card in cards[k].values()] for k in order}
    out, before = [], None
    for r in rounds:
        key = r["planKey"]
        here, row = cards[key], {"round": r.get("round"), "plan": key}
        since = before["planKey"] if before else None
        earlier = [t for k in order if order.index(k) <= order.index(since) for t in held[k]] if since else []
        for severity in ("blocking", "major"):
            found = [f for f in r.get("findings", []) if f.get("severity") == severity]
            quoting = new = 0
            for f in found:
                quotes = [a or b for a, b in QUOTED.findall(str(f.get("text", "")).split("Fix:")[0])]
                on_plan = [q for q in quotes if any(q in t for t in held[key])]
                quoting += bool(on_plan)
                new += bool(before) and any(not any(q in t for t in earlier) for q in on_plan)
            row[severity] = {"found": len(found), "quoting": quoting, "on_new_words": new}
        if before:
            was = cards[since]
            asked = {f.get("item") for f in before.get("findings", []) if f.get("severity") in ("blocking", "major")}
            gone = {}
            for item, card in here.items():
                if not str(item).startswith("dev-") or item not in was or was[item] == card:
                    continue
                old, now = sentences(was[item]), sentences(card)
                kept = sum(m.size for m in difflib.SequenceMatcher(None, old, now, autojunk=False).get_matching_blocks())
                gone[item] = round(1 - kept / max(1, len(old)), 2)
            row.update(rewritten=len(gone), unasked=sum(item not in asked for item in gone), gone=gone)
        out.append(row)
        before = r
    later = out[1:]
    return {"schema": "plan-churn-1", "rounds": out,
            "blocking_quoting_after_round_1": sum(r["blocking"]["quoting"] for r in later), "blocking_on_new_words": sum(r["blocking"]["on_new_words"] for r in later),
            "major_quoting_after_round_1": sum(r["major"]["quoting"] for r in later), "major_on_new_words": sum(r["major"]["on_new_words"] for r in later),
            "cards_rewritten": sum(r["rewritten"] for r in later), "cards_rewritten_unasked": sum(r["unasked"] for r in later)}


def churn_text(c):
    if "error" in c:
        return "no churn: " + c["error"]
    lines = ["round  blocking (quoting, on new words)  major (quoting, on new words)  cards rewritten (unasked)  most rewritten"]
    for r in c["rounds"]:
        b, m = r["blocking"], r["major"]
        cards = f"{r['rewritten']} ({r['unasked']})" if "gone" in r else "-"
        most = max(r.get("gone", {}).items(), key=lambda kv: kv[1], default=None)
        lines.append(f"{r['round']:<6} {b['found']} ({b['quoting']}, {b['on_new_words']}){'':<27}{m['found']} ({m['quoting']}, {m['on_new_words']}){'':<20}{cards:<26} {f'{most[0]} {most[1]:.0%} of its sentences gone' if most else '-'}")
    lines.append(f"after round 1: {c['blocking_on_new_words']} of {c['blocking_quoting_after_round_1']} blocking and {c['major_on_new_words']} of {c['major_quoting_after_round_1']} major findings"
                 " that quote a card are on words the revision under review wrote")
    lines.append(f"{c['cards_rewritten_unasked']} of {c['cards_rewritten']} developer cards rewritten had no blocking or major finding of that round")
    return "\n".join(lines)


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
    with tempfile.TemporaryDirectory() as t:
        w = pathlib.Path(t)
        (w / "store" / "segments").mkdir(parents=True)
        (w / "store" / ".bodies").mkdir()
        revisions = [{"dev-a": "The ball starts high. It falls.", "dev-b": "The bar is blue."}, {"dev-a": "The ball starts low. It falls.", "dev-b": "The bar is green."},
                     {"dev-a": "The ball starts low. It falls.", "dev-b": "The bar is red."}]
        log = []
        for n, cards in enumerate(revisions, 1):
            (w / "store" / ".bodies" / f"{n:040x}").write_text(json.dumps({"items": [{"id": i, "card": {"context": c}} for i, c in cards.items()]}))
            log.append(json.dumps({"kind": "item.put@1", "subject": f"planning/plan@r{n}", "payload": {"data": {"bodyId": f"{n:040x}"}}}))
        (w / "store" / "segments" / "record-planner-root.ndjson").write_text("\n".join(log) + "\n")
        said = lambda item, severity, text: {"item": item, "severity": severity, "text": text}
        rounds = [{"round": 1, "planKey": "planning/plan@r1", "findings": [said("dev-a", "blocking", "\"The ball starts high\" is wrong. Fix: \"The ball starts low\"")]},
                  {"round": 2, "planKey": "planning/plan@r2", "findings": [said("dev-a", "blocking", "\"The ball starts low\" is wrong"), said("dev-b", "major", "`It falls` has no floor")]},
                  {"round": 3, "planKey": "planning/plan@r3", "polish": True, "findings": []}]
        (w / "plan-review.json").write_text(json.dumps({"rounds": rounds}))
        c = churn(w)
        chk(c["blocking_quoting_after_round_1"] == 1 and c["blocking_on_new_words"] == 1, "a blocker on words the revision wrote is churn")
        chk(c["major_quoting_after_round_1"] == 1 and c["major_on_new_words"] == 0, "a finding on words that stood before is none")
        chk(c["cards_rewritten"] == 2 and c["cards_rewritten_unasked"] == 1 and c["rounds"][1]["gone"] == {"dev-a": 0.5, "dev-b": 1.0}, "cards rewritten, and the one no finding was filed on")
        chk(len(c["rounds"]) == 2 and "1 of 1 blocking" in churn_text(c), "polish rounds are left out; the table says the counts")
        rounds[1]["planKey"] = "planning/plan@r9"
        (w / "plan-review.json").write_text(json.dumps({"rounds": rounds}))
        chk("[2]" in churn_text(churn(w)), "a round whose plan is not in the store is named, not guessed")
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
    if cmd == "churn":
        c = churn(paths[0])
        print(json.dumps(c, indent=1) if "--json" in rest else churn_text(c))
        return 1 if "error" in c else 0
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
