"""What every loopback bridge to a hosted model shares: a server of fixed workers that refuses rather than queues, and a persistent per-port budget
(a spend cap, a call ceiling and the usage counters) that every call is reserved against before it is sent and charged with after. Standard library only.

A bridge whose cap or call ceiling is used up answers 402 before anything is sent upstream; the squad reads that as a used-up quota and pauses the
workflow, so a run stops cleanly at its cap and resumes when the owner raises it (`--adjust-budget`) or opens a new window (`--reset-budget`).
"""
from contextlib import closing, contextmanager
from http.server import HTTPServer
import hashlib
import json
import math
import queue
import re
import signal
import sqlite3
import threading

SOCKET_TIMEOUT = 600
COUNTERS = ("calls", "tokens_in", "tokens_out", "tokens_cached", "tokens_cache_write")
LOOPBACK_HOSTS = ("127.0.0.1", "localhost")
MAX_BODY = 8 * 1024 * 1024
STATUS = {"quota_exhausted": 402, "rate_limited": 429, "auth_required": 401, "engine_timeout": 504, "provider_refused": 422}
DATA_URI = re.compile(r"^data:(image/(?:png|jpeg|gif|webp));base64,([A-Za-z0-9+/=]+)$")
CONTINUE_PROMPT = (
    "Your last reply above is unfinished. Output only what comes next, starting exactly where it stops: "
    "no repetition, no preamble, no fence."
)


def is_loopback_request(headers):
    """True when the request carries no browser Origin and targets a loopback Host."""
    return not headers.get("Origin") and headers.get("Host", "").rsplit(":", 1)[0] in LOOPBACK_HOSTS


def text_of(content, images, *, image_hashes=None, image_label=None):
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
        media_type, b64_data = found.groups()
        images.append((media_type, b64_data))
        if image_hashes is not None:
            image_hashes.append(hashlib.sha256(b64_data.encode("ascii")).hexdigest()[:16])
        texts.append(image_label(len(images), media_type) if image_label else f"[image {len(images)}, attached after this message]")
    return "\n".join(texts)


def render_messages(messages):
    """(system prompt, user prompt) for a conversation, flattened monotonically so prefix caching can reuse earlier turns."""
    system = "\n\n".join(m["content"] for m in messages if m["role"] == "system")
    turns = [m for m in messages if m["role"] != "system"]
    parts = []
    for index, m in enumerate(turns):
        parts.append(m["content"] if index == 0 and m["role"] == "user" else
                     ("[your earlier reply]\n" if m["role"] == "assistant" else "[message to you]\n") + m["content"])
    if turns and turns[-1]["role"] == "assistant":
        parts.append("[message to you]\n" + CONTINUE_PROMPT)
    return system, "\n\n".join(parts)


def serve_until_stopped(server, on_stop=None):
    """Run `server.serve_forever()` until SIGINT or SIGTERM, restoring signal handlers and running `on_stop()` in `finally`."""
    def _stop(_signum, _frame):
        raise KeyboardInterrupt
    prev_sigterm = signal.signal(signal.SIGTERM, _stop)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        signal.signal(signal.SIGTERM, prev_sigterm)
        if on_stop is not None:
            on_stop()


class BridgeServer(HTTPServer):
    """Serve requests on reusable workers, with one extra for status and refusals."""
    def __init__(self, address, request_handler, slots):
        worker_count = slots + 1
        self.requests = queue.Queue(maxsize=worker_count)
        self._closing = threading.Event()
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
        while not self._closing.is_set():
            try:
                entry = self.requests.get(timeout=0.5)
            except queue.Empty:
                continue
            if entry is None:
                break
            request, client_address = entry
            try:
                self.finish_request(request, client_address)
            except Exception:
                self.handle_error(request, client_address)
            finally:
                self.shutdown_request(request)

    def server_close(self):
        self._closing.set()
        super().server_close()
        while True:
            try:
                entry = self.requests.get_nowait()
            except queue.Empty:
                break
            if entry is not None:
                self.shutdown_request(entry[0])
        for _ in self.workers:
            try:
                self.requests.put_nowait(None)
            except queue.Full:
                break
        for worker in self.workers:
            worker.join(timeout=2.0)
        self.workers.clear()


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
            if "tokens_cache_write" not in {column[1] for column in db.execute("PRAGMA table_info(bridge_budget)")}:
                db.execute("ALTER TABLE bridge_budget ADD COLUMN tokens_cache_write INTEGER NOT NULL DEFAULT 0")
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
                    names = COUNTERS[:4]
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
                    tokens_cached=row["tokens_cached"], tokens_cache_write=row["tokens_cache_write"], usd=round(row["spent"], 4),
                    budget=dict(epoch=row["epoch"], cap_usd=row["cap"], max_calls=row["max_calls"],
                                calls_used=calls_used, usd_used=round(usd_used, 4),
                                calls_remaining=max(0, row["max_calls"] - calls_used),
                                usd_remaining=round(max(0, row["cap"] - usd_used), 4),
                                active=row["active"]))

    def report(self):
        with self.transaction() as db:
            return self.report_row(self.row(db))


class Meter:
    """Reserve and charge calls against the persistent budget, and against a shared `bucket(db, add=0.0) -> (used, size)` where there is one,
    atomically. A charge is a dict of `usd` and the COUNTERS' token parts (`tokens_in` is every prompt token, cached or not)."""
    def __init__(self, ledger, cap, max_calls, slots, port=0, carry=None, bucket=None):
        self.budget = BridgeBudget(ledger, port)
        self.slots = slots
        self.bucket = bucket
        self.budget.configure(cap, max_calls, initialise=True, carry=carry)

    def exhausted(self, db, row):
        used, size = self.bucket(db) if self.bucket else (0.0, math.inf)
        return (row["calls"] - row["start_calls"] >= row["max_calls"]
                or row["spent"] - row["start_spent"] >= row["cap"] or used >= size)

    def begin(self):
        with self.budget.transaction() as db:
            row = self.budget.row(db)
            if self.exhausted(db, row):
                return 402
            if row["active"] >= self.slots:
                return 429
            db.execute("UPDATE bridge_budget SET calls=calls+1, active=active+1 WHERE port=?", (self.budget.port,))
            return 200

    def readiness(self):
        """A local, no-call capability probe; transport and account access still need a real trial."""
        with self.budget.transaction() as db:
            row = self.budget.row(db)
            if self.exhausted(db, row):
                return 402, {"ready": False, "reason": "budget_exhausted"}
            if row["active"] >= self.slots:
                return 429, {"ready": False, "reason": "slots_busy"}
            return 200, {"ready": True}

    def slot_status(self):
        busy = self.report()["budget"]["active"]
        return [{"id": i, "is_processing": i < busy} for i in range(self.slots)]

    def remaining_usd(self):
        return self.report()["budget"]["usd_remaining"]

    def end(self, charge):
        with self.budget.transaction() as db:
            if charge:
                db.execute("""UPDATE bridge_budget SET spent=spent+?, tokens_in=tokens_in+?, tokens_out=tokens_out+?, tokens_cached=tokens_cached+?,
                              tokens_cache_write=tokens_cache_write+? WHERE port=?""",
                           (charge.get("usd") or 0.0, *(charge.get(name) or 0 for name in COUNTERS[1:]), self.budget.port))
                if self.bucket:
                    self.bucket(db, add=charge.get("usd") or 0.0)
            db.execute("UPDATE bridge_budget SET active=active-1 WHERE port=?", (self.budget.port,))

    def report(self):
        return self.budget.report()


def add_budget_arguments(parser):
    """The budget's command-line modes and limits, the same on every bridge. Returns the mode group, for the bridge's own `--send` flag."""
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--budget-status", action="store_true", help="read persistent bridge budget without a model call")
    mode.add_argument("--adjust-budget", action="store_true", help="change the current cap or call ceiling")
    mode.add_argument("--reset-budget", action="store_true", help="open a new budget window, preserving usage history")
    parser.add_argument("--cap", type=float, help="USD per budget window")
    parser.add_argument("--max-calls", type=int, help="calls per budget window")
    return mode


def budget_command(parser, args, budget):
    """Runs a budget mode (status, adjust, reset) and returns 0, or returns None when the bridge is to serve. Bad limits end in `parser.error`."""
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
    return None
