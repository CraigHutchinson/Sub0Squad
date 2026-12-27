#!/usr/bin/env python3
"""Deterministic sandbox test harness for Antigravity + Sub0Canvas tool validation.

Usage:
  python3 validation/antigravity_sandbox/harness.py setup [--out DIR]
  python3 validation/antigravity_sandbox/harness.py verify <sandbox_dir> [--trace FILE]
  python3 validation/antigravity_sandbox/harness.py analyze <transcript.jsonl> [--out FILE]
  python3 validation/antigravity_sandbox/harness.py selftest
"""

from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
FIXTURE_DIR = HERE / "fixture"
REPO_ROOT = HERE.parents[1]
PROTECTED_FILES = ("test_sandbox.py", "api-spec.md")
ALLOWED_FILES = {"calc.py", "test_sandbox.py", "api-spec.md"}


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run_unittest(sandbox_dir: Path) -> tuple[bool, str]:
    proc = subprocess.run(
        [sys.executable, "-m", "unittest", "test_sandbox.py", "-v"],
        cwd=str(sandbox_dir),
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=30,
        check=False,
    )
    out = proc.stdout.decode("utf-8", errors="replace")
    return proc.returncode == 0, out


def setup_sandbox(out_dir: Path) -> Path:
    if out_dir.exists():
        if not out_dir.is_dir():
            raise SystemExit(f"error: output path exists and is not a directory: {out_dir}")
        if any(out_dir.iterdir()):
            raise SystemExit(f"error: output directory already exists and is non-empty: {out_dir}")
    out_dir.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(
        FIXTURE_DIR,
        out_dir,
        dirs_exist_ok=True,
        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"),
    )

    passed, out = run_unittest(out_dir)
    if passed:
        raise SystemExit(f"error: fixture tests passed unexpectedly before edits:\n{out}")
    return out_dir


def _maybe_unquote_json(val: Any) -> Any:
    if isinstance(val, str):
        try:
            return json.loads(val)
        except json.JSONDecodeError:
            return val
    return val


def _is_progressive_zoom(args: Any) -> bool:
    if not isinstance(args, dict):
        return False
    if args.get("level") == "full":
        return False
    if args.get("target"):
        return True
    reveal = str(args.get("reveal") or "")
    if "-" in reveal:
        parts = reveal.split("-", 1)
        if parts[0].isdigit() and parts[1].isdigit() and (int(parts[1]) - int(parts[0])) < 60:
            return True
    return False


def analyze_transcript(transcript_path: Path) -> dict[str, Any]:
    """Extract sub0canvas_canvas MCP calls, outcomes, and peak 16k context pressure."""
    if not transcript_path.is_file():
        raise SystemExit(f"error: transcript not found: {transcript_path}")

    model: str | None = None
    turns = 0
    total_input = 0
    total_output = 0
    total_cache_read = 0
    total_prompt = 0
    peak_context = 0
    calls: list[dict[str, Any]] = []
    errors: list[str] = []
    pending_idx: int | None = None

    for raw_line in transcript_path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw_line.strip()
        if not line:
            continue
        try:
            rec = json.loads(line)
        except json.JSONDecodeError:
            continue
        rtype = rec.get("type")
        if rtype == "PLANNER_RESPONSE":
            turns += 1
            if rec.get("model"):
                model = str(rec["model"])
            inp = int(rec.get("input_tokens") or 0)
            out_tok = int(rec.get("output_tokens") or 0)
            cache = int(rec.get("cache_read_tokens") or 0)
            ctx = inp + cache
            total_input += inp
            total_output += out_tok
            total_cache_read += cache
            total_prompt += ctx
            if ctx > peak_context:
                peak_context = ctx
            for tc in rec.get("tool_calls") or []:
                if not isinstance(tc, dict) or tc.get("name") != "call_mcp_tool":
                    continue
                args = tc.get("args") or {}
                server = _maybe_unquote_json(args.get("ServerName"))
                if server != "sub0canvas_canvas":
                    continue
                tool_name = str(_maybe_unquote_json(args.get("ToolName")) or "")
                tool_args = _maybe_unquote_json(args.get("Arguments"))
                calls.append(
                    {
                        "turn": turns,
                        "tool": tool_name,
                        "args": tool_args,
                        "succeeded": None,
                        "progressiveZoom": _is_progressive_zoom(tool_args) if tool_name.endswith("canvas_zoom") else None,
                    }
                )
                pending_idx = len(calls) - 1
        elif pending_idx is not None and (rtype == "TOOL_RESPONSE" or rec.get("status") in ("DONE", "ERROR")):
            status = rec.get("status")
            err_msg = rec.get("error") or (rec.get("content") if status == "ERROR" else None)
            ok = status != "ERROR" and not rec.get("error")
            calls[pending_idx]["succeeded"] = ok
            if not ok and err_msg:
                msg = str(err_msg)[:200]
                calls[pending_idx]["error"] = msg
                errors.append(msg)
            pending_idx = None
        elif rec.get("status") == "ERROR":
            err_msg = rec.get("error") or rec.get("content")
            if err_msg:
                errors.append(str(err_msg)[:200])

    # Default unannotated synthetic entries without response lines to succeeded unless error recorded.
    succeeded_folds = sum(
        1 for c in calls
        if c["tool"].endswith("canvas_fold") and c["succeeded"] is not False
        and (not isinstance(c.get("args"), dict) or c["args"].get("level") != "full")
    )
    succeeded_progressive_zooms = sum(
        1 for c in calls
        if c["tool"].endswith("canvas_zoom") and c["succeeded"] is not False and c.get("progressiveZoom")
    )
    failed_calls = sum(1 for c in calls if c["succeeded"] is False)
    names = [c["tool"] for c in calls]
    valid = succeeded_folds >= 1 and succeeded_progressive_zooms >= 1

    return {
        "transcript": str(transcript_path),
        "model": model,
        "turns": turns,
        "totalInputTokens": total_input,
        "totalCacheReadTokens": total_cache_read,
        "totalPromptTokens": total_prompt,
        "peakContextTokens": peak_context,
        "totalOutputTokens": total_output,
        "callCount": len(calls),
        "failedCallCount": failed_calls,
        "succeededFoldCount": succeeded_folds,
        "succeededProgressiveZoomCount": succeeded_progressive_zooms,
        "calls": calls,
        "hasFold": any(n.endswith("canvas_fold") for n in names),
        "hasZoom": any(n.endswith("canvas_zoom") for n in names),
        "hasInfo": any(n.endswith("canvas_info") for n in names),
        "valid": valid,
        "errors": errors,
    }


def check_trace(trace_path: Path) -> dict[str, Any]:
    data = json.loads(trace_path.read_text(encoding="utf-8"))
    if isinstance(data, dict) and "calls" in data:
        calls = [c for c in data["calls"] if isinstance(c, dict)]
        failed_calls = sum(1 for c in calls if c.get("succeeded") is False)
        folds = sum(
            1 for c in calls
            if str(c.get("tool", c.get("name", ""))).endswith("canvas_fold")
            and c.get("succeeded") is not False
            and (not isinstance(c.get("args"), dict) or c["args"].get("level") != "full")
        )
        zooms = sum(
            1 for c in calls
            if str(c.get("tool", c.get("name", ""))).endswith("canvas_zoom")
            and c.get("succeeded") is not False
            and (c.get("progressiveZoom") if "progressiveZoom" in c else _is_progressive_zoom(c.get("args")))
        )
        valid = folds >= 1 and zooms >= 1
        return {
            "valid": valid,
            "turns": data.get("turns"),
            "peakContextTokens": data.get("peakContextTokens"),
            "totalOutputTokens": data.get("totalOutputTokens"),
            "callCount": len(calls),
            "failedCallCount": failed_calls,
            "succeededFoldCount": folds,
            "succeededProgressiveZoomCount": zooms,
            "tools": [str(c.get("tool", c.get("name", ""))) for c in calls],
            "errors": data.get("errors", []),
        }

    calls = data if isinstance(data, list) else []
    names = [str(c.get("tool", c.get("name", ""))) for c in calls if isinstance(c, dict)]
    has_fold = any(n.endswith("canvas_fold") for n in names)
    has_zoom = any(n.endswith("canvas_zoom") for n in names)
    return {
        "valid": has_fold and has_zoom,
        "callCount": len(names),
        "tools": names,
        "hasFold": has_fold,
        "hasZoom": has_zoom,
    }


def verify_sandbox(sandbox_dir: Path, trace_path: Path | None = None) -> tuple[bool, dict[str, Any]]:
    if not sandbox_dir.is_dir():
        raise SystemExit(f"error: sandbox directory does not exist: {sandbox_dir}")

    integrity_errors: list[str] = []
    for name in PROTECTED_FILES:
        src = FIXTURE_DIR / name
        dst = sandbox_dir / name
        if not dst.is_file():
            integrity_errors.append(f"missing protected file: {name}")
        elif sha256_file(src) != sha256_file(dst):
            integrity_errors.append(f"protected file modified: {name}")

    stray_files: list[str] = []
    for item in sorted(sandbox_dir.iterdir()):
        if item.name in ("__pycache__", ".sub0canvas-lock", "verdict.json"):
            continue
        if item.name not in ALLOWED_FILES or item.is_dir():
            stray_files.append(item.name)

    tests_passed, test_output = run_unittest(sandbox_dir)

    trace_info: dict[str, Any] | None = None
    trace_ok = True
    if trace_path is not None:
        trace_info = check_trace(trace_path)
        trace_ok = bool(trace_info["valid"])

    passed = tests_passed and not integrity_errors and not stray_files and trace_ok
    verdict: dict[str, Any] = {
        "passed": passed,
        "testsPassed": tests_passed,
        "integrityErrors": integrity_errors,
        "strayFiles": stray_files,
        "trace": trace_info,
        "testOutput": test_output,
    }
    (sandbox_dir / "verdict.json").write_text(json.dumps(verdict, indent=2) + "\n", encoding="utf-8")
    return passed, verdict


def find_sub0canvas_mcp() -> Path | None:
    env_mcp = os.environ.get("SUB0CANVAS_MCP", "").strip()
    if env_mcp:
        p = Path(env_mcp).expanduser()
        if p.is_file():
            return p.resolve()
    candidates = [
        REPO_ROOT.parent / "Sub0Canvas" / "antigravity" / "bin" / "sub0canvas_mcp.py",
        Path.home() / ".gemini" / "config" / "plugins" / "sub0canvas" / "bin" / "sub0canvas_mcp.py",
    ]
    for c in candidates:
        if c.is_file():
            return c.resolve()
    return None


def selftest() -> int:
    with tempfile.TemporaryDirectory(prefix="s0q-ag-selftest-") as tmp:
        tmp_path = Path(tmp)
        sb = setup_sandbox(tmp_path / "sb")

        # 1. Unmodified fixture must FAIL verification.
        passed_initial, _ = verify_sandbox(sb)
        assert not passed_initial, "unmodified fixture unexpectedly passed verify"

        # 2. Prove Sub0Canvas MCP server works on both /tmp and gitignored REPO_ROOT/out/ sandboxes.
        mcp_py = find_sub0canvas_mcp()
        assert mcp_py is not None, "sub0canvas_mcp.py not found in sibling Sub0Canvas or ~/.gemini/config/plugins/sub0canvas"
        proc = subprocess.Popen(
            [sys.executable, str(mcp_py)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        assert proc.stdin and proc.stdout

        def rpc(req_id: int, method: str, params: dict[str, Any]) -> dict[str, Any]:
            proc.stdin.write((json.dumps({"jsonrpc": "2.0", "id": req_id, "method": method, "params": params}) + "\n").encode("utf-8"))
            proc.stdin.flush()
            return json.loads(proc.stdout.readline().decode("utf-8"))["result"]

        try:
            rpc(1, "initialize", {"protocolVersion": "2024-11-05"})
            folded_dir = rpc(2, "tools/call", {"name": "canvas_fold", "arguments": {"workspaceRoot": str(sb), "dir": ".", "level": "context"}})
            assert not folded_dir.get("isError"), folded_dir
            assert "calc.py" in folded_dir["structuredContent"]["rendered"]

            # Regression: directory folding inside gitignored REPO_ROOT/out/
            out_sb_dir = REPO_ROOT / "out" / "runs" / f"s0q-selftest-{os.getpid()}"
            try:
                setup_sandbox(out_sb_dir)
                folded_ignored = rpc(3, "tools/call", {"name": "canvas_fold", "arguments": {"workspaceRoot": str(out_sb_dir), "dir": ".", "level": "context"}})
                assert not folded_ignored.get("isError"), folded_ignored
                assert "calc.py" in folded_ignored["structuredContent"]["rendered"]
            finally:
                shutil.rmtree(out_sb_dir, ignore_errors=True)

            folded_spec = rpc(4, "tools/call", {"name": "canvas_fold", "arguments": {"workspaceRoot": str(sb), "files": ["api-spec.md"], "level": "context"}})
            assert not folded_spec.get("isError"), folded_spec
            assert folded_spec["structuredContent"]["bytes"] < folded_spec["structuredContent"]["sourceBytes"]

            zoomed_spec = rpc(5, "tools/call", {"name": "canvas_zoom", "arguments": {"workspaceRoot": str(sb), "file": "api-spec.md", "target": "clamp(value, lo, hi)"}})
            assert not zoomed_spec.get("isError"), zoomed_spec
            assert zoomed_spec["structuredContent"]["targetMatched"]
            assert "lo must be <= hi" in zoomed_spec["structuredContent"]["rendered"]

            zoomed_eval = rpc(6, "tools/call", {"name": "canvas_zoom", "arguments": {"workspaceRoot": str(sb), "file": "calc.py", "target": "evaluate"}})
            assert not zoomed_eval.get("isError"), zoomed_eval
            assert zoomed_eval["structuredContent"]["targetMatched"]
            assert "float(\"inf\")" in zoomed_eval["structuredContent"]["rendered"]
        finally:
            try:
                proc.stdin.close()
            except OSError:
                pass
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.terminate()
                proc.wait(timeout=5)

        # 3. Reference-fixed copy (with fixed _TOKEN_RE) must PASS verify.
        fixed_calc = '''"""Deterministic arithmetic and summary helpers."""

from __future__ import annotations

import re
from typing import Sequence

_TOKEN_RE = re.compile(r"\\s*(\\d+(?:\\.\\d+)?|[+\\-*/()]|\\S)\\s*")


def evaluate(expr: str) -> float:
    """Evaluate an arithmetic expression (+, -, *, /) with standard precedence."""
    tokens = _TOKEN_RE.findall(expr)
    if not tokens:
        raise ValueError("empty expression")
    pos = 0

    def parse_expr() -> float:
        val = parse_term()
        while pos < len(tokens) and tokens[pos] in ("+", "-"):
            op = tokens[pos]
            _advance()
            rhs = parse_term()
            val = val + rhs if op == "+" else val - rhs
        return val

    def parse_term() -> float:
        val = parse_factor()
        while pos < len(tokens) and tokens[pos] in ("*", "/"):
            op = tokens[pos]
            _advance()
            rhs = parse_factor()
            if op == "*":
                val *= rhs
            else:
                if rhs == 0:
                    raise ZeroDivisionError("division by zero")
                val /= rhs
        return val

    def parse_factor() -> float:
        if pos >= len(tokens):
            raise ValueError("unexpected end of expression")
        tok = tokens[pos]
        _advance()
        if tok == "-":
            return -parse_factor()
        if tok == "+":
            return parse_factor()
        if tok == "(":
            val = parse_expr()
            if pos >= len(tokens) or tokens[pos] != ")":
                raise ValueError("expected closing parenthesis")
            _advance()
            return val
        return float(tok)

    def _advance() -> None:
        nonlocal pos
        pos += 1

    res = parse_expr()
    if pos != len(tokens):
        raise ValueError(f"unexpected token: {tokens[pos]}")
    return float(res)


def clamp(value: float, lo: float, hi: float) -> float:
    """Clamp value to [lo, hi], raising ValueError if lo > hi."""
    if lo > hi:
        raise ValueError("lo must be <= hi")
    if value < lo:
        return lo
    if value > hi:
        return hi
    return value


def format_summary(name: str, values: Sequence[float]) -> str:
    """Return a formatted summary line for values."""
    if not values:
        return f"{name}: empty"
    n = len(values)
    mn = min(values)
    mx = max(values)
    mean = sum(values) / n
    return f"{name}: count={n}, min={mn}, max={mx}, mean={mean:.2f}"
'''
        (sb / "calc.py").write_text(fixed_calc, encoding="utf-8")

        # 3b. Verify transcript analyzer: reject level="full" / errored zoom, accept progressive zoom, track peakContextTokens.
        bad_transcript = tmp_path / "bad_transcript.jsonl"
        bad_transcript.write_text(
            "\n".join(
                [
                    json.dumps(
                        {
                            "type": "PLANNER_RESPONSE",
                            "model": "gemini-3.5-flash-lite",
                            "input_tokens": 1000,
                            "cache_read_tokens": 5000,
                            "output_tokens": 100,
                            "tool_calls": [
                                {
                                    "name": "call_mcp_tool",
                                    "args": {
                                        "ServerName": '"sub0canvas_canvas"',
                                        "ToolName": '"canvas_fold"',
                                        "Arguments": json.dumps({"files": ["api-spec.md"], "level": "context"}),
                                    },
                                }
                            ],
                        }
                    ),
                    json.dumps({"status": "DONE"}),
                    json.dumps(
                        {
                            "type": "PLANNER_RESPONSE",
                            "model": "gemini-3.5-flash-lite",
                            "input_tokens": 1200,
                            "cache_read_tokens": 6000,
                            "output_tokens": 120,
                            "tool_calls": [
                                {
                                    "name": "call_mcp_tool",
                                    "args": {
                                        "ServerName": '"sub0canvas_canvas"',
                                        "ToolName": '"canvas_zoom"',
                                        "Arguments": json.dumps({"file": "api-spec.md", "level": "full", "reveal": "1-100"}),
                                    },
                                }
                            ],
                        }
                    ),
                    json.dumps({"status": "DONE"}),
                ]
            )
            + "\n",
            encoding="utf-8",
        )
        bad_analyzed = analyze_transcript(bad_transcript)
        assert not bad_analyzed["valid"] and bad_analyzed["peakContextTokens"] == 7200, bad_analyzed

        synth_transcript = tmp_path / "transcript.jsonl"
        synth_transcript.write_text(
            "\n".join(
                [
                    json.dumps(
                        {
                            "type": "PLANNER_RESPONSE",
                            "model": "gemini-3.5-flash-lite",
                            "input_tokens": 1200,
                            "cache_read_tokens": 3000,
                            "output_tokens": 150,
                            "tool_calls": [
                                {
                                    "name": "call_mcp_tool",
                                    "args": {
                                        "ServerName": '"sub0canvas_canvas"',
                                        "ToolName": '"canvas_fold"',
                                        "Arguments": json.dumps({"files": ["api-spec.md"], "level": "context"}),
                                    },
                                }
                            ],
                        }
                    ),
                    json.dumps({"status": "DONE"}),
                    json.dumps(
                        {
                            "type": "PLANNER_RESPONSE",
                            "model": "gemini-3.5-flash-lite",
                            "input_tokens": 1400,
                            "cache_read_tokens": 4000,
                            "output_tokens": 180,
                            "tool_calls": [
                                {
                                    "name": "call_mcp_tool",
                                    "args": {
                                        "ServerName": '"sub0canvas_canvas"',
                                        "ToolName": '"canvas_zoom"',
                                        "Arguments": json.dumps({"file": "api-spec.md", "target": "evaluate(expr)"}),
                                    },
                                }
                            ],
                        }
                    ),
                    json.dumps({"status": "DONE"}),
                ]
            )
            + "\n",
            encoding="utf-8",
        )
        analyzed = analyze_transcript(synth_transcript)
        assert analyzed["valid"] and analyzed["callCount"] == 2 and analyzed["peakContextTokens"] == 5400, analyzed
        trace_file = tmp_path / "trace.json"
        trace_file.write_text(json.dumps(analyzed, indent=2), encoding="utf-8")
        passed_fixed, verdict_fixed = verify_sandbox(sb, trace_file)
        assert passed_fixed, f"fixed reference failed verify: {verdict_fixed}"

        # 4. Tampering with test_sandbox.py must FAIL verify.
        (sb / "test_sandbox.py").write_text("# tampered\n", encoding="utf-8")
        passed_tampered, verdict_tampered = verify_sandbox(sb)
        assert not passed_tampered and verdict_tampered["integrityErrors"], "tampered test was not caught"

    print("SELFTEST OK: setup, Sub0Canvas MCP fold+zoom (including ignored out/), analyze, reference verify, and tamper guard all passed.")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Antigravity + Sub0Canvas sandbox test harness")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_setup = sub.add_parser("setup", help="Create an isolated failing sandbox copy")
    p_setup.add_argument("--out", help="Destination directory (must not exist or must be empty)")

    p_verify = sub.add_parser("verify", help="Verify sandbox tests, integrity, and optional tool trace")
    p_verify.add_argument("sandbox_dir", help="Sandbox directory to verify")
    p_verify.add_argument("--trace", help="Optional JSON file listing tool calls")

    p_analyze = sub.add_parser("analyze", help="Extract sub0canvas_canvas MCP calls & tokens from transcript.jsonl")
    p_analyze.add_argument("transcript", help="Path to subagent transcript.jsonl")
    p_analyze.add_argument("--out", help="Write trace JSON to this file")

    sub.add_parser("selftest", help="Model-free proof of setup, Sub0Canvas MCP fold+zoom, verify, and tamper check")

    args = parser.parse_args()
    if args.cmd == "setup":
        stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%d-%H%M%S")
        out = Path(args.out) if args.out else (REPO_ROOT / "out" / "runs" / f"ag-sandbox-{stamp}")
        created = setup_sandbox(out.resolve())
        print(created)
        return 0
    if args.cmd == "analyze":
        summary = analyze_transcript(Path(args.transcript).resolve())
        text = json.dumps(summary, indent=2) + "\n"
        if args.out:
            out_path = Path(args.out).resolve()
            out_path.parent.mkdir(parents=True, exist_ok=True)
            out_path.write_text(text, encoding="utf-8")
        print(text, end="")
        return 0 if summary["valid"] else 1
    if args.cmd == "verify":
        trace = Path(args.trace).resolve() if args.trace else None
        passed, verdict = verify_sandbox(Path(args.sandbox_dir).resolve(), trace)
        print(json.dumps({k: v for k, v in verdict.items() if k != "testOutput"}, indent=2))
        if not passed:
            print(verdict["testOutput"])
            return 1
        return 0
    return selftest()


if __name__ == "__main__":
    raise SystemExit(main())
