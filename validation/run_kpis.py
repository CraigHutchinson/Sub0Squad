#!/usr/bin/env python3
"""One report of what a run cost and what it got for it, the same for every model, so a run on qwen, Haiku and Sonnet can be set side by side.

  run_kpis.py RUN_DIR [RUN_DIR ...] [--json]   RUN_DIR holds `home/state` (the journal and jobs) and `sandbox` (the store and the nodes)
  run_kpis.py selftest

Per run: how the workflow ended and why, the build that ran it, the hours a job was running (a pause is not counted), the usage test's result (RUN_DIR/accept.txt, lines naming PASS or FAIL,
when the driver kept one), the largest memory, thread and process counts any one job reached, and for each stage (the command its jobs ran) the jobs,
job hours and US dollars.

Per run and per engine (with the model each engine named):
  speed    reply tokens per second of job time (jobs also build and test, so it is below the model's own decode rate).
  spend    tokens in and out, the prompt tokens read from and written to a prompt cache and the cache share, US dollars, calls, replies cut off at
           the reply limit, replies the provider declined, replies given again after a lost call. Dollars are what a priced bridge said; where an
           engine said none (a local engine, or a run from before it was recorded) they are what its tokens cost at validation/engines/prices.json,
           marked "at list price" (a local engine's list price is what the same tokens would cost hosted).
  outcome  items, items accepted, items accepted at their first pass, passes, rework share (passes after the first over all passes), US dollars
           and hours per accepted item, gate faults on lines the author was never shown (validation/context_report.py).
  harness  how often each workflow decision was taken (the harness's rules firing), the concerns workers raised by kind (`need-tool`: a tool or
           a piece of information the harness did not give, which a more capable model may ask for), and review findings registered and declined.
           With the developer option `--harness-diagnostics`: what the models reported about the harness itself and what it noticed about its own
           calls (the run store's `harness` layer, the one record of them), grouped by category and the thing named, the most reported first. Given several runs, the groups
           reported in more than one run are listed last, so a fault that recurs stands out.

Reads the run's record through the program (run_record.py) and its other files directly. Standard library only."""
import collections
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "engines"))
import context_report  # noqa: E402
import prices  # noqa: E402
import run_record  # noqa: E402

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
    """The ledger-1 records of the run's store (its `bench` items), one per job run."""
    return [item["data"] for item in run_record.items(run / "sandbox", "bench") if item.get("data", {}).get("schema") == "ledger-1"]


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


def diagnostics(run):
    """The harness layer grouped (harness_diagnostics.cpp): source, category, the group key its writer published, the calls and roles, the most reported first."""
    groups, order = {}, 0
    for payload in run_record.items(run / "sandbox", "harness"):
        data = payload.get("data") if isinstance(payload.get("data"), dict) else {}
        key = (data.get("source") or "model", payload.get("kind") or "other", data.get("group") or "")
        if key not in groups:
            groups[key] = {"source": key[0], "category": key[1], "subject": data.get("subject") or "", "key": key[2], "calls": set(), "roles": set(), "order": order}
            order += 1
        groups[key]["calls"].add((payload.get("source"), data.get("call")))
        if data.get("role"):
            groups[key]["roles"].add(data["role"])
    out = [dict(g, calls=len(g["calls"]), roles=sorted(g["roles"])) for g in groups.values()]
    out.sort(key=lambda g: (-g["calls"], g["order"]))
    for g in out:
        del g["order"]
    return out


def recurring(results):
    """The diagnostic groups reported in more than one of `results`: the runs and calls of each, the most runs first."""
    seen = {}
    for result in results:
        for g in result["harness"]["diagnostics"]:
            row = seen.setdefault((g["source"], g["category"], g["key"]), {"category": g["category"], "subject": g["subject"], "runs": [], "calls": 0})
            row["runs"].append(result["run"])
            row["calls"] += g["calls"]
    return sorted((row for row in seen.values() if len(row["runs"]) > 1), key=lambda row: (-len(row["runs"]), -row["calls"]))


def summary(run, records, models):
    """How the run ended, which build ran it, what it took of the host, and where its time and money went by stage."""
    end, build, started, spans, stage_of = {}, "", {}, [], {}
    for entry in journal(run):
        d = entry.get("d", {})
        if entry.get("type") == "workflowFinished":
            end = d
        elif entry.get("type") == "jobStarted":
            started[d.get("id")] = entry.get("ts", 0)
        elif entry.get("type") == "jobFinished" and d.get("id") in started:
            spans.append((started.pop(d.get("id")), entry.get("ts", 0)))
        elif entry.get("type") == "jobSubmitted":
            argv = d.get("spec", {}).get("argv") or []
            stage_of[d.get("id")] = argv[1] if len(argv) > 1 else "?"
    try:
        build = json.loads((run / "home/state/run-info.json").read_text()).get("build", "")
    except (OSError, ValueError):
        pass
    busy, reached = 0.0, 0.0
    for first, last in sorted(spans):   # jobs overlap: a second is counted once
        busy += max(0.0, last - max(first, reached))
        reached = max(reached, last)
    stages = {}
    for record in records:
        row = stages.setdefault(stage_of.get(record.get("job"), "?"), {"jobs": set(), "hours": 0.0, "usd": 0.0})
        row["jobs"].add(record.get("job"))
        row["hours"] += (record.get("durationSec") or 0) / 3600
        row["usd"] += next(iter(spend([record], models).values()))["usd"]
    peak = {"peakRssMiB": 0, "peakThreads": 0, "peakProcesses": 0}
    for path in run.glob("home/state/jobs/*/*/footprint.json"):
        try:
            said = json.loads(path.read_text())
        except (OSError, ValueError):
            continue
        peak = {key: max(value, said.get(key) or 0) for key, value in peak.items()}
    usage = None
    try:
        verdicts = [line.split() for line in (run / "accept.txt").read_text(errors="replace").splitlines()]
        passed = sum("PASS" in words for words in verdicts)
        failed = [words[0] for words in verdicts if "FAIL" in words]
        usage = {"passed": passed, "failed": failed} if passed or failed else None
    except OSError:
        pass
    return {"state": end.get("state", "unfinished"), "note": end.get("note", ""), "build": build,
            "busyHours": round(busy / 3600, 2) if spans else None, "usage": usage, "peak": peak,
            "stages": {name: {"jobs": len(row["jobs"]), "hours": round(row["hours"], 2), "usd": round(row["usd"], 4)} for name, row in sorted(stages.items())}}


def report(run):
    models = models_of(run)
    records = ledger(run)
    engines = spend(records, models)
    total = engines.pop("all", dict.fromkeys(USAGE, 0.0) | {"usd": 0.0, "hours": 0.0, "jobs": 0})
    for row in engines.values():
        row["outPerSec"] = round(row["tokensOut"] / (row["hours"] * 3600), 1) if row["hours"] and row["tokensOut"] else None
    return {"run": run.name, "summary": summary(run, records, models), "engines": engines, "total": total, "outcome": outcome(run, total["usd"], total["hours"]), "harness": harness(run) | {"diagnostics": diagnostics(run)}}


def render(result):
    m = result["summary"]
    lines = [f"run {result['run']}",
             f"  result     {m['state']}" + (f" ({m['note']})" if m["note"] else "") + f"  running {m['busyHours']} h  build {m['build'] or '-'}"]
    if m["usage"]:
        lines.append(f"  usage test {m['usage']['passed']} passed, {len(m['usage']['failed'])} failed {' '.join(m['usage']['failed'])}".rstrip())
    if m["peak"]["peakRssMiB"]:
        lines.append(f"  peak job   {m['peak']['peakRssMiB']} MiB, {m['peak']['peakThreads']} threads, {m['peak']['peakProcesses']} processes")
    lines += [f"  stage      {name:<16} jobs {row['jobs']:>4}  job hours {row['hours']:>5.2f}  US${row['usd']:.4f}" for name, row in m["stages"].items()]
    for name, row in sorted(result["engines"].items()):
        cache = f"{row['cacheShare']:.0%}" if row["cacheShare"] is not None else "-"
        mark = " at list price" if row["usdAtListPrice"] else ""
        lines.append(f"  {name:<10} {row['model'] or '-':<22} jobs {row['jobs']:>4}  calls {row['calls']:>5.0f}  in {row['tokensIn']:>10,.0f}  out {row['tokensOut']:>9,.0f}"
                     f"  cache read {cache:>4} write {row['tokensCacheWrite']:>8,.0f}  US${row['usd']:.4f}{mark}"
                     f"  out/s {row['outPerSec'] or '-'}"
                     f"  cut off {row['cutOff']:.0f} declined {row['refused']:.0f} replayed {row['replayed']:.0f}")
    o, t = result["outcome"], result["total"]
    lines.append(f"  total      jobs {t['jobs']}  hours {t['hours']:.1f}  US${t['usd']:.4f}")
    lines.append(f"  items {o['items']}  accepted {o['accepted']}  first pass {o['firstPass']}  passes {o['passes']}  rework share {o['reworkShare']}"
                 f"  US$ per accepted {o['usdPerAccepted']}  hours per accepted {o['hoursPerAccepted']}  blind failures {o['blindFailures']}")
    h = result["harness"]
    lines.append("  decisions " + ", ".join(f"{k} {v}" for k, v in h["decisions"].items()))
    lines.append("  concerns " + (", ".join(f"{k} {v}" for k, v in h["concerns"].items()) or "none"))
    lines.append("  review findings " + ", ".join(f"{k} {v}" for k, v in h["reviewFindings"].items()))
    if h["diagnostics"]:
        lines.append(f"  harness diagnostics {sum(g['calls'] for g in h['diagnostics'])} report(s) in {len(h['diagnostics'])} group(s)")
        for g in h["diagnostics"]:
            mark = " (noticed by the harness)" if g["source"] == "harness" else ""
            lines.append(f"    {g['category']}: {g['subject'] or '(nothing named)'}  {g['calls']} call(s) {', '.join(g['roles'])}{mark}")
    return "\n".join(lines)


def render_recurring(rows):
    lines = ["harness diagnostics reported in more than one run"]
    for row in rows:
        lines.append(f"  {row['category']}: {row['subject'] or '(nothing named)'}  {len(row['runs'])} runs ({', '.join(row['runs'])}), {row['calls']} call(s)")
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
        lines = [{"kind": "item.put@1", "writer": {"namespace": "squad", "writer": "ledger"}, "lamport": n, "subject": f"ledger/{record['job']}/r1", "time": "",
                  "payload": {"layer": "bench", "source": "ledger", "kind": "ledger", "title": record["job"], "detail": "", "data": record}}
                 for n, record in enumerate((said, old, unsaid), 1)]
        (run / "sandbox/store/segments/ledger.ndjson").write_text("\n".join(map(json.dumps, lines)) + "\n")
        for item, attempts, accepted_at in (("dev-a", 1, 1), ("dev-b", 3, 3), ("dev-c", 2, None)):
            for n in range(1, attempts + 1):
                (run / f"sandbox/nodes/{item}/pass-{n}").mkdir(parents=True)
            if accepted_at:
                (run / f"sandbox/nodes/{item}/accepted.json").write_text(json.dumps({"attempt": accepted_at}))
        (run / "sandbox/nodes/dev-c/pass-1/outcome.json").write_text(json.dumps({"concerns": [{"kind": "need-tool", "text": "a browser"}, {"kind": "wrong"}]}))
        (run / "home/state/jobs/j-1/run-1").mkdir(parents=True)
        (run / "home/state/jobs/j-1/run-1/footprint.json").write_text(json.dumps({"peakProcesses": 3, "peakThreads": 9, "peakRssMiB": 70}))
        (run / "home/state/run-info.json").write_text(json.dumps({"build": "v1"}))
        (run / "accept.txt").write_text("C1 two fields PASS\nC3 divide by zero FAIL \"x\"\n")
        with (run / "home/state/journal/journal-000002.ndjson").open("w") as f:
            for at, kind, d in ((10, "jobSubmitted", {"id": "j-1", "spec": {"argv": ["sq", "llm-planner"]}}), (10, "jobStarted", {"id": "j-1"}),
                                (10, "jobStarted", {"id": "j-2"}), (1810, "jobFinished", {"id": "j-2"}), (3610, "jobFinished", {"id": "j-1"}),
                                (9999, "workflowFinished", {"state": "failed", "note": "why"})):
                f.write(json.dumps({"ts": at, "type": kind, "d": d}) + "\n")
        result = report(run)
        m = result["summary"]
        assert (m["state"], m["note"], m["build"], m["busyHours"], m["peak"]["peakRssMiB"]) == ("failed", "why", "v1", 1.0, 70), m
        assert m["usage"] == {"passed": 1, "failed": ["C3"]} and m["stages"]["llm-planner"] == {"jobs": 1, "hours": 1.0, "usd": 0.5}, m
        assert "failed (why)" in render(result) and "1 passed, 1 failed C3" in render(result)
        plan, qwen = result["engines"]["plan"], result["engines"]["qwen"]
        assert (plan["model"], plan["calls"], plan["cacheShare"], plan["usd"], plan["usdAtListPrice"]) == ("claude-haiku-5-5", 4, 0.6, 0.5, False), plan
        assert qwen["usdAtListPrice"] and abs(qwen["usd"] - 0.10) < 1e-9 and qwen["tokensIn"] == 1_000_000, qwen   # priced at the list, once
        assert abs(result["total"]["usd"] - 0.6) < 1e-9 and result["total"]["hours"] == 2
        o = result["outcome"]
        assert (o["items"], o["accepted"], o["firstPass"], o["passes"], o["reworkShare"], o["usdPerAccepted"], o["hoursPerAccepted"]) == (3, 2, 1, 6, 0.5, 0.3, 1.0), o
        h = result["harness"]
        assert h["decisions"] == {"retry": 1, "accept": 1} and h["concerns"]["need-tool"] == 1 and h["reviewFindings"] == {"registered": 2, "declined": 1}, h
        assert "need-tool 1" in render(result) and "at list price" in render(result)
        assert result["harness"]["diagnostics"] == [], result["harness"]
        # The developer option's layer: one fault worded twice by two calls is one group; an item put again is one item; a torn line is skipped.
        clock = [0]
        def diag(at, writer, call, category, subject, text, group, role="planner", source="model"):
            (at / "sandbox/store/segments").mkdir(parents=True, exist_ok=True)
            data = dict(schema="harness-report-1", source=source, category=category, subject=subject, group=group, role=role, call=call, engine="e")
            clock[0] += 1
            event = {"kind": "item.put@1", "lamport": clock[0], "time": "", "writer": {"namespace": "squad", "writer": writer}, "subject": f"harness/{writer}/{call}/{text}",
                     "payload": {"layer": "harness", "source": writer, "kind": category, "title": f"{category}: {subject}", "detail": text, "data": data}}
            with (at / f"sandbox/store/segments/{writer}.ndjson").open("a") as f:
                f.write(json.dumps(event) + "\n")
        diag(run, "planner", "c1", "missing", "Supplied/page.js", "no openPage", "supplied/page.js")
        diag(run, "planner", "c1", "missing", "Supplied/page.js", "no openPage", "supplied/page.js")
        diag(run, "reviewer-a1", "c2", "missing", "`supplied/page.js`", "openPage is not exported", "supplied/page.js", role="reviewer")
        diag(run, "reviewer-a1", "c3", "cut-off", "reviewer", "cut off", "reviewer", role="reviewer", source="harness")
        (run / "sandbox/store/segments/torn.ndjson").write_text('{"kind":"item.put@1","payload":{"layer":"harness","ki')
        groups = report(run)["harness"]["diagnostics"]
        assert [(g["category"], g["calls"], g["roles"]) for g in groups] == [("missing", 2, ["planner", "reviewer"]), ("cut-off", 1, ["reviewer"])], groups
        assert "missing: Supplied/page.js  2 call(s) planner, reviewer" in render(report(run)) and "(noticed by the harness)" in render(report(run))
        other = pathlib.Path(tmp) / "calc-y"
        diag(other, "validator", "c9", "missing", "supplied/page.js.", "again", "supplied/page.js", role="validator")
        diag(other, "validator", "c9", "wasted", "kit index", "read twice", "kit index", role="validator")
        rows = recurring([report(run), report(other)])
        assert [(r["category"], r["runs"], r["calls"]) for r in rows] == [("missing", ["calc-x", "calc-y"], 3)], rows
        assert "2 runs (calc-x, calc-y), 3 call(s)" in render_recurring(rows)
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
    text = "\n\n".join(map(render, results))
    if rows := recurring(results):
        text += "\n\n" + render_recurring(rows)
    print(json.dumps(results, indent=1) if "--json" in argv else text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
