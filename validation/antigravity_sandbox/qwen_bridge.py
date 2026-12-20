"""Loopback engine for Sub0Squad that forwards to QwenCloud. Prompts and code leave the machine: owner-requested runs only.

Squad talks to an OpenAI-style server on 127.0.0.1; declare this one ``offmachine=1`` and submit with
``--allow-off-machine``. The key stays in this process. Every reply is charged to the shared spend bucket, and the bridge
stops sending once this run's cap, its call limit or the bucket is used up.
"""
import argparse
import http.client
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import queue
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


class Meter:
    """This run's calls and spend, on top of the shared bucket."""
    def __init__(self, ledger, cap, max_calls, slots):
        self.ledger, self.cap, self.max_calls, self.slots = ledger, cap, max_calls, slots
        self.calls = self.busy = self.tokens_in = self.tokens_out = self.tokens_cached = 0
        self.spent = 0.0
        self.lock = threading.Lock()

    def begin(self):
        with self.lock:
            used, size = cloud.bucket(self.ledger)
            if self.calls >= self.max_calls or self.spent >= self.cap or used >= size:
                return 402
            if self.busy >= self.slots:
                return 429
            self.calls += 1
            self.busy += 1
            return 200

    def slot_status(self):
        with self.lock:
            return [{"id": i, "is_processing": i < self.busy} for i in range(self.slots)]

    def end(self, usage):
        with self.lock:
            self.busy -= 1
            if usage:
                price = cloud.cost(usage)
                self.spent += price
                self.tokens_in += usage["prompt_tokens"]
                self.tokens_out += usage["completion_tokens"]
                self.tokens_cached += (usage.get("prompt_tokens_details") or {}).get("cached_tokens") or 0
                cloud.bucket(self.ledger, add=price)

    def report(self):
        with self.lock:
            return dict(calls=self.calls, tokens_in=self.tokens_in, tokens_out=self.tokens_out, tokens_cached=self.tokens_cached, usd=round(self.spent, 4))


def upstream(key, body):
    """Open one request, retrying only transient refusals. Returns (connection, response)."""
    for attempt in range(4):
        if attempt:
            time.sleep(2 ** attempt)
        connection = http.client.HTTPSConnection(cloud.HOST, timeout=SOCKET_TIMEOUT)
        try:
            connection.request("POST", "/compatible-mode/v1/chat/completions", body,
                               {"Authorization": "Bearer " + key, "Content-Type": "application/json"})
            response = connection.getresponse()
        except OSError:
            connection.close()
            raise
        if response.status not in (429, 500, 502, 503, 504) or attempt == 3:
            return connection, response
        connection.close()


def handler(meter, send, context):
    """The request handler for one meter and one upstream."""
    class Bridge(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.0"  # Squad reads until the connection closes

        def log_message(self, *args):
            pass

        def reply(self, status, value):
            data = json.dumps(value).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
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
                        return self.reply(response.status, {"error": cloud.error_code(response.read(4097))})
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
    parser.add_argument("--send", action="store_true", help="owner-requested hosted run; without it, print the engine line only")
    parser.add_argument("--port", type=int, default=8095)
    parser.add_argument("--slots", type=int, default=4)
    parser.add_argument("--context", type=int, default=131072)
    parser.add_argument("--cap", type=float, default=1.0, help="USD this bridge may spend")
    parser.add_argument("--max-calls", type=int, default=800)
    args = parser.parse_args()
    if args.slots < 1:
        parser.error("--slots must be positive")
    print(f"engine: qwen=http://127.0.0.1:{args.port}/v1,model={cloud.MODEL},ctx={args.context},slots={args.slots},offmachine=1", flush=True)
    if not args.send:
        return 0
    import qwen_keyring
    key = qwen_keyring.lookup()
    if not key:
        print("no dedicated key")
        return 1
    meter = Meter(LEDGER, args.cap, args.max_calls, args.slots)
    with BridgeServer(("127.0.0.1", args.port), handler(meter, lambda body: upstream(key, body), args.context), args.slots) as server:
        print(f"serving; cap ${args.cap:.2f}, {args.max_calls} calls. GET /usage for totals.", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
    print(json.dumps(meter.report()), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
