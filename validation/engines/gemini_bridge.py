#!/usr/bin/env python3
"""An OpenAI-compatible engine on loopback, answered by headless Antigravity `agy` Gemini calls (gemini_cli.py): every model role of a squad run can use it,
and the squad's hosted workers reach it through squad_adapter.py, so one bridge holds one run's whole spend.

EVERY PROMPT IT SERVES LEAVES THE MACHINE (the task card, the plan, the project's code). The standing rule is local models only (docs/core/status.md
section 5), so it does not start without --send-off-machine, and it is run only when the owner asks for such a run.

Spend. Every call is reserved against a persistent per-port budget before it is sent (bridge_core.py): a USD cap and a call ceiling the owner sets.
At either the bridge answers 402 without a call, and the squad pauses the workflow; `--adjust-budget` or `--reset-budget` then lets `project resume`
go on from where it stopped. Gemini calls through `agy` report token counts rather than billed USD, so charges use `validation/engines/prices.json`.

    python3 validation/engines/gemini_bridge.py --send-off-machine --model gemini-4-hydrogen --effort low --cap 5 --max-calls 500 --log <dir>
    sub0squad do "..." --agent llm --engine plan=http://127.0.0.1:8195/v1,model=gemini-4-hydrogen-low,ctx=200000,slots=4,offmachine=1
    gemini_bridge.py --budget-status | --adjust-budget --cap N | --reset-budget      (no call is made)
"""

import argparse
import json
import re
import shutil
import sys
import threading
from http.server import BaseHTTPRequestHandler
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bridge_core  # noqa: E402
import gemini_cli  # noqa: E402

LEDGER = Path.home() / ".local/state/sub0squad/gemini-bridge.sqlite3"
LOOPBACK_HOSTS = ("127.0.0.1", "localhost")
MAX_BODY = 8 * 1024 * 1024
STATUS = {"quota_exhausted": 402, "rate_limited": 429, "auth_required": 401, "engine_timeout": 504}
DATA_URI = re.compile(r"^data:(image/(?:png|jpeg|gif|webp));base64,([A-Za-z0-9+/=]+)$")


def text_of(content, images):
    """A message's text: a plain string, or the text parts of a list. Data-URI images are appended to `images`; anything else is refused."""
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
        texts.append(f"[image {len(images)}: image-{len(images)}{gemini_cli.MIME_EXT[found.group(1)]}]")
    return "\n".join(texts)


def render(messages):
    """(system prompt, user prompt) for a conversation, flattened monotonically so implicit prefix caching can reuse earlier turns."""
    system = "\n\n".join(m["content"] for m in messages if m["role"] == "system")
    turns = [m for m in messages if m["role"] != "system"]
    parts = []
    for index, m in enumerate(turns):
        parts.append(m["content"] if index == 0 and m["role"] == "user" else
                     ("[your earlier reply]\n" if m["role"] == "assistant" else "[message to you]\n") + m["content"])
    if turns and turns[-1]["role"] == "assistant":
        parts.append("[message to you]\nYour last reply above is unfinished. Output only what comes next, starting exactly where it stops: "
                     "no repetition, no preamble, no fence.")
    return system, "\n\n".join(parts)


class Bridge:
    def __init__(self, args, meter):
        self.args, self.meter = args, meter
        self.lock = threading.Lock()
        self.log = Path(args.log).resolve() if args.log else None
        if self.log:
            self.log.mkdir(parents=True, exist_ok=True)

    def effort_of(self, request):
        effort = request.get("reasoning_effort") or (request.get("chat_template_kwargs") or {}).get("reasoning_effort")
        if effort in gemini_cli.EFFORTS:
            return effort
        named = str(request.get("model") or "")
        for candidate in gemini_cli.EFFORTS:
            if named.endswith("-" + candidate):
                return candidate
        return self.args.effort

    def model_of(self, request):
        """Return `(base, chosen_effort, slug)` for this call; refuses non-Gemini or unpriced models (ValueError)."""
        named = str(request.get("model") or "") or self.args.model
        effort = self.effort_of(request)
        return gemini_cli.normalize_model(named, effort)

    def complete(self, request):
        """One reply from `gemini_cli.call`. Raises `gemini_cli.GeminiError`; caller reserves and charges."""
        images = []
        messages = [{"role": str(m["role"]), "content": text_of(m.get("content"), images)} for m in request["messages"]]
        base, effort, slug = self.model_of(request)
        system, prompt = render(messages)
        result = gemini_cli.call(
            self.args.cli,
            slug,
            system,
            prompt,
            images=images,
            effort=effort,
            timeout=self.args.timeout,
            keep_conversation=self.args.keep_conversations,
        )
        return dict(result, baseModel=base, systemChars=len(system), messageChars=len(prompt)), effort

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
            """A web page must not spend the owner's quota: reject Origin headers and foreign Host names."""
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
                base, _, slug = bridge.model_of(request)
                if gemini_cli.prices.price_of(base) is None:
                    raise ValueError("no price for " + base + " (prices.json), so no spend cap could hold")
            except (ValueError, KeyError, TypeError, AttributeError) as error:
                return self.send(400, {"error": f"bad request: {error}"})
            admission = bridge.meter.begin()
            if admission == 402:
                return self.send(402, {"error": "quota_exhausted: the bridge's spend cap or call ceiling is used up (--adjust-budget or --reset-budget)"})
            if admission == 429:
                return self.send(429, {"error": "all bridge slots busy"})
            charge, record, failed = None, {"model": slug, "baseModel": base}, None
            try:
                result, effort = bridge.complete(request)
                charge = gemini_cli.charge_of(result)
                record.update(
                    effort=effort,
                    finish=result["finish"],
                    stop=result["stop"],
                    **result["usage"],
                    thinkingTokens=result["thinkingTokens"],
                    costUsd=result["costUsd"],
                    listUsd=result["listUsd"],
                    seconds=result["seconds"],
                    turns=result["turns"],
                    denied=result["denied"],
                    systemChars=result["systemChars"],
                    messageChars=result["messageChars"],
                )
                if result.get("toolErrors"):
                    record["toolErrors"] = result["toolErrors"]
            except gemini_cli.GeminiError as error:
                if error.usage:
                    charge = gemini_cli.charge_of({"usage": error.usage, "listUsd": gemini_cli.prices.cost(base, error.usage) or 0.0})
                record.update(error=error.kind, detail=str(error)[:300])
                failed = (STATUS.get(error.kind, 502), {"error": f"{error.kind}: {error}"})
            finally:
                bridge.meter.end(charge)   # charged before the response goes out
                bridge.note(record)
            if failed:
                return self.send(*failed)
            usage = gemini_cli.openai_usage(result)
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
    parser.add_argument("--port", type=int, default=8195, help="loopback port")
    parser.add_argument("--model", default="gemini-4-hydrogen")
    parser.add_argument("--effort", default="medium", choices=gemini_cli.EFFORTS, help="when a request names none")
    parser.add_argument("--slots", type=int, default=4, help="calls in flight at once (give the engine the same slots=)")
    parser.add_argument("--context", type=int, default=200000, help="the context the bridge reports (give the engine the same ctx=)")
    parser.add_argument("--timeout", type=int, default=600, help="seconds one call may take")
    parser.add_argument("--log", help="directory for calls.jsonl (counts, cost and timing, no texts)")
    parser.add_argument("--cli", nargs="+", default=None, help="the command to run instead of `agy` (tests use a stand-in)")
    parser.add_argument("--keep-conversations", action="store_true", help="keep transient agy conversations instead of cleaning them")
    parser.add_argument("--ledger", type=Path, default=LEDGER, help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    if args.slots < 1 or not 1 <= args.port <= 65535:
        parser.error("slots must be positive and port must be valid")
    budget = bridge_core.BridgeBudget(args.ledger, args.port)
    if (done := bridge_core.budget_command(parser, args, budget)) is not None:
        return done
    if not args.send_off_machine:
        print("gemini_bridge: not started. It sends every prompt off this machine; pass --send-off-machine when the owner asked for such a run.", file=sys.stderr)
        return 2
    try:
        gemini_cli.normalize_model(args.model, args.effort)
    except ValueError as error:
        parser.error(str(error))
    try:
        budget.report()
    except ValueError:
        if args.cap is None or args.max_calls is None:
            parser.error("a new budget needs --cap (USD) and --max-calls: nothing is spent without both")
    if args.cli is None:
        found = shutil.which("agy")
        if not found:
            print("gemini_bridge: no `agy` on PATH", file=sys.stderr)
            return 2
        args.cli = [found]
    with bridge_core.BridgeServer(("127.0.0.1", args.port), None, args.slots) as server:
        meter = bridge_core.Meter(args.ledger, args.cap, args.max_calls, args.slots, args.port)
        meter.budget.recover_interrupted()
        server.RequestHandlerClass = handler_for(Bridge(args, meter))
        print(f"gemini_bridge: {args.model} (effort {args.effort}) on http://127.0.0.1:{args.port}/v1; budget "
              + json.dumps(meter.report()["budget"]) + "; PROMPTS LEAVE THIS MACHINE", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        print("gemini_bridge: " + json.dumps(meter.report()), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
