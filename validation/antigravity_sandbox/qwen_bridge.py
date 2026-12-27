"""Loopback engine for Sub0Squad that forwards to QwenCloud. Prompts and code leave the machine: owner-requested runs only.

Squad talks to an OpenAI-style server on 127.0.0.1; declare this one ``offmachine=1`` and submit with
``--allow-off-machine``. The key stays in this process. Every reply is charged to the shared spend bucket, and the bridge
stops sending once this run's cap, its call limit or the bucket is used up.
"""
import argparse
import http.client
from email.utils import parsedate_to_datetime
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler
import json
import math
from pathlib import Path
import sqlite3
import sys
import time

import qwen_smoke as cloud
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engines"))
import bridge_core  # noqa: E402
from bridge_core import BridgeBudget, BridgeServer, SOCKET_TIMEOUT  # noqa: E402,F401  (the bridge's own names, as tests and callers know them)

LEDGER = Path.home()/".local/state/sub0squad/qwen-smoke.sqlite3"
FORWARD = ("messages", "max_tokens", "temperature", "top_p", "top_k", "presence_penalty", "seed", "stream")


def translate(request):
    """Squad's llama.cpp-style request as QwenCloud accepts it. Slot, cache and min_p hints have no hosted meaning. The bridge serves (and prices) one
    model: a request that names another is refused (ValueError) rather than answered by this one."""
    named = request.get("model")
    if named and named != cloud.MODEL:
        raise ValueError("this bridge serves " + cloud.MODEL + "; the engine names " + str(named))
    body = {name: request[name] for name in FORWARD if name in request}
    if body.get("top_k") == 0:
        del body["top_k"]
    body["model"] = cloud.MODEL
    body["enable_thinking"] = bool(request.get("chat_template_kwargs", {}).get("enable_thinking"))
    if body.get("stream"):
        body["stream_options"] = {"include_usage": True}
    return body


class Meter(bridge_core.Meter):
    """The shared meter, priced at Qwen's list price and charged to the owner's shared spend bucket as well."""
    def __init__(self, ledger, cap, max_calls, slots, port=0, carry=None):
        super().__init__(ledger, cap, max_calls, slots, port, carry, bucket=cloud.bucket_in_transaction)

    def end(self, usage):
        cached = ((usage or {}).get("prompt_tokens_details") or {}).get("cached_tokens") or 0
        super().end(usage and dict(usd=cloud.cost(usage), tokens_in=usage["prompt_tokens"], tokens_out=usage["completion_tokens"], tokens_cached=cached))


def retry_after_seconds(value):
    """Turn an upstream Retry-After value into a finite, positive number of seconds."""
    if not value:
        return None
    try:
        seconds = float(value)
    except ValueError:
        try:
            seconds = (parsedate_to_datetime(value) - datetime.now(timezone.utc)).total_seconds()
        except (ValueError, TypeError, OverflowError):
            return None
    return seconds if math.isfinite(seconds) and seconds > 0 else None


def upstream(key, body):
    """One upstream request per bridge reservation; the harness circuit breaker owns recovery."""
    connection = http.client.HTTPSConnection(cloud.HOST, timeout=SOCKET_TIMEOUT)
    try:
        connection.request("POST", "/compatible-mode/v1/chat/completions", body,
                           {"Authorization": "Bearer " + key, "Content-Type": "application/json"})
        return connection, connection.getresponse()
    except OSError:
        connection.close()
        raise


def handler(meter, send, context):
    """The request handler for one meter and one upstream."""
    class Bridge(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.0"  # Squad reads until the connection closes

        def log_message(self, *args):
            pass

        def reply(self, status, value, retry_after=None):
            data = json.dumps(value).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            if retry_after is not None:
                self.send_header("Retry-After", str(math.ceil(retry_after)))
            self.end_headers()
            self.wfile.write(data)

        def refused(self):
            if not bridge_core.is_loopback_request(self.headers):
                self.reply(403, {"error": "only a local program may call this engine"})
                return True
            return False

        def do_GET(self):
            if self.refused():
                return
            if self.path == "/props":
                self.reply(200, {"total_slots": meter.slots, "model_alias": cloud.MODEL,
                                 "default_generation_settings": {"n_ctx": context}})
            elif self.path == "/slots":
                self.reply(200, meter.slot_status())
            elif self.path == "/v1/models":
                self.reply(200, {"data": [{"id": cloud.MODEL}]})
            elif self.path == "/usage":
                self.reply(200, meter.report())
            elif self.path == "/ready":
                self.reply(*meter.readiness())
            else:
                self.reply(404, {"error": "not served"})

        def do_POST(self):
            if self.refused():
                return
            if self.path != "/v1/chat/completions":
                return self.reply(404, {"error": "not served"})
            try:
                length = int(self.headers.get("Content-Length", ""))
                if not 0 < length <= bridge_core.MAX_BODY:
                    raise ValueError("invalid Content-Length")
                request = json.loads(self.rfile.read(length))
                body = translate(request)
            except (ValueError, TypeError, KeyError, AttributeError) as error:
                return self.reply(400, {"error": f"unreadable request: {error}"})
            admission = meter.begin()
            if admission == 402:
                return self.reply(402, {"error": "spend cap, call limit or bucket used up"})
            if admission == 429:
                return self.reply(429, {"error": "all bridge slots busy"})
            usage, began, settled = None, time.monotonic(), False

            def settle():
                # The call is charged and its slot freed before the caller hears the end of it: a reply read first left the slot
                # looking held and the charge not yet counted.
                nonlocal settled
                if settled:
                    return
                settled = True
                meter.end(usage)
                # A call that never returns is otherwise invisible: one line per request, no content.
                print(f"call {time.monotonic() - began:.1f}s in={(usage or {}).get('prompt_tokens')} out={(usage or {}).get('completion_tokens')}", flush=True)

            def finish(*answered):
                settle()
                self.reply(*answered)

            try:
                try:
                    connection, response = send(json.dumps(body).encode())
                except TimeoutError:
                    return finish(504, {"error": "upstream_timeout"})
                except OSError:
                    return finish(503, {"error": "upstream_unavailable"})
                try:
                    if response.status != 200:
                        return finish(response.status, {"error": cloud.error_code(response.read(4097))},
                                      retry_after_seconds(response.getheader("Retry-After")))
                    if not body.get("stream"):
                        answer = json.loads(response.read())
                        usage = answer.get("usage")
                        return finish(200, answer)
                    self.send_response(200)
                    self.send_header("Content-Type", "text/event-stream")
                    self.end_headers()
                    while line := response.readline():
                        if line.startswith(b"data:") and b'"usage"' in line:
                            usage = json.loads(line[5:]).get("usage") or usage
                        self.wfile.write(line)
                        if line.strip() == b"":
                            self.wfile.flush()
                finally:
                    connection.close()
            finally:
                settle()   # a streamed reply ends when the connection closes, after this
    return Bridge


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    bridge_core.add_budget_arguments(parser).add_argument("--send", action="store_true", help="owner-requested hosted run")
    parser.add_argument("--port", type=int, default=8095)
    parser.add_argument("--slots", type=int, default=4)
    parser.add_argument("--context", type=int, default=131072)
    parser.add_argument("--carry-usage", type=Path, help="initialise a new budget from an older bridge's /usage totals")
    args = parser.parse_args()
    if args.slots < 1 or not 1 <= args.port <= 65535 or args.context < 1:
        parser.error("slots, port and context must be positive and port must be valid")
    if args.carry_usage and not args.send:
        parser.error("--carry-usage requires --send")
    if (done := bridge_core.budget_command(parser, args, BridgeBudget(LEDGER, args.port))) is not None:   # new budget default: 1.00 USD, 800 calls
        return done
    print(f"engine: qwen=http://127.0.0.1:{args.port}/v1,model={cloud.MODEL},ctx={args.context},slots={args.slots},offmachine=1", flush=True)
    if not args.send:
        return 0
    import qwen_keyring
    key = qwen_keyring.lookup()
    if not key:
        print("no dedicated key")
        return 1
    # Bind the port before restoring or changing the budget; a competing server must not alter it.
    with BridgeServer(("127.0.0.1", args.port), None, args.slots) as server:
        try:
            carry = json.loads(args.carry_usage.read_text()) if args.carry_usage else None
            meter = Meter(LEDGER, args.cap, args.max_calls, args.slots, args.port, carry)
            meter.budget.recover_interrupted()
            server.RequestHandlerClass = handler(meter, lambda body: upstream(key, body), args.context)
        except (ValueError, OSError, sqlite3.Error) as error:
            parser.error(str(error))
        print("serving; budget " + json.dumps(meter.report()["budget"]) + ". GET /usage for totals.", flush=True)
        bridge_core.serve_until_stopped(server)
    print(json.dumps(meter.report()), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
