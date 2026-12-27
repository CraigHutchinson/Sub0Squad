#!/usr/bin/env python3
"""What each role of a run was sent: the baseline every change to how views are built is measured against (docs/sessions/canvas-view-adoption.md, step 0).

  context_report.py RUN_DIR [--json]     RUN_DIR holds `home/state/jobs` (a model call log per job) and `sandbox/nodes` (hosted workers' task files)
  context_report.py selftest

Per role: calls, characters sent (median and largest), the tokens the engine counted, the share of replies cut off at the reply limit, and how many
messages carry a mark that something was cut before sending. A second table says, per section of the canvas turns (`compose.ndjson`), how much of it
there was and how much was sent. Then the reads each role asked for and how many asked for lines already in front of it, the gate faults on lines the
author was never shown (blind failures), and the paths two items both had accepted. The first line names both repositories' revisions (of the checkout
the report runs from, and the run's own build where it recorded one). Reads files only. Standard library only."""
import json
import pathlib
import re
import statistics
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import run_record  # noqa: E402

CUT = re.compile(r"\(cut\)|\[cut[:\]]|not shown: the files are over the size shown")


NUMBERED = re.compile(r"^\s*(\d+)\| ")
HEADER = re.compile(r"^=== (?:CANVAS|DRAFT|FILE|VIEW|READ|CONTENT)[: ]+([^\s(=:,]+)")
READ = re.compile(r"^\s*=== READ: (\S+) LINES (\d+)(?:-(\d+))? ===", re.M)
ANY_READ = re.compile(r"^\s*(?:=== READ: |READ B\d+)", re.M)
FAULT = re.compile(r"((?:[\w.+-]+/)*[\w.+-]+\.[A-Za-z]+):(\d+)")


def shown_lines(text):
    """The lines a prompt holds, per file: numbered lines under the latest header that names a file, and the lines of a file pasted whole and unnumbered
    (`=== FILE: path ===` to `=== END FILE ===`) as far as it goes without a cut."""
    seen, path, pasted = {}, None, 0
    for line in text.splitlines():
        if header := HEADER.match(line):
            path, pasted = header.group(1), 1 if line.startswith("=== FILE:") else 0
        elif line.startswith("=== END") or CUT.search(line):
            path, pasted = None, 0
        elif path and (number := NUMBERED.match(line)):
            seen.setdefault(path, set()).add(int(number.group(1)))
            pasted = 0
        elif path and pasted:
            seen.setdefault(path, set()).add(pasted)
            pasted += 1
    return seen


def reads_of(run):
    """Per role: replies that asked to read, line ranges asked for, and ranges whose every line was already numbered in the messages of that call."""
    rows = {}
    for log in sorted(run.glob("home/state/jobs/*/run-*/model-calls.ndjson")):
        for line in log.read_text(errors="replace").splitlines():
            try:
                call = json.loads(line)
                messages = call["request"]["messages"]
                reply = call.get("content") or ""
            except (ValueError, KeyError, TypeError):
                continue
            if not messages or not ANY_READ.search(reply):
                continue
            role = role_of(messages[0].get("content") or "")
            row = rows.setdefault(role, {"role": role, "replies": 0, "ranges": 0, "redundant": 0})
            row["replies"] += 1
            seen = shown_lines("\n".join(text_of(m.get("content")) for m in messages[1:]))
            for path, first, last in READ.findall(reply):
                row["ranges"] += 1
                row["redundant"] += set(range(int(first), int(last or first) + 1)) <= seen.get(path, set())
    return sorted(rows.values(), key=lambda r: r["role"])


def same_file(a, b):
    """A gate names a file by its path or by the tail of it (a workspace prefix, or a bare file name)."""
    return a == b or a.endswith("/" + b) or b.endswith("/" + a)


def blind_failures(run):
    """Gate faults at a `file:line` the pass neither wrote nor was shown, as (node/pass, file, line)."""
    found = []
    for gate in sorted(run.glob("sandbox/nodes/*/pass-*/gate.txt")):
        node = gate.parent
        prompt = node / "prompt.txt"
        if not prompt.is_file():
            continue
        seen = shown_lines(prompt.read_text(errors="replace"))
        for path, number in sorted(set(FAULT.findall(gate.read_text(errors="replace")))):
            shown = set().union(*(lines for name, lines in seen.items() if same_file(name, path)))
            if not (node / "out" / path).is_file() and int(number) not in shown:
                found.append((f"{node.parts[-2]}/{node.name}", path, int(number)))
    return found


def shared_paths(run):
    """Paths more than one item had accepted, with the items: the second acceptance wrote over, or beside, the first."""
    owners = {}
    for node, files in run_record.accepted(run / "sandbox").items():
        for path in files:
            owners.setdefault(path, []).append(node)
    return {path: items for path, items in owners.items() if len(items) > 1}


def revisions(run):
    """Both repositories' revisions: of the checkouts this report runs from, and the build the run recorded, so a measurement names what it measured."""
    here = pathlib.Path(__file__).resolve().parent.parent
    out = []
    common = git(here, "rev-parse", "--path-format=absolute", "--git-common-dir")
    canvas = pathlib.Path(common).parent.parent / "Sub0Canvas" if common else here.parent / "Sub0Canvas"
    for name, repo in (("squad", here), ("canvas", canvas)):
        out.append(f"{name} {git(repo, 'rev-parse', '--short', 'HEAD') or 'unknown'}")
    try:
        out.append("run build " + json.loads((run / "home/state/run-info.json").read_text())["build"])   # the daemon's, in its state directory
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return ", ".join(out)


def git(repo, *args):
    done = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True) if repo.is_dir() else None
    return done.stdout.strip() if done and done.returncode == 0 else ""


def text_of(content):
    """A message's text: a string, or the text parts of a list (a message with images is a list of parts)."""
    if isinstance(content, list):
        return "".join(part.get("text") or "" for part in content if isinstance(part, dict))
    return content or ""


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
            sent = "".join(text_of(m.get("content")) for m in messages)
            system = text_of(messages[0].get("content")) if messages else ""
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


def render_findings(reads, blind, shared):
    lines = ["| role | replies with a read | ranges asked | already shown |", "|---|---|---|---|"]
    lines += [f"| {r['role']} | {r['replies']} | {r['ranges']} | {r['redundant']} |" for r in reads]
    lines += ["", f"Blind failures (gate faults on lines never shown): {len(blind)}"]
    lines += [f"- {where}: {path}:{number}" for where, path, number in blind[:20]]
    lines += ["", f"Paths accepted by two or more items: {len(shared)}"]
    lines += [f"- {path}: {', '.join(items)}" for path, items in sorted(shared.items())[:20]]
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
        seen = {"request": {"messages": [{"content": "You are a developer."}, {"content": "=== CANVAS: a.py (revision 1) ===\n  1| x\n  2| y\n"}]},
                "content": "=== READ: a.py LINES 1-2 ===\n=== READ: a.py LINES 3 ===\n"}
        with (log / "model-calls.ndjson").open("a") as more:
            more.write(json.dumps(seen) + "\n")
        assert reads_of(run) == [{"role": "developer", "replies": 1, "ranges": 2, "redundant": 1}], reads_of(run)
        (node / "prompt.txt").write_text("=== DRAFT: a.py ===\n  1| x\n")
        assert shown_lines("=== FILE: t.py ===\na\nb\n=== END FILE ===\nc\n") == {"t.py": {1, 2}}
        (node / "out").mkdir()
        (node / "out" / "mine.py").write_text("")
        (node / "gate.txt").write_text("a.py:1 fine, a.py:7 never shown, mine.py:9 its own, b.mjs:2 shown under its full path")
        with (node / "prompt.txt").open("a") as more:
            more.write("=== FILE: tests/b.mjs ===\nx\ny\n=== END FILE ===\n")
        assert blind_failures(run) == [("test-a/pass-1", "a.py", 7)], blind_failures(run)
        for item in ("one", "two"):
            (run / "sandbox/nodes" / item).mkdir(parents=True)
            (run / "sandbox/nodes" / item / "accepted.files").write_text("e69de29bb2d1d6434b8b29ae775ad8c2e48c5391\ta.py\n")
        (run / "sandbox/store/.bodies").mkdir(parents=True)
        (run / "sandbox/store/segments").mkdir()
        (run / "sandbox/store/segments/record-gate-test-a.ndjson").write_text("")   # a run with a record; without one it is refused as too old
        (run / "sandbox/store/.bodies/e69de29bb2d1d6434b8b29ae775ad8c2e48c5391").write_text("")
        assert shared_paths(run) == {"a.py": ["one", "two"]}, shared_paths(run)
        assert "Paths accepted by two or more items: 1" in render_findings(reads_of(run), blind_failures(run), shared_paths(run))
    # What the real writer wrote (tests/data/golden-run, from the README's mock run): the build it names, each accepted path one owner's, no blind faults.
    golden = pathlib.Path(__file__).resolve().parent.parent / "tests/data/golden-run"
    build = json.loads((golden / "home/state/run-info.json").read_text())["build"]
    assert revisions(golden).startswith("squad ") and revisions(golden).endswith("run build " + build), revisions(golden)
    accepted = list(golden.glob("sandbox/nodes/*/accepted.files"))
    assert accepted and shared_paths(golden) == {} and blind_failures(golden) == [], (shared_paths(golden), blind_failures(golden))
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
    run = pathlib.Path(argv[0])
    cut, reads, blind, shared = sections(run), reads_of(run), blind_failures(run), shared_paths(run)
    if "--json" in argv:
        print(json.dumps({"revisions": revisions(run), "roles": rows, "sections": cut, "reads": reads,
                          "blind": [list(b) for b in blind], "shared": shared}))
    else:
        print(revisions(run) + "\n\n" + render(rows) + ("\n\n" + render_sections(cut) if cut else "") + "\n\n" + render_findings(reads, blind, shared))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
