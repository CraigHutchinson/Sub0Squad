#!/usr/bin/env python3
"""Run a paired Control/Canvas shootout of any registered scenario with an installed Claude Code CLI.

Scenarios: order-ledger (single-file or multi-file), report-pipeline (multi-file) and
helper-composition (spread or shared). Same fixtures, workers, integrity checks and verifiers as the other
runners; only command construction and telemetry parsing differ. Each arm has three
concurrent workers sharing a fresh ledger sandbox, Control first. Control gets
Read and Edit only (the read_file/edit_file pair of the Antigravity arms);
Canvas gets no built-in tool, only the sub0canvas MCP server. Both arms run
with the same permission policy, no user settings, no skills and no auto-memory,
so the arms differ in the tool surface alone.

Usage comes from the CLI's own stream-json events: one entry per assistant
message id, summed. Cached input is reported separately and is included in
"input" for comparability with the Codex and Antigravity tables.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import datetime
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import canvas_prompts
import codex_ledger_shootout as base
import fixture_identity
import ledger_harness
import multi_agent_harness
import scale_scenario
import cli_identity
import scenario_spec

ARMS = base.ARMS


PIPELINE_TASKS = (("normalize", "normalize_records"), ("stats", "compute_stats"), ("render", "render_report"))
STAGE_FILES = {
    "validate_order_lines": "stage_validate.py", "PricingEngine.price_order": "stage_pricing.py", "build_shipment_manifest": "stage_manifest.py",
    "normalize_records": "part_normalize.py", "compute_stats": "part_stats.py", "render_report": "part_render.py",
}
SPECS = scenario_spec.discover()
DEFAULT_LAYOUT = {"order-ledger": "single-file", "report-pipeline": "multi-file", "helper-composition": "spread", **{k: v.layout for k, v in SPECS.items()}}
LAYOUTS = {"order-ledger": ("single-file", "multi-file"), "report-pipeline": ("multi-file",), "helper-composition": ("spread", "shared"),
           **{k: (v.layout,) for k, v in SPECS.items()}}


def tasks(args: argparse.Namespace) -> tuple[tuple[str, str], ...]:
    """(worker, assigned definition) per concurrent worker for the chosen scenario."""
    if args.scenario in SPECS:
        return tuple((worker, target) for worker, target, _ in SPECS[args.scenario].tasks)
    if args.scenario == "helper-composition":
        return tuple((f"w{t['id'] + 1}", t["name"]) for t in args.fixture["targets"])
    return PIPELINE_TASKS if args.scenario == "report-pipeline" else base.TASKS


def target_file(args: argparse.Namespace, target: str) -> str:
    """The file a worker edits: one shared file in single-file layouts, otherwise its stage file."""
    if args.scenario in SPECS:
        return next(file for _, name, file in SPECS[args.scenario].tasks if name == target)
    if args.scenario == "helper-composition":
        return next(t for t in args.fixture["targets"] if t["name"] == target)["file"]
    if args.layout == "single-file":
        return "ledger.py"
    return STAGE_FILES[target]


def render_prompt(args: argparse.Namespace, arm: str, root: Path, worker: str, target: str) -> str:
    if args.scenario in SPECS:
        spec, file = SPECS[args.scenario], target_file(args, target)
        clause, include_workspace = canvas_prompts._claude_tool_clause(
            arm, root, worker, target, args.canvas_profile, prefold_text=None, target_file=file, design_file=spec.design_file)
        return scenario_spec.render_assignment(spec, root, target, file, include_workspace=include_workspace) + clause
    if args.scenario == "helper-composition":
        info = next(t for t in args.fixture["targets"] if t["name"] == target)
        clause, include_workspace = canvas_prompts._claude_tool_clause(
            arm, root, worker, target, args.canvas_profile, prefold_text=None, target_file=info["file"])
        return scale_scenario.render_assignment(root, info, include_workspace=include_workspace) + clause
    pipeline = args.scenario == "report-pipeline"
    return canvas_prompts.render_canvas_prompt(
        "claude", arm, root, worker, target, profile=args.canvas_profile, mode=args.layout, target_file=target_file(args, target),
        scenario="pipeline" if pipeline else "ledger", design_file="spec.md" if pipeline else "design.md")


def summarize_stream(path: Path) -> dict:
    """Usage, tool calls and completion state from one worker's stream-json log."""
    requests: dict[str, dict] = {}
    calls: dict[str, dict] = {}
    result: dict | None = None
    session_id = None
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        try:
            event = json.loads(line)
        except ValueError:
            continue
        kind = event.get("type")
        if kind == "system" and event.get("subtype") == "init":
            session_id = event.get("session_id")
        elif kind == "assistant":
            message = event.get("message", {})
            usage = message.get("usage")
            if usage and message.get("id"):
                requests[message["id"]] = usage  # repeated per content block; last wins
            for block in message.get("content", []):
                if block.get("type") == "tool_use":
                    calls[block["id"]] = {"name": block["name"], "failed": None}
        elif kind == "user":
            content = event.get("message", {}).get("content")
            for block in content if isinstance(content, list) else []:
                if block.get("type") == "tool_result" and block.get("tool_use_id") in calls:
                    calls[block["tool_use_id"]]["failed"] = bool(block.get("is_error"))
        elif kind == "result":
            result = event
    fields = ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens", "output_tokens")
    # Per-message usage in the stream carries interim output counts; the result event holds the final totals.
    final = (result or {}).get("usage") or {}
    totals = {name: int(final[name]) if name in final else sum(int(u.get(name) or 0) for u in requests.values()) for name in fields}
    per_request = [
        int(u.get("input_tokens") or 0) + int(u.get("cache_creation_input_tokens") or 0) + int(u.get("cache_read_input_tokens") or 0)
        for u in requests.values()
    ]
    total_input = totals["input_tokens"] + totals["cache_creation_input_tokens"] + totals["cache_read_input_tokens"]
    complete = bool(result) and result.get("subtype") == "success" and not result.get("is_error")
    by_server = {"mcp": 0, "native": 0}
    for call in calls.values():
        by_server["mcp" if call["name"].startswith("mcp__") else "native"] += 1
    return {
        "session_id": session_id,
        "requests": len(requests),
        "input_tokens": total_input,
        "uncached_input_tokens": totals["input_tokens"] + totals["cache_creation_input_tokens"],
        "cache_read_input_tokens": totals["cache_read_input_tokens"],
        "cache_creation_input_tokens": totals["cache_creation_input_tokens"],
        "output_tokens": totals["output_tokens"],
        "peak_request_input_tokens": max(per_request, default=0),
        "turns": result.get("num_turns") if result else None,
        "cost_usd": result.get("total_cost_usd") if result else None,
        "tool_calls": len(calls),
        "tool_failures": sum(1 for c in calls.values() if c["failed"]),
        "unanswered_tool_calls": sum(1 for c in calls.values() if c["failed"] is None),
        "mcp_calls": by_server["mcp"],
        "native_calls": by_server["native"],
        "tool_names": sorted({c["name"] for c in calls.values()}),
        "complete": complete,
    }


def aggregate(workers: list[dict]) -> dict:
    keys = ("requests", "input_tokens", "uncached_input_tokens", "cache_read_input_tokens", "cache_creation_input_tokens",
            "output_tokens", "turns", "tool_calls", "tool_failures", "mcp_calls", "native_calls")
    out = {k: sum(w["usage"][k] or 0 for w in workers) for k in keys}
    costs = [w["usage"]["cost_usd"] for w in workers]
    out["cost_usd"] = round(sum(costs), 6) if all(c is not None for c in costs) else None
    out["peak_request_input_tokens"] = max(w["usage"]["peak_request_input_tokens"] for w in workers)
    out["complete"] = all(w["usage"]["complete"] for w in workers)
    return out


def mcp_config(args: argparse.Namespace, root: Path) -> dict:
    env = {
        "SUB0CANVAS_EXE": str(args.canvas_exe),
        "PYTHONDONTWRITEBYTECODE": "1",
    }
    # neutral leaves the server's own defaults in force, so a change of default is measured as it ships
    if args.server_tools:
        env["SUB0CANVAS_MCP_TOOLS"] = args.server_tools
    if args.canvas_profile != "neutral":
        env["SUB0CANVAS_MCP_COMPACT_RESPONSES"] = "text" if args.canvas_profile == "targeted-text" else "0"
    if args.canvas_profile == "targeted-text":
        env["SUB0CANVAS_WORKSPACE"] = str(root)
    if args.runtime_dir:  # the CLI's own compiler runtime must win over any other libstdc++ on PATH
        env["PATH"] = str(args.runtime_dir) + os.pathsep + os.environ.get("PATH", "")
    return {"mcpServers": {"sub0canvas": {"command": sys.executable, "args": [str(args.mcp_script)], "env": env}}}


def command(args: argparse.Namespace, arm: str, config_path: Path | None, prompt: str) -> list[str]:
    argv = [
        str(args.claude), "-p", "--model", args.model, "--effort", args.effort,
        "--output-format", "stream-json", "--verbose", "--no-session-persistence",
        "--setting-sources", "project", "--disable-slash-commands", "--permission-mode", "acceptEdits", "--strict-mcp-config",
    ]
    if arm == "control":
        tools = getattr(args, "control_tools", None) or "Read,Edit"
        argv += ["--tools", tools, "--allowedTools", *tools.split(",")]
    else:
        argv += ["--tools", "", "--mcp-config", str(config_path), "--allowedTools", "mcp__sub0canvas__*"]
    return [*argv, "--", prompt]


def kill_tree(process: subprocess.Popen) -> None:
    if os.name == "nt":
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True, check=False)
    else:
        process.kill()


def run_worker(args: argparse.Namespace, arm: str, root: Path, worker: str, target: str) -> dict:
    log_dir = args.out / arm / worker
    log_dir.mkdir()
    prompt = render_prompt(args, arm, root, worker, target)
    config_path = None
    if arm == "canvas":
        config_path = log_dir / "mcp.json"
        base.write_json(config_path, mcp_config(args, root))
    argv = command(args, arm, config_path, prompt)
    (log_dir / "prompt.txt").write_text(prompt, encoding="utf-8")
    base.write_json(log_dir / "argv.json", argv)
    env = {**os.environ, "CLAUDE_CODE_DISABLE_AUTO_MEMORY": "1", "DISABLE_AUTOUPDATER": "1", "PYTHONDONTWRITEBYTECODE": "1"}
    stdout_path, stderr_path = log_dir / "stdout.jsonl", log_dir / "stderr.txt"
    started = time.monotonic()
    timed_out, launch_error, exit_code = False, None, None
    with stdout_path.open("wb") as out, stderr_path.open("wb") as err:
        try:
            process = subprocess.Popen(argv, cwd=root, env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=err)
            try:
                exit_code = process.wait(timeout=args.timeout)
            except subprocess.TimeoutExpired:
                timed_out = True
                kill_tree(process)
                exit_code = process.wait()
        except OSError as exc:
            launch_error = str(exc)
    usage = summarize_stream(stdout_path)
    summary = {
        "worker": worker, "target": target, "exit_code": exit_code, "timed_out": timed_out, "launch_error": launch_error,
        "wall_seconds": round(time.monotonic() - started, 3), "usage": usage,
    }
    base.write_json(log_dir / "result.json", summary)
    return summary


def judge_ledger(root: Path, initial_hashes: dict[str, str], unassigned_source: list[str]) -> tuple[list[str], dict]:
    protected = [
        name for name, digest in initial_hashes.items()
        if name != "ledger.py" and ((root / name).is_symlink() or not (root / name).is_file() or base.sha256(root / name) != digest)
    ]
    try:
        ledger = root / "ledger.py"
        if ledger.is_symlink() or not ledger.is_file() or base.unassigned_ledger_source(ledger) != unassigned_source:
            protected.append("ledger.py: outside assigned definitions")
    except (OSError, SyntaxError, ValueError) as exc:
        protected.append(f"ledger.py: could not check assigned definitions: {exc}")
    stray = sorted(p.name for p in root.iterdir() if p.name not in initial_hashes and p.name not in ("__pycache__", ".sub0canvas-lock"))
    if protected or stray:
        verdict = {"passed": False, "verification_skipped": "workspace integrity check failed", "strayFiles": stray}
    else:
        try:
            with tempfile.TemporaryDirectory(prefix="verify-", dir=root.parent) as scratch:
                for name in initial_hashes:
                    shutil.copyfile(root / name, Path(scratch) / name)
                _, verdict = ledger_harness.verify_sandbox(Path(scratch))
        except (OSError, ValueError, subprocess.SubprocessError, SystemExit) as exc:
            verdict = {"passed": False, "verification_error": str(exc)}
    return protected, verdict


def judge_stage_files(args: argparse.Namespace, root: Path, initial_hashes: dict[str, str]) -> tuple[list[str], dict]:
    """Multi-file layouts: only the assigned stage files may differ, nothing else may be added, and the oracle passes on a copy."""
    assigned = {target_file(args, target) for _, target in tasks(args)}
    protected = [n for n, digest in initial_hashes.items()
                 if n not in assigned and ((root / n).is_symlink() or not (root / n).is_file() or base.sha256(root / n) != digest)]
    stray = sorted(p.name for p in root.iterdir() if p.name not in initial_hashes and p.name not in ("__pycache__", ".sub0canvas-lock"))
    if protected or stray:
        return protected, {"passed": False, "verification_skipped": "workspace integrity check failed", "strayFiles": stray}
    if args.scenario in SPECS:
        verify = lambda scratch: scenario_spec.verify_sandbox(SPECS[args.scenario], scratch)
    else:
        verify = ledger_harness.verify_sandbox if args.scenario == "order-ledger" else multi_agent_harness.verify_sandbox
    try:
        with tempfile.TemporaryDirectory(prefix="verify-", dir=root.parent) as scratch:
            for name in initial_hashes:
                shutil.copyfile(root / name, Path(scratch) / name)
            _, verdict = verify(Path(scratch))
    except (OSError, ValueError, subprocess.SubprocessError, SystemExit) as exc:
        verdict = {"passed": False, "verification_error": str(exc)}
    return protected, verdict


def run_arm(args: argparse.Namespace, arm: str, root: Path, initial_hashes: dict[str, str], unassigned_source: list[str]) -> dict:
    if base.fixture_hashes(root) != initial_hashes:
        raise RuntimeError(f"{arm} fixture changed before its workers started")
    print(f"Starting {arm} arm", flush=True)
    started = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(tasks(args))) as pool:
        workers = [job.result() for job in [pool.submit(run_worker, args, arm, root, *task) for task in tasks(args)]]
    wall = round(time.monotonic() - started, 3)
    if args.scenario == "helper-composition":
        _, verdict = scale_scenario.verify_sandbox(root, args.scale, args.seed, args.layout)
        protected = list(verdict["integrityErrors"])
    elif args.layout == "single-file":
        protected, verdict = judge_ledger(root, initial_hashes, unassigned_source)
    else:
        protected, verdict = judge_stage_files(args, root, initial_hashes)
    base.write_json(root.parent / "verdict.json", verdict)
    result = {
        "wall_seconds": wall,
        "workers": workers,
        "verdict": verdict,
        "protected_changes": protected,
        "usage": aggregate(workers),
        "unexpected_native_workers": [w["worker"] for w in workers if arm == "canvas" and w["usage"]["native_calls"]],
        "unexpected_mcp_workers": [w["worker"] for w in workers if arm == "control" and w["usage"]["mcp_calls"]],
        "passed": bool(verdict.get("passed")) and not protected and all(
            w["exit_code"] == 0 and not w["timed_out"] and w["usage"]["complete"] for w in workers
        ),
    }
    base.write_json(args.out / arm / "result.json", result)
    return result


def run_pair(args: argparse.Namespace) -> bool:
    cli_record = cli_identity.check(args.canvas_exe, args.mcp_script, args.runtime_dir, args.allow_stale_cli)
    args.out.mkdir(parents=True, exist_ok=False)
    version = subprocess.run([str(args.claude), "--version"], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30, check=False)
    helper = args.scenario == "helper-composition"
    if helper:
        args.fixture = scale_scenario.generate(args.scale, args.seed, args.layout)
        roots = {arm: scale_scenario.setup_sandbox(args.out / arm / "workspace", args.scale, args.seed, args.layout) for arm in ARMS}
    else:
        args.fixture = None
        if args.scenario in SPECS:
            roots = {arm: scenario_spec.setup_sandbox(SPECS[args.scenario], args.out / arm / "workspace") for arm in ARMS}
        else:
            harness = ledger_harness if args.scenario == "order-ledger" else multi_agent_harness
            roots = {arm: harness.setup_sandbox(args.out / arm / "workspace", args.layout) for arm in ARMS}
    hashes = {arm: base.fixture_hashes(root) for arm, root in roots.items()}
    if hashes["control"] != hashes["canvas"]:
        raise RuntimeError("The Control and Canvas fixtures differ before execution")
    unassigned = base.unassigned_ledger_source(roots["control"] / "ledger.py") if args.scenario == "order-ledger" and args.layout == "single-file" else []
    provenance = {
        "date": datetime.date.today().isoformat(),
        "scenario": args.scenario, "scenario_id": scale_scenario.scenario_id(args.scale, args.seed, args.layout) if helper else f"{args.scenario}+{args.layout}",
        "layout": args.layout, "params": f"scale={args.scale};seed={args.seed}" if helper else "",
        "fixture_sha256": fixture_identity.tree_sha256(roots["control"]), "fixture_eol": fixture_identity.eol_of(roots["control"]),
        "scale": args.scale if helper else None, "seed": args.seed if helper else None,
        "fixture_size": scale_scenario.describe(args.scale, args.seed, args.layout) if helper else None, "model": args.model, "effort": args.effort,
        "claude_version": version.stdout.strip(), "python_version": sys.version, "platform": platform.platform(),
        "canvas_cli": cli_record, "canvas_profile": args.canvas_profile, "server_tools": args.server_tools,
        "permission": f"acceptEdits; control tools {args.control_tools}; canvas tools none plus mcp__sub0canvas__*",
        "isolation": "setting-sources project, no slash commands/skills, auto-memory off, strict MCP config",
        "canvas_mcp_repository": base.git_metadata(args.mcp_script.resolve().parent),
        "runner_repository": base.git_metadata(Path(__file__).resolve().parent),
        "sources": {n: {"path": str(p), "sha256": base.sha256(p)} for n, p in
                    {"runner": Path(__file__).resolve(), "mcp_script": args.mcp_script, "canvas_exe": args.canvas_exe}.items()},
        "workspace_sources": hashes, "execution_order": ARMS, "worker_count": len(tasks(args)), "trials_per_arm": 1,
        "worker_timeout_seconds": args.timeout,
        "usage_source": "result event usage totals; per-request peak from stream assistant messages; total_cost_usd from the result event",
    }
    base.write_json(args.out / "provenance.json", provenance)
    results = {arm: run_arm(args, arm, roots[arm], hashes[arm], unassigned) for arm in ARMS}
    parity_key = {"order-ledger": "manifestOutput", "report-pipeline": "reportOutput"}.get(args.scenario)
    outputs = [r["verdict"].get(parity_key) for r in results.values()] if parity_key else None
    parity = True if outputs is None else outputs[0] is not None and outputs[0] == outputs[1]
    passed = parity and all(r["passed"] for r in results.values()) and not results["canvas"]["unexpected_native_workers"]
    ctl, cvs = results["control"]["usage"], results["canvas"]["usage"]
    delta = lambda key: round(100.0 * (cvs[key] - ctl[key]) / ctl[key], 1) if ctl[key] else None
    summary = {
        "passed": passed, "manifest_parity": parity,
        "canvas_vs_control_pct": {k: delta(k) for k in ("input_tokens", "uncached_input_tokens", "output_tokens", "requests", "peak_request_input_tokens")},
        "arms": results,
    }
    base.write_json(args.out / "result.json", summary)
    print(json.dumps({"passed": passed, "parity": parity, "control": ctl, "canvas": cvs, "canvas_vs_control_pct": summary["canvas_vs_control_pct"]}, indent=2))
    return passed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    run = commands.add_parser("run", help="Submit six worker sessions to the requested model")
    run.add_argument("--out", required=True, type=Path, help="New output directory")
    run.add_argument("--claude", default=shutil.which("claude"), type=Path, help="Installed Claude Code CLI")
    run.add_argument("--model", default="claude-haiku-5-5")
    run.add_argument("--effort", default="low", choices=("low", "medium", "high", "xhigh", "max"))
    run.add_argument("--mcp-script", required=True, type=Path, help="Local sub0canvas_mcp.py")
    run.add_argument("--canvas-exe", required=True, type=Path, help="Built Sub0Canvas executable")
    run.add_argument("--runtime-dir", type=Path, default=None, help="Directory of the CLI's runtime DLLs, put first on PATH for the MCP server (Windows: MSYS2 ucrt64/bin)")
    run.add_argument("--allow-stale-cli", action="store_true", help="Run although a CLI source is newer than the executable; recorded in provenance")
    run.add_argument("--timeout", type=float, default=360, help="Per-worker timeout in seconds")
    run.add_argument("--scenario", choices=tuple(LAYOUTS), default="order-ledger", help="Scenario slug from scenarios/registry.json")
    run.add_argument("--scale", type=int, default=4, help="helper-composition size: 4 * scale modules")
    run.add_argument("--seed", type=int, default=1, help="helper-composition generator seed")
    run.add_argument("--layout", choices=("single-file", "multi-file", "spread", "shared"), default=None, help="Fixture layout; default per scenario (order-ledger single-file, report-pipeline multi-file, helper-composition spread)")
    run.add_argument("--canvas-profile", choices=("neutral", "targeted", "targeted-text"), default="neutral")
    run.add_argument("--server-tools", default=None, help="SUB0CANVAS_MCP_TOOLS for the Canvas arm: core, default, all or a comma list (server default when omitted)")
    run.add_argument("--control-tools", default=None, help="Control's built-in tools; default Read,Edit (file-named scenarios) or Read,Edit,Grep,Glob (helper-composition, which needs search)")
    args = parser.parse_args()
    args.layout = args.layout or DEFAULT_LAYOUT[args.scenario]
    if args.layout not in LAYOUTS[args.scenario]:
        run.error(f"{args.scenario} supports layouts {', '.join(LAYOUTS[args.scenario])}, not {args.layout}")
    args.control_tools = args.control_tools or ("Read,Edit,Grep,Glob" if args.scenario == "helper-composition" else "Read,Edit")
    if args.out.exists():
        run.error(f"output already exists: {args.out}")
    args.out = args.out.resolve()
    for name in ("claude", "mcp_script", "canvas_exe"):
        path = getattr(args, name)
        if path is None or not Path(path).expanduser().is_file():
            run.error(f"--{name.replace('_', '-')} must be a readable file: {path}")
        setattr(args, name, Path(path).expanduser().absolute())
    try:
        return 0 if run_pair(args) else 1
    except (OSError, subprocess.SubprocessError, RuntimeError) as exc:
        parser.exit(1, f"error: {exc}\n")


if __name__ == "__main__":
    sys.exit(main())
