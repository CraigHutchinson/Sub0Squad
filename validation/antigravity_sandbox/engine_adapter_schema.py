#!/usr/bin/env python3
"""Canonical JSON schema validators for Sub0Squad's multi-engine backbone (M0).

Covers adapter-probe-1, agent-task-1, agent-outcome-1, and ladder-1 using
Python 3 stdlib only. Shared as the contract reference for native C++23
simdjson parsers (M1/M3) and optional external engine-adapter-1 wrappers.
"""

from __future__ import annotations

from typing import Any

PROVIDER_FAULTS: frozenset[str] = frozenset({
    "quota_exhausted",
    "rate_limited",
    "auth_required",
    "engine_unavailable",
    "engine_timeout",
    "protocol_error",
    "adapter_missing",
})

TASK_FAULTS: frozenset[str] = frozenset({
    "compile_error",
    "test_failure",
    "interface_gap",
    "near_pass",
    "stuck_near_pass",
    "oversize",
    "format_error",
    "scope_violation",
    "unaccepted_section",
})

HARNESS_FAULTS: frozenset[str] = frozenset({
    "harness_defect",
    "workspace_corrupt",
})

ALL_FAILURE_CLASSES: frozenset[str] = PROVIDER_FAULTS | TASK_FAULTS | HARNESS_FAULTS

USAGE_METRIC_KEYS: tuple[str, ...] = (
    "promptTokens",
    "completionTokens",
    "cachedTokens",
    "reasoningTokens",
    "reviewerTokens",
    "wallMs",
    "costUsd",
)


def _is_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def _is_nonneg_number(value: Any) -> bool:
    return (isinstance(value, (int, float)) and not isinstance(value, bool)) and value >= 0


def _is_str_list(value: Any) -> bool:
    return isinstance(value, list) and all(isinstance(item, str) for item in value)


def validate_adapter_probe(doc: Any) -> list[str]:
    """Validate an ``adapter-probe-1`` payload; returns error strings."""
    errors: list[str] = []
    if not isinstance(doc, dict):
        return ["probe document must be a JSON object"]
    if doc.get("schema") != "adapter-probe-1":
        errors.append("schema must equal 'adapter-probe-1'")
    if not isinstance(doc.get("vendor"), str) or not doc["vendor"]:
        errors.append("vendor must be a non-empty string")
    if not isinstance(doc.get("ready"), bool):
        errors.append("ready must be a boolean")
    version = doc.get("version")
    if version is not None and not isinstance(version, str):
        errors.append("version must be a string or null")
    if not isinstance(doc.get("capabilities"), dict):
        errors.append("capabilities must be an object")
    if not _is_str_list(doc.get("missingPrereqs")):
        errors.append("missingPrereqs must be a list of strings")
    return errors


def validate_agent_task(doc: Any) -> list[str]:
    """Validate an ``agent-task-1`` payload; returns error strings."""
    errors: list[str] = []
    if not isinstance(doc, dict):
        return ["task document must be a JSON object"]
    if doc.get("schema") != "agent-task-1":
        errors.append("schema must equal 'agent-task-1'")
    for key in ("workspaceDir", "artifactsDir", "promptText"):
        if not isinstance(doc.get(key), str) or not doc[key]:
            errors.append(f"{key} must be a non-empty string")
    if not _is_str_list(doc.get("allowedWritePaths")):
        errors.append("allowedWritePaths must be a list of strings")
    read_only = doc.get("readOnlyPaths")
    if read_only is not None and not _is_str_list(read_only):
        errors.append("readOnlyPaths must be a list of strings when present")
    timeout = doc.get("timeoutSec")
    if not _is_int(timeout) or timeout <= 0:
        errors.append("timeoutSec must be an integer > 0")
    return errors


def validate_agent_outcome(doc: Any) -> list[str]:
    """Validate an ``agent-outcome-1`` payload; returns error strings."""
    errors: list[str] = []
    if not isinstance(doc, dict):
        return ["outcome document must be a JSON object"]
    if doc.get("schema") != "agent-outcome-1":
        errors.append("schema must equal 'agent-outcome-1'")
    status = doc.get("status")
    if status not in ("ok", "failed"):
        errors.append("status must be 'ok' or 'failed'")
    fc = doc.get("failureClass")
    if status == "ok" and fc is not None:
        errors.append("failureClass must be null when status is 'ok'")
    elif status == "failed" and fc not in ALL_FAILURE_CLASSES:
        errors.append("failureClass must be a known FailureClass when status is 'failed'")
    retry_after = doc.get("retryAfterSec")
    if retry_after is not None and not _is_nonneg_number(retry_after):
        errors.append("retryAfterSec must be null or a non-negative number")

    identity = doc.get("identity")
    if not isinstance(identity, dict):
        errors.append("identity must be an object")
    else:
        for key in ("vendor", "model"):
            if not isinstance(identity.get(key), str) or not identity[key]:
                errors.append(f"identity.{key} must be a non-empty string")

    usage = doc.get("usage")
    if not isinstance(usage, dict):
        errors.append("usage must be an object")
    else:
        for key in USAGE_METRIC_KEYS:
            if key not in usage:
                errors.append(f"usage.{key} must be present (null if unknown)")
            elif usage[key] is not None and not _is_nonneg_number(usage[key]):
                errors.append(f"usage.{key} must be null or a non-negative number")

    if not _is_str_list(doc.get("nativeArtifacts")):
        errors.append("nativeArtifacts must be a list of strings")
    if "concerns" in doc and (not isinstance(doc["concerns"], list) or any(
        not isinstance(concern, dict) or not isinstance(concern.get("kind"), str) or not concern["kind"]
        or not isinstance(concern.get("text"), str) or not concern["text"] for concern in doc["concerns"]
    )):
        errors.append("concerns must contain non-empty kind and text strings")
    return errors


def validate_ladder_spec(doc: Any) -> list[str]:
    """Validate a ``ladder-1`` payload; returns error strings."""
    errors: list[str] = []
    if not isinstance(doc, dict):
        return ["ladder document must be a JSON object"]
    if doc.get("schema") != "ladder-1":
        errors.append("schema must equal 'ladder-1'")
    roles = doc.get("roles")
    if not isinstance(roles, dict) or not roles:
        errors.append("roles must be a non-empty object")
        return errors

    for role, rungs in roles.items():
        if not isinstance(role, str) or not role:
            errors.append("role name must be a non-empty string")
            continue
        if not isinstance(rungs, list) or not rungs:
            errors.append(f"roles.{role} must be a non-empty list")
            continue
        prev_level = -1
        for idx, rung in enumerate(rungs):
            prefix = f"roles.{role}[{idx}]"
            if not isinstance(rung, dict):
                errors.append(f"{prefix} must be an object")
                continue
            level = rung.get("level")
            if not _is_int(level) or level < 0 or level <= prev_level:
                errors.append(f"{prefix}.level must be strictly increasing int >= 0")
            else:
                prev_level = level
            candidates = rung.get("candidates")
            if not _is_str_list(candidates) or not candidates:
                errors.append(f"{prefix}.candidates must be a non-empty list of strings")
            selection = rung.get("selection", "ordered")
            if selection not in ("ordered", "round-robin"):
                errors.append(f"{prefix}.selection must be 'ordered' or 'round-robin'")
            max_attempts = rung.get("maxTaskAttempts", 1)
            if not _is_int(max_attempts) or max_attempts < 1:
                errors.append(f"{prefix}.maxTaskAttempts must be an integer >= 1")
    return errors
