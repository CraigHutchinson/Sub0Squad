#!/usr/bin/env python3
"""Run the S2 single-file Control/Canvas pair with an installed Codex CLI.

On POSIX, use the explicit `run` subcommand to submit both arms to the requested model.
Each arm has three concurrent workers sharing a fresh ledger sandbox. Arms run
in Control, Canvas order. Prompts, process streams, verdicts, and metrics remain
in the new output directory. Codex persists the synthetic worker sessions in
its session store. The runner extracts only token usage from those rollouts.
The reported peak is the maximum input tokens on a single request, excluding
that request's output. Cached input is included in the reported input total.
Both arms use Codex automatic approval review. Turn usage may exclude tokens
from independent approval-review requests.
Verification imports the generated Python using the local fixture harness.

By default, sibling run directories can supply an identical, verified, fully
measured control baseline. Use --fresh-control to measure both arms again.
Earlier runs without a recorded environment fingerprint are ineligible.
"""

from __future__ import annotations

import argparse
import ast
import concurrent.futures
import hashlib
import json
import math
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import time
import uuid
from pathlib import Path

import codex_rollout_metrics
import shootout
import ledger_harness
import shootout_engine


TASKS = (
    ("validate", "validate_order_lines"),
    ("price", "PricingEngine.price_order"),
    ("manifest", "build_shipment_manifest"),
)
ARMS = ("control", "canvas")
USAGE_FIELDS = ("input_tokens", "cached_input_tokens", "output_tokens", "reasoning_output_tokens")
CACHE_WRITE_FIELD = "cache_write_input_tokens"
# Bump when the control execution, verification, or telemetry contract changes.
CONTROL_PROTOCOL = "s2-codex-control-v1"
CONTROL_MANIFEST = "control-baseline.json"


def write_json(path: Path, value: object) -> None:
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def fixture_hashes(root: Path) -> dict[str, str]:
    return {path.name: sha256(path) for path in sorted(root.iterdir()) if path.is_file()}


def summarize_usage(path: Path) -> dict:
    turns = []
    thread_ids = []
    diagnostics = []
    mcp_calls = []
    native_calls = []
    delegation_calls = []
    failed = False
    with path.open("rb") as stream:
        for lineno, line in enumerate(stream, 1):
            if not line.strip():
                continue
            try:
                event = json.loads(line)
            except (ValueError, UnicodeError):
                diagnostics.append({"line": lineno, "kind": "invalid_json"})
                failed = True
                continue
            if not isinstance(event, dict) or not isinstance(event.get("type"), str):
                diagnostics.append({"line": lineno, "kind": "invalid_event"})
                failed = True
                continue
            kind = event["type"]
            if kind == "thread.started":
                thread_ids.append(event.get("thread_id"))
            if kind in ("error", "turn.failed"):
                diagnostics.append({"line": lineno, "kind": kind, "event": event})
                failed = True
            if kind == "item.completed":
                item = event.get("item")
                if isinstance(item, dict) and item.get("type") == "mcp_tool_call":
                    result = item.get("result")
                    status = item.get("status")
                    result_is_error = isinstance(result, dict) and (
                        result.get("isError") is True or result.get("is_error") is True
                    )
                    mcp_calls.append({
                        "line": lineno,
                        "server": item.get("server"),
                        "tool": item.get("tool"),
                        "status": status,
                        "arguments": item.get("arguments"),
                        "error": item.get("error"),
                        "result_present": isinstance(result, dict),
                        "result_is_error": result_is_error,
                        "result_error": result if isinstance(result, dict) and (
                            status != "completed" or result_is_error
                        ) else None,
                    })
                if isinstance(item, dict) and item.get("type") in ("command_execution", "file_change"):
                    native_calls.append({
                        "line": lineno,
                        "type": item["type"],
                        "status": item.get("status"),
                        "exit_code": item.get("exit_code"),
                        "command": item.get("command"),
                        "changes": item.get("changes"),
                    })
                if isinstance(item, dict) and item.get("type") == "collab_tool_call":
                    delegation_calls.append({"line": lineno, "status": item.get("status"), "tool": item.get("tool")})
            if kind != "turn.completed":
                continue
            usage = event.get("usage")
            counts = {}
            for field in (*USAGE_FIELDS, CACHE_WRITE_FIELD):
                value = usage.get(field) if isinstance(usage, dict) else None
                counts[field] = value if type(value) is int and value >= 0 else None
                if counts[field] is None and (field in USAGE_FIELDS or value is not None):
                    diagnostics.append({"line": lineno, "kind": "missing_or_invalid_usage", "field": field})
            if (
                counts["cached_input_tokens"] is not None and counts["input_tokens"] is not None
                and counts["cached_input_tokens"] > counts["input_tokens"]
            ):
                counts["cached_input_tokens"] = None
                diagnostics.append({"line": lineno, "kind": "cached_input_exceeds_input"})
            turns.append({"line": lineno, **counts})
    if not turns:
        diagnostics.append({"kind": "missing_completed_turn"})
    return {
        "turns": turns,
        "thread_ids": thread_ids,
        "totals": aggregate_usage(turns),
        "event_stream_ok": bool(turns) and not failed,
        "diagnostics": diagnostics,
        "mcp_calls": mcp_calls,
        "native_calls": native_calls,
        "delegation_calls": delegation_calls,
    }


def aggregate_usage(reports: list[dict]) -> dict:
    totals = {
        field: sum(report[field] for report in reports)
        if reports and all(report[field] is not None for report in reports) else None
        for field in (*USAGE_FIELDS, CACHE_WRITE_FIELD)
    }
    return {**totals, "complete": all(totals[field] is not None for field in USAGE_FIELDS)}


def rollout_usage(info: object) -> dict | None:
    if not isinstance(info, dict):
        return None
    counts = {}
    for field in (*USAGE_FIELDS, CACHE_WRITE_FIELD, "total_tokens"):
        value = info.get(field)
        if type(value) is int and value >= 0:
            counts[field] = value
        elif field in USAGE_FIELDS or value is not None:
            return None
    if counts["cached_input_tokens"] > counts["input_tokens"]:
        return None
    return counts


def summarize_rollout(sessions: Path, thread_ids: list, cli_totals: dict) -> dict:
    report = {
        "thread_id": None,
        "rollout_filename": None,
        "requests": [],
        "peak_request_input_tokens": None,
        "model_context_window": None,
        "complete": False,
        "diagnostics": [],
        "wrapper_metrics": None,
        "wrapper_metrics_diagnostic": None,
    }
    diagnostics = report["diagnostics"]
    if len(thread_ids) != 1 or not isinstance(thread_ids[0], str):
        diagnostics.append({"kind": "missing_or_ambiguous_thread_id"})
        return report
    thread_id = thread_ids[0]
    try:
        canonical_id = str(uuid.UUID(thread_id))
    except ValueError:
        canonical_id = None
    if thread_id != canonical_id:
        diagnostics.append({"kind": "invalid_thread_id"})
        return report
    report["thread_id"] = thread_id
    paths = list(sessions.glob(f"*/*/*/rollout-*-{thread_id}.jsonl"))
    if len(paths) != 1 or paths[0].is_symlink() or not paths[0].is_file():
        diagnostics.append({"kind": "missing_or_ambiguous_rollout"})
        return report
    rollout = paths[0]
    report["rollout_filename"] = rollout.name
    requests = report["requests"]
    previous = None
    matched_session = False
    try:
        with rollout.open("rb") as stream:
            for lineno, line in enumerate(stream, 1):
                if not line.strip():
                    continue
                try:
                    event = json.loads(line)
                except (ValueError, UnicodeError):
                    diagnostics.append({"line": lineno, "kind": "invalid_rollout_json"})
                    continue
                payload = event.get("payload") if isinstance(event, dict) else None
                if not matched_session:
                    if (
                        not isinstance(payload, dict) or event.get("type") != "session_meta"
                        or payload.get("id") != thread_id
                    ):
                        diagnostics.append({"kind": "rollout_thread_id_mismatch"})
                        return report
                    matched_session = True
                if (
                    not isinstance(payload, dict) or event.get("type") != "event_msg"
                    or payload.get("type") != "token_count"
                ):
                    continue
                info = payload.get("info")
                if info is None:
                    continue
                total = rollout_usage(info.get("total_token_usage")) if isinstance(info, dict) else None
                last = rollout_usage(info.get("last_token_usage")) if isinstance(info, dict) else None
                window = info.get("model_context_window") if isinstance(info, dict) else None
                if total is None or last is None or type(window) is not int or window <= 0:
                    diagnostics.append({"line": lineno, "kind": "missing_or_invalid_request_usage"})
                    continue
                if previous is not None and any(total[field] < previous[field] for field in USAGE_FIELDS):
                    diagnostics.append({"line": lineno, "kind": "nonmonotonic_rollout_usage"})
                    continue
                if total == previous:
                    if last != requests[-1]["last_token_usage"] or window != requests[-1]["model_context_window"]:
                        diagnostics.append({"line": lineno, "kind": "conflicting_duplicate_rollout_usage"})
                    continue
                requests.append({
                    "line": lineno,
                    "total_token_usage": total,
                    "last_token_usage": last,
                    "model_context_window": window,
                })
                previous = total
    except OSError:
        diagnostics.append({"kind": "unreadable_rollout"})
    if matched_session:
        try:
            report["wrapper_metrics"] = codex_rollout_metrics.extract_rollout_metrics(rollout, thread_id)
        except (OSError, TypeError, ValueError) as exc:
            # This auxiliary telemetry must not invalidate reconciled request counts.
            report["wrapper_metrics_diagnostic"] = type(exc).__name__
    if not requests:
        diagnostics.append({"kind": "missing_request_usage"})
        return report
    fields = (*USAGE_FIELDS, CACHE_WRITE_FIELD)
    differences = [
        field for field in fields
        if cli_totals.get(field) is not None and previous.get(field) != cli_totals[field]
    ]
    if differences:
        diagnostics.append({"kind": "turn_rollout_usage_mismatch", "fields": differences})
    if not cli_totals["complete"]:
        diagnostics.append({"kind": "incomplete_turn_usage"})
    windows = {request["model_context_window"] for request in requests}
    if len(windows) != 1:
        diagnostics.append({"kind": "inconsistent_model_context_window"})
    if not diagnostics:
        report["complete"] = True
        report["peak_request_input_tokens"] = max(request["last_token_usage"]["input_tokens"] for request in requests)
        report["model_context_window"] = next(iter(windows))
    return report


def render_prompt(arm: str, root: Path, worker: str, target: str, canvas_profile: str = "neutral") -> str:
    server_workspace = arm == "canvas" and canvas_profile == "targeted-text"
    tool_instruction = "Use ordinary file reading and editing tools."
    if arm == "canvas":
        tool_instruction = "Use only the canvas MCP tools to read and edit task files. "
        if server_workspace:
            tool_instruction += f"Use actor {worker}. The server is configured with this fixture's workspace."
        else:
            tool_instruction += f"Always pass workspaceRoot explicitly and use a distinct actor {worker}."
        if canvas_profile == "compact":
            tool_instruction += (
                " Discover only the Canvas tools you need by name. Read the relevant design heading and code "
                "section, using declarative batch reads when useful. When displaying a read result through a tool "
                "wrapper, emit only the text from result.content instead of the full response or structuredContent. "
                "Show the edit receipt or any error detail so you can verify the result."
            )
        elif canvas_profile in ("targeted", "targeted-text"):
            workspace_args = {} if server_workspace else {"workspaceRoot": str(root)}
            read_args = {
                **workspace_args,
                "actor": worker,
                "files": ["design.md", "ledger.py"],
                "open": [f"*#{target}"] if server_workspace else [f"design.md#{target}", f"ledger.py#{target}"],
                "level": "context",
                "isolated": True,
            }
            edit_args = {**workspace_args, "actor": worker, "file": "ledger.py", "target": target}
            tool_instruction += (
                " Start with one targeted read. In Codex's tool wrapper, call the already named tool directly "
                "without printing or searching the tool catalogue first. Use this call:\n"
                f"const r = await tools.mcp__canvas__canvas_fold({json.dumps(read_args)}); "
                "for (const item of r.content) if (item.type === 'text') text(item.text);\n"
                "After reading the contract, call tools.mcp__canvas__canvas_edit_section with "
                f"{json.dumps(edit_args)} and a content string containing the complete replacement definition. "
                "Print the text receipt. If the read or edit fails, inspect the error and recover as needed."
            )
    assignment = f"Implement only {target}" if server_workspace else f"In workspace {root}, implement only {target}"
    return (
        "You are one of three concurrent workers on an order ledger task. "
        f"{assignment} in ledger.py according to design.md, "
        "preserving all other code. Other workers are editing the other two functions in "
        "the same file. Do not modify their sections, test_ledger.py, design.md, or ledger_base.py. "
        "Do not run tests while the other workers are active. Work yourself without delegation. "
        "Do not inspect the reference harness or the other arm. "
        + tool_instruction
    )


def mcp_response_mode(args: argparse.Namespace) -> str:
    if args.canvas_profile == "targeted-text":
        return "text"
    return "1" if args.compact_mcp_responses else "0"


def command(args: argparse.Namespace, arm: str, root: Path, prompt: str) -> list[str]:
    argv = [
        str(args.codex), "exec", "--ignore-user-config", "--skip-git-repo-check",
        "--json", "--approve-for-me", "-m", args.model,
        "-c", f"model_reasoning_effort={json.dumps(args.reasoning_effort)}", "-C", str(root),
    ]
    if arm == "canvas":
        argv += [
            "-c", "mcp_servers.canvas.command=" + json.dumps(sys.executable, ensure_ascii=False),
            "-c", "mcp_servers.canvas.args=" + json.dumps([str(args.mcp_script)], ensure_ascii=False),
            "-c", "mcp_servers.canvas.env.SUB0CANVAS_EXE=" + json.dumps(str(args.canvas_exe), ensure_ascii=False),
            "-c", "mcp_servers.canvas.env.SUB0CANVAS_MCP_COMPACT_RESPONSES=" + json.dumps(
                mcp_response_mode(args)
            ),
            "-c", "mcp_servers.canvas.required=true",
        ]
        if args.canvas_profile == "targeted-text":
            argv += ["-c", "mcp_servers.canvas.env.SUB0CANVAS_WORKSPACE=" + json.dumps(str(root), ensure_ascii=False)]
    return [*argv, "--", prompt]


def run_worker(args: argparse.Namespace, arm: str, root: Path, worker: str, target: str) -> dict:
    log_dir = args.out / arm / worker
    log_dir.mkdir()
    prompt = render_prompt(arm, root, worker, target, args.canvas_profile)
    argv = command(args, arm, root, prompt)
    (log_dir / "prompt.txt").write_text(prompt, encoding="utf-8")
    write_json(log_dir / "argv.json", argv)
    stderr_path = log_dir / "stderr.txt"
    stdout_path = log_dir / "stdout.jsonl"
    process_result = shootout_engine.run_process(
        argv, cwd=root, stdout_path=stdout_path, stderr_path=stderr_path, timeout=args.timeout,
        env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"},
    )
    events = summarize_usage(stdout_path)
    if (
        process_result["launch_error"] or process_result["timed_out"] or process_result["exit_code"] != 0
        or not events["event_stream_ok"]
    ):
        events["totals"]["complete"] = False
    request_usage = summarize_rollout(args.sessions, events["thread_ids"], events["totals"])
    summary = {
        "worker": worker,
        "target": target,
        **process_result,
        "request_usage": request_usage,
        **events,
    }
    write_json(log_dir / "result.json", summary)
    return summary


def unassigned_ledger_source(path: Path) -> list[str]:
    """Erase assigned definitions by span, preserving all text outside them."""
    source = path.read_text(encoding="utf-8")
    tree = ast.parse(source, filename=str(path))
    definitions = {}
    for node in tree.body:
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
            definitions[node.name] = node
        if isinstance(node, ast.ClassDef):
            for child in node.body:
                if isinstance(child, (ast.FunctionDef, ast.AsyncFunctionDef)):
                    definitions[f"{node.name}.{child.name}"] = child
    lines = source.splitlines(keepends=True)
    spans = []
    for _, target in TASKS:
        node = definitions.get(target)
        if node is None or node.end_lineno is None:
            raise ValueError(f"missing assigned definition: {target}")
        spans.append((node.lineno - 1, node.end_lineno, target))
    for start, end, target in sorted(spans, reverse=True):
        lines[start:end] = [target]
    return lines


def mcp_failed(call: dict) -> bool:
    return call["status"] != "completed" or call["error"] is not None or call["result_is_error"]


def collate_mcp(workers: list[dict], entries: list[dict]) -> dict:
    """Use the Antigravity failure catalogue for observed Codex MCP outcomes."""
    counts = {}
    details = []
    for worker in workers:
        calls = worker["mcp_calls"]
        failed = [call for call in calls if mcp_failed(call)]
        counts[worker["worker"]] = {
            "calls": len(calls), "passes": len(calls) - len(failed), "fails": len(failed),
            "worker_completed": worker["event_stream_ok"] and worker["exit_code"] == 0,
        }
        for call in failed:
            error = call["error"] if call["error"] is not None else call.get("result_error")
            if error is None:
                error = f"MCP call status: {call['status']}"
            if not isinstance(error, str):
                error = json.dumps(error, ensure_ascii=False, sort_keys=True)
            details.append({
                "worker": worker["worker"], "server": call["server"], "tool": call["tool"],
                "line": call["line"], "id": shootout.classify_error(error, entries), "error": error,
            })
    return {
        **{key: sum(row[key] for row in counts.values()) for key in ("calls", "passes", "fails")},
        "trace_complete": bool(counts) and all(row["worker_completed"] for row in counts.values()),
        "workers": counts,
        "failDetails": details,
    }


def edit_matches(op: dict, root: Path, target: str) -> bool:
    selector = op.get("target")
    if not isinstance(selector, str):
        return False
    file = op.get("file")
    if "#" in selector:
        selected_file, selector = selector.split("#", 1)
        if file is not None and file != selected_file:
            return False
        file = selected_file
    return (
        selector == target and isinstance(file, str)
        and os.path.normpath(root / file) == str(root / "ledger.py")
    )


def audit_canvas_worker(worker: dict, root: Path, *, server_workspace: bool = False) -> dict:
    reads = []
    assigned_edits = []
    unattributed_writes = []
    for call in worker["mcp_calls"]:
        if call["server"] != "canvas" or mcp_failed(call):
            continue
        args = call["arguments"]
        tool = call["tool"]
        line = call["line"]
        default_root = str(root) if server_workspace else None
        valid_receipt = (
            isinstance(args, dict) and args.get("workspaceRoot", default_root) == str(root)
            and call["result_present"]
        )
        if tool in ("canvas_fold", "canvas_zoom") and valid_receipt:
            reads.append(line)
        if tool not in ("canvas_edit_section", "canvas_batch"):
            continue
        if not valid_receipt:
            unattributed_writes.append(line)
            continue
        if tool == "canvas_edit_section":
            operations = args.get("edits", [args])
            edits = operations
        else:
            operations = args.get("ops")
            if not isinstance(operations, list) or not all(isinstance(op, dict) for op in operations):
                unattributed_writes.append(line)
                continue
            if any(op.get("op") in ("fold", "zoom", "grep", "read_near") for op in operations):
                reads.append(line)
            edits = [op for op in operations if op.get("op") in ("edit", "append")]
        if not isinstance(edits, list) or not all(isinstance(op, dict) for op in edits):
            unattributed_writes.append(line)
            continue
        for op in edits:
            if op.get("op") != "append" and edit_matches(op, root, worker["target"]):
                assigned_edits.append(line)
            else:
                unattributed_writes.append(line)
    return {"read_lines": reads, "assigned_edit_lines": assigned_edits, "unattributed_write_lines": unattributed_writes}


def run_arm(
    args: argparse.Namespace, arm: str, root: Path, initial_hashes: dict[str, str],
    unassigned_source: list[str],
) -> dict:
    if fixture_hashes(root) != initial_hashes:
        raise RuntimeError(f"{arm} fixture changed before its workers started")
    print(f"Starting {arm} arm", flush=True)
    started = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(max_workers=len(TASKS)) as pool:
        jobs = [pool.submit(run_worker, args, arm, root, *task) for task in TASKS]
        workers = [job.result() for job in jobs]
    wall_seconds = round(time.monotonic() - started, 3)
    protected_changes = [
        name for name, digest in initial_hashes.items()
        if name != "ledger.py"
        and ((root / name).is_symlink() or not (root / name).is_file() or sha256(root / name) != digest)
    ]
    try:
        ledger = root / "ledger.py"
        if ledger.is_symlink() or not ledger.is_file() or unassigned_ledger_source(ledger) != unassigned_source:
            protected_changes.append("ledger.py: outside assigned definitions")
    except (OSError, SyntaxError, ValueError) as exc:
        protected_changes.append(f"ledger.py: could not check assigned definitions: {exc}")
    stray = sorted(
        path.name for path in root.iterdir()
        if path.name not in initial_hashes and path.name not in ("__pycache__", ".sub0canvas-lock")
    )
    if protected_changes or stray:
        verdict = {
            "passed": False,
            "verification_skipped": "workspace integrity check failed",
            "strayFiles": stray,
        }
    else:
        try:
            # Verify only the checked sources, without worker-created bytecode or locks.
            with tempfile.TemporaryDirectory(prefix="verify-", dir=root.parent) as scratch:
                clean_root = Path(scratch)
                for name in initial_hashes:
                    shutil.copyfile(root / name, clean_root / name)
                _, verdict = ledger_harness.verify_sandbox(clean_root)
        except (OSError, ValueError, subprocess.SubprocessError, SystemExit) as exc:
            verdict = {"passed": False, "verification_error": str(exc)}
    write_json(root.parent / "verdict.json", verdict)
    usage = aggregate_usage([worker["totals"] for worker in workers])
    usage["complete"] = usage["complete"] and all(worker["totals"]["complete"] for worker in workers)
    request_usage_complete = all(worker["request_usage"]["complete"] for worker in workers)
    canvas_audit = {
        worker["worker"]: audit_canvas_worker(worker, root, server_workspace=args.canvas_profile == "targeted-text")
        for worker in workers
    } if arm == "canvas" else {}
    observed_canvas_reads = [worker for worker, audit in canvas_audit.items() if audit["read_lines"]]
    observed_canvas_edits = [worker for worker, audit in canvas_audit.items() if audit["assigned_edit_lines"]]
    successful_native_workers = [
        worker["worker"] for worker in workers
        if any(
            call["status"] == "completed" and (call["type"] == "file_change" or call["exit_code"] == 0)
            for call in worker["native_calls"]
        )
    ]
    unexpected_mcp_workers = [
        worker["worker"] for worker in workers
        if any(arm == "control" or call["server"] != "canvas" for call in worker["mcp_calls"])
    ]
    mcp_failure_workers = [
        worker["worker"] for worker in workers
        if any(mcp_failed(call) for call in worker["mcp_calls"])
    ]
    result = {
        "wall_seconds": wall_seconds,
        "workers": workers,
        "ledger_verdict": verdict,
        "protected_changes": protected_changes,
        "usage": usage,
        "request_usage_complete": request_usage_complete,
        "peak_request_input_tokens": max(worker["request_usage"]["peak_request_input_tokens"] for worker in workers)
        if request_usage_complete else None,
        "observed_canvas_read_workers": observed_canvas_reads,
        "observed_canvas_edit_workers": observed_canvas_edits,
        "canvas_attribution": canvas_audit,
        "native_tool_workers": [worker["worker"] for worker in workers if worker["native_calls"]],
        "successful_native_workers": successful_native_workers,
        "delegating_workers": [worker["worker"] for worker in workers if worker["delegation_calls"]],
        "unexpected_mcp_workers": unexpected_mcp_workers,
        "mcp_failure_workers": mcp_failure_workers,
        "passed": verdict["passed"] and not protected_changes and all(
            worker["event_stream_ok"] and worker["exit_code"] == 0 and not worker["timed_out"]
            for worker in workers
        ),
    }
    write_json(args.out / arm / "result.json", result)
    return result


def git_metadata(directory: Path) -> dict | None:
    git = shutil.which("git")
    if git is None:
        return None
    try:
        revision = subprocess.check_output(
            [git, "-C", str(directory), "rev-parse", "HEAD"], stdin=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, timeout=5, text=True,
        )
        status = subprocess.check_output(
            [git, "--no-optional-locks", "-C", str(directory), "status", "--porcelain"],
            stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5, text=True,
        )
    except (OSError, subprocess.SubprocessError):
        return None
    return {"revision": revision.strip(), "dirty": bool(status.strip())}


def digest_json(value: object) -> str:
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def control_environment(args: argparse.Namespace) -> dict:
    env_names = {
        "PATH", "HOME", "SHELL", "LANG", "LANGUAGE", "TZ", "HTTPS_PROXY", "HTTP_PROXY", "ALL_PROXY",
        "NO_PROXY", "SSL_CERT_FILE", "SSL_CERT_DIR", "REQUESTS_CA_BUNDLE", "XDG_CONFIG_HOME",
    }
    prefixes = ("OPENAI_", "AZURE_OPENAI_", "CODEX_", "CHATGPT_", "LC_", "OTEL_")
    env = {
        name: value for name, value in os.environ.items()
        if name.upper() in env_names or name.startswith(prefixes)
    }
    codex_home = args.sessions.parent
    candidates = [codex_home / name for name in ("config.toml", "auth.json", "AGENTS.md", "AGENTS.override.md")]
    for parent in (args.out.parent, *args.out.parent.parents):
        candidates.extend(parent / name for name in (".codex/config.toml", "AGENTS.md", "AGENTS.override.md"))
    config = {str(path): sha256(path) if path.is_file() else None for path in candidates}
    return {
        "platform": platform.platform(),
        "environment_sha256": digest_json(env),
        "configuration_sha256": digest_json(config),
    }


def control_key(args: argparse.Namespace, provenance: dict) -> dict:
    workspace = Path("<control-workspace>")
    return {
        "protocol": CONTROL_PROTOCOL,
        "scenario": provenance["scenario"],
        "fixture_mode": provenance["fixture_mode"],
        "fixture": provenance["workspace_sources"]["control"],
        "fixture_sources": provenance["fixture_sources"],
        "codex": provenance["sources"]["codex"],
        "codex_version": provenance["codex_version"],
        "runner_sha256": provenance["sources"]["runner"]["sha256"],
        "ledger_harness_sha256": provenance["sources"]["ledger_harness"]["sha256"],
        "shootout_engine_sha256": provenance["sources"]["shootout_engine"]["sha256"],
        "codex_rollout_metrics_sha256": provenance["sources"]["codex_rollout_metrics"]["sha256"],
        "python_version": provenance["python_version"],
        "model": args.model,
        "reasoning_effort": args.reasoning_effort,
        "timeout_seconds": args.timeout,
        "worker_invocations": [
            command(args, "control", workspace, render_prompt("control", workspace, worker, target))
            for worker, target in TASKS
        ],
        **control_environment(args),
    }


def control_files(fixture: dict) -> list[Path]:
    return [
        Path("result.json"),
        Path("verdict.json"),
        *(Path("workspace") / name for name in fixture),
        *(Path(worker) / name for worker, _ in TASKS
          for name in ("argv.json", "prompt.txt", "result.json", "stderr.txt", "stdout.jsonl")),
    ]


def complete_control(result: dict) -> bool:
    return (
        result.get("passed") is True and result.get("request_usage_complete") is True
        and result.get("usage", {}).get("complete") is True
        and result.get("ledger_verdict", {}).get("passed") is True
        and result.get("ledger_verdict", {}).get("manifestOutput") is not None
        and result.get("successful_native_workers") == [worker for worker, _ in TASKS]
        and result.get("unexpected_mcp_workers") == [] and result.get("delegating_workers") == []
    )


def save_control_baseline(args: argparse.Namespace, fingerprint: str, key: dict, result: dict) -> None:
    if not complete_control(result):
        return
    # Publish the index atomically after all original artefacts exist.
    pending = args.out / (CONTROL_MANIFEST + ".tmp")
    write_json(pending, {
        "fingerprint": fingerprint,
        "key": key,
        "source_workspace": str(args.out / "control" / "workspace"),
        "artifacts": {
            str(path): sha256(args.out / "control" / path) for path in control_files(key["fixture"])
        },
    })
    pending.replace(args.out / CONTROL_MANIFEST)


def read_control_candidate(
    args: argparse.Namespace, source: Path, fingerprint: str, paths: list[Path],
) -> tuple[Path, dict, dict[Path, bytes]] | None:
    control = source / "control"
    try:
        manifest_path = source / CONTROL_MANIFEST
        if source.is_symlink() or control.is_symlink() or manifest_path.is_symlink():
            return None
        index = json.loads(manifest_path.read_text(encoding="utf-8"))
        if index["fingerprint"] != fingerprint or digest_json(index["key"]) != fingerprint:
            return None
        artifacts = {}
        for relative in paths:
            path = control / relative
            if path.is_symlink() or path.parent.is_symlink() or not path.is_file():
                return None
            content = path.read_bytes()
            if hashlib.sha256(content).hexdigest() != index["artifacts"][str(relative)]:
                return None
            artifacts[relative] = content
        result = json.loads(artifacts[Path("result.json")])
        workspace = Path(index["source_workspace"])
        if (
            not workspace.is_absolute() or workspace.parts[-2:] != ("control", "workspace")
            or not complete_control(result)
            or json.loads(artifacts[Path("verdict.json")]) != result["ledger_verdict"]
        ):
            return None
        for worker, target in TASKS:
            prompt = render_prompt("control", workspace, worker, target)
            if (
                artifacts[Path(worker) / "prompt.txt"] != prompt.encode()
                or json.loads(artifacts[Path(worker) / "argv.json"]) != command(args, "control", workspace, prompt)
            ):
                return None
        return workspace, result, artifacts
    except (AttributeError, KeyError, OSError, TypeError, ValueError):
        return None


def reuse_control(args: argparse.Namespace, fingerprint: str, key: dict) -> tuple[Path, Path, dict] | None:
    paths = control_files(key["fixture"])
    for source in sorted(args.out.parent.iterdir()):
        if source == args.out or not source.is_dir():
            continue
        candidate = read_control_candidate(args, source, fingerprint, paths)
        if candidate is None:
            continue
        workspace, result, artifacts = candidate
        for relative, content in artifacts.items():
            target = args.out / "control" / relative
            target.parent.mkdir(exist_ok=True)
            target.write_bytes(content)
        return source, workspace, result
    return None


def run_pair(args: argparse.Namespace) -> bool:
    started = time.monotonic()
    args.out.mkdir(parents=True, exist_ok=False)
    version = subprocess.run(
        [str(args.codex), "--version"], cwd=args.out, stdin=subprocess.DEVNULL,
        capture_output=True, timeout=min(args.timeout, 15), check=False,
    )
    (args.out / "codex-version.stdout").write_bytes(version.stdout)
    (args.out / "codex-version.stderr").write_bytes(version.stderr)
    if version.returncode != 0 or not version.stdout.strip():
        raise RuntimeError(f"Codex --version failed with exit code {version.returncode}")
    roots = {
        arm: ledger_harness.setup_sandbox(args.out / arm / "workspace", "single-file")
        for arm in ARMS
    }
    hashes = {arm: fixture_hashes(root) for arm, root in roots.items()}
    if hashes["control"] != hashes["canvas"]:
        raise RuntimeError("The Control and Canvas fixtures differ before execution")
    unassigned_source = unassigned_ledger_source(roots["control"] / "ledger.py")
    source_paths = {
        "codex": args.codex,
        "canvas_exe": args.canvas_exe,
        "mcp_script": args.mcp_script,
        "runner": Path(__file__).resolve(),
        "ledger_harness": Path(ledger_harness.__file__).resolve(),
        "shootout_engine": Path(shootout_engine.__file__).resolve(),
        "codex_rollout_metrics": Path(codex_rollout_metrics.__file__).resolve(),
        "shootout_classifier": Path(shootout.__file__).resolve(),
        "failure_catalogue": shootout.CATALOGUE_PATH,
    }
    canvas_script = args.mcp_script.resolve().with_name("canvas_script.py")
    if canvas_script.is_file():
        source_paths["canvas_script"] = canvas_script
    provenance = {
        "scenario": "S2-order-ledger",
        "fixture_mode": "single-file",
        "model": args.model,
        "provider_attested_model": None,
        "reasoning_effort": args.reasoning_effort,
        "approval_mode": "approve-for-me",
        "canvas_profile": args.canvas_profile,
        "compact_mcp_responses": args.compact_mcp_responses,
        "mcp_response_mode": mcp_response_mode(args),
        "codex_version": version.stdout.decode("utf-8", errors="replace").strip(),
        "python_version": sys.version,
        "canvas_mcp_repository": git_metadata(args.mcp_script.resolve().parent),
        "runner_repository": git_metadata(Path(__file__).resolve().parent),
        "sources": {
            name: {"path": str(path), "sha256": sha256(path)}
            for name, path in source_paths.items()
        },
        "fixture_sources": fixture_hashes(ledger_harness.FIXTURE_DIR),
        "workspace_sources": hashes,
        "execution_order": ARMS,
        "worker_count": len(TASKS),
        "trials_per_arm": 1,
        "worker_timeout_seconds": args.timeout,
        "usage_source": "Codex turn.completed totals checked against token_count telemetry in the matched session rollout",
        "session_persistence": "Codex stores each worker rollout locally; the benchmark copies only its token usage",
        "peak_request_input_tokens_source": "maximum last_token_usage.input_tokens; includes cached input and excludes request output",
        "independent_approval_review_tokens_included": None,
        "wrapper_metrics_source": "Content-free wrapper output byte counts and separately observed approval reviewer usage",
    }
    key = control_key(args, provenance)
    fingerprint = digest_json(key)
    provenance["control_fingerprint"] = fingerprint
    provenance["control_comparison_key"] = key
    provenance["fresh_control_requested"] = args.fresh_control
    write_json(args.out / "provenance.json", provenance)
    reused = None if args.fresh_control else reuse_control(args, fingerprint, key)
    if reused is None:
        source = args.out
        source_workspace = roots["control"]
        control = run_arm(args, "control", roots["control"], hashes["control"], unassigned_source)
        save_control_baseline(args, fingerprint, key, control)
        newly_executed_arms = list(ARMS)
    else:
        source, source_workspace, control = reused
        newly_executed_arms = ["canvas"]
        print(f"Reusing control baseline from {source}", flush=True)
    baseline = {
        "mode": "fresh" if reused is None else "reused",
        "source_run": str(source_workspace.parents[1]),
        "source_workspace": str(source_workspace),
        "artifact_source_run": str(source),
        "fingerprint": fingerprint,
        "source_control_wall_seconds": control["wall_seconds"],
        "current_run_control_wall_seconds": control["wall_seconds"] if reused is None else None,
    }
    provenance["control_baseline"] = baseline
    write_json(args.out / "provenance.json", provenance)
    canvas = run_arm(args, "canvas", roots["canvas"], hashes["canvas"], unassigned_source)
    results = {"control": control, "canvas": canvas}
    entries = json.loads(shootout.CATALOGUE_PATH.read_text(encoding="utf-8"))["entries"]
    mcp = {arm: collate_mcp(result["workers"], entries) for arm, result in results.items()}
    manifests = [result["ledger_verdict"].get("manifestOutput") for result in results.values()]
    parity = manifests[0] is not None and manifests[0] == manifests[1]
    ledger_pair_passed = parity and all(result["passed"] for result in results.values())
    tool_trace_complete = (
        len(results["canvas"]["observed_canvas_edit_workers"]) == len(TASKS)
        and len(results["canvas"]["observed_canvas_read_workers"]) == len(TASKS)
        and not results["canvas"]["native_tool_workers"]
        and not any(audit["unattributed_write_lines"] for audit in results["canvas"]["canvas_attribution"].values())
        and len(results["control"]["successful_native_workers"]) == len(TASKS)
        and all(
            not result["unexpected_mcp_workers"] and not result["delegating_workers"]
            for result in results.values()
        )
    )
    turn_usage_complete = all(result["usage"]["complete"] for result in results.values())
    request_usage_complete = all(result["request_usage_complete"] for result in results.values())
    usage_complete = turn_usage_complete and request_usage_complete
    passed = ledger_pair_passed and tool_trace_complete and usage_complete
    summary = {
        "passed": passed,
        "ledger_pair_passed": ledger_pair_passed,
        "manifest_parity": parity,
        "usage_complete": usage_complete,
        "turn_usage_complete": turn_usage_complete,
        "request_usage_complete": request_usage_complete,
        "canvas_tool_trace_complete": tool_trace_complete,
        "zero_mcp_failures": (
            not any(row["fails"] for row in mcp.values())
            if all(row["trace_complete"] for row in mcp.values()) else None
        ),
        "mcp": mcp,
        "canvas_profile": args.canvas_profile,
        "control_baseline": baseline,
        "newly_executed_arms": newly_executed_arms,
        "current_run_wall_seconds": round(time.monotonic() - started, 3),
        "current_run_arm_wall_seconds": {arm: results[arm]["wall_seconds"] for arm in newly_executed_arms},
        "current_run_turn_usage": aggregate_usage([results[arm]["usage"] for arm in newly_executed_arms]),
        "peak_request_input_tokens": max(result["peak_request_input_tokens"] for result in results.values())
        if request_usage_complete else None,
        "arms": results,
    }
    write_json(args.out / "result.json", summary)
    print(f"Results written to {args.out / 'result.json'}", flush=True)
    return passed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    report = commands.add_parser("mcp-report", help="Collate MCP failures from saved worker logs without model calls")
    report.add_argument("run_directory", type=Path)
    run = commands.add_parser("run", help="Submit six worker sessions to the requested model")
    run.add_argument("--out", required=True, type=Path, help="New output directory")
    run.add_argument("--codex", required=True, type=Path, help="Installed Codex CLI executable")
    run.add_argument("--model", required=True)
    run.add_argument("--reasoning-effort", required=True, choices=("minimal", "low", "medium", "high", "xhigh"))
    run.add_argument("--mcp-script", required=True, type=Path, help="Local sub0canvas_mcp.py")
    run.add_argument("--canvas-exe", required=True, type=Path, help="Built Sub0Canvas executable")
    run.add_argument("--timeout", type=float, default=360, help="Per-worker timeout in seconds")
    run.add_argument("--fresh-control", action="store_true", help="Run control again even if a matching baseline exists")
    run.add_argument("--canvas-profile", choices=("neutral", "compact", "targeted", "targeted-text"), default="neutral",
                     help="targeted-text requires server workspace, wildcard opens, and text response support")
    run.add_argument("--compact-mcp-responses", action="store_true",
                     help="Enable compact responses in the Canvas MCP server")
    args = parser.parse_args()
    if args.command == "mcp-report":
        try:
            saved = json.loads((args.run_directory / "result.json").read_text(encoding="utf-8"))
            entries = json.loads(shootout.CATALOGUE_PATH.read_text(encoding="utf-8"))["entries"]
            rows = {
                arm: collate_mcp([
                    {**worker, **summarize_usage(args.run_directory / arm / worker["worker"] / "stdout.jsonl")}
                    for worker in result["workers"]
                ], entries)
                for arm, result in saved["arms"].items()
            }
        except (OSError, KeyError, ValueError) as exc:
            report.error(str(exc))
        print(json.dumps(rows, indent=2))
        return 0
    if os.name != "posix":
        run.error("live runs require POSIX process-group support")
    if not args.model.strip() or args.model.startswith("-"):
        run.error("--model must be a model identifier")
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        run.error("--timeout must be a finite positive number")
    if args.out.exists() or args.out.is_symlink():
        run.error(f"output already exists: {args.out}")
    args.out = args.out.resolve()
    args.sessions = (Path(os.environ.get("CODEX_HOME") or Path.home() / ".codex").expanduser().resolve() / "sessions")
    for name in ("codex", "mcp_script", "canvas_exe"):
        path = getattr(args, name).expanduser().absolute()
        if not path.is_file() or not os.access(path, os.R_OK):
            run.error(f"--{name.replace('_', '-')} must be a readable file: {path}")
        if name != "mcp_script" and not os.access(path, os.X_OK):
            run.error(f"--{name.replace('_', '-')} must be executable: {path}")
        setattr(args, name, path)
    try:
        return 0 if run_pair(args) else 1
    except (OSError, subprocess.SubprocessError, RuntimeError) as exc:
        parser.exit(1, f"error: {exc}\n")


if __name__ == "__main__":
    sys.exit(main())
