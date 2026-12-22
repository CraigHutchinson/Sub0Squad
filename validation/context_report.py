#!/usr/bin/env python3
"""What each role of a run was sent: the baseline every change to how views are built is measured against (docs/sessions/canvas-view-adoption.md, step 0).

  context_report.py RUN_DIR [--json]     RUN_DIR holds `home/state/jobs` (a model call log per job) and `sandbox/nodes` (hosted workers' task files)
  context_report.py selftest

Per role: calls, characters sent (median and largest), the tokens the engine counted, the share of replies cut off at the reply limit, and how many
messages carry a mark that something was cut before sending. Reads files only. Standard library only."""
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
    """One (role, sent characters, tokens in or None, cut off, marked) per model call and per hosted worker prompt."""
    for log in sorted(run.glob("home/state/jobs/*/run-*/model-calls.ndjson")):
        for line in log.read_text(errors="replace").splitlines():
            try:
                call = json.loads(line)
                messages = call["request"]["messages"]
            except (ValueError, KeyError, TypeError):
                continue
            sent = "".join(m.get("content") or "" for m in messages)
            system = messages[0].get("content") or "" if messages else ""
            yield role_of(system), len(sent), call.get("tokensIn"), call.get("finish") == "length", bool(CUT.search(sent))
    for task in sorted(run.glob("sandbox/nodes/*/pass-*/task.json")):
        try:
            prompt = json.loads(task.read_text(errors="replace"))["promptText"]
        except (ValueError, KeyError, TypeError):
            continue
        kind = "hosted tester" if task.parts[-3].startswith("test-") else "hosted developer"
        yield kind, len(prompt), None, False, bool(CUT.search(prompt))


def report(run):
    rows = {}
    for role, size, tokens, cut_off, marked in calls_of(run):
        rows.setdefault(role, []).append((size, tokens, cut_off, marked))
    out = []
    for role, seen in rows.items():
        sizes = [s for s, _, _, _ in seen]
        out.append({"role": role, "calls": len(seen), "median": int(statistics.median(sizes)), "largest": max(sizes), "total": sum(sizes),
                    "tokensIn": sum(t or 0 for _, t, _, _ in seen), "cutOff": sum(c for _, _, c, _ in seen), "marked": sum(m for _, _, _, m in seen)})
    return sorted(out, key=lambda r: -r["total"])


def render(rows):
    total = sum(r["total"] for r in rows) or 1
    lines = ["| role | calls | median chars | largest | all chars | share | tokens counted | replies cut off | sent with a cut |", "|---|---|---|---|---|---|---|---|---|"]
    for r in rows:
        lines.append(f"| {r['role']} | {r['calls']} | {r['median']} | {r['largest']} | {r['total']} | {r['total'] * 100 // total}% | {r['tokensIn'] or '-'} | {r['cutOff']} | {r['marked']} |")
    return "\n".join(lines)


def selftest():
    with tempfile.TemporaryDirectory() as d:
        run = pathlib.Path(d)
        log = run / "home/state/jobs/j-1/run-1"
        log.mkdir(parents=True)
        call = {"request": {"messages": [{"content": "## ROLE\nYou are the PLAN REVIEWER of a squad."}, {"content": "x\n... (cut)"}]}, "tokensIn": 7, "finish": "length"}
        (log / "model-calls.ndjson").write_text(json.dumps(call) + "\nnot json\n")
        node = run / "sandbox/nodes/test-a/pass-1"
        node.mkdir(parents=True)
        (node / "task.json").write_text(json.dumps({"promptText": "abc"}))
        rows = {r["role"]: r for r in report(run)}
        assert set(rows) == {"plan reviewer", "hosted tester"}, rows
        assert rows["plan reviewer"]["cutOff"] == 1 and rows["plan reviewer"]["marked"] == 1 and rows["plan reviewer"]["tokensIn"] == 7
        assert rows["hosted tester"]["total"] == 3 and rows["hosted tester"]["marked"] == 0
        assert "| plan reviewer | 1 |" in render(report(run))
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
    print(json.dumps(rows) if "--json" in argv else render(rows))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
