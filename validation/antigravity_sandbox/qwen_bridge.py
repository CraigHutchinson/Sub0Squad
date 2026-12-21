"""Loopback engine for Sub0Squad that forwards to QwenCloud. Prompts and code leave the machine: owner-requested runs only.

Squad talks to an OpenAI-style server on 127.0.0.1; declare this one ``offmachine=1`` and submit with
``--allow-off-machine``. The key stays in this process. Every reply is charged to the shared spend bucket, and the bridge
stops sending once this run's cap, its call limit or the bucket is used up.
"""
import argparse
from contextlib import closing, contextmanager
import http.client
from email.utils import parsedate_to_datetime
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import math
from pathlib import Path
import queue
import sqlite3
import sys
import threading
import time

import qwen_smoke as cloud

LEDGER = Path.home()/".local/state/sub0squad/qwen-smoke.sqlite3"
FORWARD = ("messages", "max_tokens", "temperature", "top_p", "top_k", "presence_penalty", "seed", "stream")
SOCKET_TIMEOUT = 600


class BridgeServer(HTTPServer):
    """Serve requests on reusable workers, with one extra for status and refusals."""
    def __init__(self, address, request_handler, slots):
        worker_count = slots + 1
        self.requests = queue.Queue(maxsize=worker_count)
        self.workers = []
        super().__init__(address, request_handler)
        try:
            for _ in range(worker_count):
                worker = threading.Thread(target=self.serve_requests, daemon=True)
                worker.start()
                self.workers.append(worker)
        except BaseException:
            self.server_close()
            raise

    def process_request(self, request, client_address):
        request.settimeout(SOCKET_TIMEOUT)
        try:
            self.requests.put_nowait((request, client_address))
        except queue.Full:
            # Never block the accept loop on a client when the queue is full.
            try:
                request.setblocking(False)
                request.sendall(b"HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
            except OSError:
                pass
            finally:
                self.shutdown_request(request)

    def serve_requests(self):
        while (entry := self.requests.get()) is not None:
            request, client_address = entry
            try:
                self.finish_request(request, client_address)
            except Exception:
                self.handle_error(request, client_address)
            finally:
                self.shutdown_request(request)

    def server_close(self):
        super().server_close()
        for worker in self.workers:
            self.requests.put(None)
        for worker in self.workers:
            worker.join()
        self.workers.clear()


def translate(request):
    """Squad's llama.cpp-style request as QwenCloud accepts it. Slot, cache and min_p hints have no hosted meaning."""
    body = {name: request[name] for name in FORWARD if name in request}
    if body.get("top_k") == 0:
        del body["top_k"]
    body["model"] = cloud.MODEL
    body["enable_thinking"] = bool(request.get("chat_template_kwargs", {}).get("enable_thinking"))
    if body.get("stream"):
        body["stream_options"] = {"include_usage": True}
    return body


class BridgeBudget:
    """Persistent per-port budget. Only the local CLI changes limits or starts a new budget window."""
    def __init__(self, ledger, port):
        self.ledger, self.port = ledger, port

    @contextmanager
    def transaction(self):
        self.ledger.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        with closing(sqlite3.connect(self.ledger)) as db, db:
            db.row_factory = sqlite3.Row
            db.execute("BEGIN IMMEDIATE")
            db.execute("""CREATE TABLE IF NOT EXISTS bridge_budget (
                port INTEGER PRIMARY KEY, cap REAL NOT NULL, max_calls INTEGER NOT NULL,
                calls INTEGER NOT NULL DEFAULT 0, active INTEGER NOT NULL DEFAULT 0,
                tokens_in INTEGER NOT NULL DEFAULT 0, tokens_out INTEGER NOT NULL DEFAULT 0,
                tokens_cached INTEGER NOT NULL DEFAULT 0, spent REAL NOT NULL DEFAULT 0,
                start_calls INTEGER NOT NULL DEFAULT 0, start_spent REAL NOT NULL DEFAULT 0,
                epoch INTEGER NOT NULL DEFAULT 1)""")
            yield db

    def row(self, db):
        return db.execute("SELECT * FROM bridge_budget WHERE port=?", (self.port,)).fetchone()

    @staticmethod
    def check_limits(cap, max_calls):
        if cap is not None and (not math.isfinite(cap) or cap < 0):
            raise ValueError("cap must be a finite non-negative dollar amount")
        if max_calls is not None and max_calls < 0:
            raise ValueError("max-calls must be non-negative")

    def configure(self, cap=None, max_calls=None, *, reset=False, initialise=False, carry=None):
        """Adjust the current limits, or open a fresh budget window while retaining cumulative usage."""
        self.check_limits(cap, max_calls)
        with self.transaction() as db:
            row = self.row(db)
            if row is None:
                if not initialise:
                    raise ValueError("no budget for this port; start the bridge first")
                db.execute("INSERT INTO bridge_budget(port, cap, max_calls) VALUES(?, ?, ?)",
                           (self.port, 1.0 if cap is None else cap, 800 if max_calls is None else max_calls))
                if carry is not None:
                    if not isinstance(carry, dict):
                        raise ValueError("carried usage must be an object")
                    names = ("calls", "tokens_in", "tokens_out", "tokens_cached")
                    if any(type(carry.get(name)) is not int or carry[name] < 0 for name in names):
                        raise ValueError("invalid carried usage counters")
                    spent = carry.get("usd")
                    if type(spent) not in (int, float) or not math.isfinite(spent) or spent < 0:
                        raise ValueError("invalid carried USD usage")
                    db.execute("""UPDATE bridge_budget SET calls=?, tokens_in=?, tokens_out=?, tokens_cached=?, spent=?
                                  WHERE port=?""", (*(carry[name] for name in names), spent, self.port))
            else:
                if carry is not None:
                    raise ValueError("usage can only be carried into a new budget")
                if reset and row["active"]:
                    raise ValueError("wait for active calls before resetting the budget window")
                db.execute("""UPDATE bridge_budget SET cap=?, max_calls=? WHERE port=?""",
                           (row["cap"] if cap is None else cap, row["max_calls"] if max_calls is None else max_calls, self.port))
                if reset:
                    db.execute("""UPDATE bridge_budget SET start_calls=calls, start_spent=spent, epoch=epoch+1
                                  WHERE port=?""", (self.port,))
            return self.report_row(self.row(db))

    def recover_interrupted(self):
        """A newly bound server owns this port; retain reserved calls from any interrupted predecessor."""
        with self.transaction() as db:
            db.execute("UPDATE bridge_budget SET active=0 WHERE port=?", (self.port,))

    @staticmethod
    def report_row(row):
        if row is None:
            raise ValueError("no budget for this port; start the bridge first")
        calls_used = row["calls"] - row["start_calls"]
        usd_used = row["spent"] - row["start_spent"]
        return dict(calls=row["calls"], tokens_in=row["tokens_in"], tokens_out=row["tokens_out"],
                    tokens_cached=row["tokens_cached"], usd=round(row["spent"], 4),
                    budget=dict(epoch=row["epoch"], cap_usd=row["cap"], max_calls=row["max_calls"],
                                calls_used=calls_used, usd_used=round(usd_used, 4),
                                calls_remaining=max(0, row["max_calls"] - calls_used),
                                usd_remaining=round(max(0, row["cap"] - usd_used), 4),
                                active=row["active"]))

    def report(self):
        with self.transaction() as db:
            return self.report_row(self.row(db))


class Meter:
    """Reserve and charge calls against the persistent budget and shared bucket atomically."""
    def __init__(self, ledger, cap, max_calls, slots, port=0, carry=None):
        self.budget = BridgeBudget(ledger, port)
        self.slots = slots
        self.budget.configure(cap, max_calls, initialise=True, carry=carry)

    def begin(self):
        with self.budget.transaction() as db:
            row = self.budget.row(db)
            used, size = cloud.bucket_in_transaction(db)
            if (row["calls"] - row["start_calls"] >= row["max_calls"]
                    or row["spent"] - row["start_spent"] >= row["cap"] or used >= size):
                return 402
            if row["active"] >= self.slots:
                return 429
            db.execute("UPDATE bridge_budget SET calls=calls+1, active=active+1 WHERE port=?", (self.budget.port,))
            return 200

    def readiness(self):
        """A local, no-call capability probe; transport and account access still need a real trial."""
        with self.budget.transaction() as db:
            row = self.budget.row(db)
            used, size = cloud.bucket_in_transaction(db)
            if (row["calls"] - row["start_calls"] >= row["max_calls"]
                    or row["spent"] - row["start_spent"] >= row["cap"] or used >= size):
                return 402, {"ready": False, "reason": "budget_exhausted"}
            if row["active"] >= self.slots:
                return 429, {"ready": False, "reason": "slots_busy"}
            return 200, {"ready": True}

    def slot_status(self):
        busy = self.report()["budget"]["active"]
        return [{"id": i, "is_processing": i < busy} for i in range(self.slots)]

    def end(self, usage):
        with self.budget.transaction() as db:
            if usage:
                price = cloud.cost(usage)
                cached = (usage.get("prompt_tokens_details") or {}).get("cached_tokens") or 0
                db.execute("""UPDATE bridge_budget SET spent=spent+?, tokens_in=tokens_in+?,
                              tokens_out=tokens_out+?, tokens_cached=tokens_cached+? WHERE port=?""",
                           (price, usage["prompt_tokens"], usage["completion_tokens"], cached, self.budget.port))
                cloud.bucket_in_transaction(db, add=price)
            db.execute("UPDATE bridge_budget SET active=active-1 WHERE port=?", (self.budget.port,))

    def report(self):
        return self.budget.report()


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

        def do_GET(self):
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
            if self.path != "/v1/chat/completions":
                return self.reply(404, {"error": "not served"})
            try:
                request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                body = translate(request)
            except (ValueError, TypeError, KeyError, AttributeError):
                return self.reply(400, {"error": "unreadable request"})
            admission = meter.begin()
            if admission == 402:
                return self.reply(402, {"error": "spend cap, call limit or bucket used up"})
            if admission == 429:
                return self.reply(429, {"error": "all bridge slots busy"})
            usage, began = None, time.monotonic()
            try:
                try:
                    connection, response = send(json.dumps(body).encode())
                except TimeoutError:
                    return self.reply(504, {"error": "upstream_timeout"})
                except OSError:
                    return self.reply(503, {"error": "upstream_unavailable"})
                try:
                    if response.status != 200:
                        return self.reply(response.status, {"error": cloud.error_code(response.read(4097))},
                                          retry_after_seconds(response.getheader("Retry-After")))
                    if not body.get("stream"):
                        answer = json.loads(response.read())
                        usage = answer.get("usage")
                        return self.reply(200, answer)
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
                meter.end(usage)
                # A call that never returns is otherwise invisible: one line per request, no content.
                print(f"call {time.monotonic() - began:.1f}s in={(usage or {}).get('prompt_tokens')} out={(usage or {}).get('completion_tokens')}", flush=True)
    return Bridge


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--send", action="store_true", help="owner-requested hosted run")
    mode.add_argument("--budget-status", action="store_true", help="read persistent bridge budget without a model call")
    mode.add_argument("--adjust-budget", action="store_true", help="change the current cap or call ceiling")
    mode.add_argument("--reset-budget", action="store_true", help="open a new budget window, preserving usage history")
    parser.add_argument("--port", type=int, default=8095)
    parser.add_argument("--slots", type=int, default=4)
    parser.add_argument("--context", type=int, default=131072)
    parser.add_argument("--cap", type=float, help="USD per budget window (new budget default: 1.00)")
    parser.add_argument("--max-calls", type=int, help="calls per budget window (new budget default: 800)")
    parser.add_argument("--carry-usage", type=Path, help="initialise a new budget from an older bridge's /usage totals")
    args = parser.parse_args()
    if args.slots < 1 or not 1 <= args.port <= 65535 or args.context < 1:
        parser.error("slots, port and context must be positive and port must be valid")
    if args.carry_usage and not args.send:
        parser.error("--carry-usage requires --send")
    budget = BridgeBudget(LEDGER, args.port)
    try:
        budget.check_limits(args.cap, args.max_calls)
        if args.budget_status:
            print(json.dumps(budget.report()))
            return 0
        if args.adjust_budget or args.reset_budget:
            if args.adjust_budget and args.cap is None and args.max_calls is None:
                parser.error("--adjust-budget requires --cap or --max-calls")
            print(json.dumps(budget.configure(args.cap, args.max_calls, reset=args.reset_budget)))
            return 0
    except (ValueError, OSError, sqlite3.Error) as error:
        parser.error(str(error))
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
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
    print(json.dumps(meter.report()), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
