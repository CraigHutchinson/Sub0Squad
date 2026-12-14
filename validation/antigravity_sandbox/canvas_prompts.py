#!/usr/bin/env python3
"""Modular cross-engine Canvas prompt clauses and orchestrator pre-fold helper.

Zero external dependencies (Python 3 stdlib only). Centralizes scenario task
assignments, engine-specific Canvas tool instructions (Codex, Antigravity,
Claude, Sub0Squad), and isolated pre-folding against sub0canvas_mcp.py so
multiple harnesses can share identical prompt contracts without duplication.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path
from typing import Any, Sequence

LEDGER_TASKS = (
    ("validate", "validate_order_lines"),
    ("price", "PricingEngine.price_order"),
    ("manifest", "build_shipment_manifest"),
)

SUPPORTED_ENGINES = ("codex", "claude", "antigravity", "squad")
SUPPORTED_PROFILES = ("neutral", "compact", "targeted", "targeted-text", "prefold")


def render_ledger_assignment(
    root: Path,
    target: str,
    *,
    include_workspace: bool = True,
    mode: str = "single-file",
    target_file: str = "ledger.py",
) -> str:
    """Render the shared scenario assignment clause independent of engine tooling."""
    assignment = f"Implement only {target}" if not include_workspace else f"In workspace {root}, implement only {target}"
    peer_scope = "the other two functions in the same file" if mode == "single-file" else "the other two stages"
    return (
        "You are one of three concurrent workers on an order ledger task. "
        f"{assignment} in {target_file} according to design.md, "
        f"preserving all other code. Other workers are editing {peer_scope}. "
        "Do not modify their sections, test_ledger.py, design.md, or ledger_base.py. "
        "Do not run tests while the other workers are active. Work yourself without delegation. "
        "Do not inspect the reference harness or the other arm. "
    )


def render_pipeline_assignment(root: Path, target: str, *, include_workspace: bool = True, target_file: str = "pipeline.py") -> str:
    """Assignment clause of the report-pipeline scenario (one stage per worker)."""
    assignment = f"Implement only {target}" if not include_workspace else f"In workspace {root}, implement only {target}"
    return (
        "You are one of three concurrent workers on a three-stage report pipeline. "
        f"{assignment} in {target_file} according to spec.md, preserving all other code. "
        "Other workers are editing the other two stages. "
        "Do not modify their files, test_pipeline.py or spec.md. "
        "Do not run tests while the other workers are active. Work yourself without delegation. "
        "Do not inspect the reference harness or the other arm. "
    )


def _discover_sub0canvas_paths(
    mcp_script: Path | None = None,
    canvas_exe: Path | None = None,
) -> tuple[Path, Path]:
    here = Path(__file__).resolve()
    squad_root = here.parents[2]
    sibling_canvas = squad_root.parent / "Sub0Canvas"

    eff_mcp = mcp_script or (
        Path(os.environ["SUB0CANVAS_MCP"]).expanduser().resolve()
        if os.environ.get("SUB0CANVAS_MCP")
        else (sibling_canvas / "antigravity" / "bin" / "sub0canvas_mcp.py").resolve()
    )
    eff_exe = canvas_exe
    if eff_exe is None:
        env_exe = os.environ.get("SUB0CANVAS_EXE", "").strip()
        if env_exe:
            eff_exe = Path(env_exe).expanduser().resolve()
        else:
            exe_name = "sub0canvas.exe" if os.name == "nt" else "sub0canvas"
            for rel in ("build/default", "out/build/default", "out/build/dev"):
                cand = (sibling_canvas / rel / exe_name).resolve()
                if cand.is_file() and os.access(cand, os.X_OK):
                    eff_exe = cand
                    break
    if not eff_mcp.is_file():
        raise FileNotFoundError(f"sub0canvas_mcp.py not found: {eff_mcp}")
    if eff_exe is None or not eff_exe.is_file():
        raise FileNotFoundError(f"sub0canvas executable not found (set SUB0CANVAS_EXE): {eff_exe}")
    return eff_mcp, eff_exe


def build_isolated_prefold(
    workspace: Path,
    files: Sequence[str],
    targets: Sequence[str],
    actor: str = "",
    *,
    claim: bool = False,
    mcp_script: Path | None = None,
    canvas_exe: Path | None = None,
    budget: int = 16_000,
) -> dict[str, Any]:
    """Run one isolated canvas_fold via sub0canvas_mcp.py for Turn-1 coordinator injection."""
    eff_mcp, eff_exe = _discover_sub0canvas_paths(mcp_script, canvas_exe)
    ws_resolved = Path(workspace).expanduser().resolve()
    env = {
        **os.environ,
        "PYTHONDONTWRITEBYTECODE": "1",
        "SUB0CANVAS_EXE": str(eff_exe),
        "SUB0CANVAS_WORKSPACE": str(ws_resolved),
        "SUB0CANVAS_MCP_COMPACT_RESPONSES": "text",
    }
    proc = subprocess.Popen(
        [sys.executable, str(eff_mcp)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=env,
    )
    assert proc.stdin and proc.stdout and proc.stderr
    try:
        def rpc(req_id: int, method: str, params: dict[str, Any]) -> dict[str, Any]:
            payload = {"jsonrpc": "2.0", "id": req_id, "method": method, "params": params}
            proc.stdin.write((json.dumps(payload) + "\n").encode("utf-8"))
            proc.stdin.flush()
            line = proc.stdout.readline()
            if not line:
                err_txt = proc.stderr.read().decode("utf-8", errors="replace")
                raise RuntimeError(f"sub0canvas_mcp.py exited early during {method}: {err_txt}")
            msg = json.loads(line.decode("utf-8"))
            if "error" in msg:
                raise RuntimeError(f"MCP error in {method}: {msg['error']}")
            return msg["result"]

        rpc(1, "initialize", {"protocolVersion": "2024-11-05"})
        fold_args: dict[str, Any] = {
            "workspaceRoot": str(ws_resolved),
            "files": list(files),
            "open": list(targets),
            "level": "context",
            "isolated": True,
            "budget": budget,
        }
        if claim and actor:
            fold_args["actor"] = actor
        res = rpc(
            2,
            "tools/call",
            {
                "name": "canvas_fold",
                "arguments": fold_args,
            },
        )
        texts = [
            item["text"]
            for item in res.get("content", [])
            if isinstance(item, dict) and item.get("type") == "text" and isinstance(item.get("text"), str)
        ]
        rendered = "\n".join(texts).rstrip()
        if res.get("isError"):
            raise RuntimeError(f"canvas_fold prefold error for {targets}: {rendered}")
        byte_len = len(rendered.encode("utf-8"))
        return {
            "text": rendered,
            "bytes": byte_len,
            "approxTokens": byte_len // 4,
            "open": list(targets),
        }
    finally:
        proc.stdin.close()
        proc.wait(timeout=5)
        proc.stdout.close()
        proc.stderr.close()


def _codex_tool_clause(
    arm: str,
    root: Path,
    worker: str,
    target: str,
    profile: str,
    *,
    prefold_text: str | None,
    target_file: str,
    design_file: str = "design.md",
) -> tuple[str, bool]:
    if arm == "control":
        return "Use ordinary file reading and editing tools.", False
    if profile == "prefold":
        if not prefold_text:
            raise ValueError("profile='prefold' requires non-empty prefold_text")
        edit_args = {"actor": worker, "file": target_file, "target": target}
        clause = (
            "Use only the canvas MCP edit tool. The isolated spec and section are pre-folded below; do NOT read them again.\n"
            "Call tools.mcp__canvas__canvas_edit_section directly without printing the tool catalogue:\n"
            f"{json.dumps(edit_args)} with content containing the complete replacement definition, then print the text receipt.\n"
            f"<prefolded-canvas>\n{prefold_text}\n</prefolded-canvas>"
        )
        return clause, False

    server_workspace = profile == "targeted-text"
    tool_instruction = "Use only the canvas MCP tools to read and edit task files. "
    if server_workspace:
        tool_instruction += f"Use actor {worker}. The server is configured with this fixture's workspace."
    else:
        tool_instruction += f"Always pass workspaceRoot explicitly and use a distinct actor {worker}."

    if profile == "compact":
        tool_instruction += (
            " Discover only the Canvas tools you need by name. Read the relevant design heading and code "
            "section, using declarative batch reads when useful. When displaying a read result through a tool "
            "wrapper, emit only the text from result.content instead of the full response or structuredContent. "
            "Show the edit receipt or any error detail so you can verify the result."
        )
    elif profile in ("targeted", "targeted-text"):
        workspace_args = {} if server_workspace else {"workspaceRoot": str(root)}
        read_args = {
            **workspace_args,
            "actor": worker,
            "files": [design_file, target_file],
            "open": [f"*#{target}"] if server_workspace else [f"{design_file}#{target}", f"{target_file}#{target}"],
            "level": "context",
            "isolated": True,
        }
        edit_args = {**workspace_args, "actor": worker, "file": target_file, "target": target}
        tool_instruction += (
            " Start with one targeted read. In Codex's tool wrapper, call the already named tool directly "
            "without printing or searching the tool catalogue first. Use this call:\n"
            f"const r = await tools.mcp__canvas__canvas_fold({json.dumps(read_args)}); "
            "for (const item of r.content) if (item.type === 'text') text(item.text);\n"
            "After reading the contract, call tools.mcp__canvas__canvas_edit_section with "
            f"{json.dumps(edit_args)} and a content string containing the complete replacement definition. "
            "Print the text receipt. If the read or edit fails, inspect the error and recover as needed."
        )
    return tool_instruction, not server_workspace


def _antigravity_tool_clause(
    arm: str,
    root: Path,
    worker: str,
    target: str,
    profile: str,
    *,
    prefold_text: str | None,
    target_file: str,
) -> tuple[str, bool]:
    if arm == "control":
        return "Use built-in file reading and editing tools cleanly.", True
    server_workspace = profile == "targeted-text"
    ws_obj = {} if server_workspace else {"workspaceRoot": str(root)}
    if profile == "prefold":
        if not prefold_text:
            raise ValueError("profile='prefold' requires non-empty prefold_text")
        edit_ex = json.dumps({
            **ws_obj,
            "file": target_file,
            "target": target,
            "actor": worker,
            "returnFold": False,
            "lines": ["def ...", "    ..."],
        })
        clause = (
            "Your spec contract and code stub are pre-folded below; do NOT call canvas_fold.\n"
            "Write your implementation directly using ONE call to `call_mcp_tool` with top-level keys "
            "`ServerName: \"sub0canvas_canvas\"`, `ToolName: \"canvas_edit_section\"`, and `Arguments` set to a JSON object matching:\n"
            f"`{edit_ex}` (always include `actor: \"{worker}\"`; pass Python `lines: [...]` directly without extra escaping).\n"
            f"<prefolded-canvas>\n{prefold_text}\n</prefolded-canvas>"
        )
        return clause, not server_workspace
    if profile in ("targeted", "targeted-text"):
        fold_ex = json.dumps({
            **ws_obj,
            "files": ["design.md", target_file],
            "open": [f"*#{target}"],
            "level": "context",
            "isolated": True,
            "actor": worker,
        })
        edit_ex = json.dumps({
            **ws_obj,
            "file": target_file,
            "target": target,
            "actor": worker,
            "returnFold": False,
            "lines": ["def ...", "    ..."],
        })
        clause = (
            "Use `call_mcp_tool` (`ServerName: \"sub0canvas_canvas\"`, top-level `ToolName`, JSON object `Arguments`).\n"
            f"1) Read spec+stub in 1 call (`canvas_fold`): `{fold_ex}`\n"
            f"2) Write implementation (`canvas_edit_section`): `{edit_ex}`"
        )
        return clause, not server_workspace
    return (
        f"Use Sub0Canvas MCP (`sub0canvas_canvas`) via `call_mcp_tool` with explicit `workspaceRoot` and `actor: \"{worker}\"`.",
        True,
    )


def _claude_tool_clause(
    arm: str,
    root: Path,
    worker: str,
    target: str,
    profile: str,
    *,
    prefold_text: str | None,
    target_file: str,
    design_file: str = "design.md",
) -> tuple[str, bool]:
    if arm == "control":
        return "Use ordinary file reading and editing tools.", True
    server_workspace = profile == "targeted-text"
    ws_obj = {} if server_workspace else {"workspaceRoot": str(root)}
    if profile == "prefold":
        if not prefold_text:
            raise ValueError("profile='prefold' requires non-empty prefold_text")
        edit_ex = json.dumps({**ws_obj, "file": target_file, "target": target, "actor": worker, "returnFold": False})
        return (
            f"Spec and stub are pre-folded below; skip read tools and call `mcp__sub0canvas__canvas_edit_section` ({edit_ex}).\n"
            f"<prefolded-canvas>\n{prefold_text}\n</prefolded-canvas>",
            not server_workspace,
        )
    if profile in ("targeted", "targeted-text"):
        fold_ex = json.dumps({**ws_obj, "files": [design_file, target_file], "open": [f"*#{target}"], "level": "context", "isolated": True, "actor": worker})
        edit_ex = json.dumps({**ws_obj, "file": target_file, "target": target, "actor": worker, "returnFold": False})
        return (
            f"Read via `mcp__sub0canvas__canvas_fold` ({fold_ex}), then edit via `mcp__sub0canvas__canvas_edit_section` ({edit_ex}).",
            not server_workspace,
        )
    return f"Use `mcp__sub0canvas__canvas_*` tools with workspaceRoot={root} and actor={worker}.", True


def _squad_tool_clause(
    arm: str,
    root: Path,
    worker: str,
    target: str,
    profile: str,
    *,
    prefold_text: str | None,
    target_file: str,
) -> tuple[str, bool]:
    if arm == "control":
        return "Use standard file read and patch tools.", True
    if profile == "prefold":
        if not prefold_text:
            raise ValueError("profile='prefold' requires non-empty prefold_text")
        return (
            f"Target contract and section are pre-folded below; emit only the updated `{target}` implementation for `{target_file}` (actor `{worker}`).\n"
            f"<prefolded-canvas>\n{prefold_text}\n</prefolded-canvas>",
            False,
        )
    return (
        f"Run `sub0canvas fold --root {root} --open design.md#{target} --open {target_file}#{target} -- design.md context` "
        f"(or `sub0canvas` Canvas requests as actor `{worker}`), then apply the `{target}` section update cleanly.",
        True,
    )


def render_canvas_prompt(
    engine: str,
    arm: str,
    root: Path,
    worker: str,
    target: str,
    *,
    profile: str = "neutral",
    prefold_text: str | None = None,
    mode: str = "single-file",
    target_file: str = "ledger.py",
    scenario: str = "ledger",
    design_file: str = "design.md",
) -> str:
    """Compose assignment + engine-specific Canvas tool clause for any supported harness."""
    if engine not in SUPPORTED_ENGINES:
        raise ValueError(f"Unsupported engine {engine!r}; expected one of {SUPPORTED_ENGINES}")
    if profile not in SUPPORTED_PROFILES:
        raise ValueError(f"Unsupported profile {profile!r}; expected one of {SUPPORTED_PROFILES}")
    if arm not in ("control", "canvas"):
        raise ValueError(f"Unsupported arm {arm!r}; expected 'control' or 'canvas'")

    builders = {
        "codex": _codex_tool_clause,
        "antigravity": _antigravity_tool_clause,
        "claude": _claude_tool_clause,
        "squad": _squad_tool_clause,
    }
    extra = {"design_file": design_file} if engine in ("claude", "codex") else {}
    tool_clause, include_workspace = builders[engine](
        arm,
        root,
        worker,
        target,
        profile,
        prefold_text=prefold_text,
        target_file=target_file,
        **extra,
    )
    if engine == "codex" and arm == "control":
        include_workspace = True
    if scenario == "pipeline":
        assignment = render_pipeline_assignment(root, target, include_workspace=include_workspace, target_file=target_file)
    else:
        assignment = render_ledger_assignment(root, target, include_workspace=include_workspace, mode=mode, target_file=target_file)
    return assignment + tool_clause


def main() -> int:
    parser = argparse.ArgumentParser(description="Modular Canvas prompt & pre-fold utility")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_pre = sub.add_parser("prefold", help="Generate isolated pre-fold block for Turn-1 coordinator injection")
    p_pre.add_argument("--workspace", required=True, type=Path)
    p_pre.add_argument("--files", nargs="+", default=["design.md", "ledger.py"])
    p_pre.add_argument("--open", nargs="+", required=True, help="Targets (supports *#SYMBOL)")
    p_pre.add_argument("--actor", default="")
    p_pre.add_argument("--claim", action="store_true", help="Also acquire section claims during prefold")
    p_pre.add_argument("--budget", type=int, default=16_000)
    p_pre.add_argument("--mcp-script", type=Path)
    p_pre.add_argument("--canvas-exe", type=Path)
    p_pre.add_argument("--json", action="store_true")

    p_ren = sub.add_parser("render", help="Render an engine-adapted worker prompt")
    p_ren.add_argument("--engine", choices=SUPPORTED_ENGINES, required=True)
    p_ren.add_argument("--arm", choices=("control", "canvas"), default="canvas")
    p_ren.add_argument("--workspace", required=True, type=Path)
    p_ren.add_argument("--worker", required=True)
    p_ren.add_argument("--target", required=True)
    p_ren.add_argument("--profile", choices=SUPPORTED_PROFILES, default="targeted-text")
    p_ren.add_argument("--prefold-file", type=Path)

    args = parser.parse_args()
    if args.cmd == "prefold":
        out = build_isolated_prefold(
            args.workspace,
            args.files,
            args.open,
            args.actor,
            claim=args.claim,
            mcp_script=args.mcp_script,
            canvas_exe=args.canvas_exe,
            budget=args.budget,
        )
        if args.json:
            print(json.dumps(out, indent=2))
        else:
            print(out["text"])
        return 0

    pf_txt = args.prefold_file.read_text(encoding="utf-8").rstrip() if args.prefold_file else None
    print(
        render_canvas_prompt(
            args.engine,
            args.arm,
            args.workspace,
            args.worker,
            args.target,
            profile=args.profile,
            prefold_text=pf_txt,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
