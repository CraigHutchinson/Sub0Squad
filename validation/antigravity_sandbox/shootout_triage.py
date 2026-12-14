"""Rank what goes wrong inside worker sessions, to choose the next thing to fix.

Reads the private Qwen journals (arguments and results of every call) and the results store (calls and failures per
worker on every host). Prints classes and counts with one example each; it sends nothing.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sqlite3

import shootout_store as store

JOURNALS = Path.home()/".local/state/sub0squad/matrix-state"
LONG = 8  # tool calls by one worker


def kind(text):
    """The first line of a refusal with names and numbers removed, so the same fault counts once."""
    line = (text.strip().splitlines() or ["(empty)"])[0]
    return re.sub(r"'[^']*'|\[[^\]]*\]|\S+\.(?:py|js|md)\b|\d+", "_", line)[:100]


def journal(path):
    """Faults and call counts of one arm, from the newest record of each call."""
    faults, per_worker, seen, examples = Counter(), Counter(), Counter(), {}
    db = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
    try:
        rows = db.execute("select id,payload,result from events order by rowid").fetchall()
    finally:
        db.close()
    for name, payload, result in rows:
        if "/tool-" not in name or result is None:
            continue
        worker, function, reply = name.split("/")[0], json.loads(payload)["function"], json.loads(result)
        tool, arguments = function["name"], function["arguments"]
        per_worker[worker] += 1
        seen[worker, tool, arguments] += 1
        found = []
        if not reply["ok"]:
            found.append((tool, "refused: " + kind(reply["text"])))
        elif reply["text"].startswith("(no matches") or not reply["text"].strip() and not reply["done"]:
            found.append((tool, "found nothing"))
        if seen[worker, tool, arguments] > 1:
            found.append((tool, "repeated an identical call"))
        for fault in found:
            faults[fault] += 1
            examples.setdefault(fault, arguments.replace("\n", " ")[:160])
    return faults, per_worker, examples


def latest_journals(root, only=None):
    """One journal per cell and arm: a resumed run contains the earlier one, so only the longest counts."""
    best = {}
    for path in root.glob("v*/*/*/*/events.sqlite3"):
        run, cell, arm = path.parts[-4:-1]
        if run.startswith("rehearsal") or only and run != only:
            continue
        size = path.stat().st_size
        if size > best.get((cell, arm), (0,))[0]:
            best[cell, arm] = (size, path)
    return {key: path for key, (_, path) in sorted(best.items())}


def hosts(rows, version):
    """Calls, failures and passes per worker for each model and role: the headline Canvas arms and their own Controls."""
    canvas = [r for r in rows if r["role"] == "canvas" and r["canvas_version"] == version and r["validity"] == "valid"
              and r["profile_class"] in store.HEADLINE_CLASSES]
    controls = {r["control_ref"] for r in canvas}
    groups = {}
    for r in canvas + [r for r in rows if r["id"] in controls]:
        if r["workers"]:
            groups.setdefault((r["model"], r["role"]), []).append(r)
    for key, arms in sorted(groups.items()):
        workers = sum(r["workers"] for r in arms)
        yield (*key, len(arms), sum(r["tool_calls"] or 0 for r in arms)/workers,
               sum(r["tool_failures"] or 0 for r in arms)/workers, sum(bool(r["tests_passed"]) for r in arms))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", help="only this run directory, such as recheck-40 or a series name")
    parser.add_argument("--journals", type=Path, default=JOURNALS)
    parser.add_argument("--version", default="0.6.4")
    args = parser.parse_args()

    faults, examples, long = Counter(), {}, []
    paths = latest_journals(args.journals, args.run)
    for (cell, arm), path in paths.items():
        found, per_worker, first = journal(path)
        faults.update({(arm, *k): n for k, n in found.items()})
        for k, v in first.items():
            examples.setdefault((arm, *k), f"{cell}: {v}")
        long += [(n, cell, arm, w) for w, n in per_worker.items() if n >= LONG]
    print(f"## Faults in {len(paths)} journalled arms (most frequent first)")
    for key, n in faults.most_common(15):
        print(f"{n:4}  {key[0]:8} {key[1]:20} {key[2]}\n        e.g. {examples[key]}")
    print(f"\n## Sessions of {LONG} or more calls")
    for n, cell, arm, worker in sorted(long, reverse=True)[:10]:
        print(f"{n:4}  {cell} {arm} {worker}")
    print(f"\n## Headline arms of {args.version}: model, role, arms, calls/worker, failures/worker, passed")
    for model, role, n, calls, fails, passed in hosts(store.load(), args.version):
        print(f"      {model:20} {role:8} {n:4} {calls:6.1f} {fails:6.2f} {passed:4}")


if __name__ == "__main__":
    main()
