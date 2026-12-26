"""One headless Gemini call through the Antigravity `agy` command line, and what it used: the one place the squad's validation tools build that call.

EVERY PROMPT GIVEN HERE LEAVES THE MACHINE. Callers run only when the owner asked for such a run (docs/core/status.md section 5).

Model and effort handling. `agy` rejects combining an effort-suffixed `--model` slug (e.g. `gemini-4-hydrogen-medium`) with `--effort`. So this
module resolves `(model, effort)` to the exact `agy models` slug (`<base>-<effort>`) and never passes `--effort`.

Tool containment and images. Calls run in an isolated temporary directory with `--input-format stream-json --output-format stream-json
--disable-slash-commands` and a session-only `--settings` JSON file (written outside the call's cwd) denying shell, write, URL, and MCP tools. When no
images are attached, `read_file` is also denied (`toolPermission: "strict"`). Because `agy --input-format stream-json` accepts `text` content blocks only,
attached data-URI images are decoded into `image-1.<ext>`, ... in the isolated cwd, `read_file` is permitted under `request-review` with
`allowNonWorkspaceAccess: false`, and the prompt directs the model to inspect those files first.

Usage accounting. In `agy`'s `result.usage`, `input_tokens` is fresh uncached input only, `cache_read_tokens` is cached input, and `output_tokens`
already includes `thinking_tokens`. Gemini implicit caching has no separate cache-write surcharge (`cacheWrite = 0`). Each call's transient saved
conversation is removed best-effort with `agy conversations clean --yes <conversation_id>` unless `keep_conversation=True`.
"""
import base64
import binascii
import json
import re
import subprocess
import tempfile
import time
from pathlib import Path

import prices

EFFORTS = ("low", "medium", "high", "xhigh", "max")
MODEL_EFFORTS = {
    "gemini-4-hydrogen": ("low", "medium", "high", "xhigh"),
    "gemini-helium": ("low", "medium", "high", "xhigh"),
    "gemini-4-neon": ("low", "medium", "high", "xhigh"),
    "gemini-4-carbon": ("low", "medium", "high"),
}
DEFAULT_EFFORT = "medium"
MIME_EXT = {"image/png": ".png", "image/jpeg": ".jpg", "image/gif": ".gif", "image/webp": ".webp"}

SPENT_LIMIT = re.compile(
    r"(hit|reached|exceeded) your .{0,40}limit|"
    r"(?:5-hour|five hour|weekly|daily|session|usage) limit\b.{0,40}(reset|reached|remaining)|"
    r"out of .{0,20}usage"
)
FAILURES = (
    ("resource_exhausted", "quota_exhausted"),
    ("quota", "quota_exhausted"),
    ("credit", "quota_exhausted"),
    ("billing", "quota_exhausted"),
    ("rate_limit", "rate_limited"),
    ("rate limit", "rate_limited"),
    ("429", "rate_limited"),
    ("too many requests", "rate_limited"),
    ("overloaded", "rate_limited"),
    ("authentication required", "auth_required"),
    ("unauthenticated", "auth_required"),
    ("401", "auth_required"),
    ("403", "auth_required"),
    ("auth", "auth_required"),
    ("login", "auth_required"),
    ("api key", "auth_required"),
    ("permission_denied", "auth_required"),
    ("timeout", "engine_timeout"),
    ("timed out", "engine_timeout"),
    ("deadline exceeded", "engine_timeout"),
    ("canceled", "engine_timeout"),
)
NO_TOOL_HEADER = (
    "[Execution constraint]\n"
    "This is a single-turn text completion request. Do not call any tools; answer directly with text only.\n\n"
)
IMAGE_HEADER = (
    "[Execution constraint]\n"
    "This is a single-turn completion with local image file(s) attached at these absolute paths: {names}. "
    "Use read_file with those exact absolute path(s) first, then answer directly with text only. Do not call any other tool.\n\n"
)


class GeminiError(RuntimeError):
    """A call that gave no reply: `kind` is the squad's failure class (quota_exhausted, rate_limited, auth_required, engine_timeout,
    engine_unavailable), `usage` what it may still have cost."""
    def __init__(self, kind, detail, usage=None):
        super().__init__(detail)
        self.kind, self.usage = kind, usage or {}


def normalize_model(model, effort=None):
    """Return `(base, chosen_effort, slug)` for a supported Gemini model. Raises ValueError for unsupported or unpriced models."""
    raw = str(model or "").strip()
    if not raw.startswith("gemini"):
        raise ValueError("this bridge runs Gemini models; the engine names " + (raw or "<empty>"))
    base, suffix_effort = raw, None
    for candidate in EFFORTS:
        suffix = "-" + candidate
        if raw.endswith(suffix):
            base = raw[:-len(suffix)]
            suffix_effort = candidate
            break
    supported = MODEL_EFFORTS.get(base)
    if supported is None or prices.price_of(base) is None:
        raise ValueError("unsupported or unpriced Gemini model: " + raw)
    chosen = effort if effort in EFFORTS else (suffix_effort or DEFAULT_EFFORT)
    if chosen not in supported:
        if chosen == "max":
            chosen = supported[-1]
        elif chosen == "xhigh" and "high" in supported:
            chosen = "high"
        else:
            chosen = DEFAULT_EFFORT if DEFAULT_EFFORT in supported else supported[-1]
    return base, chosen, f"{base}-{chosen}"


def kind_of(text):
    lower = str(text or "").lower()
    if SPENT_LIMIT.search(lower):
        return "quota_exhausted"
    return next((kind for word, kind in FAILURES if word in lower), "engine_unavailable")


def settings_for(has_images):
    """Session-only `settings.json` overrides for `agy`."""
    if has_images:
        return {
            "toolPermission": "request-review",
            "allowNonWorkspaceAccess": False,
            "enableTerminalSandbox": True,
            "permissions": {"deny": ["command(*)", "write_file(*)", "read_url(*)", "execute_url(*)", "mcp(*)"]},
        }
    return {
        "toolPermission": "strict",
        "allowNonWorkspaceAccess": False,
        "enableTerminalSandbox": True,
        "permissions": {"deny": ["command(*)", "write_file(*)", "read_file(*)", "read_url(*)", "execute_url(*)", "mcp(*)"]},
    }


def command(cli, slug, settings_file, timeout):
    """Argument vector for one headless `agy` stream-json turn (no `--effort`, since `slug` already carries the effort suffix)."""
    return [
        *cli,
        "--input-format", "stream-json",
        "--output-format", "stream-json",
        "--model", slug,
        "--disable-slash-commands",
        "--settings", str(settings_file),
        "--print-timeout", f"{max(1, int(timeout))}s",
    ]


def parse_stream(output):
    """Parse `agy --output-format stream-json` NDJSON into `(result, text, conversation_id, denied, tool_errors)`."""
    result = None
    conversation_id = ""
    deltas = []
    denied = 0
    tool_errors = []
    for line in output.splitlines():
        if not line.startswith("{"):
            continue
        try:
            entry = json.loads(line)
        except ValueError:
            continue
        event = entry.get("event")
        if event == "init":
            conversation_id = str(entry.get("conversation_id") or conversation_id)
        elif event == "step_update":
            step = entry.get("step_update") or {}
            if not conversation_id and step.get("conversation_id"):
                conversation_id = str(step["conversation_id"])
            step_type = step.get("step_type")
            if step_type == "agent_response" and step.get("text_delta"):
                deltas.append(str(step["text_delta"]))
            elif step_type == "tool":
                tool_info = step.get("tool_info") or {}
                err = tool_info.get("error")
                if step.get("state") == "ERROR" or err:
                    denied += 1
                    tool_name = str(step.get("tool_name") or tool_info.get("name") or "tool")
                    err_type = str(err.get("type") if isinstance(err, dict) else (err or "ERROR"))
                    tool_errors.append(f"{tool_name}:{err_type}")
        elif event == "result":
            result = entry.get("result") or {}
            if not conversation_id and result.get("conversation_id"):
                conversation_id = str(result["conversation_id"])
    if result is None:
        raise ValueError("the stream has no result")
    text = str(result.get("response") or "") or "".join(deltas)
    return result, text, conversation_id, denied, tool_errors


def usage_of(reply):
    """The four usage parts (prices.PARTS) of an `agy` result. `input_tokens` is fresh input only; `output_tokens` includes thinking."""
    usage = reply.get("usage") or {}
    return {
        "input": int(usage.get("input_tokens") or 0),
        "cacheWrite": 0,
        "cacheRead": int(usage.get("cache_read_tokens") or 0),
        "output": int(usage.get("output_tokens") or 0),
    }


def finish_of(reply):
    """OpenAI-style finish reason mapped from `agy`'s `finished_reason` / `stop_reason`."""
    reason = str(reply.get("finished_reason") or reply.get("stop_reason") or "").lower()
    if reason in ("max_tokens", "length"):
        return "length"
    if reason in ("safety", "refusal", "content_filter"):
        return "content_filter"
    return "stop"


def cleanup_conversation(cli, conversation_id):
    """Best-effort removal of a transient `agy` conversation so bridge calls do not fill disk."""
    if not conversation_id:
        return
    try:
        subprocess.run([*cli, "conversations", "clean", "--yes", conversation_id],
                       capture_output=True, text=True, timeout=10)
    except (OSError, subprocess.SubprocessError):
        pass


def build_prompt(system, prompt, image_names):
    """Combine system instructions, prompt text, and execution constraints into one stdin message."""
    header = IMAGE_HEADER.format(names=", ".join(image_names)) if image_names else NO_TOOL_HEADER
    sections = [header.rstrip()]
    if system:
        sections.append("[Role instructions]\n" + system)
    if prompt:
        sections.append("[Request]\n" + prompt)
    return "\n\n".join(sections)


def call(cli, model, system, prompt, *, images=(), effort=None, timeout=600, keep_conversation=False):
    """One reply: a dict of `text`, `finish`, `stop`, `usage`, `thinkingTokens`, `costUsd`, `listUsd`, `seconds`, `turns`, `denied`,
    `model`, `baseModel`, `effort`, `conversationId`. Raises GeminiError."""
    base, chosen_effort, slug = normalize_model(model, effort)
    began = time.monotonic()
    conversation_id = ""
    try:
        with tempfile.TemporaryDirectory(prefix="s0q-gemini-") as work:
            cwd = Path(work, "cwd")
            cwd.mkdir()
            settings_file = Path(work, "settings.json")
            settings_file.write_text(json.dumps(settings_for(bool(images))), encoding="utf-8")
            image_names = []
            for idx, (media_type, b64_data) in enumerate(images, 1):
                ext = MIME_EXT.get(media_type)
                if not ext:
                    raise GeminiError("engine_unavailable", f"unsupported image media type: {media_type}")
                try:
                    raw_bytes = base64.b64decode(b64_data, validate=True)
                except (binascii.Error, ValueError) as error:
                    raise GeminiError("engine_unavailable", f"invalid image base64: {error}") from None
                name = f"image-{idx}{ext}"
                path = cwd / name
                path.write_bytes(raw_bytes)
                image_names.append(str(path.resolve()))
            combined = build_prompt(system, prompt, image_names)
            payload = json.dumps({"event": "user", "message": {"content": combined}}) + "\n"
            try:
                done = subprocess.run(
                    command(cli, slug, settings_file, timeout),
                    input=payload,
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    cwd=cwd,
                    timeout=max(1, int(timeout)) + 15,
                )
            except subprocess.TimeoutExpired:
                raise GeminiError("engine_timeout", f"no reply within {timeout} s") from None
            except OSError as error:
                raise GeminiError("engine_unavailable", str(error)) from None
        try:
            reply, text, conversation_id, denied, tool_errors = parse_stream(done.stdout)
        except ValueError:
            detail = f"agy exited {done.returncode}: {(done.stderr or done.stdout).strip()[:500]}"
            raise GeminiError(kind_of(detail), detail) from None
        usage = usage_of(reply)
        thinking_tokens = int((reply.get("usage") or {}).get("thinking_tokens") or 0)
        status = str(reply.get("status") or "").upper()
        if status != "SUCCESS" or done.returncode != 0:
            error_msg = str(reply.get("error") or done.stderr or f"agy exited {done.returncode}").strip()
            detail = f"agy reported {status or 'ERROR'}: {error_msg[:400]}"
            raise GeminiError(kind_of(detail), detail, usage)
        listed = prices.cost(base, usage) or 0.0
        stop = str(reply.get("finished_reason") or reply.get("stop_reason") or "stop")
        return {
            "text": text,
            "finish": finish_of(reply),
            "stop": stop,
            "usage": usage,
            "thinkingTokens": thinking_tokens,
            "costUsd": 0.0,
            "listUsd": listed,
            "seconds": round(time.monotonic() - began, 2),
            "turns": reply.get("num_turns"),
            "denied": denied,
            "toolErrors": tool_errors,
            "model": slug,
            "baseModel": base,
            "effort": chosen_effort,
            "conversationId": conversation_id,
        }
    finally:
        if conversation_id and not keep_conversation:
            cleanup_conversation(cli, conversation_id)


def charge_of(result):
    """What a reply is charged against a budget: exact total prompt tokens (`input + cacheRead`), output including thinking, and list-price USD."""
    usage = result.get("usage") or {}
    return {
        "usd": max(result.get("costUsd") or 0.0, result.get("listUsd") or 0.0),
        "tokens_in": usage.get("input", 0) + usage.get("cacheWrite", 0) + usage.get("cacheRead", 0),
        "tokens_out": usage.get("output", 0),
        "tokens_cached": usage.get("cacheRead", 0),
        "tokens_cache_write": usage.get("cacheWrite", 0),
    }


def openai_usage(result):
    """A reply's usage as the squad's engine client reads it."""
    charge = charge_of(result)
    return {
        "prompt_tokens": charge["tokens_in"],
        "completion_tokens": charge["tokens_out"],
        "prompt_tokens_details": {"cached_tokens": charge["tokens_cached"], "cache_write_tokens": charge["tokens_cache_write"]},
        "cost_usd": round(charge["usd"], 6),
    }
