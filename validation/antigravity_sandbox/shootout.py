#!/usr/bin/env python3
"""Codified Failure => Pass regression runner and token-efficient shootout scorer.

Usage:
  python3 validation/antigravity_sandbox/shootout.py replay
  python3 validation/antigravity_sandbox/shootout.py ingest --round R1 --arm Canvas-A-R1 [--verdict V] [--update-catalogue] W1=path ...
  python3 validation/antigravity_sandbox/shootout.py report
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
CATALOGUE_PATH = HERE / "failure_catalogue.json"
REPO_ROOT = HERE.parents[1]


def _load_catalogue() -> dict[str, Any]:
    return json.loads(CATALOGUE_PATH.read_text(encoding="utf-8"))


def _save_catalogue(data: dict[str, Any]) -> None:
    CATALOGUE_PATH.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def _find_mcp_server() -> Path:
    import multi_agent_harness

    mcp_py = multi_agent_harness.find_sub0canvas_mcp()
    if mcp_py is None:
        raise SystemExit(
            "error: sub0canvas_mcp.py not found (set SUB0CANVAS_MCP or check ../Sub0Canvas)"
        )
    return mcp_py


def replay(case_filter: str | None = None) -> int:
    """Execute codified Failure => Pass regression vectors against sub0canvas_mcp.py."""
    mcp_py = _find_mcp_server()
    def _want(tag: str) -> bool:
        return not case_filter or case_filter.lower() in tag.lower()
    clean_env = {k: v for k, v in os.environ.items() if k not in ("SUB0CANVAS_WORKSPACE", "SUB0CANVAS_MCP_COMPACT_RESPONSES")}
    proc = subprocess.Popen(
        [sys.executable, str(mcp_py)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=clean_env,
    )
    assert proc.stdin and proc.stdout
    req_id = 0

    def rpc(method: str, params: dict[str, Any]) -> dict[str, Any]:
        nonlocal req_id
        req_id += 1
        msg = {"jsonrpc": "2.0", "id": req_id, "method": method, "params": params}
        proc.stdin.write((json.dumps(msg) + "\n").encode("utf-8"))
        proc.stdin.flush()
        line = proc.stdout.readline()
        assert line, f"EOF from MCP server; stderr={proc.stderr.read().decode()}"
        return json.loads(line.decode("utf-8"))["result"]

    def call_tool(name: str, arguments: dict[str, Any]) -> dict[str, Any]:
        return rpc("tools/call", {"name": name, "arguments": arguments})

    passed_checks = 0
    out_sb = REPO_ROOT / "out" / "runs" / f"s0q-replay-{os.getpid()}"
    try:
        init = rpc("initialize", {"protocolVersion": "2024-11-05"})
        # F09: initialize surfaces concise instructions
        if _want("F09-instructions"):
            assert "workspaceRoot" in init.get("instructions", ""), init
            passed_checks += 1

        with tempfile.TemporaryDirectory(prefix="s0q-replay-") as tmp:
            root = Path(tmp)
            spec = root / "spec.md"
            code = root / "pipeline.py"
            spec.write_text("# Spec\n\n## compute_stats\nGroup by category.\n", encoding="utf-8")
            code.write_text(
                "def compute_stats(rows):\n    return {}\n\n"
                "def render_report(stats):\n    return ''\n",
                encoding="utf-8",
            )

            # F01: file#target shorthand passes, and omitted file without # returns actionable JSON hint
            if _want("F01-shorthand"):
                r_short = call_tool("canvas_zoom", {"workspaceRoot": str(root), "target": "spec.md#compute_stats"})
                assert not r_short.get("isError"), r_short
                assert r_short["structuredContent"]["targetMatched"]
                r_hint = call_tool("canvas_zoom", {"workspaceRoot": str(root), "target": "compute_stats"})
                assert r_hint.get("isError") and "Example:" in r_hint["content"][0]["text"], r_hint
                passed_checks += 1

            # F02: abs path inside workspaceRoot succeeds; outside path / traversal still blocked
            if _want("F02-abs-path"):
                r_abs = call_tool("canvas_zoom", {"workspaceRoot": str(root), "file": str(spec), "target": "compute_stats"})
                assert not r_abs.get("isError"), r_abs
                r_edit_abs = call_tool(
                    "canvas_edit_section",
                    {
                        "workspaceRoot": str(root),
                        "file": str(code),
                        "target": "compute_stats",
                        "actor": "replay-w1",
                        "content": "def compute_stats(rows):\n    return {'ok': len(rows)}\n",
                    },
                )
                assert not r_edit_abs.get("isError"), r_edit_abs
                for bad in ({"workspaceRoot": str(root), "file": "/etc/passwd", "target": "x"}, {"workspaceRoot": str(root), "file": "../README.md", "target": "x"}):
                    r_bad = call_tool("canvas_zoom", bad)
                    assert r_bad.get("isError"), f"expected rejection for {bad}"
                passed_checks += 1

            # F03: missing file reports resolved workspaceRoot & directory entries
            if _want("F03-missing-file"):
                r_miss = call_tool("canvas_zoom", {"workspaceRoot": str(root), "file": "missing.py", "target": "compute_stats"})
                assert r_miss.get("isError") and str(root) in r_miss["content"][0]["text"] and "spec.md" in r_miss["content"][0]["text"], r_miss
                passed_checks += 1

            # F04: filename mistakenly placed in target gives file hint
            if _want("F04-file-in-target"):
                r_fit = call_tool("canvas_zoom", {"workspaceRoot": str(root), "target": "spec.md"})
                assert r_fit.get("isError") and "is a file" in r_fit["content"][0]["text"], r_fit
                passed_checks += 1

            # F05: reveal as 2-int list passes
            if _want("F05-reveal-list"):
                r_rev = call_tool("canvas_zoom", {"workspaceRoot": str(root), "file": "pipeline.py", "reveal": [1, 4]})
                assert not r_rev.get("isError"), r_rev
                passed_checks += 1

            # F06: level="full" rejected with guidance
            if _want("F06-level-full"):
                r_full = call_tool("canvas_zoom", {"workspaceRoot": str(root), "file": "pipeline.py", "target": "render_report", "level": "full"})
                assert r_full.get("isError") and "canvas_fold" in r_full["content"][0]["text"], r_full
                passed_checks += 1

            # F07: dir="." inside gitignored REPO_ROOT/out/runs/ succeeds
            if _want("F07-dir-dot"):
                out_sb.mkdir(parents=True, exist_ok=True)
                (out_sb / "sample.py").write_text("def f():\n    return 1\n", encoding="utf-8")
                r_dir = call_tool("canvas_fold", {"workspaceRoot": str(out_sb), "dir": ".", "level": "context"})
                assert not r_dir.get("isError") and "sample.py" in r_dir["structuredContent"]["rendered"], r_dir
                passed_checks += 1

            # F08: batched canvas_fold(files + open + actor) expands both and claims section
            if _want("F08-batch-fold"):
                r_batch = call_tool(
                    "canvas_fold",
                    {
                        "workspaceRoot": str(root),
                        "files": ["spec.md", "pipeline.py"],
                        "open": ["spec.md#compute_stats", "pipeline.py#render_report"],
                        "level": "context",
                        "actor": "replay-w2",
                    },
                )
                assert not r_batch.get("isError"), r_batch
                assert "Group by category." in r_batch["structuredContent"]["rendered"]
                assert "pipeline.py#render_report (replay-w2)" in r_batch["content"][0]["text"]
                passed_checks += 1

            # F11: AST syntax guard rejects malformed Python content AND lines[] array succeeds cleanly
            if _want("F11-ast-lines"):
                r_syn = call_tool(
                    "canvas_edit_section",
                    {
                        "workspaceRoot": str(root),
                        "file": "pipeline.py",
                        "target": "render_report",
                        "actor": "replay-w2",
                        "content": "def render_report(stats):\n    return '\n'.join([])\n",
                    },
                )
                assert r_syn.get("isError") and "SyntaxError in replacement" in r_syn["content"][0]["text"], r_syn
                assert "return ''" in code.read_text(encoding="utf-8")
                r_lines = call_tool(
                    "canvas_edit_section",
                    {
                        "workspaceRoot": str(root),
                        "file": "pipeline.py",
                        "target": "render_report",
                        "actor": "replay-w2",
                        "lines": ["def render_report(stats):", "    return 'EMPTY' if not stats else 'OK'"],
                    },
                )
                assert not r_lines.get("isError") and "EMPTY" in code.read_text(encoding="utf-8"), r_lines
                passed_checks += 1

            # F12: truly unknown fold keys fail fast while harmless TitleCase/path/nested aliases normalize (0.5.3)
            if _want("F12-alias-unwrap"):
                r_f12 = call_tool("canvas_fold", {"workspaceRoot": str(root), "BogusKey": ["spec.md"]})
                assert r_f12.get("isError") and "unexpected parameter" in r_f12["content"][0]["text"], r_f12
                r_alias = call_tool("canvas_fold", {"Arguments": {"WorkspaceRoot": str(root), "Files": ["spec.md"]}})
                assert not r_alias.get("isError") and "compute_stats" in r_alias["structuredContent"]["rendered"], r_alias
                passed_checks += 1

            # F13: Class.method dedented replacement + unqualified unambiguous method lookup (0.5.3)
            if _want("F13-class-method"):
                cls_py = root / "engine.py"
                cls_py.write_text(
                    "class Engine:\n"
                    "    def helper(self):\n"
                    "        return 10\n\n"
                    "    def calc(self, x):\n"
                    "        return x\n",
                    encoding="utf-8",
                )
                r_cls = call_tool(
                    "canvas_edit_section",
                    {
                        "workspaceRoot": str(root),
                        "path": "engine.py",
                        "target": "Engine.calc",
                        "actor": "replay-w4",
                        "content": "def calc(self, x):\n    return x + self.helper()\n",
                    },
                )
                assert not r_cls.get("isError"), r_cls
                r_unq = call_tool(
                    "canvas_edit_section",
                    {
                        "workspaceRoot": str(root),
                        "file": "engine.py",
                        "target": "calc",
                        "actor": "replay-w4",
                        "lines": ["def calc(self, x):", "    return x * self.helper()"],
                    },
                )
                assert not r_unq.get("isError"), r_unq
                ns: dict[str, Any] = {}
                exec(cls_py.read_text(encoding="utf-8"), ns)
                assert ns["Engine"]().calc(3) == 30
                passed_checks += 1

            # F14: canvas_batch multi-op (grep + fold + edit + append + read_near) & returnFold=false (0.6.0)
            if _want("F14-canvas-batch-multi-op"):
                b_py = root / "batch_mod.py"
                b_py.write_text(
                    "def step_one(x):\n    return x\n\n"
                    "def step_two(x):\n    return x\n",
                    encoding="utf-8",
                )
                r_b = call_tool(
                    "canvas_batch",
                    {
                        "workspaceRoot": str(root),
                        "actor": "replay-m1",
                        "ops": [
                            {"op": "grep", "pattern": "return x", "files": ["batch_mod.py"]},
                            {"op": "edit", "file": "batch_mod.py", "target": "step_one", "lines": ["def step_one(x):", "    return x + 2"]},
                            {"op": "append", "file": "batch_mod.py", "position": "back", "content": "\ndef step_three(x):\n    return x * 3\n"},
                            {"op": "read_near", "file": "batch_mod.py", "beforeLines": 2, "afterLines": 2},
                        ],
                    },
                )
                assert not r_b.get("isError"), r_b
                assert "batch_mod.py#step_one:" in r_b["content"][0]["text"]
                assert "anchor=last_put" in r_b["content"][0]["text"]
                r_compact = call_tool(
                    "canvas_edit_section",
                    {
                        "workspaceRoot": str(root),
                        "actor": "replay-m1",
                        "returnFold": False,
                        "edits": [{"file": "batch_mod.py", "target": "step_two", "lines": ["def step_two(x):", "    return x + 5"]}],
                    },
                )
                assert not r_compact.get("isError"), r_compact
                assert r_compact["structuredContent"]["rendered"] == ""
                ns_b: dict[str, Any] = {}
                exec(b_py.read_text(encoding="utf-8"), ns_b)
                assert (ns_b["step_one"](4), ns_b["step_two"](4), ns_b["step_three"](4)) == (6, 9, 12)
                passed_checks += 1

            # F15: atomic rollback on failed 2nd write in canvas_batch keeps 1st file untouched (0.6.0)
            if _want("F15-batch-rollback-and-grep"):
                guard_md = root / "guard.md"
                guard_py = root / "guard.py"
                guard_md.write_text("# Guard\n\n## s1\nOriginal text.\n", encoding="utf-8")
                guard_py.write_text("def ok():\n    return 1\n", encoding="utf-8")
                r_rb = call_tool(
                    "canvas_batch",
                    {
                        "workspaceRoot": str(root),
                        "actor": "replay-m2",
                        "ops": [
                            {"op": "edit", "file": "guard.md", "target": "s1", "content": "## s1\nShould rollback.\n"},
                            {"op": "edit", "file": "guard.py", "target": "ok", "content": "def ok(:\n    return 2\n"},
                        ],
                    },
                )
                assert r_rb.get("isError") and "SyntaxError" in r_rb["content"][0]["text"], r_rb
                assert "Original text." in guard_md.read_text(encoding="utf-8")
                assert "return 1" in guard_py.read_text(encoding="utf-8")
                passed_checks += 1

            # F16: canvas_batch(script=...) AST sandbox + security blocking + F11 quote recovery (0.6.1)
            if _want("F16-canvas-script-ast-sandbox"):
                sc_py = root / "sc_mod.py"
                sc_py.write_text("def a(v):\n    return v\n\ndef b(v):\n    return v\n", encoding="utf-8")
                r_sc = call_tool(
                    "canvas_batch",
                    {
                        "workspaceRoot": str(root),
                        "actor": "replay-m5",
                        "script": (
                            "for idx, h in enumerate(grep('return v', files=['sc_mod.py']), 1):\n"
                            "    sym = h['symbol']\n"
                            "    edit('sc_mod.py', sym, content=f'def {sym}(v):\\n    \\\"\\\"\\\"Doc {idx}.\\\"\\\"\\\"\\n    return v + {idx}\\n')"
                        ),
                    },
                )
                assert not r_sc.get("isError"), r_sc
                r_bad_sc = call_tool(
                    "canvas_batch",
                    {"workspaceRoot": str(root), "script": "import os\nos.system('id')"},
                )
                assert r_bad_sc.get("isError"), r_bad_sc
                ns_s: dict[str, Any] = {}
                exec(sc_py.read_text(encoding="utf-8"), ns_s)
                assert (ns_s["a"](10), ns_s["b"](10)) == (11, 12)
                passed_checks += 1

            # F17: isolated=true single-file virtual parity & compact edit_section default (0.6.2)
            if _want("F17-single-file-view-parity"):
                alone = root / "alone.py"
                bundle = root / "bundle.py"
                alone.write_text("class Box:\n    def val(self, x):\n        return x\n", encoding="utf-8")
                bundle.write_text(
                    "\n".join(f"def h{i}(v):\n    return v + {i}\n" for i in range(12))
                    + "\nclass Box:\n    def other(self):\n        return 0\n\n    def val(self, x):\n        return x\n",
                    encoding="utf-8",
                )
                r_iso_a = call_tool(
                    "canvas_fold",
                    {"workspaceRoot": str(root), "files": ["alone.py"], "open": ["alone.py#Box.val"], "isolated": True, "actor": "iso-a"},
                )
                r_iso_b = call_tool(
                    "canvas_fold",
                    {"workspaceRoot": str(root), "files": ["bundle.py"], "open": ["bundle.py#Box.val"], "isolated": True, "actor": "iso-b"},
                )
                assert not r_iso_a.get("isError") and not r_iso_b.get("isError"), (r_iso_a, r_iso_b)
                assert abs(r_iso_b["structuredContent"]["bytes"] - r_iso_a["structuredContent"]["bytes"]) < 120
                assert "h0" not in r_iso_b["structuredContent"]["rendered"]
                r_ed_cmp = call_tool(
                    "canvas_edit_section",
                    {"workspaceRoot": str(root), "file": "bundle.py", "target": "Box.val", "actor": "iso-b", "lines": ["def val(self, x):", "    return x * 7"]},
                )
                assert not r_ed_cmp.get("isError") and r_ed_cmp["structuredContent"]["rendered"] == "", r_ed_cmp
                passed_checks += 1

            # F18: defaulted-CWD abs-path recovery hint + wildcard '*#TARGET' cross-file open + doc claim filter
            if _want("F18-defaulted-root-abs-path"):
                r_f18 = call_tool(
                    "canvas_edit_section",
                    {
                        "file": str(code),
                        "target": "render_report",
                        "actor": "f18-w1",
                        "content": "def render_report(stats):\n    return 'ok'\n",
                    },
                )
                f18_txt = r_f18["content"][0]["text"]
                assert r_f18.get("isError") and f'workspaceRoot="{root.resolve()}"' in f18_txt and "SUB0CANVAS_WORKSPACE" in f18_txt, r_f18
                r_wild = call_tool(
                    "canvas_fold",
                    {
                        "workspaceRoot": str(root),
                        "files": ["spec.md", "pipeline.py"],
                        "open": ["*#compute_stats"],
                        "isolated": True,
                        "actor": "wild-f18",
                    },
                )
                assert not r_wild.get("isError"), r_wild
                wild_txt = r_wild["content"][0]["text"]
                assert "Group by category." in wild_txt and "def compute_stats(rows):" in wild_txt, wild_txt
                assert "pipeline.py#compute_stats (wild-f18)" in wild_txt and "spec.md#compute_stats" not in wild_txt, wild_txt
                passed_checks += 1
        assert passed_checks > 0, f"no replay cases matched --filter {case_filter!r}"
    finally:
        shutil.rmtree(out_sb, ignore_errors=True)
        if proc.stdin:
            proc.stdin.close()
        proc.wait(timeout=5)
        if proc.stdout:
            proc.stdout.close()
        if proc.stderr:
            proc.stderr.close()

    print(f"REPLAY OK: {passed_checks}/{passed_checks} failure=>pass + guidance cases verified.")
    return 0


def classify_error(err: str, entries: list[dict[str, Any]]) -> str:
    for e in entries:
        pat = e.get("errorRegex") or ""
        if pat and re.search(pat, err):
            return str(e["id"])
    return "NEW-THEME"


def _measure_transcript(path: Path, entries: list[dict[str, Any]]) -> dict[str, Any]:
    turns = 0
    turn1_ctx: int | None = None
    peak_ctx = 0
    prompt_tok = 0
    cache_tok = 0
    uncached_tok = 0
    out_tok = 0
    model: str | None = None
    calls: list[str] = []
    fail_details: list[dict[str, str]] = []
    pending_tool: str | None = None

    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        raw = raw.strip()
        if not raw:
            continue
        try:
            rec = json.loads(raw)
        except json.JSONDecodeError:
            continue
        rt = rec.get("type")
        if rt == "PLANNER_RESPONSE":
            turns += 1
            if not model and rec.get("model"):
                model = str(rec["model"])
            inp = int(rec.get("input_tokens") or 0)
            cache = int(rec.get("cache_read_tokens") or 0)
            out = int(rec.get("output_tokens") or 0)
            ctx = inp + cache
            if turn1_ctx is None:
                turn1_ctx = ctx
            if ctx > peak_ctx:
                peak_ctx = ctx
            prompt_tok += ctx
            cache_tok += cache
            uncached_tok += inp
            out_tok += out
            for tc in rec.get("tool_calls") or []:
                if not isinstance(tc, dict):
                    continue
                tname = str(tc.get("name") or "")
                if tname == "call_mcp_tool":
                    args = tc.get("args") or {}
                    raw_tn = args.get("ToolName", "")
                    try:
                        raw_tn = json.loads(raw_tn)
                    except Exception:
                        pass
                    tname = str(raw_tn)
                calls.append(tname)
                pending_tool = tname
        elif pending_tool is not None and (rt == "TOOL_RESPONSE" or rec.get("status") in ("DONE", "ERROR", "INVALID")):
            if rec.get("status") in ("ERROR", "INVALID") or rec.get("error"):
                err = str(rec.get("error") or rec.get("content") or "")[:200]
                fail_details.append({"tool": pending_tool, "id": classify_error(err, entries), "error": err})
            pending_tool = None

    t1 = turn1_ctx or 0
    return {
        "turns": turns,
        "calls": len(calls),
        "fails": len(fail_details),
        "turn1Ctx": t1,
        "peakCtx": peak_ctx,
        "growth": peak_ctx - t1,
        "promptTok": prompt_tok,
        "cacheRead": cache_tok,
        "uncachedIn": uncached_tok,
        "outTok": out_tok,
        "model": model or "unknown",
        "tools": calls,
        "failDetails": fail_details,
    }


def ingest(args: argparse.Namespace) -> int:
    """Measure Antigravity worker transcripts; with --record, append the arm to the results store."""
    cat = _load_catalogue()
    entries = cat.get("entries", [])
    verdict_ok: bool | None = None
    if args.verdict:
        v, _ = json.JSONDecoder().raw_decode(Path(args.verdict).read_text(encoding="utf-8").lstrip())
        verdict_ok = bool(v.get("passed"))

    workers: list[tuple[str, str, dict[str, Any]]] = []
    for item in args.workers:
        if "=" not in item:
            raise SystemExit(f"error: expected LABEL=TRANSCRIPT_PATH, got {item!r}")
        label, p_str = item.split("=", 1)
        p = Path(p_str).expanduser().resolve()
        if not p.is_file():
            raise SystemExit(f"error: transcript not found: {p}")
        workers.append((label, str(p), _measure_transcript(p, entries)))

    total = lambda key: sum(m[key] for _, _, m in workers)
    detected = sorted({m.get("model") for _, _, m in workers if m.get("model") and m.get("model") != "unknown"})
    model = args.model or (", ".join(detected) if detected else "unknown")
    print(f"### {args.id}" + (f" (oracle={'PASS' if verdict_ok else 'FAIL'})" if verdict_ok is not None else ""))
    print("| Worker | Turns | Calls / Fails | Turn1 Ctx | Peak Ctx | Growth | Prompt Tok | Cache Read | Uncached | Out Tok |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for label, _, m in workers:
        print(f"| {label} | {m['turns']} | {m['calls']} / {m['fails']} | {m['turn1Ctx']:,} | {m['peakCtx']:,} | +{m['growth']:,} | "
              f"{m['promptTok']:,} | {m['cacheRead']:,} | {m['uncachedIn']:,} | {m['outTok']:,} |")
    all_fails = [(label, fd) for label, _, m in workers for fd in m["failDetails"]]
    for label, fd in all_fails:
        print(f"  - {label} [{fd['id']}] {fd['tool']}: {fd['error']}")

    new_themes = [fd for _, fd in all_fails if fd["id"] == "NEW-THEME"]
    if args.record:
        import shootout_store
        rows = shootout_store.load()
        row = {c: None for c in shootout_store.COLUMNS}
        row.update(
            id=args.id, date=dt.date.today().isoformat(), role=args.role, control_ref=args.control_ref, paired=False, scenario=args.scenario, layout=args.layout,
            fixture_sha256=args.fixture_sha256, fixture_provenance="hashed", runner="antigravity-subagent", model=model,
            model_class=args.model_class or ("cloud-flash-lite" if "flash-lite" in model else "custom"), canvas_version=args.canvas_version, canvas_rev=args.canvas_rev,
            profile=args.profile, profile_class=args.profile_class, server_options=args.server_options, series=args.series, workers=len(workers),
            harness="shootout.py ingest", control_tools="read_file,edit_file" if args.role == "control" else None, requests=total("turns"), tool_calls=total("calls"),
            tool_failures=total("fails"), input_total=total("promptTok"), input_uncached=total("uncachedIn"), cache_read=total("cacheRead"), output=total("outTok"),
            peak_request_input=max((m["peakCtx"] for _, _, m in workers), default=0), turn1_input=sum(m["turn1Ctx"] for _, _, m in workers) // max(1, len(workers)),
            tests_passed=verdict_ok, validity="valid")
        rows.append(row)
        errors = shootout_store.validate(rows)
        if errors:
            raise SystemExit("error: the new arm does not validate:\n  " + "\n  ".join(errors))
        shootout_store.save(rows)
        print(f"Recorded {args.id} in {shootout_store.ARMS_CSV}; run shootout_store.py render.")
    if args.update_catalogue and new_themes:
        for nt in new_themes:
            cat["entries"].append({"id": f"F{len(cat['entries']) + 1:02d}-{nt['tool']}", "theme": "uncategorized-model-error", "status": "open-consider-supporting",
                                   "observedIn": [args.id], "errorRegex": re.escape(nt["error"][:60]), "cause": nt["error"], "resolution": "Pending triage.",
                                   "futureConsider": "Review failure pattern from shootout transcript.", "regressionKind": "pending"})
        _save_catalogue(cat)
    return 0


def report() -> int:
    cat = _load_catalogue()
    print(f"# Failure Catalogue ({len(cat['entries'])} entries)")
    for e in cat["entries"]:
        print(f"- **{e['id']}** [{e['status']} | {e['theme']}]: {e['cause']} -> Future: {e['futureConsider']}")
    return 0


def plan_shootout(
    tier: str = "smoke",
    scenario: str = "auto",
    mode: str = "auto",
    include_control: bool = False,
) -> dict[str, Any]:
    """Build a quota-scoped shootout run plan without invoking any live model calls."""
    eff_scen = scenario
    eff_mode = mode
    eff_ctrl = include_control
    if tier == "smoke":
        if eff_scen == "auto":
            eff_scen = "s2"
        if eff_mode == "auto":
            eff_mode = "single-file"
    elif tier == "single-file":
        if eff_scen == "auto":
            eff_scen = "all"
        if eff_mode == "auto":
            eff_mode = "single-file"
    else:  # full release-gate / docs update
        if eff_scen == "auto":
            eff_scen = "all"
        if eff_mode == "auto":
            eff_mode = "both"
        eff_ctrl = True

    scenarios = ["s1", "s2"] if eff_scen == "all" else [eff_scen]
    modes = ["multi-file", "single-file"] if eff_mode == "both" else [eff_mode]
    arms: list[dict[str, Any]] = []
    for sc in scenarios:
        harness = "multi_agent_harness.py" if sc == "s1" else "ledger_harness.py"
        prefix = "S1" if sc == "s1" else "S2"
        kinds = (["Control", "Canvas"] if eff_ctrl else ["Canvas"])
        for kind in kinds:
            for md in modes:
                tag = "A" if md == "multi-file" else "B"
                arm_name = f"{prefix}-{kind}-{tag}" if prefix == "S2" or kind == "Control" else f"Canvas-{tag}-next"
                arms.append(
                    {
                        "scenario": sc,
                        "kind": kind.lower(),
                        "mode": md,
                        "arm": arm_name,
                        "workers": 3,
                        "setupCmd": f"python3 validation/antigravity_sandbox/{harness} setup --mode {md}",
                        "verifyCmd": f"python3 validation/antigravity_sandbox/{harness} verify <SANDBOX_DIR>",
                        "ingestCmd": f"python3 validation/antigravity_sandbox/shootout.py ingest --round {prefix} --arm {arm_name} --verdict <VERDICT_JSON> W1=<T1> W2=<T2> W3=<T3>",
                    }
                )
    return {
        "tier": tier,
        "scenarioScope": scenarios,
        "modeScope": modes,
        "includeControl": eff_ctrl,
        "armCount": len(arms),
        "estimatedWorkers": sum(int(a["workers"]) for a in arms),
        "arms": arms,
        "postGateCmds": (
            [
                "python3 validation/antigravity_sandbox/shootout.py summary --format full",
                "python3 validation/antigravity_sandbox/shootout.py charts --format full",
            ]
            if tier == "full"
            else ["python3 validation/antigravity_sandbox/shootout.py replay"]
        ),
    }


def plan_cmd(args: argparse.Namespace) -> int:
    spec = plan_shootout(args.tier, args.scenario, args.mode, args.include_control)
    if args.json:
        print(json.dumps(spec, indent=2))
        return 0
    print(
        f"# Shootout Plan (tier={spec['tier']}, arms={spec['armCount']}, "
        f"estimatedWorkers={spec['estimatedWorkers']}, scenarios={','.join(spec['scenarioScope'])}, "
        f"modes={','.join(spec['modeScope'])}, control={'on' if spec['includeControl'] else 'off'})"
    )
    for a in spec["arms"]:
        print(f"- **{a['arm']}** (`{a['scenario']}`, `{a['mode']}`, {a['workers']}w):")
        print(f"  - setup: `{a['setupCmd']}`")
        print(f"  - verify: `{a['verifyCmd']}`")
        print(f"  - ingest: `{a['ingestCmd']}`")
    print("- **Post-run deterministic checks / docs update:**")
    for c in spec["postGateCmds"]:
        print(f"  - `{c}`")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Codified Failure=>Pass & Shootout Scorer")
    sub = parser.add_subparsers(dest="cmd", required=True)
    p_rep = sub.add_parser("replay")
    p_rep.add_argument("--filter", help="Run only matching replay vectors (substring match on check ID)")
    sub.add_parser("report")
    p_plan = sub.add_parser("plan")
    p_plan.add_argument("--tier", choices=["smoke", "single-file", "full"], default="smoke")
    p_plan.add_argument("--scenario", choices=["auto", "s1", "s2", "all"], default="auto")
    p_plan.add_argument("--mode", choices=["auto", "single-file", "multi-file", "both"], default="auto")
    p_plan.add_argument("--include-control", action="store_true")
    p_plan.add_argument("--json", action="store_true")
    p_ing = sub.add_parser("ingest")
    p_ing.add_argument("--id", required=True, help="Unique arm id for the results store")
    p_ing.add_argument("--role", choices=["control", "canvas"], default="canvas")
    p_ing.add_argument("--verdict")
    p_ing.add_argument("--scenario", default="order-ledger", help="Scenario slug from docs/proving/shootout/scenarios/registry.json")
    p_ing.add_argument("--layout", default="single-file")
    p_ing.add_argument("--fixture-sha256")
    p_ing.add_argument("--model")
    p_ing.add_argument("--model-class")
    p_ing.add_argument("--canvas-version")
    p_ing.add_argument("--canvas-rev")
    p_ing.add_argument("--profile", default="neutral-canvas")
    p_ing.add_argument("--profile-class", default="neutral", choices=["neutral", "tuned", "prefold", "iteration", "control"])
    p_ing.add_argument("--server-options")
    p_ing.add_argument("--control-ref")
    p_ing.add_argument("--series")
    p_ing.add_argument("--record", action="store_true", help="append the arm to docs/proving/shootout/results/arms.csv")
    p_ing.add_argument("--update-catalogue", action="store_true", help="add unclassified failures to the failure catalogue")
    p_ing.add_argument("workers", nargs="+")

    args = parser.parse_args()
    if args.cmd == "replay":
        return replay(args.filter)
    if args.cmd == "report":
        return report()
    if args.cmd == "plan":
        return plan_cmd(args)
    return ingest(args)


if __name__ == "__main__":
    raise SystemExit(main())
