"""Bounded synthetic provider check. Independent of daemon and worker credentials."""
import argparse
from contextlib import closing
from datetime import datetime, timezone
from decimal import Decimal, InvalidOperation
import getpass
import http.client
import json
import math
from pathlib import Path
import re
import sqlite3
import ssl
import sys
import time
import warnings

MODEL = "qwen4-35b-a3b"
HOST = "ap-southeast-1.maas.qwencloudapi.com"
DAILY = 12
ATTEMPTS = 3
# USD per million tokens, from the one price table (validation/engines/prices.json). The bucket is what the owner put on the account.
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engines"))
import prices  # noqa: E402
PRICE = dict(input=prices.table()[MODEL]["input"], cached=prices.table()[MODEL]["cacheRead"], output=prices.table()[MODEL]["output"])
BUCKET_USD = 5.0
BODY = json.dumps({
    "model": MODEL, "enable_thinking": False, "max_completion_tokens": 16,
    "messages": [{"role": "user", "content": "Return only the integer value of (17 + 25) * 3 - 6."}],
}).encode()


def cost(usage):
    """List price of one reply's usage."""
    cached = (usage.get("prompt_tokens_details") or {}).get("cached_tokens") or 0
    return ((usage["prompt_tokens"] - cached) * PRICE["input"] + cached * PRICE["cached"]
            + usage["completion_tokens"] * PRICE["output"]) / 1e6


def bucket_in_transaction(db, *, add=0.0, new=None):
    """Read or charge the shared bucket inside the caller's existing write transaction."""
    db.execute("CREATE TABLE IF NOT EXISTS bucket (id INTEGER PRIMARY KEY CHECK(id=1), usd REAL, spent REAL)")
    row = db.execute("SELECT usd, spent FROM bucket WHERE id=1").fetchone()
    size, spent = row or (BUCKET_USD, 0.0)
    if new is not None:
        size, spent = float(new), 0.0
        db.execute("DROP TABLE IF EXISTS budget")
    spent += add
    db.execute("INSERT OR REPLACE INTO bucket VALUES(1, ?, ?)", (size, spent))
    return spent, size


def bucket(path, *, add=0.0, new=None):
    """Return (spent, size) in USD after adding a charge. A new size starts a fresh bucket and clears the day's attempts."""
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    with closing(sqlite3.connect(path)) as db, db:
        db.execute("BEGIN IMMEDIATE")
        return bucket_in_transaction(db, add=add, new=new)


def reconcile_billing(path, month, billed_usd, cap=None):
    """Record a billed month-to-date snapshot and conservatively raise the shared spend floor."""
    if not re.fullmatch(r"\d{4}-(0[1-9]|1[0-2])", month):
        raise ValueError("billing month must be YYYY-MM")
    try:
        billed = Decimal(billed_usd)
    except InvalidOperation as error:
        raise ValueError("billed amount must be a decimal USD value") from error
    if not billed.is_finite() or billed < 0 or not math.isfinite(float(billed)):
        raise ValueError("billed amount must be finite and non-negative")
    if cap is not None and (not math.isfinite(cap) or cap < 0):
        raise ValueError("bucket cap must be finite and non-negative")
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    with closing(sqlite3.connect(path)) as db, db:
        db.execute("BEGIN IMMEDIATE")
        previous, size = bucket_in_transaction(db)
        reconciled = max(previous, float(billed))
        size = size if cap is None else cap
        db.execute("""CREATE TABLE IF NOT EXISTS billing_snapshots (
            month TEXT NOT NULL, recorded_at TEXT NOT NULL, billed_usd TEXT NOT NULL,
            local_spent_before REAL NOT NULL, reconciled_spent REAL NOT NULL, cap_usd REAL NOT NULL)""")
        db.execute("""INSERT INTO billing_snapshots VALUES(?, ?, ?, ?, ?, ?)""",
                   (month, datetime.now(timezone.utc).isoformat(), str(billed), previous, reconciled, size))
        db.execute("UPDATE bucket SET spent=?, usd=? WHERE id=1", (reconciled, size))
        return dict(month=month, billed_usd=str(billed), local_spent_before=previous,
                    reconciled_spent=reconciled, cap_usd=size, remaining_usd=max(0, size - reconciled))


def reserve(path, now, *, matrix_day=None):
    """Commit before sending, serializing independent processes and rejecting clock rollback."""
    spent, size = bucket(path)
    if spent >= size:
        return False
    with closing(sqlite3.connect(path)) as db, db:
        db.execute("PRAGMA synchronous=FULL")
        db.execute("BEGIN IMMEDIATE")
        db.execute("CREATE TABLE IF NOT EXISTS budget (id INTEGER PRIMARY KEY CHECK(id=1), day TEXT, used INTEGER)")
        day = now().astimezone(timezone.utc).date().isoformat()
        limit = 600 if matrix_day == day else DAILY
        row = db.execute("SELECT day, used FROM budget WHERE id=1").fetchone()
        used = 0
        if row:
            previous, count = row
            if previous > day or type(count) is not int or not 1 <= count <= 600:
                return False
            if previous == day:
                used = count
        if used >= limit:
            return False
        db.execute("INSERT OR REPLACE INTO budget VALUES(1, ?, ?)", (day, used + 1))
        return True


def send(key, body=BODY):
    """One direct HTTPS POST. Never follow redirects. A refusal body is for error_code only."""
    with closing(http.client.HTTPSConnection(HOST, timeout=20)) as conn:
        conn.request("POST", "/compatible-mode/v1/chat/completions", body,
                     {"Authorization": "Bearer " + key, "Content-Type": "application/json"})
        response = conn.getresponse()
        return response.status, response.read(32769 if response.status == 200 else 4097)


def error_code(data):
    """The provider's short error identifier, or nothing. Its message and every other field are dropped."""
    try:
        reply = json.loads(data)
        code = reply.get("error", reply).get("code")
    except (ValueError, AttributeError, RecursionError):
        return ""
    # No hyphen, so an echoed API key can never pass.
    return code if isinstance(code, str) and re.fullmatch(r"[A-Za-z][A-Za-z0-9_.]{0,79}", code) else ""


def check(path, transport, now=lambda: datetime.now(timezone.utc), sleep=time.sleep, matrix_day=None):
    """Charge all attempts, retrying only transient failures."""
    for attempt in range(ATTEMPTS):
        if attempt:
            sleep(2 ** attempt)
        if not reserve(path, now, matrix_day=matrix_day):
            return "daily limit reached or invalid ledger"
        try:
            status, body = transport()
        except ssl.SSLError:
            return "TLS failure"
        except (TimeoutError, ConnectionError, http.client.IncompleteRead):
            continue
        if status in (408, 429, 500, 502, 503, 504):
            continue
        if status != 200:
            return f"HTTP {status} {error_code(body)}".rstrip()
        try:
            if len(body) <= 32768:
                reply = json.loads(body)
                choice = reply["choices"][0]
                if reply["model"] == MODEL:
                    if "usage" in reply:
                        bucket(path, add=cost(reply["usage"]))
                    # The model answering is what shows the account works; a wrong sum is reported, not failed.
                    answer = choice["message"]["content"].strip()
                    if choice["finish_reason"] == "stop" and answer in ("120", "**120**"):
                        return "pass"
                    return f"pass, but the model answered {answer[:40]!r} (finish {str(choice['finish_reason'])[:16]!r})"
        except (ValueError, KeyError, IndexError, TypeError, AttributeError, RecursionError):
            pass
        return "unexpected response"
    return "retry limit reached"


def main():
    """Default to an offline preview. Read a dedicated key only at a hidden terminal prompt."""
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--send", action="store_true", help="owner-approved paid smoke check")
    parser.add_argument("--keyring", action="store_true", help="use the dedicated GNOME Keyring entry")
    parser.add_argument("--matrix-day", help="owner-authorized UTC date: count against that day's matrix ceiling")
    parser.add_argument("--new-bucket", type=float, metavar="USD", help="owner put fresh money on the account: reset spend and today's attempts")
    parser.add_argument("--spend", action="store_true", help="show what the harness has spent from the bucket")
    parser.add_argument("--reconcile-billing-month", metavar="YYYY-MM", help="record a billed month-to-date total and raise the shared spend floor")
    parser.add_argument("--billed-usd", help="exact month-to-date bill in USD")
    parser.add_argument("--bucket-cap", type=float, help="adjust the shared bucket ceiling while reconciling; preserve spend")
    args = parser.parse_args()
    ledger = Path.home() / ".local/state/sub0squad/qwen-smoke.sqlite3"
    if args.reconcile_billing_month:
        if args.billed_usd is None or args.new_bucket is not None or args.send:
            parser.error("billing reconciliation requires --billed-usd and cannot reset the bucket or send a call")
        try:
            print(json.dumps(reconcile_billing(ledger, args.reconcile_billing_month, args.billed_usd, args.bucket_cap)))
            return 0
        except (ValueError, OSError, sqlite3.Error) as error:
            parser.error(str(error))
    if args.billed_usd is not None or args.bucket_cap is not None:
        parser.error("--billed-usd and --bucket-cap require --reconcile-billing-month")
    if args.new_bucket is not None or args.spend:
        print("spent ${:.4f} of ${:.2f}".format(*bucket(ledger, new=args.new_bucket)))
        return 0
    if not args.send:
        print(f"Offline preview: {MODEL} Singapore, {DAILY}/UTC day, {ATTEMPTS}/run", BODY.decode())
        return 0
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("error", getpass.GetPassWarning)
            if args.keyring:
                import qwen_keyring
                key = qwen_keyring.lookup() or ""
            else:
                key = getpass.getpass("Dedicated Singapore pay-as-you-go key: ")
        if not re.fullmatch(r"sk-[!-~]{10,1024}", key) or key.startswith("sk-sp-"):
            print("Invalid pay-as-you-go key format")
            return 1
        path = Path.home() / ".local/state/sub0squad/qwen-smoke.sqlite3"
        if not path.is_absolute():
            return 1
        result = check(path, lambda: send(key), matrix_day=args.matrix_day)
    except (OSError, sqlite3.Error, http.client.HTTPException, getpass.GetPassWarning, EOFError):
        result = "terminal, ledger or network failure"
    print(result)
    return int(not result.startswith("pass"))


if __name__ == "__main__":
    raise SystemExit(main())
