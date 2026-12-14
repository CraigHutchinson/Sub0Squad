"""Narrow task-scoped tools for the QwenCloud 0.6.4 collection."""
import ast
import json
import os
import re
import subprocess
import sys
import textwrap
import threading
import time
from datetime import datetime, timezone
from pathlib import Path

import matrix_state as state
import qwen_smoke as cloud

LOCK = threading.Lock()
LEVELS = ("line", "names", "context", "declarations", "full")
LOOP_LIMIT = 4  # the same call with the same arguments this many times ends the worker
REFUSAL_LIMIT = 6  # this many refused calls in a row ends it too, however they differ


class Rejected(ValueError):
    """The adapter's own refusal, worded so the worker can correct its call."""


class CanvasError(ValueError):
    """The server's own refusal, which the worker needs to correct its call."""


def tools(canvas):
    """Expose equivalent read, search and definition edits. Bind identity and workspace locally."""
    def tool(name, description, required, **fields):
        properties = {key: ({"type": "array", "items": {"type": "string"}} if kind == "array"
                            else {"type": kind}) for key, kind in fields.items()}
        if "level" in properties:
            properties["level"]["enum"] = list(LEVELS)
        return {"type": "function", "function": {"name": name, "description": description,
                "parameters": {"type": "object", "properties": properties, "required": required,
                               "additionalProperties": False}}}
    read = (tool("canvas_fold", "Fold files and open sections such as *#symbol. Use context level.",
                 ["files"], files="array", open="array", level="string", isolated="boolean")
            if canvas else tool("read_files", "Read named files in full.", ["files"], files="array"))
    search = tool("canvas_grep" if canvas else "search_files", "Find a literal string in project files.",
                  ["pattern"], pattern="string")
    edit = tool("canvas_edit_section" if canvas else "replace_function",
                "Replace your assigned function. Supply complete definition, no code fences. Ends the task on success.",
                ["file", "target", "content"], file="string", target="string", content="string")
    return [read, search, edit]


def mcp(cfg, root, name, args):
    """Send only validated arguments to the local release server."""
    init = {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2024-11-05"}}
    payload = {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": name, "arguments": args}}
    env = dict(PATH=os.environ["PATH"], SUB0CANVAS_EXE=str(cfg.canvas_exe), PYTHONDONTWRITEBYTECODE="1")
    if cfg.canvas_profile == "targeted-text":
        env.update(SUB0CANVAS_WORKSPACE=str(root), SUB0CANVAS_MCP_COMPACT_RESPONSES="text")
    else:
        args["workspaceRoot"] = str(root)
    proc = subprocess.run([sys.executable, str(cfg.mcp_script)], input=json.dumps(init)+"\n"+json.dumps(payload)+"\n",
                          text=True, capture_output=True, timeout=30, check=True, env=env, cwd=root)
    result = json.loads(proc.stdout.splitlines()[-1])["result"]
    text = "\n".join(item["text"] for item in result["content"] if item["type"] == "text").replace(str(root), ".")
    if result.get("isError"):
        raise CanvasError(text[:600])
    return text


def replace(source, target, code, js):
    """Replace only the named stub in a native Control workspace."""
    if js:
        start = source.index("function " + target + "(")
        end = source.index("\n}", start) + 2
        return source[:start] + code + source[end:]
    node = next(n for n in ast.walk(ast.parse(source)) if isinstance(n, ast.FunctionDef)
                and n.name == target.split(".")[-1])
    lines = source.splitlines(keepends=True)
    lines[node.lineno-1:node.end_lineno] = [textwrap.indent(code + "\n", " " * node.col_offset)]
    return "".join(lines)


def dispatch(cfg, root, actor, target, file, canvas, name, args):
    """Restrict reads to the materialized fixture and edits to the assigned symbol."""
    read, search, edit = [t["function"]["name"] for t in tools(canvas)]
    allowed = cfg.files
    if not isinstance(args, dict):
        raise ValueError
    if name == read:
        files = args.get("files")
        if not isinstance(files, list) or not 1 <= len(files) <= 8 or not all(f in allowed for f in files):
            raise Rejected(f"files must list 1 to 8 of: {', '.join(sorted(allowed))}")
        if not canvas:
            return "\n".join(f"=== {f} ===\n{(root/f).read_text()}" for f in files), False
        opened = args.get("open", [])
        if not isinstance(opened, list) or any(not isinstance(o, str) or "/" in o or "\\" in o or ".." in o for o in opened):
            raise ValueError
        return mcp(cfg, root, name, dict(files=files, open=opened, actor=actor,
                   level=args.get("level", "context"), isolated=args.get("isolated", False))), False
    if name == search:
        pattern = args["pattern"]
        if not isinstance(pattern, str) or not pattern or len(pattern) > 120:
            raise ValueError
        if canvas:
            return mcp(cfg, root, name, {"pattern": re.escape(pattern), "regex": True, "files": sorted(allowed)}), False
        return "\n".join(f"{f}:{line}" for f in sorted(allowed)
                         for line in (root/f).read_text().splitlines() if pattern in line), False
    wanted = str(args.get("target"))
    prefix, mark, symbol = wanted.rpartition("#")
    if mark and prefix in ("", "*", file):
        wanted = symbol
    if name != edit:
        raise Rejected(f"no such tool; use {read}, {search} or {edit}")
    if args.get("file") != file or wanted != target:
        raise Rejected(f"edit only your own definition: set file to '{file}' and target to '{target}'")
    code = args["content"]
    if not isinstance(code, str):
        raise ValueError
    code = textwrap.dedent(code).strip()
    js = file.endswith(".js")
    if js:
        if not code.startswith("function " + target + "(") or not code.endswith("}"):
            raise Rejected(f"content must be only 'function {target}(...) {{ ... }}', with nothing before or after it")
    else:
        nodes = ast.parse(code).body
        if len(nodes) != 1 or not isinstance(nodes[0], ast.FunctionDef) or nodes[0].name != target.split(".")[-1] or nodes[0].decorator_list:
            raise Rejected(f"content must be exactly one definition of {target.split('.')[-1]}: no imports, decorators or "
                           "other statements outside it. Put any import inside the function.")
    with LOCK:
        if canvas:
            mcp(cfg, root, name, dict(file=file, target=target, content=code, actor=actor))
        else:
            path = root / file
            path.write_text(replace(path.read_text(), target, code, js))
    return "edited", True


def provider(key, day, body, trace):
    """Bound every network attempt before dispatch. Stop on provider errors."""
    if len(body) > 96000:
        raise RuntimeError("request too large")
    for attempt in range(3):
        if attempt:
            time.sleep(2 ** attempt)
        if not cloud.reserve(Path.home()/".local/state/sub0squad/qwen-smoke.sqlite3",
                             lambda: datetime.now(timezone.utc), matrix_day=day):
            # Only a first attempt is certain: an earlier one may have reached the provider.
            raise (RuntimeError if attempt else state.Refused)("daily limit reached")
        trace["attempts"] += 1
        try:
            status, data = cloud.send(key, body)
        except (TimeoutError, ConnectionError):
            continue
        if status in (408, 429, 500, 502, 503, 504):
            continue
        if status != 200 or len(data) > 32768:
            error = state.Refused if 400 <= status < 500 else RuntimeError
            raise error(f"provider error HTTP {status} {cloud.error_code(data)}".rstrip())
        result = json.loads(data)
        if result["model"] != cloud.MODEL:
            raise RuntimeError("wrong provider model")
        cloud.bucket(Path.home()/".local/state/sub0squad/qwen-smoke.sqlite3", add=cloud.cost(result["usage"]))
        trace["usage"].append(result["usage"])
        return result["choices"][0]["message"]
    raise RuntimeError("provider unavailable")


# Stops a runaway loop's token use. Set well above what a finishing worker needs; it is not part of the task.
TURN_CAP = 40


def worker(cfg, root, arm, actor, target, file, prompt, ask, *, journal, turns=TURN_CAP):
    """Replay a journal before requesting new work. Require a durable record for every turn and call."""
    canvas = arm == "canvas"
    messages = [{"role": "user", "content": prompt + " Workspace and actor are bound automatically. "
                 "Use the provided functions to read, then submit the complete replacement with the edit tool."}]
    trace = dict(worker=actor, target=target, calls=[], usage=[], attempts=0, edited=False, turns=[])
    seen, refused = {}, 0
    for n in range(turns):
        body = json.dumps(dict(model=cloud.MODEL, messages=messages, tools=tools(canvas),
                               enable_thinking=False, max_completion_tokens=1536)).encode()
        prefix = f"{actor}/{n:02}"
        reply = journal.model(prefix+"/model", body, trace, ask)
        calls = reply.get("tool_calls") or []
        trace["turns"].append(dict(turn=n+1, proposed=len(calls), answer_chars=len(reply.get("content") or "")))
        if not calls or len(calls) > 8:
            trace["stop"] = "no-tool" if not calls else "too-many-tools"
            return trace
        messages.append(dict(role="assistant", content=reply.get("content") or "", tool_calls=calls))
        for index, call in enumerate(calls):
            tool = call["function"]["name"]
            def invoke():
                try:
                    args = json.loads(call["function"]["arguments"])
                    text, done = dispatch(cfg, root, actor, target, file, canvas, tool, args)
                    return text, done, True
                except SyntaxError as error:
                    return f"Syntax error on line {error.lineno}: {error.msg}", False, False
                except (Rejected, CanvasError) as refusal:
                    return str(refusal), False, False
                except (ValueError, KeyError, TypeError, StopIteration):
                    return f"Invalid arguments. Use assigned file {file} and target {target}. Check syntax.", False, False
            text, done, ok = journal.tool(prefix+f"/tool-{index}", call, root, file, invoke)
            known = {t["function"]["name"] for t in tools(canvas)}
            trace["calls"].append(dict(name=tool if tool in known else "unknown", ok=ok,
                                       turn=n+1, result_chars=0 if done else len(text[:14000])))
            if done:
                trace.update(edited=True, stop="edit")
                return trace
            key = (tool, call["function"]["arguments"])
            seen[key] = seen.get(key, 0) + 1
            note = "" if seen[key] == 1 else "\nYou already made this exact call and the result has not changed. Try something else."
            messages.append(dict(role="tool", tool_call_id=call["id"], content=text[:14000] + note))
            refused = 0 if ok else refused + 1
            if seen[key] >= LOOP_LIMIT or refused >= REFUSAL_LIMIT:
                trace["stop"] = "loop"
                return trace
    trace["stop"] = "turn-limit"
    return trace
