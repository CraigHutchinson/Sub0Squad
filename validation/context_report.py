#!/usr/bin/env python3
"""What each role of a run was sent: the baseline every change to how views are built is measured against (docs/sessions/canvas-view-adoption.md, step 0).

  context_report.py RUN_DIR [--json]     RUN_DIR holds `home/state/jobs` (a model call log per job) and `sandbox/nodes` (hosted workers' task files)
  context_report.py selftest

Per role: calls, characters sent (median and largest), the tokens the engine counted, the share of replies cut off at the reply limit, and how many
messages carry a mark that something was cut before sending. A second table says, per section of the canvas turns (`compose.ndjson`), how much of it
there was and how much was sent. Reads files only. Standard library only."""
import json
import pathlib
import re
import statistics
import sys
import tempfile

CUT = re.compile(r"\(cut\)|\[cut[:\]]|not shown: the files are over the size shown")


def role_of(system):
    """The role a system prompt names: "## ROLE\\nYou are the PLAN REVIEWER of ..." is `plan reviewer`."""
    found = re.search(r"You are (?:the |a |an )?([A-Za-z][A-Za-z &/-]*?)(?: of\b| on\b| for\b| in\b| who\b|[.,:(\n])", system)
    if found:
        return found.group(1).strip().lower()
    return "settle disagreements" if "You settle" in system[:200] else "other"


def calls_of(run):
    """One (role, sent characters, tokens in or None, cut off, marked, tokens served from cache, prompt milliseconds) per model call and hosted worker prompt."""
    for log in sorted(run.glob("home/state/jobs/*/run-*/model-calls.ndjson")):
        for line in log.read_text(errors="replace").splitlines():
            try:
                call = json.loads(line)
                messages = call["request"]["messages"]
            except (ValueError, KeyError, TypeError):
                continue
            sent = "".join(m.get("content") or "" for m in messages)
            system = messages[0].get("content") or "" if messages else ""
            yield (role_of(system), len(sent), call.get("tokensIn"), call.get("finish") == "length", bool(CUT.search(sent)),
                   call.get("cachedTokens") or 0, call.get("promptMs") or 0)
    for task in sorted(run.glob("sandbox/nodes/*/pass-*/task.json")):
        try:
            prompt = json.loads(task.read_text(errors="replace"))["promptText"]
        except (ValueError, KeyError, TypeError):
            continue
        kind = "hosted tester" if task.parts[-3].startswith("test-") else "hosted developer"
        yield kind, len(prompt), None, False, bool(CUT.search(prompt)), 0, 0


def report(run):
    rows = {}
    for role, *seen_call in calls_of(run):
        rows.setdefault(role, []).append(seen_call)
    out = []
    for role, seen in rows.items():
        sizes = [c[0] for c in seen]
        counted = sum(c[1] or 0 for c in seen)
        out.append({"role": role, "calls": len(seen), "median": int(statistics.median(sizes)), "largest": max(sizes), "total": sum(sizes),
                    "tokensIn": counted, "cutOff": sum(c[2] for c in seen), "marked": sum(c[3] for c in seen),
                    "cachedShare": sum(c[4] for c in seen) * 100 // counted if counted else None, "promptSeconds": round(sum(c[5] for c in seen) / 1000)})
    return sorted(out, key=lambda r: -r["total"])


def sections(run):
    """Per section of the recorded turns (a view per file counts as `view`): turns holding it, characters whole and sent, turns that sent less than whole."""
    rows = {}
    for log in sorted(run.glob("sandbox/nodes/*/pass-*/compose.ndjson")):
        for line in log.read_text(errors="replace").splitlines():
            try:
                parts = json.loads(line)["sections"]
            except (ValueError, KeyError, TypeError):
                continue
            for part in parts:
                name = part["id"].partition(":")[0]
                row = rows.setdefault(name, {"section": name, "seen": 0, "full": 0, "sent": 0, "cut": 0})
                row["seen"] += 1
                row["full"] += part["full"]
                row["sent"] += part["sent"]
                row["cut"] += part["sent"] < part["full"]
    return sorted(rows.values(), key=lambda r: -(r["full"] - r["sent"]))


def render_sections(rows):
    lines = ["| section | turns | chars whole | chars sent | sent less than whole |", "|---|---|---|---|---|"]
    lines += [f"| {r['section']} | {r['seen']} | {r['full']} | {r['sent']} | {r['cut']} |" for r in rows]
    return "\n".join(lines)


def render(rows):
    total = sum(r["total"] for r in rows) or 1
    lines = ["| role | calls | median chars | largest | all chars | share | tokens counted | from cache | prompt s | replies cut off | sent with a cut |", "|---|---|---|---|---|---|---|---|---|---|---|"]
    for r in rows:
        lines.append(f"| {r['role']} | {r['calls']} | {r['median']} | {r['largest']} | {r['total']} | {r['total'] * 100 // total}% | {r['tokensIn'] or '-'} | {'-' if r['cachedShare'] is None else str(r['cachedShare']) + '%'} | {r['promptSeconds'] or '-'} | {r['cutOff']} | {r['marked']} |")
    return "\n".join(lines)


def selftest():
    with tempfile.TemporaryDirectory() as d:
        run = pathlib.Path(d)
        log = run / "home/state/jobs/j-1/run-1"
        log.mkdir(parents=True)
        call = {"request": {"messages": [{"content": "## ROLE\nYou are the PLAN REVIEWER of a squad."}, {"content": "x\n... (cut)"}]}, "tokensIn": 8, "finish": "length", "cachedTokens": 2, "promptMs": 3000}
        (log / "model-calls.ndjson").write_text(json.dumps(call) + "\nnot json\n")
        node = run / "sandbox/nodes/test-a/pass-1"
        node.mkdir(parents=True)
        (node / "task.json").write_text(json.dumps({"promptText": "abc"}))
        rows = {r["role"]: r for r in report(run)}
        assert set(rows) == {"plan reviewer", "hosted tester"}, rows
        assert rows["plan reviewer"]["cutOff"] == 1 and rows["plan reviewer"]["marked"] == 1 and rows["plan reviewer"]["tokensIn"] == 8 and rows["plan reviewer"]["cachedShare"] == 25 and rows["plan reviewer"]["promptSeconds"] == 3
        assert rows["hosted tester"]["total"] == 3 and rows["hosted tester"]["marked"] == 0
        assert "| plan reviewer | 1 |" in render(report(run))
        turn = {"sections": [{"id": "view:a.py", "full": 100, "sent": 40}, {"id": "view:b.py", "full": 10, "sent": 10}, {"id": "card", "full": 5, "sent": 5}]}
        (node / "compose.ndjson").write_text(json.dumps(turn) + "\nnot json\n")
        assert sections(run)[0] == {"section": "view", "seen": 2, "full": 110, "sent": 50, "cut": 1}, sections(run)
        assert "| view | 2 | 110 | 50 | 1 |" in render_sections(sections(run))
    print("context_report selftest: ok")


def main(argv):
    if argv[:1] == ["selftest"]:
        selftest()
        return 0
    if not argv:
        print(__doc__, file=sys.stderr)
        return 2
    rows = report(pathlib.Path(argv[0]))
    if not rows:
        print(f"no model calls under {argv[0]}", file=sys.stderr)
        return 1
    cut = sections(pathlib.Path(argv[0]))
    if "--json" in argv:
        print(json.dumps({"roles": rows, "sections": cut}))
    else:
        print(render(rows) + ("\n\n" + render_sections(cut) if cut else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
