"""Private replay journal for tool-driven workers. Never store transport headers or keyring material."""
from contextlib import closing, contextmanager
from datetime import datetime, timezone
import fcntl
import json
import os
from pathlib import Path
import re
import shutil
import sqlite3
import threading


def utc_day():
    return datetime.now(timezone.utc).date().isoformat()


@contextmanager
def temporary_store(version, *, parent=None, day=None):
    """Rotate only marked, runner-owned caches. One process owns the active generation."""
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("invalid release")
    parent = parent or Path.home()/".cache/sub0squad/matrix-state"
    parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    if parent.is_symlink() or parent.stat().st_uid != os.getuid():
        raise RuntimeError("invalid checkpoint owner")
    parent.chmod(0o700)
    stamp = day or utc_day()
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", stamp):
        raise ValueError("invalid date")
    active = parent / f"{stamp}-v{version}"
    marker = ".sub0squad-temporary-matrix"
    with (parent/".lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        for old in parent.iterdir():
            if (old != active and re.fullmatch(r"\d{4}-\d{2}-\d{2}-v\d+\.\d+\.\d+", old.name)
                    and not old.is_symlink() and (old/marker).is_file()):
                shutil.rmtree(old)
        if active.is_symlink() or (active.exists() and not (active/marker).is_file()):
            raise RuntimeError("unexpected checkpoint directory")
        active.mkdir(mode=0o700, exist_ok=True)
        (active/marker).touch(mode=0o600)
        yield active


class Journal:
    """Commit intent before each action, then save its result for deterministic replay."""
    def __init__(self, path):
        self.path = path
        self.lock = threading.Lock()
        with closing(sqlite3.connect(path)) as db:
            db.execute("CREATE TABLE IF NOT EXISTS events (id TEXT PRIMARY KEY, payload TEXT, result TEXT)")
        path.chmod(0o600)

    def step(self, name, payload, action):
        encoded = json.dumps(payload, sort_keys=True)
        with closing(sqlite3.connect(self.path)) as db:
            db.execute("PRAGMA synchronous=FULL")
            with self.lock, db:
                row = db.execute("SELECT payload,result FROM events WHERE id=?", (name,)).fetchone()
                if row:
                    if row[0] != encoded:
                        raise RuntimeError("checkpoint input changed")
                    if row[1] is None:
                        raise RuntimeError("uncertain prior action, inspect locally before retry")
                    return json.loads(row[1])
                db.execute("INSERT INTO events VALUES(?,?,NULL)", (name, encoded))
            result = action()
            with db:
                db.execute("UPDATE events SET result=? WHERE id=?", (json.dumps(result), name))
            return result

    def model(self, name, body, trace, ask):
        """Keep the request, provider reply and metering, never the credential."""
        def execute():
            reply = ask(body, trace)
            return dict(reply=reply, usage=trace["usage"], attempts=trace["attempts"])
        saved = self.step(name, json.loads(body), execute)
        trace.update(usage=saved["usage"], attempts=saved["attempts"])
        return saved["reply"]

    def tool(self, name, call, root, file, invoke):
        """Retain the result and the updated stage file for every successful edit."""
        def execute():
            text, done, ok = invoke()
            return dict(text=text, done=done, ok=ok, file=file,
                        source=(root/file).read_text() if done else None)
        saved = self.step(name, call, execute)
        return saved["text"], saved["done"], saved["ok"]


def codex_events(path):
    """Require a complete CLI transcript and export only event kinds, call names, counts and status."""
    events = []
    complete = False
    for line in path.read_text().splitlines():
        if not line.strip():
            continue
        event = json.loads(line)
        if event["type"] == "turn.completed":
            complete = True
            events.append({"type": "turn.completed"})
        if event["type"] != "item.completed":
            continue
        item = event["item"]
        kind = item.get("type")
        if kind == "mcp_tool_call":
            tool = item.get("tool")
            if tool not in ("canvas_fold", "canvas_grep", "canvas_zoom", "canvas_edit_section", "canvas_batch", "canvas_info"):
                tool = "other"
            result = item.get("result") or {}
            events.append(dict(type=kind, tool=tool, ok=item.get("status") == "completed" and not item.get("error")
                               and not (result.get("isError") or result.get("is_error")),
                               chars=sum(len(c.get("text", "")) for c in result.get("content", []) if isinstance(c, dict))))
        elif kind == "command_execution":
            events.append(dict(type=kind, exit=item.get("exit_code"), chars=len(item.get("aggregated_output") or "")))
        elif kind == "file_change":
            events.append(dict(type=kind, files=len(item.get("changes") or [])))
        elif kind == "agent_message":
            events.append(dict(type=kind, chars=len(item.get("text", ""))))
    if not complete:
        raise RuntimeError("missing completed Codex transcript")
    return events
