"""One QwenCloud fixed-context ledger pair. Local reference answers by default."""
import argparse
import ast
import concurrent.futures
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import textwrap
import time

import canvas_prompts
import cli_identity
import codex_ledger_shootout as base
from collection_064 import REVISION
import fixture_identity
import ledger_harness as ledger
import qwen_smoke as cloud

FIXTURE = "ff4defc921ee35cd0dcac83ee42105ee1d3a05435809452b0ac1db722c090647"
FILES = ("stage_validate.py", "stage_pricing.py", "stage_manifest.py")
REFS = (ledger.REF_VALIDATE, ledger.REF_PRICE_DEDENTED, ledger.REF_MANIFEST)


def infer(key, body, path):
    """Restrict retries to transient transport and server failures. Never retry an answer."""
    for attempt in range(3):
        if attempt:
            time.sleep(2 ** attempt)
        if not cloud.reserve(path, lambda: datetime.now(timezone.utc)):
            raise RuntimeError("local daily budget unavailable")
        try:
            status, data = cloud.send(key, body)
        except (TimeoutError, ConnectionError):
            continue
        if status in (408, 429, 500, 502, 503, 504):
            continue
        if status != 200 or len(data) > 32768:
            raise RuntimeError(f"provider failure (HTTP {status})")
        result = json.loads(data)
        if result["model"] != cloud.MODEL:
            raise RuntimeError("provider model mismatch")
        cloud.bucket(path, add=cloud.cost(result["usage"]))
        choice = result["choices"][0]
        return choice["message"]["content"], dict(attempts=attempt + 1, finish=choice["finish_reason"],
                                                  usage=result["usage"])
    raise RuntimeError("provider unavailable")


def code_only(content, target):
    """Only one complete, assigned Python definition may reach an edit."""
    match = re.fullmatch(r"\s*```(?:python|py)?\s*\n(.*?)\n\s*```\s*", content, re.S)
    code = textwrap.dedent(match[1] if match else content).strip() + "\n"
    nodes = ast.parse(code).body
    if (len(nodes) != 1 or not isinstance(nodes[0], ast.FunctionDef)
            or nodes[0].name != target.split(".")[-1] or nodes[0].decorator_list):
        raise ValueError("unassigned definition")
    return code


def worker(root, arm, i, script, exe, request):
    """Use the same instructions and output contract with either whole files or an isolated fold."""
    actor, target = base.TASKS[i]
    file = FILES[i]
    stage = root / file
    files = ["design.md", file, "ledger_base.py"]
    if arm == "canvas":
        context = canvas_prompts.build_isolated_prefold(root, files, [f"*#{target}"],
                    mcp_script=script, canvas_exe=exe)["text"]
    else:
        context = "\n".join(f"=== {name} ===\n{(root/name).read_text()}" for name in files)
    if target not in context or str(root) in context:
        raise RuntimeError("unexpected context")
    prompt = (f"Implement only {target} in {file} according to design.md. Return only the complete "
              "replacement Python function starting with def, including its signature. No class wrapper, "
              "markdown, explanation, or module-level imports. Preserve the existing API.\n" + context)
    body = json.dumps(dict(model=cloud.MODEL, messages=[dict(role="user", content=prompt)],
                           enable_thinking=False, max_completion_tokens=1536)).encode()
    if len(body) > 24000:
        raise RuntimeError("input cap exceeded")
    content, stats = request(i, body)
    stats.update(target=target, input_bytes=len(body), request_sha256=hashlib.sha256(body).hexdigest())
    try:
        code = code_only(content, target)
    except (ValueError, SyntaxError, TypeError):
        return dict(stats, edited=False)
    if arm == "canvas":
        payload = {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {
            "name": "canvas_edit_section", "arguments": {"actor": actor, "workspaceRoot": str(root),
            "file": file, "target": target, "content": code}}}
        init = {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2024-11-05"}}
        proc = subprocess.run([sys.executable, str(script)], input=json.dumps(init)+"\n"+json.dumps(payload)+"\n",
            text=True, capture_output=True, timeout=30, check=True,
            env={"PATH": os.environ["PATH"], "SUB0CANVAS_EXE": str(exe), "PYTHONDONTWRITEBYTECODE": "1"})
        result = json.loads(proc.stdout.splitlines()[-1])["result"]
        return dict(stats, edited=not result.get("isError", False))
    source = stage.read_text()
    node = next(n for n in ast.walk(ast.parse(source)) if isinstance(n, ast.FunctionDef)
                and n.name == target.split(".")[-1])
    lines = source.splitlines(keepends=True)
    lines[node.lineno-1:node.end_lineno] = [textwrap.indent(code, " " * node.col_offset)]
    stage.write_text("".join(lines))
    return dict(stats, edited=True)


def oracle(root):
    """Execute generated code without host home, network, session bus or writable fixture."""
    command = ["/usr/bin/bwrap", "--unshare-all", "--die-with-parent", "--new-session", "--clearenv",
               "--ro-bind", "/usr", "/usr", "--symlink", "usr/lib", "/lib", "--symlink", "usr/lib64", "/lib64",
               "--proc", "/proc", "--dev", "/dev", "--ro-bind", str(root), "/task", "--chdir", "/task",
               "/usr/bin/python3", "-I", "-B", "-c",
               "import sys,unittest;sys.path.insert(0,'/task');import test_ledger;unittest.main(module=test_ledger)"]
    result = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, timeout=20, env={})
    report = result.stderr.decode(errors="replace")
    if "bwrap:" in report:
        raise RuntimeError("isolated oracle unavailable")
    return result.returncode == 0 and "Ran 7 tests" in report and report.rstrip().endswith("OK")


def pair(directory, script, exe, request, live):
    """Finish Control before Canvas, with concurrent workers inside each arm."""
    directory.mkdir(parents=True, exist_ok=False, mode=0o700)
    identity = cli_identity.check(exe, script, None)
    if base.git_metadata(script.parent) != {"revision": REVISION, "dirty": False}:
        raise RuntimeError("requires clean 0.6.4 checkout")
    results = dict(live=live, model=cloud.MODEL, canvas=identity, fixture=FIXTURE, arms={})
    for arm in base.ARMS:
        root = ledger.setup_sandbox(directory / arm / "workspace", "multi-file")
        if fixture_identity.tree_sha256(root) != FIXTURE:
            raise RuntimeError("unexpected ledger fixture")
        start = time.monotonic()
        with concurrent.futures.ThreadPoolExecutor(3) as pool:
            jobs = [pool.submit(worker, root, arm, i, script, exe, request) for i in range(3)]
            workers = [job.result() for job in jobs]
        results["arms"][arm] = dict(workers=workers, seconds=round(time.monotonic()-start, 3),
                                    passed=oracle(root) and all(w["edited"] for w in workers))
        base.write_json(directory / "result.json", results)
        print(arm, "passed", results["arms"][arm]["passed"], flush=True)
    return all(a["passed"] for a in results["arms"].values())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--send", action="store_true")
    args = parser.parse_args()
    script = Path(os.environ["SUB0CANVAS_MCP"]).resolve()
    exe = Path(os.environ["SUB0CANVAS_EXE"]).resolve()
    if args.send:
        import qwen_keyring
        key = qwen_keyring.lookup()
        if not key or not Path.home().is_absolute():
            raise RuntimeError("missing dedicated key")
        path = Path.home()/".local/state/sub0squad/qwen-smoke.sqlite3"
        def request(i, body):
            return infer(key, body, path)
    else:
        def request(i, body):
            return REFS[i], {"attempts": 0}
    return int(not pair(args.out.resolve(), script, exe, request, args.send))


if __name__ == "__main__":
    raise SystemExit(main())
