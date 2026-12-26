#!/usr/bin/env -S python3 -E -s -B
"""Sub0Squad cli-adapter: one hosted model request per job, so Squad's off-machine call count stays true.

A ``qwen*`` model goes through its loopback bridge (qwen_bridge.py, which holds the key), a ``claude*`` model through
validation/engines/claude_bridge.py (``SUB0SQUAD_CLAUDE_BRIDGE``, default port 8193), and a ``gemini*`` model through
validation/engines/gemini_bridge.py (``SUB0SQUAD_GEMINI_BRIDGE``, default port 8195). Each bridge holds its run's spend cap, so the workers and every
other role of a run spend from one budget, and each reports what a call wrote to and read from the provider's prompt cache and what it cost. The prompt is the work card from plan.json, the files the
card includes, the files to write as they stand, the earlier draft and how the passes went. Why the last attempt failed and what a review asks are in
Squad's own text (``promptText``), which alone knows whether a verdict still holds. A reviewed repair starts from the best judged coherent draft. Only
the allowed files are written.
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

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parent.parent)]   # beside this file when copied, else validation/
import run_record  # noqa: E402

BRIDGES = {
    "qwen": "http://127.0.0.1:8095/v1",
    "claude": os.environ.get("SUB0SQUAD_CLAUDE_BRIDGE", "http://127.0.0.1:8193/v1"),
    "gemini": os.environ.get("SUB0SQUAD_GEMINI_BRIDGE", "http://127.0.0.1:8195/v1"),
}
LIMIT = 60000  # characters of one included file
PROMPT_BUDGET = (65536 - 24000) * 3  # conservative input estimate, reserving the existing completion allowance
SYSTEM = (
    "You are one worker in a software team. Write exactly the files you are asked for, complete and working, and nothing "
    "else. Reply with each file as:\n=== FILE: path ===\n<whole file content>\n=== END ===\n"
    "ES modules, no external dependencies, no placeholders or elided code. Tests use node:test and node:assert/strict.\n"
    "Build all the card asks, complete and well made, on clean, reusable modules, and nothing it does not: how far the work reaches is the card's to say "
    "(the run's scope shaped it). Never substitute something simpler than asked; "
    "if part of the card cannot be done, say which part and why after the files."
)
SPECIALIST_SYSTEM = SYSTEM.replace(
    "ES modules, no external dependencies, no placeholders or elided code. Tests use node:test and node:assert/strict.",
    "Follow the pinned kit's source format and dependency rules. No placeholders or elided content.")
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


def read(path, limit=LIMIT):
    try:
        return path.read_text(errors="replace")[:limit]
    except OSError:
        return None


def accepted_files(workflow, node=None):
    """What the run's record holds as accepted work, node to {path: text}, asked of the program (run_record.py)."""
    return run_record.accepted(workflow, node)


def accepted_inputs(accepted, items, item):
    """Mirror the gate's dependency closure and file ownership in the worker prompt."""
    by_id = {entry["id"]: entry for entry in items}
    dependencies = set()
    pending = list(item.get("deps", []))
    # A test-* node tests its paired dev-* node, which imports from dev-*'s deps; surface any already-accepted dep sources so tests use exact exports/shapes.
    item_id = item.get("id", "")
    if item_id.startswith("test-"):
        paired = by_id.get("dev-" + item_id[5:])
        if paired:
            pending.extend(d for d in paired.get("deps", []) if d != item_id)
    while pending:
        dependency = pending.pop()
        if dependency not in dependencies and dependency in by_id:
            dependencies.add(dependency)
            pending.extend(by_id[dependency].get("deps", []))
    out = {}
    for dependency in sorted(dependencies):
        record = accepted.get(dependency, {})
        for path in by_id[dependency].get("files", []):
            if path in record:
                out[path] = record[path]
    return out


def previous_passes(attempt_dir):
    """Read live attempts first, then archived retries, newest to oldest."""
    number = int(attempt_dir.name.rsplit("-", 1)[-1])
    node = attempt_dir.parent
    for previous in range(number - 1, 0, -1):
        yield node / f"pass-{previous}"
    archives = sorted(node.glob("prior-retry-[0-9]*"),
                      key=lambda path: int(path.name.rsplit("-", 1)[-1]), reverse=True)
    for archive in archives:
        yield from sorted(archive.glob("pass-[0-9]*"),
                          key=lambda path: int(path.name.rsplit("-", 1)[-1]), reverse=True)


def verdict_of(attempt):
    """What the gate recorded of a pass, {} when it judged nothing."""
    try:
        verdict = json.loads((attempt / "verdict.json").read_text())
    except (OSError, ValueError):
        return {}
    return verdict if isinstance(verdict, dict) else {}


def judged_alike(attempt_dir):
    """The judged passes whose verdicts can be compared, newest first: those the tests of the latest verdict judged (its `testIds`).

    That is this pass's own when Squad judged the earlier draft again under changed tests. A count under other tests says nothing of this one."""
    judged = [attempt for attempt in [attempt_dir, *previous_passes(attempt_dir)]
              if (attempt / "gate.txt").is_file() or (attempt / "verdict.json").is_file()]
    ids = [verdict_of(attempt).get("testIds") for attempt in judged]
    return [attempt for attempt, tests in zip(judged, ids) if tests == ids[0] and attempt != attempt_dir]


def reviewed_draft(attempt_dir, editable):
    """The coherent draft with the fewest failures, only when the immediately preceding pass gave repair guidance."""
    number = int(attempt_dir.name.rsplit("-", 1)[-1])
    if not read(attempt_dir.parent / f"pass-{number - 1}" / "repair-guidance.txt", 4000):
        return None
    best = None
    for attempt in judged_alike(attempt_dir):
        count = re.match(r"GATE FAIL: (\d+) of \d+ tests failed", read(attempt / "gate.txt", 6000) or "")
        if count:
            texts = {path: read(attempt / "out" / path, LIMIT + 1) for path in editable}
            if (all(texts.values()) and all(len(text) <= LIMIT for text in texts.values())
                    and (best is None or int(count[1]) < best[0])):
                best = int(count[1]), attempt.relative_to(attempt_dir.parent).as_posix(), texts
    return best


def gate_history(attempt_dir):
    """Summarise the outcomes of the passes the same tests judged and the changes to their failing cases, including archived retries."""
    history = []
    for attempt in judged_alike(attempt_dir):
        verdict = verdict_of(attempt)
        try:
            observation = json.loads((attempt / "observation.json").read_text())
        except (OSError, ValueError):
            continue
        if not verdict or not isinstance(observation, dict):
            continue
        failures = observation.get("failingTests", [])
        if not isinstance(failures, list):
            continue
        history.append((attempt.relative_to(attempt_dir.parent).as_posix(), verdict, set(failures)))
    lines = []
    previous_failures = None
    for name, verdict, failures in reversed(history):
        summary = f"{name}: {verdict.get('outcome', 'unknown')}, {verdict.get('failed', '?')}/{verdict.get('tests', '?')} failed ({verdict.get('class', 'unknown')})"
        if previous_failures is not None:
            resolved = previous_failures - failures
            introduced = failures - previous_failures
            summary += f"; {len(resolved)} resolved, {len(introduced)} newly failing"
            if introduced:
                summary += "; new failures: " + "; ".join(sorted(introduced))
        lines.append(summary)
        previous_failures = failures
    return "\n".join(lines)


def repair_context(attempt_dir, editable, shown=""):
    """The draft to repair, how the passes went and how to edit it. Why the last one failed is Squad's to tell (`promptText`): it knows whether the
    verdict still holds under the tests as they are now."""
    drafts = {}
    for attempt in previous_passes(attempt_dir):
        previous = attempt.relative_to(attempt_dir.parent).as_posix()
        for path in editable:
            if path not in drafts and (text := read(attempt / "out" / path, 48000)):
                # A draft the prompt already holds as the file's current content is not sent twice (calc-19: a retry prompt more than doubled).
                drafts[path] = "" if text.strip() in shown else f"Draft from {previous} ({path}):\n```\n{text}\n```"
        if len(drafts) == len(editable):
            break
    if best := reviewed_draft(attempt_dir, editable):
        _, previous, texts = best
        drafts = {path: f"Best judged draft {previous} ({path}):\n```\n{text}\n```"
                  for path, text in texts.items()}
    out = [draft for draft in drafts.values() if draft]
    if history := gate_history(attempt_dir):
        out.append("Observed gate trajectory (oldest to newest):\n" + history)
    if drafts:
        syntax_file = Path(__file__).resolve().parents[2] / "registry/prompts/worker/canvas/search-replace-syntax.md"
        edit_syntax = read(syntax_file, 2000) or (
            "=== EDIT: <path> ===\n<<<<<<< SEARCH\n<exact existing lines>\n=======\n<replacement lines>\n>>>>>>> REPLACE\n=== END EDIT ===\n"
        )
        out.append(
            "For targeted repairs to your draft above, you may reply with:\n"
            + edit_syntax.rstrip() + "\n"
            "(one or more SEARCH/REPLACE hunks per file) instead of rewriting the whole file, or use === FILE: path === as usual."
        )
    return out


def latest_drafts(attempt_dir, allowed):
    """Return untruncated previous-pass draft contents for allowed files, for applying === EDIT === hunks."""
    drafts = {}
    if not re.fullmatch(r"pass-\d+", attempt_dir.name):
        return drafts
    if best := reviewed_draft(attempt_dir, allowed):
        return best[2]
    for attempt in previous_passes(attempt_dir):
        for path in allowed:
            if path not in drafts:
                cand = attempt / "out" / path
                if cand.is_file():
                    drafts[path] = cand.read_text(errors="replace").replace("\r\n", "\n")
        if len(drafts) == len(allowed):
            break
    return drafts


def dependency_outline(path, content, owner, contract_limit):
    """Retain the owning contract and declarations when a dependency's implementation is folded."""
    contract = owner.get("card", {}).get("contract", "")
    if len(contract) > contract_limit:
        contract = contract[:contract_limit] + " [contract excerpt]"
    declarations = []
    for line in content.splitlines():
        if re.match(r"^(?:export\s|(?:async\s+)?def\s|class\s|pub\s)", line):
            declarations.append(line.split(" {", 1)[0][:240])
    return f"Dependency {path} (owner {owner.get('id', 'declared input')}):\n{contract}\n" + "\n".join(declarations)


def prompt_for(task):
    """The work card plus what the worker needs to see. Falls back to Squad's own short prompt."""
    attempt_dir = Path(task["artifactsDir"])
    workflow, item_id = attempt_dir.parents[2], attempt_dir.parent.name
    parts = [task["promptText"]]
    try:
        plan = json.loads((workflow/"plan.json").read_text())
        item = next(i for i in plan["items"] if i["id"] == item_id)
    except (OSError, ValueError, StopIteration, KeyError):
        return parts[0], [], SYSTEM
    card = item.get("card", {})
    # Squad's prompt already holds the card, the files it shows and the last failure (cli-agent builds them): each is added here only when it does not.
    said = task["promptText"]
    shown = lambda name, content: f"=== FILE: {name} ===\n{content}" in said
    # Put shared workflow-level static context before node-specific promptText so cross-node worker calls hit prefix caches.
    parts = ["The whole request:\n" + plan.get("task", ""), task["promptText"]]
    for label in ("context", "contract"):
        if card.get(label) and card[label] not in said:
            parts.append(f"{label.title()}:\n{card[label]}")
    for label in ("acceptance", "notes", "examples"):
        lines = "\n".join("- " + line for line in card.get(label) or [])
        if lines and lines not in said:
            parts.append(f"{label.title()}:\n" + lines)
    kit = item.get("kit") or plan.get("kit", "")
    kit_files = workflow / "kits" / kit / "files" if re.fullmatch(r"[a-z0-9-]+/[a-z0-9-]+@[0-9]+", kit) else None
    specialist = False
    if kit_files is not None:
        manifest = read(kit_files.parent / "kit.json")
        if manifest:
            spec = json.loads(manifest)
            specialist = bool(spec.get("authorDiscipline"))
            if specialist:
                parts.append(f"Pinned kit {kit}:\n" + "\n".join(spec.get(key, "") for key in ("brief", "facts")))
    starting = {entry["path"]: entry["content"]
                for group in ("scaffold", "given") for entry in plan.get(group, [])}
    everything = accepted_files(workflow)
    accepted = accepted_inputs(everything, plan["items"], item)
    # Also surface any already-accepted non-test source file explicitly named in the card's contract/context or in why the last attempt failed.
    repair_parts = repair_context(attempt_dir, item.get("files", []), task["promptText"])
    failure = task.get("failure", "")
    card_blob = (card.get("contract", "") or "") + "\n" + (card.get("context", "") or "") + "\n" + failure
    for entry in plan["items"]:
        if entry["id"] == item_id:
            continue
        for rel in entry.get("files", []):
            if rel in accepted or rel.startswith("tests/"):
                continue
            base = Path(rel).name
            if rel in card_blob or base in card_blob:
                cand = everything.get(entry["id"], {}).get(rel)
                if cand:
                    accepted[rel] = cand
    given = {entry["path"] for entry in plan.get("given", [])}
    gate_tests = item.get("gate", {}).get("tests", [])
    given_tests = [name for name in gate_tests if name in given or name in accepted]
    dep_sources = [p for p in accepted if not p.startswith("tests/")]
    explicit = list(dict.fromkeys([*card.get("include", []), *given_tests, *item.get("files", [])]))
    inputs = {}
    for name in dict.fromkeys([*dep_sources, *explicit]):
        content = accepted.get(name, "")[:LIMIT + 1] or starting.get(name)
        if content is None and kit_files is not None:
            path = Path(name)
            if not path.is_absolute() and ".." not in path.parts:
                content = read(kit_files / path, LIMIT + 1)
        if content and not shown(name, content[:LIMIT]):
            if len(content) > LIMIT:
                content = content[:LIMIT] + "\n[Excerpt ends here; remaining file content was not included]"
            inputs[name] = content
    dispute = read(attempt_dir.parent / "dispute.txt", 6000)
    essential = [f"Current {name}:\n```\n{inputs[name]}\n```" for name in explicit if name in inputs]
    dependencies = {name: content for name, content in inputs.items() if name not in explicit}
    available = max(0, PROMPT_BUDGET - sum(len(part) + 2 for part in [*parts, *essential, *repair_parts]) - len(dispute or ""))
    if sum(len(content) + len(name) + 20 for name, content in dependencies.items()) <= available:
        parts.extend(f"Current {name}:\n```\n{content}\n```" for name, content in dependencies.items())
    elif dependencies:
        # Keep every dependency visible through its work card and actual declarations. Prefer
        # complete implementations named by the current card or its editable drafts in the remaining room.
        owners = {path: entry for entry in plan["items"] for path in entry.get("files", [])}
        contract_limit = max(0, available // (2 * len(dependencies)))
        outlines = [dependency_outline(name, content, owners.get(name, {}), contract_limit)
                    for name, content in dependencies.items()]
        parts.append("Folded dependency interfaces (implementation bodies omitted to preserve context; use the actual paths and contracts):\n" + "\n\n".join(outlines))
        remaining = max(0, available - sum(len(outline) + 2 for outline in outlines))
        relevant = "\n".join([card.get("context", ""), card.get("contract", ""), *card.get("notes", []), *repair_parts])
        ordered = sorted(dependencies, key=lambda name: (name not in failure, name not in relevant))
        for name in ordered:
            content = dependencies[name]
            if name in failure or Path(name).stem in relevant or name in relevant:
                entry = f"Current {name}:\n```\n{content}\n```"
                if len(entry) <= remaining:
                    parts.append(entry)
                    remaining -= len(entry) + 2
    parts.extend(essential)
    if item_id.startswith("test-") and dep_sources:
        parts.append("Note: dependency modules shown above reflect their real exports for contract accuracy, but during your stub-run gate modules outside your own deps may still be stubs (`undefined`); never dereference imported constants at top-level module load — read them inside test() bodies.")
    if kit.startswith("web/") and any(path.endswith(".test.mjs") for path in item.get("files", [])):
        parts.append("Browser test lifecycle: register awaited cleanup immediately after every openPage() (for example, in test('case', async t => { const page = await openPage({ html }); t.after(() => page.close()); ... })). A shared variable overwritten by later tests and closed once at suite exit leaks earlier browser contexts. In stub runs, assert missing or wrong result shapes instead of dereferencing an undefined return or waiting for a signal the stub cannot emit. Use the actual accepted dependency imports and reset mutable state independently for each case.")
    if dispute and dispute not in said:
        parts.append(f"Dispute / review guidance for this pass:\n{dispute}")
    parts.extend(repair_parts)
    return "\n\n".join(parts), item.get("files", []), SPECIALIST_SYSTEM if specialist else SYSTEM


def ask_bridge(url, body):
    """One reply from a loopback bridge: (text, usage) with the prompt, completion, cache-read and cache-write tokens, cost and finish reason."""
    request = urllib.request.Request(url + "/chat/completions", data=json.dumps(body).encode(), headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=900) as response:
        answer = json.load(response)
    usage = answer.get("usage", {})
    details = usage.get("prompt_tokens_details") or {}
    return answer["choices"][0]["message"]["content"], dict(
        finish=answer["choices"][0].get("finish_reason"),
        promptTokens=usage.get("prompt_tokens"), completionTokens=usage.get("completion_tokens"),
        cachedTokens=details.get("cached_tokens"), cacheWriteTokens=details.get("cache_write_tokens"), costUsd=usage.get("cost_usd"))


def ask_qwen(model, prompt, system=SYSTEM):
    return ask_bridge(BRIDGES["qwen"], dict(model=model, max_tokens=24000, temperature=0.2,
                                            messages=[dict(role="system", content=system), dict(role="user", content=prompt)]))


def ask_claude(model, prompt, system=SYSTEM):
    """No sampling settings (Claude's current models refuse them); the reply limit counts thinking, so it is larger than qwen's."""
    return ask_bridge(BRIDGES["claude"], dict(model=model, max_tokens=32000,
                                              messages=[dict(role="system", content=system), dict(role="user", content=prompt)]))


def ask_gemini(model, prompt, system=SYSTEM):
    """No sampling settings (agy takes model slug + prompt); the reply limit counts thinking."""
    return ask_bridge(BRIDGES["gemini"], dict(model=model, max_tokens=32000,
                                              messages=[dict(role="system", content=system), dict(role="user", content=prompt)]))


def write_files(reply, allowed, root, base_contents=None, complete=False):
    """Write the reply's allowed files under ``root`` (supporting === FILE === and === EDIT === blocks). Returns the names written.
    ``complete`` says the model stopped by itself, so a last block without its END line is a whole one. A reply continued over turns may
    begin a cut file again: a later whole block replaces the earlier, and an edit applies to what this reply wrote before it."""
    written = {}
    base_contents = base_contents or {}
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
                continue
            hunks = list(HUNK.finditer(content))
            if not hunks:
                continue
            patched = base
            ok = True
            for hunk in hunks:
                search, repl = hunk[1], hunk[2]
                if not search or search not in patched:
                    ok = False
                    break
                patched = patched.replace(search, repl, 1)
            if not ok or not patched.strip():
                continue
            content = patched
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)
        written[name] = content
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
    return {429: "rate_limited", 401: "auth_required", 403: "auth_required", 504: "engine_timeout"}.get(error.code, "engine_unavailable")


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
        prompt, allowed, system = prompt_for(task)
        allowed = allowed or task.get("allowedWritePaths") or re.findall(r"^\S+\.\w+$", task["promptText"], re.M)
        if not allowed:
            return dict(outcome, failureClass="protocol_error", errorDetail="the task names no file to write")
        prompt += "\n\nWrite these files: " + ", ".join(allowed)
        system += SYSTEM_EXTRA.get(model.split("-")[0], "")
        Path(task["artifactsDir"], "prompt.txt").write_text(system + "\n\n" + prompt)
        if ask:
            reply, outcome["usage"] = when_free(lambda: ask(model, prompt))
        elif system == SYSTEM:
            reply, outcome["usage"] = when_free(lambda: provider(model)(model, prompt))
        else:
            reply, outcome["usage"] = when_free(lambda: provider(model)(model, prompt, system))
        finish = outcome["usage"].pop("finish", None)
        outcome["usage"] = {name: value for name, value in outcome["usage"].items() if value is not None}
        if finish == "content_filter":   # a provider's refusal: nothing to write, and the run report counts it
            Path(task["artifactsDir"], "reply.txt").write_text(reply)
            return dict(outcome, failureClass="format_error", errorDetail="the model declined the request (refusal)")
        Path(task["artifactsDir"], "reply.txt").write_text(reply)
        if concerns := reported_concerns(reply):
            outcome["concerns"] = concerns
        drafts = latest_drafts(Path(task["artifactsDir"]), allowed)
        written = write_files(reply, allowed, Path(task["workspaceDir"]), drafts, finish == "stop")
        outcome["nativeArtifacts"] = written
        if sorted(written) == sorted(allowed):
            outcome["status"] = "ok"
        else:
            outcome.update(failureClass="format_error",
                           errorDetail=("reply cut off at the token limit; " if finish == "length" else "") + "reply lacked: " + ", ".join(sorted(set(allowed) - set(written))))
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
