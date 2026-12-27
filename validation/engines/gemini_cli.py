"""One headless Gemini call through the Antigravity `agy` command line, and what it used: the one place the squad's validation tools build that call.

EVERY PROMPT GIVEN HERE LEAVES THE MACHINE. Callers run only when the owner asked for such a run (docs/core/status.md section 5).

Model and effort handling. `agy` rejects combining an effort-suffixed `--model` slug (e.g. `gemini-4-hydrogen-medium`) with `--effort`. So this
module resolves `(model, effort)` to the exact `agy models` slug (`<base>-<effort>`) and never passes `--effort`.

Tool containment and images. Calls run in an isolated temporary directory with `--input-format stream-json --output-format stream-json
--disable-slash-commands`, a workspace-local minimal custom agent (`.agents/agents/squad-text.md` with `tools: []`, or `squad-vision.md` with
`tools: [read_file]`, both `skills: []` and `commandExecutionPolicy: off`) to trim `agy`'s default ~13.5k-token tool preamble, and a session-only
`--settings` JSON file (written outside the call's cwd) denying shell, write, URL, and MCP tools as defense-in-depth. When no images are attached,
`read_file` is also denied (`toolPermission: "strict"`). Because `agy --input-format stream-json` accepts `text` content blocks only, attached data-URI
images are decoded into `image-1.<ext>`, ... in the isolated cwd, `read_file` is permitted under `request-review` with `allowNonWorkspaceAccess: false`,
and the prompt directs the model to inspect those files first.

Sessions and usage accounting. `Session` keeps one isolated `cwd`, custom agent, and `conversation_id` across exact multi-turn extensions via
`--conversation <id>`, unlocking Gemini's intra-conversation implicit cache. In `agy`'s `result.usage`, `input_tokens` is fresh uncached input only,
`cache_read_tokens` is cached input, and `output_tokens` already includes `thinking_tokens`. Across resumed turns `agy` reports cumulative totals, so
`delta_usage` subtracts the previous turn's totals for per-turn billing. Gemini implicit caching has no separate cache-write surcharge
(`cacheWrite = 0`). Each session's transient saved conversation is removed best-effort with `agy conversations clean --yes <conversation_id>` on
`close()` unless `keep_conversation=True`.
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

TEXT_AGENT = "squad-text"
VISION_AGENT = "squad-vision"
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
    "Answer directly with text only. Do not call any tools.\n\n"
)
IMAGE_HEADER = (
    "[Execution constraint]\n"
    "You have read_file to inspect attached local image files. Read every attached absolute path first, then answer directly with text only. "
    "Do not call any other tool.\n\n"
)
IMAGE_FILES_HEADER = (
    "[Attached local image files]\n"
    "Read these exact absolute path(s) with read_file first, then answer with text only: {names}\n\n"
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


def write_agent(cwd, has_images, system):
    """Write a minimal workspace-local custom agent into `cwd/.agents/agents/` and return its name."""
    agents_dir = Path(cwd) / ".agents" / "agents"
    agents_dir.mkdir(parents=True, exist_ok=True)
    if has_images:
        name = VISION_AGENT
        frontmatter = (
            "---\n"
            f"name: {name}\n"
            "description: Minimal visual inspection using read_file only.\n"
            "mainAgent: true\n"
            "commandExecutionPolicy: off\n"
            "tools:\n"
            "  - read_file\n"
            "skills: []\n"
            "---\n"
        )
        body = IMAGE_HEADER.rstrip()
    else:
        name = TEXT_AGENT
        frontmatter = (
            "---\n"
            f"name: {name}\n"
            "description: Minimal text completion without tools.\n"
            "mainAgent: true\n"
            "commandExecutionPolicy: off\n"
            "tools: []\n"
            "skills: []\n"
            "---\n"
        )
        body = NO_TOOL_HEADER.rstrip()
    if system:
        body += "\n\n" + system
    (agents_dir / f"{name}.md").write_text(frontmatter + body + "\n", encoding="utf-8")
    return name


def command(cli, slug, settings_file, timeout, *, agent_name=None, conversation_id=None):
    """Argument vector for one headless `agy` stream-json turn (no `--effort`, since `slug` already carries the effort suffix)."""
    argv = [
        *cli,
        "--input-format", "stream-json",
        "--output-format", "stream-json",
        "--model", slug,
        "--disable-slash-commands",
        "--settings", str(settings_file),
        "--print-timeout", f"{max(1, int(timeout))}s",
    ]
    if agent_name:
        argv += ["--agent", agent_name]
    if conversation_id:
        argv += ["--conversation", conversation_id]
    return argv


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
        err = ValueError("the stream has no result")
        err.conversation_id = conversation_id
        raise err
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


def delta_usage(cur_usage, cur_thinking, cur_turns, prev):
    """Convert `agy`'s cumulative session totals into per-turn delta `(usage, thinking, turns, new_cumulative)`."""
    cur_thinking = int(cur_thinking or 0)
    cur_turns_int = int(cur_turns) if cur_turns is not None else None
    cur_cum = {
        "input": int(cur_usage.get("input") or 0),
        "cacheWrite": 0,
        "cacheRead": int(cur_usage.get("cacheRead") or 0),
        "output": int(cur_usage.get("output") or 0),
        "thinking": cur_thinking,
        "turns": cur_turns_int,
    }
    if prev is None:
        return (
            {"input": cur_cum["input"], "cacheWrite": 0, "cacheRead": cur_cum["cacheRead"], "output": cur_cum["output"]},
            cur_thinking,
            cur_turns,
            cur_cum,
        )
    if (cur_cum["input"] >= prev["input"] and cur_cum["cacheRead"] >= prev["cacheRead"]
            and cur_cum["output"] >= prev["output"]):
        d_usage = {
            "input": max(0, cur_cum["input"] - prev["input"]),
            "cacheWrite": 0,
            "cacheRead": max(0, cur_cum["cacheRead"] - prev["cacheRead"]),
            "output": max(0, cur_cum["output"] - prev["output"]),
        }
        d_thinking = max(0, cur_thinking - int(prev.get("thinking") or 0))
        prev_turns = prev.get("turns")
        d_turns = max(1, cur_turns_int - int(prev_turns)) if (cur_turns_int is not None and prev_turns is not None) else cur_turns
        return d_usage, d_thinking, d_turns, cur_cum
    # Defensive fallback if a future `agy` release emits per-turn rather than cumulative counters.
    d_usage = {
        "input": cur_cum["input"],
        "cacheWrite": 0,
        "cacheRead": cur_cum["cacheRead"],
        "output": cur_cum["output"],
    }
    prev_turns = prev.get("turns")
    new_cum = {
        "input": prev["input"] + cur_cum["input"],
        "cacheWrite": 0,
        "cacheRead": prev["cacheRead"] + cur_cum["cacheRead"],
        "output": prev["output"] + cur_cum["output"],
        "thinking": int(prev.get("thinking") or 0) + cur_thinking,
        "turns": (int(prev_turns) + cur_turns_int) if (cur_turns_int is not None and prev_turns is not None) else cur_turns_int,
    }
    return d_usage, cur_thinking, cur_turns, new_cum


def build_turn_prompt(prompt, image_names):
    """Build one stdin user turn payload (system instructions live in the custom agent file)."""
    body = str(prompt or "")
    if image_names:
        header = IMAGE_FILES_HEADER.format(names=", ".join(image_names))
        return header + (body or "Inspect the attached image(s).")
    return body if body.strip() else "Continue."


def build_prompt(system, prompt, image_names):
    """Combine system instructions, prompt text, and execution constraints into one stdin message."""
    header = IMAGE_HEADER.format(names=", ".join(image_names)) if image_names else NO_TOOL_HEADER
    sections = [header.rstrip()]
    if system:
        sections.append("[Role instructions]\n" + system)
    turn = build_turn_prompt(prompt, image_names)
    if turn:
        sections.append("[Request]\n" + turn)
    return "\n\n".join(sections)


class Session:
    """One isolated `agy` workspace, minimal custom agent, and resumable conversation."""

    def __init__(self, cli, model, system, *, has_images=False, effort=None, keep_conversation=False):
        self.base, self.effort, self.slug = normalize_model(model, effort)
        self.cli = list(cli)
        self.has_images = bool(has_images)
        self.keep_conversation = bool(keep_conversation)
        self.conversation_id = ""
        self.cumulative = None
        self.image_count = 0
        self.last_used = time.monotonic()
        self._closed = False
        self._tempdir = tempfile.TemporaryDirectory(prefix="s0q-gemini-")
        try:
            work = Path(self._tempdir.name)
            self.cwd = work / "cwd"
            self.cwd.mkdir()
            self.settings_file = work / "settings.json"
            self.settings_file.write_text(json.dumps(settings_for(self.has_images)), encoding="utf-8")
            self.agent_name = write_agent(self.cwd, self.has_images, system)
        except Exception:
            self._tempdir.cleanup()
            raise

    def send(self, prompt, *, images=(), timeout=600):
        """Send one user turn on this session and return the standard result dict with delta usage."""
        if self._closed:
            raise GeminiError("engine_unavailable", "session is closed")
        if images and not self.has_images:
            raise GeminiError("engine_unavailable", "cannot attach images to a text-only session")
        began = time.monotonic()
        was_resumed = bool(self.conversation_id)
        image_names = []
        for media_type, b64_data in images:
            ext = MIME_EXT.get(media_type)
            if not ext:
                raise GeminiError("engine_unavailable", f"unsupported image media type: {media_type}")
            try:
                raw_bytes = base64.b64decode(b64_data, validate=True)
            except (binascii.Error, ValueError) as error:
                raise GeminiError("engine_unavailable", f"invalid image base64: {error}") from None
            self.image_count += 1
            path = self.cwd / f"image-{self.image_count}{ext}"
            path.write_bytes(raw_bytes)
            image_names.append(str(path.resolve()))
        turn_text = build_turn_prompt(prompt, image_names)
        payload = json.dumps({"event": "user", "message": {"content": turn_text}}) + "\n"
        try:
            done = subprocess.run(
                command(
                    self.cli,
                    self.slug,
                    self.settings_file,
                    timeout,
                    agent_name=self.agent_name,
                    conversation_id=self.conversation_id or None,
                ),
                input=payload,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                cwd=self.cwd,
                timeout=max(1, int(timeout)) + 15,
            )
        except subprocess.TimeoutExpired:
            raise GeminiError("engine_timeout", f"no reply within {timeout} s") from None
        except OSError as error:
            raise GeminiError("engine_unavailable", str(error)) from None
        try:
            reply, text, conv_id, denied, tool_errors = parse_stream(done.stdout)
        except ValueError as err:
            if getattr(err, "conversation_id", ""):
                self.conversation_id = err.conversation_id
            detail = f"agy exited {done.returncode}: {(done.stderr or done.stdout).strip()[:500]}"
            raise GeminiError(kind_of(detail), detail) from None
        if conv_id:
            self.conversation_id = conv_id
        raw_usage = usage_of(reply)
        raw_thinking = int((reply.get("usage") or {}).get("thinking_tokens") or 0)
        d_usage, d_thinking, d_turns, new_cum = delta_usage(raw_usage, raw_thinking, reply.get("num_turns"), self.cumulative)
        status = str(reply.get("status") or "").upper()
        if status != "SUCCESS" or done.returncode != 0:
            self.cumulative = new_cum
            error_msg = str(reply.get("error") or done.stderr or f"agy exited {done.returncode}").strip()
            detail = f"agy reported {status or 'ERROR'}: {error_msg[:400]}"
            raise GeminiError(kind_of(detail), detail, d_usage)
        self.cumulative = new_cum
        self.last_used = time.monotonic()
        listed = prices.cost(self.base, d_usage) or 0.0
        stop = str(reply.get("finished_reason") or reply.get("stop_reason") or "stop")
        return {
            "text": text,
            "finish": finish_of(reply),
            "stop": stop,
            "usage": d_usage,
            "thinkingTokens": d_thinking,
            "costUsd": 0.0,
            "listUsd": listed,
            "seconds": round(time.monotonic() - began, 2),
            "turns": d_turns,
            "denied": denied,
            "toolErrors": tool_errors,
            "model": self.slug,
            "baseModel": self.base,
            "effort": self.effort,
            "conversationId": self.conversation_id,
            "reused": was_resumed,
        }

    def close(self):
        """Remove the transient `agy` conversation (unless kept) and delete the isolated temp directory."""
        if self._closed:
            return
        self._closed = True
        try:
            if self.conversation_id and not self.keep_conversation:
                cleanup_conversation(self.cli, self.conversation_id)
        finally:
            self._tempdir.cleanup()


def call(cli, model, system, prompt, *, images=(), effort=None, timeout=600, keep_conversation=False):
    """One reply: a dict of `text`, `finish`, `stop`, `usage`, `thinkingTokens`, `costUsd`, `listUsd`, `seconds`, `turns`, `denied`,
    `model`, `baseModel`, `effort`, `conversationId`, `reused`. Raises GeminiError."""
    session = Session(cli, model, system, has_images=bool(images), effort=effort, keep_conversation=keep_conversation)
    try:
        return session.send(prompt, images=images, timeout=timeout)
    finally:
        session.close()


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
