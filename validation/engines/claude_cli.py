"""One headless Claude call through the `claude` command line, and what it used: the one place the squad's validation tools build that call.

EVERY PROMPT GIVEN HERE LEAVES THE MACHINE. Callers run only when the owner asked for such a run (docs/core/status.md section 5).

The call has no tools, no settings, no slash commands, no saved session and an empty working directory: the model sees the system prompt and the
message, nothing of this machine. The command line uses the sign-in it already has; nothing here reads a credential. With a claude.ai sign-in the command line itself adds the
account's e-mail, a line naming the Claude agent and a block about the call's machine to what the model sees (probe of 2026-12-24).

Caching. The command line marks its prompt for Claude's prompt cache itself; this module decides only the layout. Text that is the same across calls
goes in the system prompt, which is sent first, so a later call with the same system prompt reads it from the cache (at a tenth of the input price, or
a twentieth on Sonnet 5.6) instead of paying for it again. A system prompt under the model's minimum (512 tokens on Haiku 5.5 and Sonnet 5.6) is not
cached at all. What a call wrote to and read from the cache is in its usage, so a run shows whether the layout works. The command line is asked for the
five-minute cache lifetime (FORCE_PROMPT_CACHING_5M), whose write price is the one in prices.json; its own default writes for an hour at a higher price.
SUB0SQUAD_CLAUDE_CACHE_1H=1 leaves it at its default, for a run whose calls of one kind are more than five minutes apart.
"""
import functools
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import prices

EFFORTS = ("low", "medium", "high", "xhigh", "max")
# The `CLAUDE*` variables that carry the sign-in or the provider; every other one belongs to the session the caller happens to be in.
SIGN_IN = ("CLAUDE_CONFIG_DIR", "CLAUDE_CODE_OAUTH_TOKEN", "CLAUDE_CODE_USE_BEDROCK", "CLAUDE_CODE_USE_VERTEX", "CLAUDE_CODE_MAX_OUTPUT_TOKENS")
# The command line's own outcome words (`subtype`) and what the squad makes of them.
FAILURES = (("max_budget", "quota_exhausted"), ("rate_limit", "rate_limited"), ("429", "rate_limited"), ("overloaded", "rate_limited"),
            ("credit", "quota_exhausted"), ("usage limit", "quota_exhausted"), ("quota", "quota_exhausted"), ("billing", "quota_exhausted"),
            ("401", "auth_required"), ("auth", "auth_required"), ("login", "auth_required"), ("api key", "auth_required"))
# What the command line says, as an error, of a reply that ran past CLAUDE_CODE_MAX_OUTPUT_TOKENS ("Claude's response exceeded the 2500 output token maximum").
CUT_OFF = "output token maximum"
# How far the command line's cost may stand from the list price before the table or the request is taken to be wrong.
COST_TOLERANCE = 0.02


class ClaudeError(RuntimeError):
    """A call that gave no reply: `kind` is the squad's failure class (quota_exhausted, rate_limited, auth_required, engine_timeout,
    engine_unavailable, provider_refused), `usage` and `cost` (the command line's own figure) what it may still have cost, `calls` the model turns that usage
    is the sum of."""
    def __init__(self, kind, detail, usage=None, cost=0.0, calls=1):
        super().__init__(detail)
        self.kind, self.usage, self.cost, self.calls = kind, usage or {}, cost, calls


# A subscription's spent allowance, in the command line's words ("You've hit your 5-hour limit · resets 12:30am", weekly and per-model alike): waiting for
# the reset is the only cure, so it is a used-up quota and never an engine that is down (calc-haiku-10, calc-haiku-full-2: two runs failed on it).
SPENT_LIMIT = re.compile(r"(hit|reached|exceeded) your .{0,40}limit|(hour|weekly|daily|session|usage|opus|sonnet|haiku) limit\b.{0,40}(reset|reached)|out of .{0,20}usage")


# The provider declining the request under its usage policy ("API Error: <model> can't help with this. ... https://www.anthropic.com/legal/aup"): the same
# request draws the same answer, so it is neither a passing fault nor to be asked again (lylat-haiku-full-1: a dozen calls were).
REFUSAL = "anthropic.com/legal/aup"
REFUSED = "the model's provider refused this request under its usage policy; it is not asked again"


def kind_of(text):
    lower = text.lower()
    if REFUSAL in lower:
        return "provider_refused"
    if SPENT_LIMIT.search(lower):
        return "quota_exhausted"
    return next((kind for word, kind in FAILURES if word in lower), "engine_unavailable")


def command(cli, model, effort, system_file, budget_usd=None, images=False):
    """The argument vector of one call. `budget_usd` is the command line's own stop for this call (its `--max-budget-usd`)."""
    argv = [*cli, "-p", "--model", model, "--tools", "", "--strict-mcp-config", "--setting-sources", "", "--disable-slash-commands",
            "--no-session-persistence", "--system-prompt-file", str(system_file)]
    # The stream, because the `result` alone is only the last turn of a reply (reply_of); a picture can only be given as a block of a streamed message.
    argv += ["--output-format", "stream-json", "--verbose"] + (["--input-format", "stream-json"] if images else [])
    if effort:
        argv += ["--effort", effort]
    if budget_usd is not None:
        argv += ["--max-budget-usd", f"{max(budget_usd, 0.0):.4f}"]
    return argv


def usage_of(reply):
    """The four usage parts (prices.PARTS) of a command-line result."""
    usage = reply.get("usage") or {}
    return {"input": usage.get("input_tokens") or 0, "cacheWrite": usage.get("cache_creation_input_tokens") or 0,
            "cacheRead": usage.get("cache_read_input_tokens") or 0, "output": usage.get("output_tokens") or 0}


def finish_of(stop_reason):
    """The OpenAI-style finish reason the squad reads: `length` for a reply cut off at its limit, `content_filter` for a refusal."""
    return {"max_tokens": "length", "refusal": "content_filter"}.get(stop_reason or "", "stop")


def streamed(prompt, images):
    """The one user message of a call with pictures: the text, then each (media type, base64) image."""
    blocks = [{"type": "text", "text": prompt}]
    blocks += [{"type": "image", "source": {"type": "base64", "media_type": media, "data": data}} for media, data in images]
    return json.dumps({"type": "user", "message": {"role": "user", "content": blocks}}) + "\n"


HEADER = re.compile(r"^=== (?:FILE|EDIT): \S.* ===[ \t]*$", re.M)
BLOCK_END = re.compile(r"^=== END\b", re.M)


def first_line(body):
    """The first line of a block's body that is not a code fence."""
    return next((line.strip() for line in body.splitlines() if line.strip() and not line.startswith("```")), "")


def resumed(partial, turn):
    """`partial` with the next turn of the same reply. Told to resume, a model goes on with the text, or begins the cut file again, or the next one: a block
    begun again replaces its cut one, the whole blocks before it stand, and a header always begins a line, so no reader takes it for a file's text."""
    header = HEADER.search(turn)
    if not partial or not header or BLOCK_END.search(turn, 0, header.start()):
        return partial + turn
    before = turn[:header.start()].strip()
    opened = next(reversed(list(HEADER.finditer(partial))), None)
    if opened and BLOCK_END.search(partial, opened.end()):
        opened = None
    if opened and opened[0].strip() == header[0].strip():
        was, now = first_line(partial[opened.end():]), first_line(turn[header.end():])
        if before or not was or now.startswith(was):
            return partial[:opened.start()] + turn[header.start():]
        return partial + turn[header.end():].removeprefix("\n")   # the header said once more, then the text goes on
    whole, line = partial[:partial.rfind("\n") + 1], partial[partial.rfind("\n") + 1:]
    if line and not before and header[0].startswith(line):
        return whole + turn[header.start():]   # cut inside the header itself
    return partial + ("\n" if line and not before else "") + turn


def reply_of(output):
    """(the command line's `result` object, the model's whole text, the turns the model took: more than one where the command line continued the reply past
    its limit). A reply that runs past CLAUDE_CODE_MAX_OUTPUT_TOKENS is continued by the command line
    itself, up to three more turns ("Output token limit hit. Resume directly"), and `result` holds the LAST turn only: the reply is the text of every
    turn, joined by `resumed` where the model was told to pick up (calc-haiku-full-3: a design division lost its first half twice, was refused for the modules it no
    longer held, and the run failed). The command line's own messages carry the model `<synthetic>` and are no part of it."""
    result, turns, messages = None, [], set()
    for line in output.splitlines():
        if not line.startswith("{"):
            continue
        try:
            entry = json.loads(line)
        except ValueError:
            continue
        if entry.get("type") == "result":
            result = entry
        elif entry.get("type") == "assistant":
            message = entry.get("message") or {}
            if message.get("model") != "<synthetic>":
                messages.add(message.get("id"))   # one for every block of a turn; there are no tools here, so a second turn is a continuation
                turns += [str(block.get("text") or "") for block in message.get("content") or [] if block.get("type") == "text"]
    if result is None:
        raise ValueError("the stream has no result")
    return result, functools.reduce(resumed, turns, ""), max(1, len(messages))


def call(cli, model, system, prompt, *, images=(), effort=None, max_output=None, budget_usd=None, timeout=300):
    """One reply: a dict of `text`, `finish`, `stop` (Claude's stop reason), `usage` (prices.PARTS), `costUsd` (the command line's own figure),
    `listUsd` (prices.json's), `seconds`, `turns` and `denied`. Raises ClaudeError."""
    began = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="s0q-claude-") as work:
        empty = Path(work, "cwd")
        empty.mkdir()
        system_file = Path(work, "system.txt")
        system_file.write_text(system or "Follow the instructions in the message.", encoding="utf-8")
        # A squad run started from a Claude session would pass that session on: the caller's identity, and some 250 prompt tokens a call.
        env = {name: value for name, value in os.environ.items() if not name.startswith("CLAUDE") or name in SIGN_IN}
        if max_output:
            env["CLAUDE_CODE_MAX_OUTPUT_TOKENS"] = str(int(max_output))   # the reply's limit, thinking included
        if env.get("SUB0SQUAD_CLAUDE_CACHE_1H") != "1":
            env["FORCE_PROMPT_CACHING_5M"] = "1"
        try:
            done = subprocess.run(command(cli, model, effort, system_file, budget_usd, bool(images)),
                                  input=streamed(prompt, images) if images else prompt, capture_output=True, text=True,
                                  encoding="utf-8", errors="replace", cwd=empty, env=env, timeout=timeout)
        except subprocess.TimeoutExpired:
            raise ClaudeError("engine_timeout", f"no reply within {timeout} s") from None
        except OSError as error:
            raise ClaudeError("engine_unavailable", str(error)) from None
    try:
        reply, text, calls = reply_of(done.stdout)
    except ValueError:
        detail = f"claude exited {done.returncode}: {(done.stderr or done.stdout).strip()[:500]}"
        raise ClaudeError(kind_of(detail), detail) from None
    usage = usage_of(reply)
    listed = prices.cost(model, usage, calls)   # the usage sums every turn: a long-prompt price is for one turn's prompt, not for their sum
    billed = reply.get("total_cost_usd") or 0.0
    if billed and listed and abs(billed - listed) > COST_TOLERANCE * listed:
        print(f"claude_cli: {model}: the command line's cost ${billed:.6f} and the list price ${listed:.6f} (prices.json) differ by more than "
              f"{COST_TOLERANCE:.0%}", file=sys.stderr, flush=True)
    if reply.get("is_error") and CUT_OFF in str(reply.get("result") or ""):
        # The command line reports a reply still unfinished after its continuations as an error: it is a cut-off, not an engine that is down, and the
        # caller is told so (`length`) and given what was written, as for any other reply that reached its limit (calc-haiku-7: three of these became
        # 502 engine_unavailable).
        return {"text": text, "stop": "max_tokens", "finish": "length", "usage": usage, "costUsd": reply.get("total_cost_usd") or 0.0,
                "listUsd": listed, "seconds": round(time.monotonic() - began, 2), "turns": reply.get("num_turns"), "denied": 0,
                "models": sorted(reply.get("modelUsage") or {})}
    if reply.get("is_error") or not isinstance(reply.get("result"), str):
        said = str(reply.get("result") or "")
        detail = f"claude reported an error: {str(reply.get('subtype') or '')} {said[:400]}".strip()
        kind = "provider_refused" if reply.get("stop_reason") == "refusal" else kind_of(detail)
        if kind == "provider_refused":
            detail = f"{REFUSED}: {said[:400]}"
        raise ClaudeError(kind, detail, usage, reply.get("total_cost_usd") or 0.0, calls)
    finish = finish_of(reply.get("stop_reason"))
    if calls > 1 and finish == "stop":
        finish = "continued"   # whole only as stitched text: the squad keeps what it wrote and takes no verdict from it
    return {"text": text or reply["result"], "stop": reply.get("stop_reason"), "finish": finish, "usage": usage,
            "costUsd": reply.get("total_cost_usd") or 0.0, "listUsd": listed, "seconds": round(time.monotonic() - began, 2),
            "turns": reply.get("num_turns"), "denied": len(reply.get("permission_denials") or []), "models": sorted(reply.get("modelUsage") or {})}


def charge_of(result):
    """What a reply is charged against a budget: the higher of the two cost figures, so a stale price table never lets a run spend past its cap."""
    usage = result.get("usage") or {}
    return {"usd": max(result.get("costUsd") or 0.0, result.get("listUsd") or 0.0),
            "tokens_in": usage.get("input", 0) + usage.get("cacheWrite", 0) + usage.get("cacheRead", 0), "tokens_out": usage.get("output", 0),
            "tokens_cached": usage.get("cacheRead", 0), "tokens_cache_write": usage.get("cacheWrite", 0)}


def openai_usage(result):
    """A reply's usage as the squad's engine client reads it: the whole prompt, the reply, and the cache parts under `prompt_tokens_details`."""
    charge = charge_of(result)
    return {"prompt_tokens": charge["tokens_in"], "completion_tokens": charge["tokens_out"],
            "prompt_tokens_details": {"cached_tokens": charge["tokens_cached"], "cache_write_tokens": charge["tokens_cache_write"]},
            "cost_usd": round(charge["usd"], 6)}
