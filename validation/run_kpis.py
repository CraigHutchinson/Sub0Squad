#!/usr/bin/env python3
"""One report of what a run cost and what it got for it, the same for every model, so a run on qwen, Haiku and Sonnet can be set side by side.

  run_kpis.py RUN_DIR [RUN_DIR ...] [--json]   RUN_DIR holds `home/state` (the journal and jobs) and `sandbox` (the store and the nodes)
  run_kpis.py selftest

Per run and per engine (with the model each engine named):
  spend    tokens in and out, the prompt tokens read from and written to a prompt cache and the cache share, US dollars, calls, replies cut off at
           the reply limit, replies the provider declined, replies given again after a lost call. Dollars are what a priced bridge said; where an
           engine said none (a local engine, or a run from before it was recorded) they are what its tokens cost at validation/engines/prices.json,
           marked "at list price" (a local engine's list price is what the same tokens would cost hosted).
  outcome  items, items accepted, items accepted at their first pass, passes, rework share (passes after the first over all passes), US dollars
           and hours per accepted item, gate faults on lines the author was never shown (validation/context_report.py).
  harness  how often each workflow decision was taken (the harness's rules firing), the concerns workers raised by kind (`need-tool`: a tool or
           a piece of information the harness did not give, which a more capable model may ask for), and review findings registered and declined.

Reads files only. Standard library only."""
import collections
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "engines"))
import context_report  # noqa: E402
import prices  # noqa: E402

USAGE = ("tokensIn", "tokensOut", "tokensCached", "tokensCacheWrite", "costUsd", "calls", "cutOff", "refused", "replayed")


def journal(run):
    for path in sorted(run.glob("home/state/journal/journal-*.ndjson")):
        for line in path.read_text(errors="replace").splitlines():
            try:
                yield json.loads(line)
            except ValueError:
                continue   # a torn last line


def models_of(run):
    """Engine name to model, from the `--engine` profiles the workflow was given."""
    models = {}
    for entry in journal(run):
        if entry.get("type") != "workflowSubmitted":
            continue
        for profile in entry.get("d", {}).get("spec", {}).get("engines", []):
            name, _, rest = profile.partition("=")
            fields = dict(part.split("=", 1) for part in rest.split(",")[1:] if "=" in part)
            models[name] = fields.get("model", "")
    return models


def ledger(run):
    """The ledger-1 records of the run's store, one per job run (a record written again replaces the first)."""
    records = {}
    for segment in sorted(run.glob("sandbox/store/segments/*.ndjson")):
        for line in segment.read_text(errors="replace").splitlines():
            if '"ledger-1"' not in line:
                continue
            try:
                data = json.loads(line)["payload"]["data"]
            except (ValueError, KeyError, TypeError):
                continue
            if isinstance(data, str):
                data = json.loads(data)
            records[(data.get("job"), data.get("run"))] = data
    return list(records.values())


def spend(records, models):
    """Per engine (and `all`): the usage sums, the cache share, and dollars said or at list price."""
    rows = {}
    for record in records:
        for name in (record.get("engine") or "local", "all"):
            row = rows.setdefault(name, dict.fromkeys(USAGE, 0.0) | {"jobs": 0, "hours": 0.0, "listUsd": 0.0, "priced": True})
            row["jobs"] += 1
            row["hours"] += (record.get("durationSec") or 0) / 3600
            for key in USAGE:
                row[key] += record.get(key) or 0
            if not record.get("costUsd") and (record.get("tokensIn") or record.get("tokensOut")):
                listed = prices.cost(models.get(record.get("engine"), ""), {"input": max(0, (record.get("tokensIn") or 0) - (record.get("tokensCached") or 0) - (record.get("tokensCacheWrite") or 0)),
                                                                            "cacheWrite": record.get("tokensCacheWrite") or 0, "cacheRead": record.get("tokensCached") or 0,
                                                                            "output": record.get("tokensOut") or 0}, max(1, record.get("calls") or 0))
                row["listUsd"] += listed or 0
                row["priced"] = row["priced"] and listed is not None
    for name, row in rows.items():
        row["model"] = models.get(name, "") if name != "all" else ""
        row["cacheShare"] = round(row["tokensCached"] / row["tokensIn"], 3) if row["tokensIn"] and row["calls"] else None   # no calls said: a run from before they were
        row["usd"] = round(row["costUsd"] + row["listUsd"], 4)
        row["usdAtListPrice"] = row["listUsd"] > 0
    return rows


def outcome(run, total_usd, hours):
    nodes = [node for node in sorted(run.glob("sandbox/nodes/*")) if node.is_dir() and any(node.glob("pass-*"))]
    passes = sum(len(list(node.glob("pass-*"))) for node in nodes)
    accepted, first = 0, 0
    for node in nodes:
        try:
            record = json.loads((node / "accepted.json").read_text())
        except (OSError, ValueError):
            continue
        accepted += 1
        first += record.get("attempt") == 1
    return {"items": len(nodes), "accepted": accepted, "firstPass": first, "passes": passes,
            "reworkShare": round((passes - len(nodes)) / passes, 3) if passes else None,
            "usdPerAccepted": round(total_usd / accepted, 4) if accepted else None,
            "hoursPerAccepted": round(hours / accepted, 2) if accepted else None,
            "blindFailures": len(context_report.blind_failures(run))}


def harness(run):
    decisions, concerns, findings = collections.Counter(), collections.Counter(), collections.Counter()
    for entry in journal(run):
        if entry.get("type") != "workflowDecision":
            continue
        d = entry.get("d", {})
        decisions[d.get("action", "?")] += 1
        said = d.get("decision", {}).get("findings") or {}
        findings["registered"] += len(said.get("registered") or [])
        findings["declined"] += len(said.get("declined") or [])
    for path in sorted(run.glob("sandbox/nodes/*/pass-*/outcome.json")):
        try:
            for concern in json.loads(path.read_text(errors="replace")).get("concerns") or []:
                concerns[concern.get("kind", "?")] += 1
        except (ValueError, AttributeError):
            continue
    return {"decisions": dict(decisions.most_common()), "concerns": dict(concerns.most_common()), "reviewFindings": dict(findings)}


def report(run):
    models = models_of(run)
    engines = spend(ledger(run), models)
    total = engines.pop("all", dict.fromkeys(USAGE, 0.0) | {"usd": 0.0, "hours": 0.0, "jobs": 0})
    return {"run": run.name, "engines": engines, "total": total, "outcome": outcome(run, total["usd"], total["hours"]), "harness": harness(run)}


def render(result):
    lines = [f"run {result['run']}"]
    for name, row in sorted(result["engines"].items()):
        cache = f"{row['cacheShare']:.0%}" if row["cacheShare"] is not None else "-"
        mark = " at list price" if row["usdAtListPrice"] else ""
        lines.append(f"  {name:<10} {row['model'] or '-':<22} jobs {row['jobs']:>4}  calls {row['calls']:>5.0f}  in {row['tokensIn']:>10,.0f}  out {row['tokensOut']:>9,.0f}"
                     f"  cache read {cache:>4} write {row['tokensCacheWrite']:>8,.0f}  US${row['usd']:.4f}{mark}"
                     f"  cut off {row['cutOff']:.0f} declined {row['refused']:.0f} replayed {row['replayed']:.0f}")
    o, t = result["outcome"], result["total"]
    lines.append(f"  total      jobs {t['jobs']}  hours {t['hours']:.1f}  US${t['usd']:.4f}")
    lines.append(f"  items {o['items']}  accepted {o['accepted']}  first pass {o['firstPass']}  passes {o['passes']}  rework share {o['reworkShare']}"
                 f"  US$ per accepted {o['usdPerAccepted']}  hours per accepted {o['hoursPerAccepted']}  blind failures {o['blindFailures']}")
    h = result["harness"]
    lines.append("  decisions " + ", ".join(f"{k} {v}" for k, v in h["decisions"].items()))
    lines.append("  concerns " + (", ".join(f"{k} {v}" for k, v in h["concerns"].items()) or "none"))
    lines.append("  review findings " + ", ".join(f"{k} {v}" for k, v in h["reviewFindings"].items()))
    return "\n".join(lines)


def selftest():
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:
        run = pathlib.Path(tmp) / "calc-x"
        (run / "home/state/journal").mkdir(parents=True)
        (run / "sandbox/store/segments").mkdir(parents=True)
        spec = {"engines": ["qwen=adapter,kind=cli-adapter,model=claude-haiku-5-5", "plan=http://127.0.0.1:8193/v1,model=claude-haiku-5-5"]}
        entries = [{"type": "workflowSubmitted", "d": {"id": "w-1", "spec": spec}},
                   {"type": "workflowDecision", "d": {"action": "retry", "decision": {}}},
                   {"type": "workflowDecision", "d": {"action": "accept", "decision": {"findings": {"registered": [1, 2], "declined": [3]}}}}]
        (run / "home/state/journal/journal-000001.ndjson").write_text("\n".join(map(json.dumps, entries)) + "\n{torn")
        said = dict(schema="ledger-1", job="j-1", run=1, engine="plan", durationSec=3600, tokensIn=10_000, tokensOut=1000, tokensCached=6000,
                    tokensCacheWrite=2000, costUsd=0.5, calls=4, cutOff=1, refused=1, replayed=0)
        unsaid = dict(schema="ledger-1", job="j-2", run=1, engine="qwen", durationSec=3600, tokensIn=1_000_000, tokensOut=0, calls=20)   # 50K a prompt
        old = dict(unsaid, tokensIn=5)   # the same job run, recorded again: the later record counts
        lines = [{"payload": {"data": record}} for record in (said, old, unsaid)]
        (run / "sandbox/store/segments/ledger.ndjson").write_text("\n".join(map(json.dumps, lines)) + "\n")
        for item, attempts, accepted_at in (("dev-a", 1, 1), ("dev-b", 3, 3), ("dev-c", 2, None)):
            for n in range(1, attempts + 1):
                (run / f"sandbox/nodes/{item}/pass-{n}").mkdir(parents=True)
            if accepted_at:
                (run / f"sandbox/nodes/{item}/accepted.json").write_text(json.dumps({"attempt": accepted_at}))
        (run / "sandbox/nodes/dev-c/pass-1/outcome.json").write_text(json.dumps({"concerns": [{"kind": "need-tool", "text": "a browser"}, {"kind": "wrong"}]}))
        result = report(run)
        plan, qwen = result["engines"]["plan"], result["engines"]["qwen"]
        assert (plan["model"], plan["calls"], plan["cacheShare"], plan["usd"], plan["usdAtListPrice"]) == ("claude-haiku-5-5", 4, 0.6, 0.5, False), plan
        assert qwen["usdAtListPrice"] and abs(qwen["usd"] - 0.10) < 1e-9 and qwen["tokensIn"] == 1_000_000, qwen   # priced at the list, once
        assert abs(result["total"]["usd"] - 0.6) < 1e-9 and result["total"]["hours"] == 2
        o = result["outcome"]
        assert (o["items"], o["accepted"], o["firstPass"], o["passes"], o["reworkShare"], o["usdPerAccepted"], o["hoursPerAccepted"]) == (3, 2, 1, 6, 0.5, 0.3, 1.0), o
        h = result["harness"]
        assert h["decisions"] == {"retry": 1, "accept": 1} and h["concerns"]["need-tool"] == 1 and h["reviewFindings"] == {"registered": 2, "declined": 1}, h
        assert "need-tool 1" in render(result) and "at list price" in render(result)
    # What the real writer wrote (tests/data/golden-run, from the README's mock run): every node, its acceptance and its ledger records are read.
    golden = HERE.parent / "tests/data/golden-run"
    nodes = [p for p in (golden / "sandbox/nodes").iterdir() if p.is_dir()]
    result = report(golden)
    o = result["outcome"]
    assert nodes and (o["items"], o["accepted"], o["firstPass"], o["passes"]) == (len(nodes), len(nodes), len(nodes), len(nodes)), o
    assert result["total"]["jobs"] > 0 and result["total"]["hours"] > 0, result["total"]
    print("run_kpis selftest: ok")
    return 0


def main(argv):
    if argv[:1] == ["selftest"]:
        return selftest()
    runs = [pathlib.Path(a) for a in argv if not a.startswith("--")]
    if not runs:
        print(__doc__, file=sys.stderr)
        return 2
    results = [report(run) for run in runs]
    print(json.dumps(results, indent=1) if "--json" in argv else "\n\n".join(map(render, results)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
