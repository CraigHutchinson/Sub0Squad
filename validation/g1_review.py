#!/usr/bin/env python3
"""Repeatable, isolated review of one G1 phase (docs/sessions/generalised-delivery-assurance.md, G1).

A phase is reviewed on its own: `packet PHASE` builds a self-contained review packet (goal, acceptance criteria, the diff
of the phase's files since its base commit, the mechanical checks' results, and the reviewer's instructions) under
out/g1-review/PHASE/run-N/. A reviewer (a fresh agent or a person) reads only that packet and the repository, runs the
listed commands, and writes findings to findings.txt in the same run directory, one per line:

    FINDING | blocking|major|minor | path:line | what is wrong | evidence or command

`status` lists every phase and its latest run; `check PHASE` re-runs only the mechanical checks; `verdict PHASE`
reads the latest findings and exits 1 while any blocking or major finding is open. Nothing here edits the repository.

Usage: python3 -I validation/g1_review.py list | check PHASE | packet PHASE [--base REF] | verdict PHASE [--run N] | status
"""
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "out" / "g1-review"
DEFS = ROOT / "validation" / "g1_phases.json"


def run(cmd, timeout=900):
    p = subprocess.run(cmd, shell=True, cwd=ROOT, capture_output=True, text=True, timeout=timeout)
    return p.returncode, (p.stdout + p.stderr)


def phases():
    return json.loads(DEFS.read_text())["phases"]


def phase(name):
    for p in phases():
        if p["id"] == name:
            return p
    sys.exit(f"unknown phase {name!r}; try: list")


def mechanical(p):
    results = []
    for chk in p["checks"]:
        kind = chk["kind"]
        if kind == "command":
            rc, out = run(chk["run"], chk.get("timeout", 900))
            ok = (rc == 0) == chk.get("expectPass", True)
            results.append({"id": chk["id"], "what": chk["what"], "ok": ok, "detail": out[-1500:]})
        elif kind == "grep":
            path = ROOT / chk["file"]
            text = path.read_text() if path.exists() else ""
            n = len(re.findall(chk["pattern"], text))
            lo, hi = chk.get("min", 0 if "max" in chk else 1), chk.get("max", 10**9)
            results.append({"id": chk["id"], "what": chk["what"], "ok": lo <= n <= hi, "detail": f"{n} match(es) of /{chk['pattern']}/ in {chk['file']} (want {lo}..{hi})"})
        elif kind == "exists":
            ok = (ROOT / chk["file"]).exists()
            results.append({"id": chk["id"], "what": chk["what"], "ok": ok, "detail": chk["file"]})
    return results


def next_run(name):
    d = OUT / name
    d.mkdir(parents=True, exist_ok=True)
    n = 1 + max([int(x.name.split("-")[1]) for x in d.glob("run-*")] or [0])
    r = d / f"run-{n}"
    r.mkdir()
    return r, n


REVIEWER = """## Your role
You are an independent reviewer of ONE phase. You have not seen the implementer's reasoning and must not trust it.
Work from this packet and the repository only. Do not edit anything under src/, include/, tests/, docs/ or validation/.
1. Read the goal and acceptance criteria. For each criterion decide: met, partly met, not met, with evidence you produced
   yourself (run the listed commands, read the code at the cited lines, try an input the tests do not).
2. Hunt for what the implementer's tests cannot see: a state or input the table or tests omit, a path that bypasses the new
   code, a message other code or docs still depend on, an old mechanism left running beside the new one (standing rule: no
   legacy), behaviour that only holds for the one project the change was motivated by (the change must be general).
3. Write findings to `findings.txt` in this run directory, one per line, exactly:
   FINDING | blocking|major|minor | path:line | what is wrong | evidence or command
   Write `NO FINDINGS | <what you checked>` if there are none. Blocking means a criterion is not met or the change can lose
   work or mislead; major means a real gap with a workaround; minor is polish. Do not soften findings.
4. End with one paragraph: which criteria are met and what you could not verify.
"""


def packet(p, base):
    run_dir, n = next_run(p["id"])
    base = base or p.get("base") or "HEAD"
    mech = mechanical(p)
    files = " ".join(p["files"])
    _, stat = run(f"git diff --stat {base} -- {files}")
    _, diff = run(f"git diff {base} -- {files}")
    md = [f"# G1 review packet: {p['id']} — {p['title']}  (run {n})", "", f"Base: `{base}`. Files: {', '.join(p['files'])}", "",
          "## Goal", p["goal"], "", "## Acceptance criteria"]
    md += [f"{i + 1}. {c}" for i, c in enumerate(p["criteria"])]
    md += ["", "## Mechanical checks (run by the packet builder; rerun them yourself)"]
    for m in mech:
        md.append(f"- [{'PASS' if m['ok'] else 'FAIL'}] {m['id']}: {m['what']}")
    md += ["", "Commands a reviewer should run:"] + [f"- `{c}`" for c in p.get("reviewerCommands", [])]
    md += ["", "## Diff summary", "```", stat.strip(), "```", "", "## Diff", "```diff", diff[:120000], "```", "", REVIEWER]
    (run_dir / "packet.md").write_text("\n".join(md))
    (run_dir / "mechanical.json").write_text(json.dumps(mech, indent=1))
    print(f"packet: {run_dir / 'packet.md'}  ({sum(1 for m in mech if m['ok'])}/{len(mech)} mechanical checks pass)")
    print(f"write findings to: {run_dir / 'findings.txt'}")
    return 0


def findings_of(name, run_no=None):
    d = OUT / name
    runs = sorted(d.glob("run-*"), key=lambda x: int(x.name.split("-")[1])) if d.exists() else []
    if run_no:
        runs = [r for r in runs if r.name == f"run-{run_no}"]
    if not runs:
        return None, []
    r = runs[-1]
    f = r / "findings.txt"
    rows = []
    if f.exists():
        for line in f.read_text().splitlines():
            if line.startswith("FINDING"):
                parts = [x.strip() for x in line.split("|")]
                rows.append({"severity": parts[1] if len(parts) > 1 else "?", "where": parts[2] if len(parts) > 2 else "", "text": parts[3] if len(parts) > 3 else ""})
    return r, rows if f.exists() else None


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    cmd = argv[0]
    if cmd == "list":
        for p in phases():
            print(f"{p['id']:6} {p['title']}")
        return 0
    if cmd == "status":
        for p in phases():
            r, rows = findings_of(p["id"])
            if r is None:
                print(f"{p['id']:6} no review run yet")
            elif rows is None:
                print(f"{p['id']:6} {r.name}: packet built, findings not written")
            else:
                open_ = [x for x in rows if x["severity"] in ("blocking", "major")]
                print(f"{p['id']:6} {r.name}: {len(rows)} finding(s), {len(open_)} blocking/major")
        return 0
    if len(argv) < 2:
        sys.exit("usage: g1_review.py check|packet|verdict PHASE")
    p = phase(argv[1])
    if cmd == "check":
        res = mechanical(p)
        for m in res:
            print(f"[{'PASS' if m['ok'] else 'FAIL'}] {m['id']}: {m['what']}")
            if not m["ok"]:
                print("    " + m["detail"].replace("\n", "\n    "))
        return 0 if all(m["ok"] for m in res) else 1
    if cmd == "packet":
        base = argv[argv.index("--base") + 1] if "--base" in argv else None
        return packet(p, base)
    if cmd == "verdict":
        run_no = argv[argv.index("--run") + 1] if "--run" in argv else None
        r, rows = findings_of(p["id"], run_no)
        if r is None or rows is None:
            print("no findings written yet"); return 2
        open_ = [x for x in rows if x["severity"] in ("blocking", "major")]
        for x in rows:
            print(f"{x['severity']:8} {x['where']}  {x['text']}")
        print(f"{r.name}: {len(open_)} blocking/major open")
        return 1 if open_ else 0
    sys.exit(f"unknown command {cmd}")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
