#!/usr/bin/env python3
"""An OpenAI-compatible engine on loopback, answered by headless Claude calls (claude_cli.py): every model role of a squad run can use it, and the
squad's hosted workers reach it through squad_adapter.py, so one bridge holds one run's whole spend.

EVERY PROMPT IT SERVES LEAVES THE MACHINE (the task card, the plan, the project's code). The standing rule is local models only (docs/core/status.md
section 5), so it does not start without --send-off-machine, and it is run only when the owner asks for such a run.

Spend. Every call is reserved against a persistent per-port budget before it is sent (bridge_core.py): a USD cap and a call ceiling the owner sets.
At either the bridge answers 402 without a call, and the squad pauses the workflow; `--adjust-budget` or `--reset-budget` then lets `project resume`
go on from where it stopped. Each call is also given the cap's remainder as the command line's own `--max-budget-usd`. A charge is the higher of the
command line's cost figure and prices.json's, so the cap holds even when one of them is stale.

Cache. Claude's prompt cache keeps a marked prefix; the command line is expected to mark the end of the system prompt (unproven until a probe). The squad's role rules are its system
messages, so they are cached for every call of a role; the bridge also moves the prefix a role's calls share inside their message to the system
prompt (Prefixes), as qwen's server reuses it by itself. Each call's cache writes and reads are in its usage, its log line and the squad's ledger.

What a request may set: `reasoning_effort` (an engine profile's `effort=`) is the call's effort, otherwise the bridge's `--effort`; `max_tokens` is the
reply's limit, thinking included. Sampling settings, seeds, slots and the rest of `chat_template_kwargs` have no meaning here and are ignored. The reply arrives
whole, so a stream is one piece and early abort saves nothing. An unfinished assistant message cannot be prefilled: it is shown, and the model is
asked to continue it.

    python validation/engines/claude_bridge.py --send-off-machine --model claude-haiku-5-5 --cap 5 --max-calls 1500 --log <dir>
    sub0squad do "..." --agent llm --engine plan=http://127.0.0.1:8193/v1,model=claude-haiku-5-5,ctx=200000,slots=4,offmachine=1
    claude_bridge.py --budget-status | --adjust-budget --cap N | --reset-budget      (no call is made)
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import sys
import threading
from http.server import BaseHTTPRequestHandler
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bridge_core  # noqa: E402
import claude_cli  # noqa: E402

LEDGER = Path.home() / ".local/state/sub0squad/claude-bridge.sqlite3"
LOOPBACK_HOSTS = ("127.0.0.1", "localhost")
MAX_BODY = 8 * 1024 * 1024
# A shared prefix is moved into the system prompt only when it is long enough for Claude to cache: about the 512-token minimum, at the 3 to 4
# characters a token these prompts run at.
SPLIT_MIN = 4096
MARK = "\n\n[The message to you starts here and goes on after this system prompt.]\n"
STATUS = {"quota_exhausted": 402, "rate_limited": 429, "auth_required": 401, "engine_timeout": 504}


DATA_URI = re.compile(r"^data:(image/(?:png|jpeg|gif|webp));base64,([A-Za-z0-9+/=]+)$")


def text_of(content, images):
    """A message's text: a plain string, or the text parts of a list. Its pictures (data URIs) are added to `images`; anything that cannot be passed on
    is refused, never dropped: a reviewer sent no screenshot reports the product unverified, and the run fails on it (calc-haiku-2)."""
    if isinstance(content, str):
        return content
    parts = content if isinstance(content, list) else []
    texts = [str(part.get("text", "")) for part in parts if isinstance(part, dict) and part.get("type") == "text"]
    for part in parts:
        if not isinstance(part, dict) or part.get("type") == "text":
            continue
        found = DATA_URI.match(str((part.get("image_url") or {}).get("url", ""))) if part.get("type") == "image_url" else None
        if not found:
            raise ValueError("a message part that is neither text nor an image in a data URI")
        images.append(found.groups())
        texts.append(f"[image {len(images)}, attached after this message]")
    return "\n".join(texts)


def render(messages):
    """(system prompt, user prompt) for a conversation, which one headless call takes as two texts. Every system message goes in the system prompt,
    which the command line sends first and the cache keeps: the squad's role rules are the same on every call of a role. Later turns are appended to
    the first message, so each turn's text starts with the one before it (Prefixes)."""
    system = "\n\n".join(m["content"] for m in messages if m["role"] == "system")
    turns = [m for m in messages if m["role"] != "system"]
    parts = []
    for index, m in enumerate(turns):   # the first message stands as it is, so a conversation's text only ever grows at its end
        parts.append(m["content"] if index == 0 and m["role"] == "user" else
                     ("[your earlier reply]\n" if m["role"] == "assistant" else "[message to you]\n") + m["content"])
    if turns and turns[-1]["role"] == "assistant":
        parts.append("[message to you]\nYour last reply above is unfinished. Output only what comes next, starting exactly where it stops: "
                     "no repetition, no preamble, no fence.")
    return system, "\n\n".join(parts)


class Prefixes:
    """Claude's cache for the command line: what qwen's server does by itself. A prompt cache keeps a prefix only up to a marked point, and the
    command line marks the end of the system prompt; one user message is one block, so text two calls share inside it is paid for twice. So the
    bridge remembers, per system prompt, the last message it sent, and moves the whole lines a new message shares with it (or with the prefix it
    moved before, which it keeps while messages still start with it) to the end of the system prompt. A growing conversation, flattened into one
    message, then reads all its earlier turns from the cache. A prefix shorter than SPLIT_MIN is left where it is."""
    def __init__(self):
        self.lock = threading.Lock()
        self.known = {}   # digest of the system prompt: (the prefix moved last, the last message)

    def split(self, system, prompt):
        """(system prompt, message) to send: `system` with the shared prefix after MARK, and the rest of `prompt`, never blank: the command line refuses
        a message of white space only, and a request asked again word for word shares all of itself (calc-haiku-11: three calls lost)."""
        key = hashlib.sha256(system.encode("utf-8")).hexdigest()
        with self.lock:
            kept, last = self.known.get(key, ("", ""))
            if kept and prompt.startswith(kept) and prompt[len(kept):].strip():
                chosen = kept
            else:
                common = os.path.commonprefix([last, prompt.rstrip()[:-1]])
                chosen = common[:common.rfind("\n") + 1]
                chosen = chosen if len(chosen) >= SPLIT_MIN else ""
            self.known[key] = (chosen or kept, prompt)
        return (system + MARK + chosen, prompt[len(chosen):]) if chosen else (system, prompt)


class Bridge:
    def __init__(self, args, meter):
        self.args, self.meter = args, meter
        self.lock = threading.Lock()
        self.prefixes = Prefixes()
        self.log = Path(args.log).resolve() if args.log else None
        if self.log:
            self.log.mkdir(parents=True, exist_ok=True)

    def complete(self, request):
        """(one reply from claude_cli.call, the effort it ran at). Raises claude_cli.ClaudeError; the caller has reserved the call and charges it."""
        images = []
        messages = [{"role": str(m["role"]), "content": text_of(m.get("content"), images)} for m in request["messages"]]
        effort = request.get("reasoning_effort") or (request.get("chat_template_kwargs") or {}).get("reasoning_effort")   # the squad sends it in the latter
        effort = effort if effort in claude_cli.EFFORTS else self.args.effort
        limit = request.get("max_tokens")
        system, prompt = self.prefixes.split(*render(messages))
        model = self.model_of(request)
        result = claude_cli.call(self.args.cli, model, system, prompt, images=images, effort=effort,
                                 max_output=limit if isinstance(limit, int) and limit > 0 else None,
                                 budget_usd=self.meter.remaining_usd(), timeout=self.args.timeout)
        return dict(result, model=model, systemChars=len(system), messageChars=len(prompt)), effort

    def model_of(self, request):
        """The model this call runs: the one the engine profile names, so a ladder's rungs differ on one bridge; `--model` when it names none. One cap
        covers them all. A name that is not a Claude model is refused (ValueError) rather than answered by another model than the profile says."""
        named = str(request.get("model") or "")
        if named and not named.startswith("claude"):
            raise ValueError("this bridge runs Claude models; the engine names " + named)
        return named or self.args.model

    def note(self, record):
        """Counts, cost and timing only: the squad's own traces hold the texts."""
        line = json.dumps(record)
        print(line, flush=True)
        if self.log:
            with self.lock, open(self.log / "calls.jsonl", "a", encoding="utf-8") as out:
                out.write(line + "\n")


def handler_for(bridge):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *_):
            pass

        def send(self, status, body, kind="application/json"):
            data = (body if isinstance(body, str) else json.dumps(body)).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(data)
            self.close_connection = True

        def refused(self):
            """A web page must not spend the owner's quota: no request from a browser, none for another host name (DNS rebinding)."""
            if self.headers.get("Origin") or self.headers.get("Host", "").rsplit(":", 1)[0] not in LOOPBACK_HOSTS:
                self.send(403, {"error": "only a local program may call this engine"})
                return True
            return False

        def do_GET(self):
            if self.refused():
                return
            meter = bridge.meter
            if self.path == "/health":
                self.send(200, {"status": "ok", **meter.report()})
            elif self.path == "/usage":
                self.send(200, meter.report())
            elif self.path == "/ready":
                self.send(*meter.readiness())
            elif self.path == "/props":
                self.send(200, {"total_slots": meter.slots, "model_alias": bridge.args.model, "default_generation_settings": {"n_ctx": bridge.args.context}})
            elif self.path == "/slots":
                self.send(200, meter.slot_status())
            elif self.path == "/v1/models":
                self.send(200, {"object": "list", "data": [{"id": bridge.args.model, "object": "model"}]})
            else:
                self.send(404, {"error": "not served"})

        def do_POST(self):
            if self.refused():
                return
            if self.path != "/v1/chat/completions":
                return self.send(404, {"error": "not served"})
            try:
                length = int(self.headers.get("Content-Length", ""))
                if not 0 < length <= MAX_BODY or self.headers.get_content_type() != "application/json":
                    raise ValueError("a JSON body with its length is needed")
                request = json.loads(self.rfile.read(length))
                if not isinstance(request.get("messages"), list) or not request["messages"] or not all("role" in m for m in request["messages"]):
                    raise ValueError("no messages")
                for message in request["messages"]:
                    text_of(message.get("content"), [])
                if claude_cli.prices.price_of(bridge.model_of(request)) is None:
                    raise ValueError("no price for " + bridge.model_of(request) + " (prices.json), so no spend cap could hold")
            except (ValueError, KeyError, TypeError, AttributeError) as error:
                return self.send(400, {"error": f"bad request: {error}"})
            admission = bridge.meter.begin()
            if admission == 402:
                return self.send(402, {"error": "quota_exhausted: the bridge's spend cap or call ceiling is used up (--adjust-budget or --reset-budget)"})
            if admission == 429:
                return self.send(429, {"error": "all bridge slots busy"})
            charge, record, failed = None, {"model": bridge.model_of(request)}, None
            try:
                result, effort = bridge.complete(request)
                charge = claude_cli.charge_of(result)
                record.update(effort=effort, finish=result["finish"], stop=result["stop"], **result["usage"], costUsd=result["costUsd"],
                              listUsd=result["listUsd"], seconds=result["seconds"], turns=result["turns"], denied=result["denied"],
                              systemChars=result["systemChars"], messageChars=result["messageChars"])
            except claude_cli.ClaudeError as error:
                charge = claude_cli.charge_of({"usage": error.usage, "listUsd": claude_cli.prices.cost(bridge.model_of(request), error.usage)}) if error.usage else None
                record.update(error=error.kind, detail=str(error)[:300])
                failed = (STATUS.get(error.kind, 502), {"error": f"{error.kind}: {error}"})
            finally:
                bridge.meter.end(charge)   # charged before the answer goes out: whoever reads the budget next sees this call
                bridge.note(record)
            if failed:
                return self.send(*failed)
            usage = claude_cli.openai_usage(result)
            if not request.get("stream"):
                return self.send(200, {"choices": [{"index": 0, "finish_reason": result["finish"],
                                                    "message": {"role": "assistant", "content": result["text"]}}], "usage": usage})
            events = [{"choices": [{"index": 0, "delta": {"content": result["text"]}, "finish_reason": None}]},
                      {"choices": [{"index": 0, "delta": {}, "finish_reason": result["finish"]}], "usage": usage}]
            self.send(200, "".join(f"data: {json.dumps(e)}\n\n" for e in events) + "data: [DONE]\n\n", "text/event-stream")

    return Handler


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    bridge_core.add_budget_arguments(parser).add_argument("--send-off-machine", action="store_true",
                                                          help="serve: every prompt served is sent to the model's provider")
    parser.add_argument("--port", type=int, default=8193, help="loopback port")
    parser.add_argument("--model", default="claude-haiku-5-5")
    parser.add_argument("--effort", default="medium", choices=claude_cli.EFFORTS, help="when a request names none")
    parser.add_argument("--slots", type=int, default=4, help="calls in flight at once (give the engine the same slots=)")
    parser.add_argument("--context", type=int, default=200000, help="the context the bridge reports (give the engine the same ctx=)")
    parser.add_argument("--timeout", type=int, default=600, help="seconds one call may take")
    parser.add_argument("--log", help="directory for calls.jsonl (counts, cost and timing, no texts)")
    parser.add_argument("--cli", nargs="+", default=None, help="the command to run instead of `claude` (tests use a stand-in)")
    parser.add_argument("--ledger", type=Path, default=LEDGER, help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    if args.slots < 1 or not 1 <= args.port <= 65535:
        parser.error("slots must be positive and port must be valid")
    budget = bridge_core.BridgeBudget(args.ledger, args.port)
    if (done := bridge_core.budget_command(parser, args, budget)) is not None:
        return done
    if not args.send_off_machine:
        print("claude_bridge: not started. It sends every prompt off this machine; pass --send-off-machine when the owner asked for such a run.", file=sys.stderr)
        return 2
    try:
        budget.report()
    except ValueError:
        if args.cap is None or args.max_calls is None:
            parser.error("a new budget needs --cap (USD) and --max-calls: nothing is spent without both")
    if args.cli is None:
        found = shutil.which("claude")
        if not found:
            print("claude_bridge: no `claude` on PATH", file=sys.stderr)
            return 2
        args.cli = [found]
    # Bind the port before restoring or changing the budget: a competing server must not alter it.
    with bridge_core.BridgeServer(("127.0.0.1", args.port), None, args.slots) as server:
        meter = bridge_core.Meter(args.ledger, args.cap, args.max_calls, args.slots, args.port)
        meter.budget.recover_interrupted()
        server.RequestHandlerClass = handler_for(Bridge(args, meter))
        print(f"claude_bridge: {args.model} (effort {args.effort}) on http://127.0.0.1:{args.port}/v1; budget "
              + json.dumps(meter.report()["budget"]) + "; PROMPTS LEAVE THIS MACHINE", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        print("claude_bridge: " + json.dumps(meter.report()), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
