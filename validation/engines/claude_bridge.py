#!/usr/bin/env python3
"""An OpenAI-compatible engine on loopback, answered by headless Claude calls: for the squad smoke test.

EVERY PROMPT IT SERVES LEAVES THE MACHINE (the task card, the plan, the project's code). The standing rule is local models only (docs/core/status.md
section 5), so it does not start without --send-off-machine, and it is run only when the owner asks for such a run.

Each request is one `claude -p` call with no tools, no settings, no slash commands, no saved session and an empty working directory: the model sees
the squad's messages and nothing of this machine. The CLI uses the sign-in it already has; this program reads no credential.

What differs from llama-server, so results here say nothing about a local model:
  - sampling settings, seeds, `max_tokens` and `chat_template_kwargs` are ignored;
  - an unfinished assistant message cannot be prefilled: it is shown to the model, which is asked to continue it;
  - the reply arrives whole, so a stream is one piece and early abort saves nothing.

    python validation/engines/claude_bridge.py --send-off-machine --port 8193 --log <dir>
    sub0squad do "..." --agent llm --engine haiku=http://127.0.0.1:8193/v1,model=claude-haiku-5-5,ctx=100000,slots=2
"""

import argparse
import json
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

LOOPBACK_HOSTS = ("127.0.0.1", "localhost")
MAX_BODY = 4 * 1024 * 1024


def render(messages):
    """(system prompt, user prompt) for a conversation, which one headless call takes as two texts."""
    system = "\n\n".join(m["content"] for m in messages if m["role"] == "system")
    turns = [m for m in messages if m["role"] != "system"]
    if len(turns) == 1 and turns[0]["role"] == "user":
        return system, turns[0]["content"]
    parts = []
    for m in turns:
        parts.append(("[your earlier reply]\n" if m["role"] == "assistant" else "[message to you]\n") + m["content"])
    if turns and turns[-1]["role"] == "assistant":
        parts.append("[message to you]\nYour last reply above is unfinished. Output only what comes next, starting exactly where it stops: "
                     "no repetition, no preamble, no fence.")
    return system, "\n\n".join(parts)


class Bridge:
    def __init__(self, args):
        self.args = args
        self.lock = threading.Lock()
        self.slots = threading.Semaphore(args.parallel)
        self.calls = 0
        self.cost = 0.0
        self.work = Path(tempfile.mkdtemp(prefix="claude-bridge-"))
        self.empty = self.work / "cwd"
        self.empty.mkdir()
        self.log = Path(args.log).resolve() if args.log else None
        if self.log:
            self.log.mkdir(parents=True, exist_ok=True)

    def complete(self, messages):
        """One reply as a dict (content, finish, prompt, completion), or raises RuntimeError with the reason."""
        with self.lock:
            if self.calls >= self.args.max_calls:
                raise RuntimeError(f"the bridge's call limit is reached ({self.args.max_calls}; --max-calls)")
            self.calls += 1
            number = self.calls
        system, prompt = render(messages)
        system_file = self.work / f"system-{number}.txt"
        system_file.write_text(system or "Follow the instructions in the message.", encoding="utf-8")
        command = [*self.args.cli, "-p", "--model", self.args.model, "--effort", self.args.effort, "--tools", "", "--strict-mcp-config",
                   "--setting-sources", "", "--disable-slash-commands", "--no-session-persistence", "--system-prompt-file", str(system_file),
                   "--output-format", "json"]
        began = time.monotonic()
        record = {"call": number}
        try:
            with self.slots:
                done = subprocess.run(command, input=prompt, capture_output=True, text=True, encoding="utf-8", errors="replace",
                                      cwd=self.empty, timeout=self.args.timeout)
            try:
                reply = json.loads(done.stdout)
            except ValueError:
                raise RuntimeError(f"claude exited {done.returncode}: {(done.stderr or done.stdout).strip()[:500]}") from None
            if reply.get("is_error") or not isinstance(reply.get("result"), str):
                raise RuntimeError(f"claude reported an error: {str(reply.get('result') or reply.get('subtype'))[:500]}")
            usage = reply.get("usage", {})
            record.update(models=sorted(reply.get("modelUsage", {})), stop=reply.get("stop_reason"), costUsd=reply.get("total_cost_usd", 0.0),
                          turns=reply.get("num_turns"), denied=len(reply.get("permission_denials", [])),
                          prompt=sum(usage.get(k, 0) for k in ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens")),
                          completion=usage.get("output_tokens", 0), chars=len(reply["result"]))
            with self.lock:
                self.cost += record["costUsd"] or 0.0
            return {"content": reply["result"], "finish": "length" if record["stop"] == "max_tokens" else "stop",
                    "prompt": record["prompt"], "completion": record["completion"]}
        except subprocess.TimeoutExpired:
            record["error"] = f"no reply within {self.args.timeout} s"
            raise RuntimeError(record["error"]) from None
        except (RuntimeError, OSError) as error:
            record["error"] = str(error)
            raise RuntimeError(str(error)) from None
        finally:
            system_file.unlink(missing_ok=True)
            record["seconds"] = round(time.monotonic() - began, 2)
            self.note(record)

    def note(self, record):
        """Counts and cost only: the squad's own traces hold the texts."""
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
            data = body.encode("utf-8")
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
                self.send(403, json.dumps({"error": "only a local program may call this engine"}))
                return True
            return False

        def do_GET(self):
            if self.refused():
                return
            if self.path == "/health":
                self.send(200, json.dumps({"status": "ok", "calls": bridge.calls, "costUsd": round(bridge.cost, 6)}))
            elif self.path == "/v1/models":
                self.send(200, json.dumps({"object": "list", "data": [{"id": bridge.args.model, "object": "model"}]}))
            else:
                self.send(404, json.dumps({"error": "not served"}))

        def do_POST(self):
            if self.refused():
                return
            if self.path != "/v1/chat/completions":
                self.send(404, json.dumps({"error": "not served"}))
                return
            try:
                length = int(self.headers.get("Content-Length", ""))
                if not 0 < length <= MAX_BODY or self.headers.get_content_type() != "application/json":
                    raise ValueError("a JSON body with its length is needed")
                request = json.loads(self.rfile.read(length))
                messages = [{"role": str(m["role"]), "content": str(m["content"])} for m in request["messages"]]
                if not messages:
                    raise ValueError("no messages")
            except (ValueError, KeyError, TypeError) as error:
                self.send(400, json.dumps({"error": f"bad request: {error}"}))
                return
            try:
                reply = bridge.complete(messages)
            except RuntimeError as error:
                self.send(502, json.dumps({"error": str(error)}))
                return
            usage = {"prompt_tokens": reply["prompt"], "completion_tokens": reply["completion"]}
            if not request.get("stream"):
                self.send(200, json.dumps({"choices": [{"index": 0, "finish_reason": reply["finish"],
                                                        "message": {"role": "assistant", "content": reply["content"]}}], "usage": usage}))
                return
            events = [{"choices": [{"index": 0, "delta": {"content": reply["content"]}, "finish_reason": None}]},
                      {"choices": [{"index": 0, "delta": {}, "finish_reason": reply["finish"]}], "usage": usage}]
            self.send(200, "".join(f"data: {json.dumps(e)}\n\n" for e in events) + "data: [DONE]\n\n", "text/event-stream")

    return Handler


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--send-off-machine", action="store_true", help="required: every prompt served is sent to the model's provider")
    parser.add_argument("--port", type=int, default=8193, help="loopback port (0: any free one, printed)")
    parser.add_argument("--model", default="claude-haiku-5-5")
    parser.add_argument("--effort", default="low", choices=("low", "medium", "high", "max"))
    parser.add_argument("--parallel", type=int, default=2, help="calls in flight at once (give the engine the same slots=)")
    parser.add_argument("--max-calls", type=int, default=150, help="refuse every call after this many: a bound on spend")
    parser.add_argument("--timeout", type=int, default=300, help="seconds one call may take")
    parser.add_argument("--log", help="directory for calls.jsonl (counts and cost, no texts)")
    parser.add_argument("--cli", nargs="+", default=None, help="the command to run instead of `claude` (tests use a stand-in)")
    args = parser.parse_args(argv)
    if not args.send_off_machine:
        print("claude_bridge: not started. It sends every prompt off this machine; pass --send-off-machine when the owner asked for such a run.", file=sys.stderr)
        return 2
    if args.cli is None:
        found = shutil.which("claude")
        if not found:
            print("claude_bridge: no `claude` on PATH", file=sys.stderr)
            return 2
        args.cli = [found]
    bridge = Bridge(args)
    server = ThreadingHTTPServer(("127.0.0.1", args.port), handler_for(bridge))
    print(f"claude_bridge: {args.model} ({args.effort}) on http://127.0.0.1:{server.server_port}/v1, at most {args.max_calls} calls; PROMPTS LEAVE THIS MACHINE", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        shutil.rmtree(bridge.work, ignore_errors=True)
        print(f"claude_bridge: {bridge.calls} call(s), {bridge.cost:.4f} USD reported", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
