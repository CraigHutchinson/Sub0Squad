#!/usr/bin/env python3
"""Tool-call analysis of Claude Code stream-json logs: what each worker did, and what it wasted.

Token totals say *that* an arm cost more; the call trace says *why*. ``analyse`` turns one worker stream into calls
(tool, argument size, result size, error flag) and the generic waste rules below, which depend on no scenario:

- ``error``: the call returned an error, so its request bought nothing.
- ``repeat``: the same tool with identical arguments was called before.
- ``reread``: a native ``Read`` of a file already read whole (no offset or limit).
- ``outline``: a fold that opens nothing, followed later by a call that reads sections; the first call cost a request and
  the second one would have served alone.
- ``postedit``: a read after the last edit of the worker's run, which no edit can use.

``show`` prints the sequence of a worker for diagnosis; ``summarise`` totals a list of workers into the columns the results
store keeps (``calls_by_tool``, ``result_chars``, ``first_request_input``, ``wasted_calls``).
"""

from __future__ import annotations

import argparse
import gzip
import json
import sys
from collections import Counter
from pathlib import Path

READ_TOOLS = {"Read", "Grep", "Glob", "canvas_fold", "canvas_zoom", "canvas_info"}
EDIT_TOOLS = {"Edit", "Write", "canvas_edit_section"}
MIXED_TOOLS = {"canvas_batch"}


def short(name: str) -> str:
    return name.removeprefix("mcp__sub0canvas__")


def open_log(path: Path):
    return gzip.open(path, "rt", encoding="utf-8") if path.suffix == ".gz" else path.open(encoding="utf-8")


def analyse(path: Path) -> dict:
    """Calls, per-request input and waste flags of one worker stream."""
    requests: dict[str, dict] = {}
    calls: dict[str, dict] = {}
    order: list[str] = []
    with open_log(path) as handle:
        for line in handle:
            try:
                event = json.loads(line)
            except ValueError:
                continue
            if event.get("type") == "assistant":
                message = event.get("message", {})
                if message.get("id") and message.get("usage"):
                    requests[message["id"]] = message["usage"]
                for block in message.get("content", []):
                    if block.get("type") == "tool_use":
                        args = block.get("input", {})
                        calls[block["id"]] = {"tool": short(block["name"]), "args": args, "args_chars": len(json.dumps(args)), "out_chars": None, "error": False}
                        order.append(block["id"])
            elif event.get("type") == "user":
                content = event.get("message", {}).get("content")
                for block in content if isinstance(content, list) else []:
                    if block.get("type") == "tool_result" and block.get("tool_use_id") in calls:
                        body = block.get("content")
                        text = body if isinstance(body, str) else "".join(part.get("text", "") for part in body or [])
                        call = calls[block["tool_use_id"]]
                        call["out_chars"], call["error"], call["text"] = len(text), bool(block.get("is_error")), text
    sequence = [calls[i] for i in order]
    inputs = [u.get("input_tokens", 0) + u.get("cache_creation_input_tokens", 0) + u.get("cache_read_input_tokens", 0) for u in requests.values()]
    flag(sequence)
    return {"calls": sequence, "request_inputs": inputs}


def target_of(call: dict) -> str | None:
    args = call["args"]
    return args.get("file_path") or args.get("file") or (args.get("files") or [None])[0]


def reads_section(call: dict) -> bool:
    args = call["args"]
    return call["tool"] in ("canvas_zoom", "canvas_batch") or bool(args.get("open") or args.get("reveal"))


def flag(sequence: list[dict]) -> None:
    """Annotate each call with the waste rules that apply."""
    seen: set[str] = set()
    last_edit = max((i for i, c in enumerate(sequence) if c["tool"] in EDIT_TOOLS), default=-1)
    whole: set[str] = set()
    for i, call in enumerate(sequence):
        waste = []
        args = call["args"]
        key = call["tool"] + json.dumps(args, sort_keys=True)
        if call["error"]:
            waste.append("error")
        if key in seen:
            waste.append("repeat")
        seen.add(key)
        if call["tool"] == "Read":
            path = args.get("file_path")
            if path in whole and "offset" not in args and "limit" not in args:
                waste.append("reread")
            if "offset" not in args and "limit" not in args:
                whole.add(path)
        if call["tool"] == "canvas_fold" and not args.get("open") and not args.get("reveal") \
                and any(reads_section(later) for later in sequence[i + 1:]):
            waste.append("outline")
        if call["tool"] in READ_TOOLS | MIXED_TOOLS and last_edit >= 0 and i > last_edit:
            waste.append("postedit")
        call["waste"] = waste


def summarise(workers: list[dict]) -> dict:
    """Arm totals of analysed workers, in the units of the results store."""
    tools = Counter(c["tool"] for w in workers for c in w["calls"])
    wasted = [(c["tool"], r) for w in workers for c in w["calls"] for r in c["waste"]]
    return {
        "calls_by_tool": ";".join(f"{t}:{n}" for t, n in sorted(tools.items())),
        "result_chars": sum(c["out_chars"] or 0 for w in workers for c in w["calls"]),
        "first_request_input": round(sum(w["request_inputs"][0] for w in workers if w["request_inputs"]) / max(1, sum(1 for w in workers if w["request_inputs"]))),
        "wasted_calls": sum(1 for w in workers for c in w["calls"] if c["waste"]),
        "waste_kinds": dict(Counter(r for _, r in wasted)),
    }


def stream_files(arm_dir: Path) -> list[Path]:
    return sorted([*arm_dir.glob("*/stdout.jsonl"), *arm_dir.glob("*/stdout.jsonl.gz")])


def show(path: Path, width: int = 150) -> None:
    run = analyse(path)
    print(f"## {path}  requests={len(run['request_inputs'])} first_request_input={run['request_inputs'][:1]}")
    for n, call in enumerate(run["calls"], 1):
        args = {k: v for k, v in call["args"].items() if k not in ("workspaceRoot", "actor")}
        mark = f"  <-- {','.join(call['waste'])}" if call["waste"] else ""
        print(f"{n:>2} {call['tool']:<20} args={json.dumps(args)[:width]}  result={call['out_chars']}{mark}")
        if call["error"]:
            print(f"     error: {call.get('text', '')[:200]}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    one = sub.add_parser("show", help="print the call sequence of worker stream logs")
    one.add_argument("logs", nargs="+", type=Path)
    arm = sub.add_parser("arm", help="summarise one arm directory (workers as subdirectories)")
    arm.add_argument("arm_dir", type=Path)
    args = parser.parse_args()
    if args.command == "show":
        for path in args.logs:
            show(path)
    else:
        print(json.dumps(summarise([analyse(p) for p in stream_files(args.arm_dir)]), indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
