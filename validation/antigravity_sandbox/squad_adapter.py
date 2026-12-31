#!/usr/bin/env -S python3 -E -s -B
"""Sub0Squad cli-adapter: one hosted model request per job, so Squad's off-machine call count stays true.

A ``qwen*`` model goes through its loopback bridge (qwen_bridge.py, which holds the key), a ``claude*`` model through
validation/engines/claude_bridge.py (``SUB0SQUAD_CLAUDE_BRIDGE``, default port 8193), and a ``gemini*`` model through
validation/engines/gemini_bridge.py (``SUB0SQUAD_GEMINI_BRIDGE``, default port 8195). Each bridge holds its run's spend cap, so the workers and every
other role of a run spend from one budget, and each reports what a call wrote to and read from the provider's prompt cache and what it cost.

The prompt is Squad's own text (``promptText``), sent as it is: Squad alone knows which files the gate runs the work with, which draft a failure is about and
whether a verdict still holds, and a second view of the project beside its own contradicted it. The adapter adds only how a reply is written, and applies an
edit to the file as Squad showed it (``currentFiles``). Only the allowed files are written.
"""
import io
import json
import math
import os
from pathlib import Path
import re
import sys
import time
import urllib.error
import urllib.request
from qwen_profiles import PAYG, PROFILE_HEADER

BRIDGES = {
    "qwen": PAYG.loopback_url,
    "claude": os.environ.get("SUB0SQUAD_CLAUDE_BRIDGE", "http://127.0.0.1:8193/v1"),
    "gemini": os.environ.get("SUB0SQUAD_GEMINI_BRIDGE", "http://127.0.0.1:8195/v1"),
}
SYSTEM = (
    "You are one worker in a software team. Write exactly the files you are asked for, complete and working, and nothing "
    "else. Reply with each file as:\n=== FILE: path ===\n<whole file content>\n=== END ===\n"
    "A file whose current content you are shown may instead be changed by edits, each SEARCH block copied exactly from that content:\n"
    "=== EDIT: path ===\n<<<<<<< SEARCH\n<existing lines>\n=======\n<replacement lines>\n>>>>>>> REPLACE\n=== END EDIT ===\n"
    "(one or more SEARCH/REPLACE hunks in a block).\n"
    "Follow the project type's source format and dependency rules. No placeholders or elided content.\n"
    "Build all the card asks, complete and well made, on clean, reusable modules, and nothing it does not: how far the work reaches is the card's to say "
    "(the run's scope shaped it). Never substitute something simpler than asked; "
    "if part of the card cannot be done, say which part and why after the files."
)
# What a more capable model is told beside the shared instructions: a way to say what the harness lacks, which the run report counts (run_kpis.py).
NEED_TOOL = ("\nIf doing this well needs a tool or information you were not given (a command to run, a page to look at, a file not shown), say "
             "what and why in a === CONCERN: need-tool === block before the files, then do all you can without it.")
SYSTEM_EXTRA = {"claude": NEED_TOOL, "gemini": NEED_TOOL}
FILE = re.compile(r"^=== (FILE|EDIT): (\S+) ===\n", re.M)
FOOTER = re.compile(r"^=== END(?: (?:FILE|EDIT))? ===$", re.M)
HUNK = re.compile(r"^<<<<<<< SEARCH\n(.*?)\n=======\n(.*?)\n>>>>>>> REPLACE$", re.M | re.S)
FENCE = re.compile(r"\A```[\w.+-]*\n(.*?)^```\s*\Z", re.S | re.M)
OPEN_FENCE = re.compile(r"\A```[\w.+-]*\n")
CONCERN = re.compile(r"^=== CONCERN: ([a-z-]+) ===\n(.*?)^=== END CONCERN ===\s*", re.M | re.S)
# A block filled in to say there is nothing to say (saysNothing in src/stance.cpp).
NOTHING = re.compile(r"\W*(?:(?:none|nothing|nil|null|n/?a|no(?: (?:concern|question|request|assumption|exclusion|issue|objection)s?)?)"
                     r"(?: (?:at (?:this|the) (?:time|moment|stage)|so far|to (?:report|raise|add|declare)|needed|identified|required|found|raised))?)?\W*", re.I)


def reported_concerns(reply):
    """Read complete concern blocks before any file or edit, never inside source text."""
    first_file = FILE.search(reply)
    prefix = reply[:first_file.start()] if first_file else reply
    return [dict(kind=match[1], text=match[2].strip()) for match in CONCERN.finditer(prefix) if not NOTHING.fullmatch(match[2])]


def ask_bridge(url, body, *, billing_profile=None):
    """One reply from a loopback bridge: (text, usage) with the prompt, completion, cache-read and cache-write tokens, cost and finish reason."""
    headers = {"Content-Type": "application/json"}
    if billing_profile is not None:
        # A Token Plan worker must also refuse an older PAYG bridge which does not understand the profile header.
        if billing_profile != PAYG:
            with urllib.request.urlopen(url.removesuffix("/v1") + "/props", timeout=5) as response:
                if json.load(response).get("billing_profile") != billing_profile.name:
                    raise ValueError("Qwen bridge billing profile mismatch")
        headers[PROFILE_HEADER] = billing_profile.name
    request = urllib.request.Request(url + "/chat/completions", data=json.dumps(body).encode(), headers=headers)
    with urllib.request.urlopen(request, timeout=900) as response:
        answer = json.load(response)
    usage = answer.get("usage", {})
    details = usage.get("prompt_tokens_details") or {}
    return answer["choices"][0]["message"]["content"], dict(
        finish=answer["choices"][0].get("finish_reason"),
        promptTokens=usage.get("prompt_tokens"), completionTokens=usage.get("completion_tokens"),
        cachedTokens=details.get("cached_tokens"), cacheWriteTokens=details.get("cache_write_tokens"), costUsd=usage.get("cost_usd"))


def ask_qwen(model, prompt, system=SYSTEM, *, profile=PAYG):
    url = BRIDGES["qwen"] if profile == PAYG else profile.loopback_url
    return ask_bridge(url, dict(model=model, max_tokens=24000, temperature=0.2,
                                messages=[dict(role="system", content=system), dict(role="user", content=prompt)]),
                      billing_profile=profile)


def ask_claude(model, prompt, system=SYSTEM):
    """No sampling settings (Claude's current models refuse them); the reply limit counts thinking, so it is larger than qwen's."""
    return ask_bridge(BRIDGES["claude"], dict(model=model, max_tokens=32000,
                                              messages=[dict(role="system", content=system), dict(role="user", content=prompt)]))


def ask_gemini(model, prompt, system=SYSTEM):
    """No sampling settings (agy takes model slug + prompt); the reply limit counts thinking."""
    return ask_bridge(BRIDGES["gemini"], dict(model=model, max_tokens=32000,
                                              messages=[dict(role="system", content=system), dict(role="user", content=prompt)]))


def keep_unmentioned(reply, left_out, task):
    """Writes the files a finished reply says nothing of as they were on the worker's earlier pass (``earlierWork``), and returns their names: a worker that
    mended one file of two was refused as "reply lacked" the other (calc-haiku-full-9). A stub is still lacking, and so is a file whose block or edit could
    not be used."""
    named = {header[2] for header in FILE.finditer(reply)}
    kept = sorted(set(task.get("earlierWork", [])) & (left_out - named))
    for name in kept:
        path = Path(task["workspaceDir"], name)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(task["currentFiles"][name].replace("\r\n", "\n"))
    return kept


def write_files(reply, allowed, root, base_contents=None, complete=False, errors=None):
    """Write the reply's allowed files under ``root`` (supporting === FILE === and === EDIT === blocks). Returns the names written.
    ``complete`` says the reply came to its end, so a last block without its END line is a whole one. A reply continued over turns may
    begin a cut file again: a later whole block replaces the earlier, and an edit applies to what this reply wrote before it."""
    written = {}
    failed = {}
    base_contents = {name: text.replace("\r\n", "\n") for name, text in (base_contents or {}).items()}
    reply = reply.replace("\r\n", "\n")
    headers = list(FILE.finditer(reply))
    for index, header in enumerate(headers):
        kind, name = header[1], header[2]
        if name not in allowed:
            continue
        end = headers[index + 1].start() if index + 1 < len(headers) else len(reply)
        block = reply[header.end():end]
        footer = FOOTER.search(block)
        content = block[:footer.start()] if footer else block
        fenced = FENCE.fullmatch(content)
        if fenced:
            content = fenced[1]
        elif not footer and not (complete and index == len(headers) - 1):
            continue   # a raw or unclosed reply may have been cut off
        elif not name.endswith((".md", ".markdown")):
            content = OPEN_FENCE.sub("", content, count=1)   # a fence opened and never closed: no source file starts with one
        if not content.strip():
            continue
        path = root / name
        if kind == "EDIT":
            base = written.get(name, base_contents.get(name))
            if base is None and path.is_file():
                base = path.read_text(errors="replace").replace("\r\n", "\n")
            if base is None:
                failed[name] = f"{name}: edit has no base file"
                continue
            hunks = list(HUNK.finditer(content))
            if not hunks:
                failed[name] = f"{name}: edit block had no SEARCH/REPLACE hunks"
                continue
            patched = base
            ok = True
            for hunk in hunks:
                search, repl = hunk[1], hunk[2]
                if not search or search not in patched:
                    first_line = next((line.strip() for line in search.splitlines() if line.strip()), "")
                    snippet = first_line[:80] if first_line else "(empty SEARCH)"
                    failed[name] = f"{name}: SEARCH block not found: {snippet!r}"
                    ok = False
                    break
                patched = patched.replace(search, repl, 1)
            if not ok:
                continue
            if not patched.strip():
                failed[name] = f"{name}: edit produced an empty file"
                continue
            content = patched
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)
        written[name] = content
        failed.pop(name, None)
    if errors is not None:
        unresolved = {name: msg for name, msg in failed.items() if name not in written}
        if isinstance(errors, dict):
            errors.update(unresolved)
        else:
            errors.extend(unresolved.values())
    return list(written)


PROVIDERS = {"qwen": ask_qwen, "claude": ask_claude, "gemini": ask_gemini}  # model name prefix to its one-request call; add a vendor here


def provider(model):
    found = [ask for prefix, ask in PROVIDERS.items() if model.startswith(prefix)]
    if not found:
        raise ValueError("no provider for model " + model)
    return found[0]


def http_failure(error):
    """Map the bridge's sanitised status to the harness's provider outcomes."""
    with error:
        try:
            code = json.loads(error.read(4096)).get("error")
        except (ValueError, AttributeError):
            code = None
    if error.code == 402 or code in ("insufficient_quota", "quota_exhausted"):
        return "quota_exhausted"
    return {429: "rate_limited", 401: "auth_required", 403: "auth_required", 422: "provider_refused",
            504: "engine_timeout"}.get(error.code, "engine_unavailable")


BUSY_WAIT = 600  # seconds one job waits in total for a free bridge slot


def when_free(call):
    """``call()``, asked again after a doubling wait while the bridge says every slot holds another job's call. It refuses before anything is sent upstream,
    so asking again costs nothing; past ``BUSY_WAIT`` seconds of waiting the refusal is the outcome. A provider's own 429 (rate limit, quota) is not
    repeated here: the harness decides that."""
    waited, delay = 0, 1
    while True:
        try:
            return call()
        except urllib.error.HTTPError as error:
            if error.code != 429:
                raise
            with error:
                body = error.read(4096)
            if b"slots busy" not in body or waited >= BUSY_WAIT:
                raise urllib.error.HTTPError(error.url, error.code, error.reason, error.headers, io.BytesIO(body)) from None
        time.sleep(delay)
        waited, delay = waited + delay, min(delay * 2, 30)


def run(task, ask=None):
    model = task.get("model") or ""
    outcome = dict(schema="agent-outcome-1", status="failed", identity=dict(vendor=model.split("-")[0] or "hosted", model=model))
    # Every model this adapter calls is hosted: it sends nothing the squad did not approve to leave the machine (the engine's `offmachine=1`, or a
    # Claude model, under the owner's consent), and calls only the model the engine names.
    if not model:
        return dict(outcome, failureClass="protocol_error", errorDetail="the engine names no model (model=...)")
    if not task.get("offMachine"):
        return dict(outcome, failureClass="protocol_error",
                    errorDetail="the task is not approved to leave this machine: give the engine offmachine=1 and the owner's consent")
    try:
        prompt = task["promptText"]
        allowed = task.get("allowedWritePaths") or re.findall(r"^\S+\.\w+$", prompt, re.M)
        if not allowed:
            return dict(outcome, failureClass="protocol_error", errorDetail="the task names no file to write")
        system = SYSTEM + SYSTEM_EXTRA.get(model.split("-")[0], "")
        Path(task["artifactsDir"], "prompt.txt").write_text(system + "\n\n" + prompt)
        if ask:
            reply, outcome["usage"] = when_free(lambda: ask(model, prompt))
        elif system == SYSTEM:
            reply, outcome["usage"] = when_free(lambda: provider(model)(model, prompt))
        else:
            reply, outcome["usage"] = when_free(lambda: provider(model)(model, prompt, system))
        finish = outcome["usage"].get("finish")
        ended = finish in ("stop", "continued")   # a reply joined from several turns came to its end too
        outcome["usage"] = {name: value for name, value in outcome["usage"].items() if value is not None}
        if finish == "content_filter":   # a provider's refusal: nothing to write, and the run report counts it
            Path(task["artifactsDir"], "reply.txt").write_text(reply)
            return dict(outcome, failureClass="format_error", errorDetail="the model declined the request (refusal)")
        Path(task["artifactsDir"], "reply.txt").write_text(reply)
        if concerns := reported_concerns(reply):
            outcome["concerns"] = concerns
        edit_errors = []
        written = write_files(reply, allowed, Path(task["workspaceDir"]), task.get("currentFiles"), ended, errors=edit_errors)
        if written and ended:
            written += keep_unmentioned(reply, set(allowed) - set(written), task)
        outcome["nativeArtifacts"] = written
        if sorted(written) == sorted(allowed):
            outcome["status"] = "ok"
        else:
            written_set = set(written)
            detail = ("reply cut off at the token limit; " if finish == "length" else "") + "reply lacked: " + ", ".join(sorted(set(allowed) - written_set))
            unresolved = [err for err in edit_errors if err.split(": ", 1)[0] not in written_set]
            if unresolved:
                detail += "; " + "; ".join(unresolved)
            outcome.update(failureClass="format_error", errorDetail=detail)
    except urllib.error.HTTPError as error:
        try:
            retry_after = float(error.headers.get("Retry-After", "")) if error.headers else 0
        except (ValueError, TypeError):
            retry_after = 0
        if math.isfinite(retry_after) and retry_after > 0:
            outcome["retryAfterSec"] = retry_after
        outcome.update(failureClass=http_failure(error), errorDetail=f"bridge HTTP {error.code}")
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
