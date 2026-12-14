#!/usr/bin/env -S python3 -E -s -B
"""Sub0Squad cli-adapter: one hosted model request per job, so Squad's off-machine call count stays true.

A ``qwen*`` model goes through the loopback bridge (qwen_bridge.py), which holds the key and the spend cap. A
``claude*`` model goes through ``claude -p`` with no tools. The prompt is the work card from plan.json, the files the
card includes, the files to write as they stand, and the last attempt's failure. Only the allowed files are written.
"""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import urllib.request

BRIDGE = "http://127.0.0.1:8095/v1/chat/completions"
LIMIT = 60000  # characters of one included file
SYSTEM = (
    "You are one worker in a software team. Write exactly the files you are asked for, complete and working, and nothing "
    "else. Reply with each file as:\n=== FILE: path ===\n<whole file content>\n=== END ===\n"
    "ES modules, no external dependencies, no placeholders or elided code. Tests use node:test and node:assert/strict.\n"
    "Build the card's full scope with depth and polish on clean, reusable modules. Never substitute something simpler than asked; "
    "if part of the card cannot be done, say which part and why after the files."
)
BLOCK = re.compile(r"^=== FILE: (\S+) ===\n(.*?)^=== END ===$", re.S | re.M)


def read(path, limit=LIMIT):
    try:
        return path.read_text(errors="replace")[:limit]
    except OSError:
        return None


def prompt_for(task):
    """The work card plus what the worker needs to see. Falls back to Squad's own short prompt."""
    attempt_dir = Path(task["artifactsDir"])
    workflow, item_id = attempt_dir.parents[2], attempt_dir.parent.name
    parts = [task["promptText"]]
    try:
        plan = json.loads((workflow/"plan.json").read_text())
        item = next(i for i in plan["items"] if i["id"] == item_id)
    except (OSError, ValueError, StopIteration, KeyError):
        return parts[0], []
    card = item.get("card", {})
    parts.append("The whole request:\n" + plan.get("task", ""))
    for label in ("context", "contract"):
        if card.get(label):
            parts.append(f"{label.title()}:\n{card[label]}")
    for label in ("acceptance", "notes", "examples"):
        if card.get(label):
            parts.append(f"{label.title()}:\n" + "\n".join("- " + line for line in card[label]))
    stubs = {entry["path"]: entry["content"] for entry in plan.get("scaffold", [])}
    for name in dict.fromkeys([*card.get("include", []), *item.get("files", [])]):
        content = read(workflow/"project"/name) or stubs.get(name)
        if content:
            parts.append(f"Current {name}:\n```\n{content}\n```")
    number = int(attempt_dir.name.rsplit("-", 1)[-1])
    if number > 1:
        before = attempt_dir.parent/f"attempt-{number - 1}"
        for path in sorted(before.glob("*")):
            if path.is_file() and re.search("fail|gate|error|report", path.name):
                parts.append(f"Your previous attempt failed ({path.name}):\n{read(path, 6000)}")
    return "\n\n".join(parts), item.get("files", [])


def ask_qwen(model, prompt):
    body = dict(model=model, max_tokens=24000, temperature=0.2,
                messages=[dict(role="system", content=SYSTEM), dict(role="user", content=prompt)])
    request = urllib.request.Request(BRIDGE, data=json.dumps(body).encode(), headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=600) as response:
        answer = json.load(response)
    usage = answer.get("usage", {})
    return answer["choices"][0]["message"]["content"], dict(
        promptTokens=usage.get("prompt_tokens"), completionTokens=usage.get("completion_tokens"))


def ask_claude(model, prompt):
    with tempfile.TemporaryDirectory(prefix="s0q-claude-") as empty:
        ran = subprocess.run(["claude", "-p", "--model", model, "--tools", "", "--strict-mcp-config",
                              "--setting-sources", "", "--no-session-persistence", "--output-format", "json",
                              "--system-prompt", SYSTEM], input=prompt, cwd=empty, capture_output=True, text=True, timeout=600)
    answer = json.loads(ran.stdout)
    if ran.returncode or answer.get("is_error"):
        raise RuntimeError("claude failed: " + str(answer.get("result", ran.returncode))[:300])
    usage = answer.get("usage", {})
    read_in = usage.get("cache_read_input_tokens", 0)
    return answer["result"], dict(
        promptTokens=usage.get("input_tokens", 0) + usage.get("cache_creation_input_tokens", 0) + read_in,
        completionTokens=usage.get("output_tokens"), cachedTokens=read_in, costUsd=answer.get("total_cost_usd"))


def write_files(reply, allowed, root):
    """Write the reply's allowed files under ``root``. Returns the names written."""
    written = []
    for name, content in BLOCK.findall(reply.replace("\r\n", "\n")):
        if name in allowed and name not in written:
            content = re.sub(r"\A```[\w.+-]*\n(.*?)^```\n?\Z", r"\1", content, flags=re.S | re.M)
            path = root/name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content)
            written.append(name)
    return written


PROVIDERS = {"qwen": ask_qwen, "claude": ask_claude}  # model name prefix to its one-request call; add a vendor here


def provider(model):
    found = [ask for prefix, ask in PROVIDERS.items() if model.startswith(prefix)]
    if not found:
        raise ValueError("no provider for model " + model)
    return found[0]


def run(task, ask=None):
    model = task.get("model") or "qwen4-35b-a3b"
    outcome = dict(schema="agent-outcome-1", status="failed", identity=dict(vendor=model.split("-")[0], model=model))
    try:
        prompt, allowed = prompt_for(task)
        allowed = allowed or task.get("allowedWritePaths") or re.findall(r"^\S+\.\w+$", task["promptText"], re.M)
        if not allowed:
            return dict(outcome, failureClass="protocol_error", errorDetail="the task names no file to write")
        reply, outcome["usage"] = (ask or provider(model))(model, prompt + "\n\nWrite these files: " + ", ".join(allowed))
        Path(task["artifactsDir"], "reply.txt").write_text(reply)
        written = write_files(reply, allowed, Path(task["workspaceDir"]))
        outcome["nativeArtifacts"] = written
        if sorted(written) == sorted(allowed):
            outcome["status"] = "ok"
        else:
            outcome.update(failureClass="protocol_error",
                           errorDetail="reply lacked: " + ", ".join(sorted(set(allowed) - set(written))))
    except Exception as error:
        outcome.update(failureClass="engine_unavailable", errorDetail=f"{type(error).__name__}: {error}"[:300])
    return outcome


def main(argv):
    if argv[:1] == ["probe"]:
        print(json.dumps(dict(schema="adapter-probe-1", vendor="hosted", ready=True, missingPrereqs=[])))
        return 0
    if argv[:1] != ["run"] or len(argv) != 5:
        return 64
    outcome = run(json.loads(Path(argv[2]).read_text()))
    Path(argv[4]).write_text(json.dumps(outcome))
    return 0 if outcome["status"] == "ok" else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
