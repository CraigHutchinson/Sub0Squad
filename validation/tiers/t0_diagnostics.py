"""Shadow retry diagnostics and fixture-specific golden path checks."""
from collections import Counter
import json
from pathlib import Path
import re


FENCE = re.compile(r"^(\x60{3,})$\n(.*?)^\1(?:\n|\Z)", re.MULTILINE | re.DOTALL)
VERDICT = re.compile(r"^### Verdict, turn (-?\d+) \([^\n]*\)\n\n$", re.MULTILINE)
DUPLICATE = re.compile(
    r"\bredefinition\b|\bredeclaration\b|cannot be overloaded with|has the same name as the class",
    re.IGNORECASE,
)


def classify(verdict):
    if verdict.startswith(("staged (does not compile", "stopped: the same compile error")):
        return "duplicateDeclaration" if DUPLICATE.search(verdict) else "compileFailure"
    if verdict.startswith("committed; GATE FAIL:"):
        if "INTERFACE MISMATCH" in verdict:
            return "interfaceFailure"
        if "crashed " in verdict and "before it reported" in verdict:
            return "testCrash"
        return "behaviorFailure"
    if verdict.startswith(("transaction refused:", "stopped: the same refusal", "stagnated: the transaction")):
        return "transactionRefusal"
    if verdict.startswith("no transaction"):
        return "noTransaction"
    if verdict.startswith("bounded plan cut off"):
        return "planCutoff"
    if verdict.startswith("cut off at the token limit"):
        return "replyContinuation"
    if verdict.startswith("read request refused"):
        return "readRefusal"
    if verdict.startswith("the engine call failed"):
        return "engineFailure"
    return None


TURN = re.compile(r"^## Turn (\d+) ", re.MULTILINE)
USAGE = re.compile(r"^### Reply, turn \d+ \([^\n]*\): (\d+) prompt tokens, (\d+) completion tokens", re.MULTILINE)


def _read_store_body(store_dir, text_id):
    if not text_id:
        return ""
    body = store_dir / ".bodies" / text_id
    return body.read_text(encoding="utf-8", errors="replace") if body.is_file() else ""


def attempt_conversation_text(attempt):
    """Return legacy `conversation.md` or reconstruct the equivalent transcript from unified `store/`."""
    path = attempt / "conversation.md"
    if path.is_file():
        return path.read_text(encoding="utf-8", errors="replace")
    m = re.fullmatch(r"attempt-(\d+)", attempt.name)
    if not m or attempt.parent.parent.name != "items":
        return ""
    attempt_no = int(m.group(1))
    item_id = attempt.parent.name
    store_dir = attempt.parent.parent.parent / "store"
    seg_dir = store_dir / "segments"
    if not seg_dir.is_dir():
        return ""
    entries = []
    for seg in sorted(seg_dir.glob("*.ndjson")):
        for line in seg.read_text(encoding="utf-8", errors="replace").splitlines():
            if not line.strip():
                continue
            try:
                ev = json.loads(line)
            except json.JSONDecodeError:
                continue
            if ev.get("kind") != "item.put@1":
                continue
            payload = ev.get("payload") or {}
            if payload.get("layer") != "control":
                continue
            data = payload.get("data") or {}
            if not isinstance(data, dict) or data.get("part") != item_id or data.get("attempt") != attempt_no:
                continue
            kind = payload.get("kind", "")
            order = 0 if kind == "transcript" else 1 if kind == "verdict" else 2
            entries.append((int(data.get("turn", 0)), str(data.get("section", "")), order, str(ev.get("subject", "")), kind, data))
    entries.sort()
    lines = []
    for turn, _sec, _order, _key, kind, data in entries:
        if kind == "transcript":
            lines.append(f"## Turn {turn} (00:00)\n")
            prompt_text = _read_store_body(store_dir, data.get("promptTextId", ""))
            if prompt_text:
                sys_marker = "=== system ===\n"
                if sys_marker in prompt_text:
                    after_sys = prompt_text.split(sys_marker, 1)[1]
                    sys_block = after_sys.split("\n=== ", 1)[0]
                    lines.append(f"### Sent as system\n\n```\n{sys_block}\n```\n")
            extra = ""
            if float(data.get("promptMs", 0) or 0) > 0:
                extra += f", {float(data['promptMs']) / 1000.0:.1f} s prompt"
            if int(data.get("cachedTokens", 0) or 0) > 0:
                extra += f", {int(data['cachedTokens'])} of them already cached on the slot"
            lines.append(
                f"### Reply, turn {turn} (00:00): {int(data.get('tokensIn', 0) or 0)} prompt tokens, "
                f"{int(data.get('tokensOut', 0) or 0)} completion tokens, finish `{data.get('finish', '')}`{extra}\n"
            )
            answer_text = _read_store_body(store_dir, data.get("answerTextId", ""))
            lines.append(f"Answer:\n\n```\n{answer_text}\n```\n")
        elif kind == "verdict":
            verdict_text = _read_store_body(store_dir, data.get("verdictTextId", "")) or str(data.get("verdict", ""))
            if verdict_text:
                lines.append(f"### Verdict, turn {turn} (00:00)\n\n```\n{verdict_text}\n```\n")
    return "\n".join(lines)


def repair_diagnostics(attempts):
    """Count each observed verdict class once per attempt and model call."""
    counts = Counter()
    for attempt in attempts:
        text = attempt_conversation_text(attempt)
        if not text:
            continue
        seen = set()
        for fence in FENCE.finditer(text):
            # The server reply is itself fenced. Only a preceding harness verdict heading can classify a block.
            heading = VERDICT.search(text, max(0, fence.start() - 200), fence.start())
            if heading is None or int(heading[1]) < 0:
                continue
            if category := classify(fence[2]):
                seen.add((int(heading[1]), category))
        counts.update(category for _, category in seen)
    return dict(sorted(counts.items()))


def stage_trace(attempt):
    text = attempt_conversation_text(attempt)
    if not text:
        return []
    calls = []
    current = None
    previous_end = 0
    for fence in FENCE.finditer(text):
        headings = text[previous_end:fence.start()]
        previous_end = fence.end()
        if turn := TURN.search(headings):
            current = {"call": int(turn[1]), "requested": "act", "outcomes": []}
            calls.append(current)
        if current is None:
            continue
        if "### Sent as system\n\n" in headings and "On a plan turn, follow the plan-only instruction" in fence[2]:
            current["requested"] = "plan" if current["call"] == 0 else "replan"
        if usage := USAGE.search(headings):
            current.update(pp=int(usage[1]), tg=int(usage[2]))
        if verdict := VERDICT.search(headings):
            if int(verdict[1]) != current["call"]:
                continue
            value = fence[2]
            outcome = classify(value)
            if value.startswith("plan written"):
                outcome = "plan"
            elif value.startswith("read request:"):
                outcome = "read"
            elif "self-check passed:" in value:
                outcome = "passed"
            if outcome and outcome not in current["outcomes"]:
                current["outcomes"].append(outcome)
    return calls


def workflow_jobs(run):
    jobs = []
    for journal in sorted((run / "state/journal").glob("journal-*.ndjson")):
        for row in journal.read_text(encoding="utf-8", errors="replace").splitlines():
            if '"jobSubmitted"' not in row:
                continue
            try:
                event = json.loads(row)
                if event["type"] != "jobSubmitted":
                    continue
                spec = event["d"]["spec"]
                if spec.get("workflow") != "w-000001":
                    continue
                jobs.append({key: spec[key] for key in ("role", "tool", "attempt") if key in spec})
            except (ValueError, KeyError):
                continue
    return jobs


def load_golden_paths():
    return json.loads(Path(__file__).with_name("t0-golden-paths.json").read_text(encoding="utf-8"))


def compare_golden_path(registry, name, key, engine, arm, profile, counts, observed):
    """Allowances are explicit fixture policy. These findings never vote on acceptance."""
    case = registry["cases"].get(name)
    if (not case or case["key"] != key or registry["engine"] != engine
            or registry["editAddress"] != arm or registry["workflowProfile"] != profile):
        return {"calibration": "uncalibrated", "counts": counts, "warnings": []}
    observed = {**counts, **observed}
    limits = {**case["golden"]["trajectory"], **case["allow"]}
    warnings = [{"kind": kind, "observed": actual, "allowed": limits.get(kind, 0)}
                for kind, actual in sorted(observed.items()) if actual > limits.get(kind, 0)]
    return {"calibration": "golden", "counts": counts, "warnings": warnings}
