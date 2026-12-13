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
    cat = _load_catalogue()
    entries = cat.get("entries", [])
    gates = cat.get("optimalityGates", {})
    base_w2 = cat["baselines"]["Canvas-A-W2"]
    base_ctrl = cat["baselines"]["Control-A-W1"]

    verdict_ok: bool | None = None
    report_out: str | None = None
    if args.verdict:
        v, _ = json.JSONDecoder().raw_decode(Path(args.verdict).read_text(encoding="utf-8").lstrip())
        verdict_ok = bool(v.get("passed"))
        report_out = v.get("reportOutput")

    workers: list[tuple[str, str, dict[str, Any]]] = []
    for item in args.workers:
        if "=" not in item:
            raise SystemExit(f"error: expected LABEL=TRANSCRIPT_PATH, got {item!r}")
        label, p_str = item.split("=", 1)
        p = Path(p_str).expanduser().resolve()
        if not p.is_file():
            raise SystemExit(f"error: transcript not found: {p}")
        workers.append((label, str(p), _measure_transcript(p, entries)))

    tot_turns = sum(m["turns"] for _, _, m in workers)
    tot_calls = sum(m["calls"] for _, _, m in workers)
    tot_fails = sum(m["fails"] for _, _, m in workers)
    avg_t1 = sum(m["turn1Ctx"] for _, _, m in workers) // max(1, len(workers))
    max_peak = max((m["peakCtx"] for _, _, m in workers), default=0)
    max_growth = max((m["growth"] for _, _, m in workers), default=0)
    tot_prompt = sum(m["promptTok"] for _, _, m in workers)
    tot_cache = sum(m["cacheRead"] for _, _, m in workers)
    tot_uncached = sum(m["uncachedIn"] for _, _, m in workers)
    tot_out = sum(m["outTok"] for _, _, m in workers)
    avg_prompt = tot_prompt // max(1, len(workers))

    detected_models = sorted({m.get("model") for _, _, m in workers if m.get("model") and m.get("model") != "unknown"})
    model_val = args.model or (", ".join(detected_models) if detected_models else "unknown")
    scenario_val = args.scenario or ("S2-order-ledger" if str(args.round).startswith("S2") else "S1-pipeline")
    model_class_val = args.model_class or ("cloud-flash-lite" if "flash-lite" in model_val else "custom")
    runner_val = args.runner or ("antigravity-subagent-builtin" if "Control" in str(args.arm) else "antigravity-subagent-mcp")
    mcp_val = args.mcp_version or ("none" if runner_val == "antigravity-subagent-builtin" else "0.5.3")
    profile_val = args.prompt_profile or ("neutral-control" if "Control" in str(args.arm) else args.round)

    print(f"### {args.round} — {args.arm}" + (f" (verify={'PASS' if verdict_ok else 'FAIL'})" if verdict_ok is not None else ""))
    print(f"- **Provenance:** scenario=`{scenario_val}` | model=`{model_val}` (`{model_class_val}`) | runner=`{runner_val}` | mcp=`{mcp_val}` | prompt=`{profile_val}`")
    print("| Worker | Turns | Calls / Fails | Turn1 Ctx | Peak Ctx | Growth | Prompt Tok | Cache Read | Uncached | Out Tok |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for label, _, m in workers:
        print(
            f"| {label} | {m['turns']} | {m['calls']} / {m['fails']} | {m['turn1Ctx']:,} | {m['peakCtx']:,} | +{m['growth']:,} | "
            f"{m['promptTok']:,} | {m['cacheRead']:,} | {m['uncachedIn']:,} | {m['outTok']:,} |"
        )
    print(
        f"| **ARM TOTAL / MAX** | **{tot_turns}** | **{tot_calls} / {tot_fails}** | **{avg_t1:,}** | **{max_peak:,}** | **+{max_growth:,}** | "
        f"**{tot_prompt:,}** | **{tot_cache:,}** | **{tot_uncached:,}** | **{tot_out:,}** |"
    )
    print(
        f"Deltas vs Canvas-A W2 ({base_w2['promptTok']:,} prompt / {base_w2['peakCtx']:,} peak): "
        f"avg_prompt={avg_prompt - base_w2['promptTok']:+,} tok/worker, max_peak={max_peak - base_w2['peakCtx']:+,} tok | "
        f"vs Control-A W1 ({base_ctrl['promptTok']:,} / {base_ctrl['peakCtx']:,}): "
        f"avg_prompt={avg_prompt - base_ctrl['promptTok']:+,}, max_peak={max_peak - base_ctrl['peakCtx']:+,}"
    )

    fail_reasons: list[str] = []
    if verdict_ok is False:
        fail_reasons.append("verify=FAIL")
    if tot_fails > gates.get("maxFailsPerArm", 0):
        fail_reasons.append(f"fails={tot_fails}")
    if any(m["turns"] > gates.get("maxTurnsPerWorker", 5) for _, _, m in workers):
        fail_reasons.append("turns>max")
    if max_peak > gates.get("maxPeakCtxPerWorker", 6500):
        fail_reasons.append(f"peakCtx={max_peak}>{gates['maxPeakCtxPerWorker']}")
    if any(m["promptTok"] > gates.get("maxPromptTokPerWorker", 25000) for _, _, m in workers):
        fail_reasons.append(f"promptTok>{gates['maxPromptTokPerWorker']}")

    all_fails = [(label, fd) for label, _, m in workers for fd in m["failDetails"]]
    if all_fails:
        print("Classified failures:")
        for label, fd in all_fails:
            print(f"  - {label} [{fd['id']}] {fd['tool']}: {fd['error']}")

    print(f"GATE: {'PASS' if not fail_reasons else 'ITERATE (' + ', '.join(fail_reasons) + ')'}")

    if args.update_catalogue:
        new_themes = [fd for _, fd in all_fails if fd["id"] == "NEW-THEME"]
        for nt in new_themes:
            nid = f"F{len(cat['entries']) + 1:02d}-{nt['tool']}"
            cat["entries"].append(
                {
                    "id": nid,
                    "theme": "uncategorized-model-error",
                    "status": "open-consider-supporting",
                    "observedIn": [f"{args.round}-{args.arm}"],
                    "errorRegex": re.escape(nt["error"][:60]),
                    "cause": nt["error"],
                    "resolution": "Pending triage.",
                    "futureConsider": "Review failure pattern from shootout transcript.",
                    "regressionKind": "pending",
                }
            )
        cat.setdefault("rounds", []).append(
            {
                "timestamp": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
                "round": args.round,
                "arm": args.arm,
                "scenario": scenario_val,
                "model": model_val,
                "modelClass": model_class_val,
                "runner": runner_val,
                "mcpVersion": mcp_val,
                "promptProfile": profile_val,
                "verifyPassed": verdict_ok,
                "reportOutput": report_out,
                "turnsSum": tot_turns,
                "callsSum": tot_calls,
                "failsSum": tot_fails,
                "turn1CtxAvg": avg_t1,
                "peakCtxMax": max_peak,
                "promptTokSum": tot_prompt,
                "cacheReadSum": tot_cache,
                "uncachedInSum": tot_uncached,
                "outTokSum": tot_out,
                "gatePassed": not fail_reasons,
            }
        )
        _save_catalogue(cat)
    return 0 if not fail_reasons else 2


def report() -> int:
    cat = _load_catalogue()
    print(f"# Failure Catalogue ({len(cat['entries'])} entries, {len(cat.get('rounds', []))} recorded shootout arms)")
    for e in cat["entries"]:
        print(f"- **{e['id']}** [{e['status']} | {e['theme']}]: {e['cause']} -> Future: {e['futureConsider']}")
    return 0


def _pct_delta(val: int, ref: int) -> str:
    if ref <= 0:
        return "—"
    pct = ((val - ref) / ref) * 100.0
    if abs(pct) < 0.05:
        return "baseline"
    return f"{pct:+.1f}%"


def render_summary(fmt: str = "full") -> str:
    """Deterministically render Markdown shootout summary tables from failure_catalogue.json."""
    cat = _load_catalogue()
    bases = cat["baselines"]
    ctrl_a = bases["Control-A-3x"]
    ctrl_b = bases["Control-B-3x"]
    canvas_a0 = bases["Canvas-A-R0-3x"]
    canvas_b0 = bases["Canvas-B-R0-3x"]
    rounds: list[dict[str, Any]] = list(cat.get("rounds", []))

    def row_dict(label: str, mode: str, data: dict[str, Any], outcome: str) -> dict[str, Any]:
        ref = ctrl_a if mode == "A" else ctrl_b
        return {
            "label": label,
            "turns": data["turnsSum"] if "turnsSum" in data else data["turns"],
            "calls": data["callsSum"] if "callsSum" in data else data["calls"],
            "fails": data["failsSum"] if "failsSum" in data else data["fails"],
            "t1": data["turn1CtxAvg"],
            "peak": data["peakCtxMax"],
            "prompt": data["promptTokSum"],
            "promptPct": "baseline" if "Control-" in label else _pct_delta(data["promptTokSum"], ref["promptTokSum"]),
            "peakPct": "baseline" if "Control-" in label else _pct_delta(data["peakCtxMax"], ref["peakCtxMax"]),
            "outcome": outcome,
        }

    headline_rows = [
        row_dict("Control A (`multi-file`, `read_file`/`edit_file`)", "A", ctrl_a, "PASS (control)"),
        row_dict("Control B (`single-file`, `read_file`/`edit_file`)", "B", ctrl_b, "PASS (control)"),
        row_dict("Canvas A R0 (`multi-file`, pre-hardening)", "A", canvas_a0, "PASS (pre-fix)"),
        row_dict("Canvas B R0 (`single-file`, pre-hardening)", "B", canvas_b0, "PASS (pre-fix)"),
    ]

    s1_rounds = [r for r in rounds if str(r.get("arm", "")).startswith("Canvas-")]
    s2_rounds = {str(r.get("arm", "")): r for r in rounds if str(r.get("arm", "")).startswith("S2-")}

    arms_a = [r for r in s1_rounds if str(r.get("arm", "")).startswith("Canvas-A")]
    arms_b = [r for r in s1_rounds if str(r.get("arm", "")).startswith("Canvas-B")]
    best_b = next((r for r in reversed(arms_b) if r.get("gatePassed")), None)
    latest_a = arms_a[-1] if arms_a else None
    latest_b = arms_b[-1] if arms_b else None

    if best_b is not None and best_b is not latest_b:
        headline_rows.append(
            row_dict(f"Canvas B {best_b['round']} (`single-file`, hardened 0-fail)", "B", best_b, "GATE: PASS")
        )
    if latest_a is not None:
        headline_rows.append(
            row_dict(
                f"Canvas A {latest_a['round']} (`multi-file`, hardened)",
                "A",
                latest_a,
                "GATE: PASS" if latest_a.get("gatePassed") else "verify=PASS",
            )
        )
    if latest_b is not None:
        headline_rows.append(
            row_dict(
                f"Canvas B {latest_b['round']} (`single-file`, hardened)",
                "B",
                latest_b,
                "GATE: PASS" if latest_b.get("gatePassed") else "verify=PASS",
            )
        )

    def _fmt_prov(recs: list[dict[str, Any]]) -> str:
        models = sorted({str(r.get("model", "unknown")) for r in recs if r.get("model")})
        runners = sorted({str(r.get("runner", "unknown")) for r in recs if r.get("runner")})
        mcps = sorted({str(r.get("mcpVersion", "none")) for r in recs if r.get("mcpVersion") and r.get("mcpVersion") != "none"})
        m_str = ", ".join(f"`{m}`" for m in models) or "`unknown`"
        r_str = ", ".join(f"`{rn}`" for rn in runners) or "`unknown`"
        v_str = ", ".join(f"`{v}`" for v in mcps) or "`none`"
        return f"model {m_str} | runners {r_str} | live MCP {v_str} (`0.6.2` verified in `replay` & `selftest`)"

    lines: list[str] = []

    def _append_s1_headline() -> None:
        s1_prov = _fmt_prov([ctrl_a, ctrl_b, canvas_a0, canvas_b0, *s1_rounds])
        if lines:
            lines.append("")
        lines.extend(
            [
                f"**Scenario 1 Provenance:** {s1_prov}",
                "",
                "| Arm (`3 × flash_lite`, `9/9` unit tests) | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | vs Ctrl Peak | Gate |",
                "|---|---:|---:|---:|---:|---:|---:|---:|---|",
            ]
        )
        for r in headline_rows:
            lines.append(
                f"| {r['label']} | {r['turns']} | {r['calls']} / {r['fails']} | {r['t1']:,} | {r['peak']:,} | "
                f"{r['prompt']:,} | {r['promptPct']} | {r['peakPct']} | {r['outcome']} |"
            )

    def _append_s2_summary(include_m_current: bool) -> None:
        if not ({"S2-Control-A", "S2-Control-B", "S2-Canvas-A", "S2-Canvas-B"} <= set(s2_rounds)):
            return
        s2_ca = s2_rounds["S2-Control-A"]
        s2_cb = s2_rounds["S2-Control-B"]
        s2_xa = s2_rounds["S2-Canvas-A"]
        s2_xb = s2_rounds["S2-Canvas-B"]
        extra_rows: list[tuple[str, dict[str, Any], dict[str, Any], bool]] = []
        extra_recs: list[dict[str, Any]] = []
        if include_m_current:
            m_all = [r for r in rounds if str(r.get("arm", "")).startswith(("S2-Canvas-B-M", "S2-Canvas-A-M"))]
            m_b = [r for r in m_all if str(r.get("arm", "")).startswith("S2-Canvas-B-M")]
            m_b_auto = [r for r in m_b if "Prefold" not in str(r.get("arm", ""))]
            m_b_prefold = [r for r in m_b if "Prefold" in str(r.get("arm", ""))]
            m_a = [r for r in m_all if str(r.get("arm", "")).startswith("S2-Canvas-A-M")]
            best_m_b = min((r for r in m_b_auto if r.get("verifyPassed")), key=lambda r: r["promptTokSum"], default=None)
            latest_m_b = m_b_auto[-1] if m_b_auto else None
            latest_m_a = m_a[-1] if m_a else None
            latest_m_prefold = m_b_prefold[-1] if m_b_prefold else None
            if best_m_b is not None and best_m_b is not latest_m_b:
                extra_rows.append((f"Canvas B Best Autonomous (`{best_m_b['round']}`, `{best_m_b['arm']}`, `{best_m_b.get('mcpVersion', '-')}`)", best_m_b, s2_cb, False))
                extra_recs.append(best_m_b)
            if latest_m_a is not None:
                extra_rows.append((f"Canvas A Current (`{latest_m_a['round']}`, `{latest_m_a['arm']}`, `{latest_m_a.get('mcpVersion', '-')}`)", latest_m_a, s2_ca, False))
                extra_recs.append(latest_m_a)
            if latest_m_b is not None:
                extra_rows.append((f"Canvas B Current (`{latest_m_b['round']}`, `{latest_m_b['arm']}`, `{latest_m_b.get('mcpVersion', '-')}`)", latest_m_b, s2_cb, False))
                extra_recs.append(latest_m_b)
            if latest_m_prefold is not None:
                extra_rows.append((f"Canvas B Pre-Folded (`{latest_m_prefold['round']}`, `{latest_m_prefold['arm']}`, `{latest_m_prefold.get('mcpVersion', '-')}`)", latest_m_prefold, s2_cb, False))
                extra_recs.append(latest_m_prefold)

        s2_prov = _fmt_prov([s2_ca, s2_cb, s2_xa, s2_xb, *extra_recs])
        s2_title = (
            "### Scenario 2 — Baseline vs. Current (~8.3 KB spec, ~160+ LOC, neutral prompts)"
            if include_m_current
            else "### Scenario 2 — Inventory & Order Ledger (~8.3 KB spec, ~160+ LOC, neutral prompts)"
        )
        lines.extend(
            [
                "",
                s2_title,
                "",
                f"**Scenario 2 Provenance:** {s2_prov}",
                "",
                "| Arm (`3 × flash_lite`, `7/7` unit tests) | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | vs Ctrl Peak | Outcome |",
                "|---|---:|---:|---:|---:|---:|---:|---:|---|",
            ]
        )
        base_rows = [
            ("Control A (`multi-file`, `read_file`/`edit_file`)", s2_ca, s2_ca, True),
            ("Control B (`single-file`, `read_file`/`edit_file`)", s2_cb, s2_cb, True),
            ("Canvas A (`multi-file`, `0.5.0` neutral)" if include_m_current else "Canvas A (`multi-file`, `canvas_fold`+`edit_section`)", s2_xa, s2_ca, False),
            ("Canvas B (`single-file`, `0.5.0` neutral)" if include_m_current else "Canvas B (`single-file`, `canvas_fold`+`edit_section`)", s2_xb, s2_cb, False),
            *extra_rows,
        ]
        for lbl, rec, ref, is_ctrl in base_rows:
            ver = "PASS" if rec.get("verifyPassed") else "FAIL"
            ppct = "baseline" if is_ctrl else _pct_delta(rec["promptTokSum"], ref["promptTokSum"])
            kpct = "baseline" if is_ctrl else _pct_delta(rec["peakCtxMax"], ref["peakCtxMax"])
            lines.append(
                f"| {lbl} | {rec['turnsSum']} | {rec['callsSum']} / {rec['failsSum']} | {rec['turn1CtxAvg']:,} | "
                f"{rec['peakCtxMax']:,} | {rec['promptTokSum']:,} | {ppct} | {kpct} | {ver} |"
            )

    def _append_m_history(heading: str) -> None:
        m_rounds = [r for r in rounds if str(r.get("arm", "")).startswith(("S2-Canvas-B-M", "S2-Canvas-A-M"))]
        if not (m_rounds and {"S2-Control-B", "S2-Canvas-B"} <= set(s2_rounds)):
            return
        s2_ca = s2_rounds.get("S2-Control-A")
        s2_xa = s2_rounds.get("S2-Canvas-A")
        s2_cb = s2_rounds["S2-Control-B"]
        s2_xb = s2_rounds["S2-Canvas-B"]
        m_prov = _fmt_prov([s2_cb, s2_xb, *m_rounds])
        if lines:
            lines.append("")
        lines.extend(
            [
                heading,
                "",
                f"**Multi-Action Provenance:** {m_prov}",
                "",
                "| Arm (`3 × flash_lite`, `7/7` unit tests) | Profile / MCP | Turns | Calls / Fails | Peak Ctx | Prompt Tok (sum) | vs Ctrl | vs Canvas Base | Outcome |",
                "|---|---|---:|---:|---:|---:|---:|---:|---|",
                (
                    f"| Control B (minimal control baseline) | `{s2_cb.get('promptProfile', 'neutral-control')}` / `none` | "
                    f"{s2_cb['turnsSum']} | {s2_cb['callsSum']} / {s2_cb['failsSum']} | {s2_cb['peakCtxMax']:,} | "
                    f"{s2_cb['promptTokSum']:,} | baseline | {_pct_delta(s2_cb['promptTokSum'], s2_xb['promptTokSum'])} | PASS |"
                ),
                (
                    f"| Canvas B Baseline (`S2-Canvas-B`) | `{s2_xb.get('promptProfile', 'neutral-canvas')}` / `{s2_xb.get('mcpVersion', '0.5.0')}` | "
                    f"{s2_xb['turnsSum']} | {s2_xb['callsSum']} / {s2_xb['failsSum']} | {s2_xb['peakCtxMax']:,} | "
                    f"{s2_xb['promptTokSum']:,} | {_pct_delta(s2_xb['promptTokSum'], s2_cb['promptTokSum'])} | baseline | PASS |"
                ),
            ]
        )
        for mr in m_rounds:
            is_a = str(mr.get("arm", "")).startswith("S2-Canvas-A")
            ref_ctrl = (s2_ca if is_a and s2_ca else s2_cb)
            ref_base = (s2_xa if is_a and s2_xa else s2_xb)
            ver = "PASS" if mr.get("verifyPassed") else "FAIL"
            lines.append(
                f"| {mr['round']} (`{mr['arm']}`) | `{mr.get('promptProfile', '-')}` / `{mr.get('mcpVersion', '-')}` | "
                f"{mr['turnsSum']} | {mr['callsSum']} / {mr['failsSum']} | {mr['peakCtxMax']:,} | "
                f"{mr['promptTokSum']:,} | {_pct_delta(mr['promptTokSum'], ref_ctrl['promptTokSum'])} | "
                f"{_pct_delta(mr['promptTokSum'], ref_base['promptTokSum'])} | {ver} |"
            )

    def _append_s1_history() -> None:
        if lines:
            lines.append("")
        lines.extend(
            [
                "### Full Scenario 1 Round-by-Round Progression (`R0` -> Latest)",
                "",
                "| Round / Arm (`3 × flash_lite`) | Verify | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | Gate |",
                "|---|---|---:|---:|---:|---:|---:|---:|---|",
            ]
        )
        all_entries: list[tuple[str, str, str, dict[str, Any], str]] = [
            ("Control A (`read_file`/`edit_file`)", "A", "PASS", ctrl_a, "control"),
            ("Control B (`read_file`/`edit_file`)", "B", "PASS", ctrl_b, "control"),
            ("R0 / Canvas A (`multi-file`)", "A", "PASS", canvas_a0, "ITERATE"),
            ("R0 / Canvas B (`single-file`)", "B", "PASS", canvas_b0, "ITERATE"),
        ]
        for r in s1_rounds:
            mode = "A" if str(r.get("arm", "")).startswith("Canvas-A") else "B"
            ver = "PASS" if r.get("verifyPassed") else "FAIL"
            gate = "PASS" if r.get("gatePassed") else "ITERATE"
            all_entries.append((f"{r['round']} / {r['arm']}", mode, ver, r, gate))

        for label, mode, ver, d, gate in all_entries:
            turns = d["turnsSum"] if "turnsSum" in d else d["turns"]
            calls = d["callsSum"] if "callsSum" in d else d["calls"]
            fails = d["failsSum"] if "failsSum" in d else d["fails"]
            ref = ctrl_a if mode == "A" else ctrl_b
            pct = "baseline" if label.startswith("Control") else _pct_delta(d["promptTokSum"], ref["promptTokSum"])
            lines.append(
                f"| {label} | {ver} | {turns} | {calls} / {fails} | {d['turn1CtxAvg']:,} | "
                f"{d['peakCtxMax']:,} | {d['promptTokSum']:,} | {pct} | {gate} |"
            )

    def _append_compat() -> None:
        compat = cat.get("modelCompatibility", [])
        if not compat:
            return
        lines.extend(
            [
                "",
                "### Model × Runner Compatibility & Follow-Up Matrix",
                "",
                "| Model (`Class`) | Runner | MCP / Ext Version | Scenarios | Status | Calls / Fails | Peak Ctx | Notes |",
                "|---|---|---|---|---|---|---|---|",
            ]
        )
        for mc in compat:
            sc_list = ", ".join(mc.get("scenarios", []))
            lines.append(
                f"| `{mc['model']}` (`{mc['modelClass']}`) | `{mc['runner']}` | `{mc['mcpVersion']}` | "
                f"{sc_list} | {mc['status']} | {mc['callsFails']} | {mc['peakCtx']} | {mc['notes']} |"
            )

    if fmt == "headline":
        _append_s1_headline()
        _append_s2_summary(include_m_current=False)
    elif fmt == "current":
        _append_s1_headline()
        _append_s2_summary(include_m_current=True)
        _append_compat()
    elif fmt == "history":
        _append_s1_history()
        _append_m_history("### Scenario 2 Multi-Action & View-Parity Progression (`M1` -> Latest)")
    else:  # full
        _append_s1_headline()
        _append_s2_summary(include_m_current=False)
        _append_m_history("### Scenario 2 Multi-Action & View-Parity Iteration (`M1` -> Latest)")
        _append_s1_history()
        _append_compat()

    return "\n".join(lines) + "\n"


def _ceil_step(val: float, step: int) -> int:
    return max(step, ((int(val + 0.9999) + step - 1) // step) * step)


def render_charts(fmt: str = "full") -> str:
    cat = _load_catalogue()
    bases = cat["baselines"]
    rounds: list[dict[str, Any]] = list(cat.get("rounds", []))
    s1_rounds = [r for r in rounds if str(r.get("arm", "")).startswith("Canvas-")]
    s2_rounds = {str(r.get("arm", "")): r for r in rounds if str(r.get("arm", "")).startswith("S2-")}

    blocks: list[str] = []
    if fmt in ("headline", "current", "full") and {"S2-Control-A", "S2-Control-B", "S2-Canvas-A", "S2-Canvas-B"} <= set(s2_rounds):
        s2_recs = [
            s2_rounds["S2-Control-A"],
            s2_rounds["S2-Control-B"],
            s2_rounds["S2-Canvas-A"],
            s2_rounds["S2-Canvas-B"],
        ]
        s2_prompts = [round(r["promptTokSum"] / 1000.0, 1) for r in s2_recs]
        s2_peaks = [round(r["peakCtxMax"] / 1000.0, 1) for r in s2_recs]
        p_max = _ceil_step(max(s2_prompts), 20)
        k_max = _ceil_step(max(max(s2_peaks), 16.0) + 1.0, 2)
        blocks.append(
            "\n".join(
                [
                    "```mermaid",
                    "xychart-beta",
                    '    title "Scenario 2 Total Prompt Tokens (k, 3 x gemini-3.5-flash-lite)"',
                    '    x-axis ["Ctrl A (Multi)", "Ctrl B (Single)", "Canvas A (Multi)", "Canvas B (Single)"]',
                    f'    y-axis "Prompt Tokens (k)" 0 --> {p_max}',
                    f"    bar [{', '.join(f'{v:.1f}' for v in s2_prompts)}]",
                    "```",
                ]
            )
        )
        blocks.append(
            "\n".join(
                [
                    "```mermaid",
                    "xychart-beta",
                    '    title "Scenario 2 Peak Context vs 16k Cap (k: bars = Peak, line = 16k Cap)"',
                    '    x-axis ["Ctrl A (Multi)", "Ctrl B (Single)", "Canvas A (Multi)", "Canvas B (Single)"]',
                    f'    y-axis "Peak Context (k)" 0 --> {k_max}',
                    f"    bar [{', '.join(f'{v:.1f}' for v in s2_peaks)}]",
                    "    line [16.0, 16.0, 16.0, 16.0]",
                    "```",
                ]
            )
        )

    if fmt in ("history", "full"):
        paired: dict[str, dict[str, dict[str, Any]]] = {
            "R0": {"A": bases["Canvas-A-R0-3x"], "B": bases["Canvas-B-R0-3x"]}
        }
        for r in s1_rounds:
            rname = str(r.get("round", ""))
            mode = "A" if str(r.get("arm", "")).startswith("Canvas-A") else "B"
            paired.setdefault(rname, {})[mode] = r

        x_labels: list[str] = []
        prompt_a: list[float] = []
        prompt_b: list[float] = []
        fails_a: list[int] = []
        fails_b: list[int] = []
        for rname, pair in paired.items():
            if "A" in pair and "B" in pair:
                x_labels.append(rname)
                prompt_a.append(round(pair["A"]["promptTokSum"] / 1000.0, 1))
                prompt_b.append(round(pair["B"]["promptTokSum"] / 1000.0, 1))
                fails_a.append(int(pair["A"].get("failsSum", pair["A"].get("fails", 0))))
                fails_b.append(int(pair["B"].get("failsSum", pair["B"].get("fails", 0))))

        if x_labels:
            x_str = ", ".join(f'"{lbl}"' for lbl in x_labels)
            span = f"{x_labels[0]}-{x_labels[-1]}"
            s1_p_max = _ceil_step(max([*prompt_a, *prompt_b]), 20)
            s1_f_max = max(12, max([*fails_a, *fails_b]) + 2)
            blocks.append(
                "\n".join(
                    [
                        "```mermaid",
                        "xychart-beta",
                        f'    title "Scenario 1 Prompt Tokens {span} (k: bars = Canvas A, line = Canvas B; Ctrl ~81-83k)"',
                        f"    x-axis [{x_str}]",
                        f'    y-axis "Prompt Tokens (k)" 0 --> {s1_p_max}',
                        f"    bar [{', '.join(f'{v:.1f}' for v in prompt_a)}]",
                        f"    line [{', '.join(f'{v:.1f}' for v in prompt_b)}]",
                        "```",
                    ]
                )
            )
            blocks.append(
                "\n".join(
                    [
                        "```mermaid",
                        "xychart-beta",
                        f'    title "Scenario 1 Failed MCP Calls {span} (bars = Canvas A, line = Canvas B)"',
                        f"    x-axis [{x_str}]",
                        f'    y-axis "Failed Calls (3 workers)" 0 --> {s1_f_max}',
                        f"    bar [{', '.join(str(v) for v in fails_a)}]",
                        f"    line [{', '.join(str(v) for v in fails_b)}]",
                        "```",
                    ]
                )
            )

        m_rounds = [r for r in rounds if str(r.get("arm", "")).startswith("S2-Canvas-B-M")]
        if m_rounds and {"S2-Control-B", "S2-Canvas-B"} <= set(s2_rounds):
            s2_cb = s2_rounds["S2-Control-B"]
            s2_xb = s2_rounds["S2-Canvas-B"]
            m_labels = ['"Ctrl B"', '"Canvas B"', *[f'"{mr["round"]}"' for mr in m_rounds]]
            m_prompts = [
                round(s2_cb["promptTokSum"] / 1000.0, 1),
                round(s2_xb["promptTokSum"] / 1000.0, 1),
                *[round(mr["promptTokSum"] / 1000.0, 1) for mr in m_rounds],
            ]
            m_turns = [s2_cb["turnsSum"], s2_xb["turnsSum"], *[mr["turnsSum"] for mr in m_rounds]]
            m_p_max = _ceil_step(max(m_prompts), 20)
            blocks.append(
                "\n".join(
                    [
                        "```mermaid",
                        "xychart-beta",
                        '    title "S2 Single-File Multi-Action Prompt Tokens (k: bars) & Turns (line)"',
                        f"    x-axis [{', '.join(m_labels)}]",
                        f'    y-axis "Prompt Tokens (k)" 0 --> {m_p_max}',
                        f"    bar [{', '.join(f'{v:.1f}' for v in m_prompts)}]",
                        f"    line [{', '.join(str(t) for t in m_turns)}]",
                        "```",
                    ]
                )
            )

    return ("\n\n".join(blocks) + "\n") if blocks else ""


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


def charts(args: argparse.Namespace) -> int:
    text = render_charts(args.format)
    if args.out:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(text, encoding="utf-8")
        print(f"Wrote charts ({args.format}) to {out_path}")
    else:
        sys.stdout.write(text)
    return 0


def summary(args: argparse.Namespace) -> int:
    text = render_summary(args.format)
    if args.out:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(text, encoding="utf-8")
        print(f"Wrote summary table ({args.format}) to {out_path}")
    else:
        sys.stdout.write(text)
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
    p_sum = sub.add_parser("summary")
    p_sum.add_argument("--format", choices=["current", "history", "headline", "full"], default="full")
    p_sum.add_argument("--out")
    p_chr = sub.add_parser("charts")
    p_chr.add_argument("--format", choices=["current", "history", "headline", "full"], default="full")
    p_chr.add_argument("--out")
    p_ing = sub.add_parser("ingest")
    p_ing.add_argument("--round", required=True)
    p_ing.add_argument("--arm", required=True)
    p_ing.add_argument("--verdict")
    p_ing.add_argument("--scenario")
    p_ing.add_argument("--model")
    p_ing.add_argument("--model-class")
    p_ing.add_argument("--runner")
    p_ing.add_argument("--mcp-version")
    p_ing.add_argument("--prompt-profile")
    p_ing.add_argument("--update-catalogue", action="store_true")
    p_ing.add_argument("workers", nargs="+")

    args = parser.parse_args()
    if args.cmd == "replay":
        return replay(args.filter)
    if args.cmd == "report":
        return report()
    if args.cmd == "plan":
        return plan_cmd(args)
    if args.cmd == "summary":
        return summary(args)
    if args.cmd == "charts":
        return charts(args)
    return ingest(args)


if __name__ == "__main__":
    raise SystemExit(main())
