"""Extract content-free diagnostics from a matched Codex session rollout.

All byte counts describe UTF-8 text retained in the rollout, not tokens or
network wire bytes. Custom-tool output is model-visible wrapper text; MCP
content and structured fields are components of that same text and must not be
added to the wrapper total. Reviewer usage is separately observed telemetry,
not a claim that all reviewer work or account cost is captured.
"""

from __future__ import annotations

import json
import re
from pathlib import Path


_MCP_TOOL = re.compile(r"\bmcp__[A-Za-z0-9_]+")
_REVIEW_FIELDS = ("input_tokens", "cached_input_tokens", "output_tokens", "reasoning_output_tokens")


def _classify(name: object, source: object) -> tuple[str, list[str]]:
    script = source if isinstance(source, str) else ""
    names = sorted(set(_MCP_TOOL.findall(script)))
    if "ALL_TOOLS" in script:
        return "discovery", names
    if names:
        return "mcp", names
    if name in ("exec_command", "write_stdin", "apply_patch") or any(
        token in script for token in ("tools.exec_command", "tools.write_stdin", "tools.apply_patch")
    ):
        return "command", []
    return "other", []


def _size(text: str) -> int:
    return len(text.encode("utf-8"))


def _output_metrics(output: object) -> dict:
    blocks = output if isinstance(output, list) else [{"text": output}] if isinstance(output, str) else []
    text_blocks = [b["text"] for b in blocks if isinstance(b, dict) and isinstance(b.get("text"), str)]
    mcp_objects = content_bytes = structured_bytes = duplicate_bytes = 0
    for text in text_blocks:
        try:
            value = json.loads(text)
        except ValueError:
            continue
        if not isinstance(value, dict) or not isinstance(value.get("content"), list):
            continue
        mcp_objects += 1
        contents = [part["text"] for part in value["content"] if isinstance(part, dict) and isinstance(part.get("text"), str)]
        content_bytes += sum(map(_size, contents))
        structured = value.get("structuredContent")
        if isinstance(structured, dict):
            # Compact JSON is a canonical approximation, not the transport encoding.
            structured_bytes += _size(json.dumps(structured, ensure_ascii=False, separators=(",", ":")))
            rendered = structured.get("rendered")
            if isinstance(rendered, str) and rendered and any(rendered in content for content in contents):
                duplicate_bytes += _size(rendered)
    return {
        "visible_text_bytes": sum(map(_size, text_blocks)),
        "text_block_count": len(text_blocks),
        "mcp_json_objects": mcp_objects,
        "mcp_content_text_bytes": content_bytes,
        "mcp_structured_json_bytes_canonical": structured_bytes,
        "mcp_duplicate_rendered_text_bytes": duplicate_bytes,
    }


def extract_rollout_metrics(path: Path, expected_thread_id: str) -> dict:
    """Read only a verified session and return safe, content-free diagnostics."""
    records = []
    with path.open("r", encoding="utf-8") as stream:
        for line in stream:
            if line.strip():
                records.append(json.loads(line))
    metas = [r.get("payload", {}) for r in records if isinstance(r, dict) and r.get("type") == "session_meta"]
    if len(metas) != 1 or not isinstance(metas[0], dict) or metas[0].get("id") != expected_thread_id:
        raise ValueError("rollout session identity does not match")
    pending = {}
    calls = []
    reviewer = []
    reviewer_ids = {}
    reviewer_invalid = False
    models = set()
    unmatched = 0
    for record in records:
        if not isinstance(record, dict) or not isinstance(record.get("payload"), dict):
            continue
        payload = record["payload"]
        kind = payload.get("type")
        if record.get("type") == "token_usage_record":
            if isinstance(payload.get("model"), str):
                models.add(payload["model"])
        elif record.get("type") == "response_item" and kind in ("custom_tool_call", "function_call"):
            call_id = payload.get("call_id")
            if isinstance(call_id, str):
                category, names = _classify(payload.get("name"), payload.get("input", payload.get("arguments")))
                pending[call_id] = {"category": category, "tool_names": names}
        elif record.get("type") == "response_item" and kind in ("custom_tool_call_output", "function_call_output"):
            call = pending.pop(payload.get("call_id"), None)
            if call is None:
                unmatched += 1
            else:
                calls.append({**call, **_output_metrics(payload.get("output"))})
        elif record.get("type") == "event_msg" and kind == "raw_response_completed" and isinstance(payload.get("guardian"), dict):
            response_id, usage = payload.get("response_id"), payload.get("token_usage")
            if not isinstance(response_id, str) or not isinstance(usage, dict) or any(
                type(usage.get(field)) is not int or usage[field] < 0 for field in _REVIEW_FIELDS
            ):
                reviewer_invalid = True
                continue
            counts = {field: usage[field] for field in _REVIEW_FIELDS}
            if response_id in reviewer_ids:
                if reviewer_ids[response_id] != counts:
                    reviewer_invalid = True
            else:
                reviewer_ids[response_id] = counts
                reviewer.append(counts)
    totals = {field: sum(r[field] for r in reviewer) for field in _REVIEW_FIELDS} if reviewer else None
    return {
        "recorded_models": sorted(models),
        "calls": calls,
        "unmatched_call_count": len(pending),
        "unmatched_output_count": unmatched,
        "reviewer_usage": {
            "observation_available": bool(reviewer),
            "observed_request_count": len(reviewer) if reviewer else None,
            "observed_totals": totals,
            "invalid_event_observed": reviewer_invalid,
            "completeness_known": False,
        },
    }
