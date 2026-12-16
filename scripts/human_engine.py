#!/usr/bin/env python3
"""You are the model: an inbox of the engine requests of a running workflow, answered by hand.

The portal (port 8780) shows the same inbox in a dock of its page, when this runs on port 8790.

It serves the part of the OpenAI chat API that an engine uses, on this machine only. Each request waits in the inbox at http://127.0.0.1:8790/ until you submit a
reply there; the reply goes back as the model's answer, so the harness parses, gates and retries it like any other. Start it, then name it as the engine:

    python3 scripts/human_engine.py
    sub0squad up
    sub0squad do "..." --agent llm --engine me=http://127.0.0.1:8790/v1,model=human,ctx=131072,slots=4 --budget-wall 86400

A worker waits about 28 minutes for a reply and the planner about 55; after that the harness treats the call as failed and retries or gives up as it would for a
model. Every exchange is written to --log (default out/human), one JSON file each. Standard library only; nothing is sent off the machine.
"""
import argparse
import json
import select
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

KEEPALIVE_SEC = 5


class Inbox:
    """The requests, oldest first. A request is `waiting` until it is `answered`, or `gone` when the engine stopped waiting."""

    def __init__(self, log=None):
        self.lock = threading.Lock()
        self.jobs = []
        self.log = Path(log) if log else None

    def add(self, request):
        with self.lock:
            job = {"id": len(self.jobs) + 1, "asked": time.time(), "state": "waiting", "messages": request["messages"],
                   "maxTokens": request.get("max_tokens"), "answer": "", "done": threading.Event()}
            self.jobs.append(job)
            return job

    def get(self, number):
        with self.lock:
            return self.jobs[number - 1] if 0 < number <= len(self.jobs) else None

    def answer(self, number, text):
        """True when the request was still waiting."""
        job = self.get(number)
        with self.lock:
            if not job or job["state"] != "waiting":
                return False
            job.update(state="answered", answer=text, answered=time.time())
        self.save(job)
        job["done"].set()
        return True

    def drop(self, job):
        with self.lock:
            if job["state"] != "waiting":
                return
            job["state"] = "gone"
        self.save(job)

    def busy(self):
        with self.lock:
            return sum(j["state"] == "waiting" for j in self.jobs)

    def summaries(self):
        with self.lock:
            return [{"id": j["id"], "state": j["state"], "asked": j["asked"], "title": title_of(j["messages"])} for j in self.jobs]

    @staticmethod
    def public(job):
        return {k: v for k, v in job.items() if k != "done"}

    def save(self, job):
        if not self.log:
            return
        try:
            self.log.mkdir(parents=True, exist_ok=True)
            stamp = int(job["asked"] * 1000)
            (self.log / f"{stamp}-{job['id']:03}.json").write_text(json.dumps(self.public(job), indent=2), encoding="utf-8")
        except OSError as error:
            print(f"not logged: {error}", file=sys.stderr)


def title_of(messages):
    """One line for the list: who is asked (the system prompt's first line) and about what (the last message's first line)."""
    def first_line(text):
        return next((line.strip() for line in str(text).splitlines() if line.strip() and not line.startswith("#")), "")[:90]
    if not messages:
        return "(empty request)"
    who = first_line(messages[0].get("content", "")) if messages[0].get("role") == "system" else ""
    return " | ".join(part for part in (who, first_line(messages[-1].get("content", ""))) if part) or "(empty request)"


def usage_of(job):
    """An estimate (four characters a token): no tokenizer is here, and the harness's budgets need a number."""
    asked = sum(len(str(m.get("content", ""))) for m in job["messages"]) // 4
    told = len(job["answer"]) // 4
    return {"prompt_tokens": asked, "completion_tokens": told, "total_tokens": asked + told}


PAGE = r"""<!doctype html>
<meta charset="utf-8"><title>You are the model</title>
<meta name="viewport" content="width=device-width,initial-scale=1">
<style>
:root{color-scheme:light dark}
body{margin:0;font:14px/1.45 system-ui,sans-serif;display:grid;grid-template-columns:minmax(200px,300px) 1fr;height:100vh}
nav{border-right:1px solid #8884;overflow:auto;padding:8px}
nav button{display:block;width:100%;text-align:left;margin:0 0 4px;padding:6px 8px;border:1px solid #8884;border-radius:6px;background:none;color:inherit;cursor:pointer}
nav button.on{border-color:#3b82f6;background:#3b82f622}
nav small{opacity:.7}
main{display:grid;grid-template-rows:auto 1fr auto;min-width:0;min-height:0}
header{padding:8px 12px;border-bottom:1px solid #8884}
#context{overflow:auto;padding:8px 12px}
details{border:1px solid #8884;border-radius:6px;margin:0 0 8px}
summary{padding:6px 10px;cursor:pointer;font-weight:600}
pre{margin:0;padding:8px 10px;white-space:pre-wrap;overflow-wrap:anywhere;font:12.5px/1.5 ui-monospace,monospace}
form{border-top:1px solid #8884;padding:8px 12px}
@media (max-width:640px){body{grid-template-columns:1fr;grid-template-rows:22% 1fr}nav{border-right:0;border-bottom:1px solid #8884}main{height:auto}}
textarea{box-sizing:border-box;width:100%;height:30vh;font:12.5px/1.5 ui-monospace,monospace}
form button{padding:6px 18px;margin-right:8px}
</style>
<nav aria-label="Inbox"><h3>Inbox</h3><div id="list"></div></nav>
<main>
  <header id="title">Nothing yet. Requests appear here as the workflow makes them.</header>
  <div id="context"></div>
  <form id="reply">
    <textarea id="answer" aria-label="Your reply" placeholder="Your reply, exactly as the model would give it. Ctrl+Enter submits." disabled></textarea>
    <button id="submit" disabled>Submit</button><span id="note" role="status"></span>
  </form>
</main>
<script>
'use strict';
const $ = (id) => document.getElementById(id);
let shown = 0, shownState = '', listed = '';
const draftKey = (job) => 'draft-' + job.asked;
let current;

async function api(path, body) {
  const response = await fetch(path, body === undefined ? undefined : {method: 'POST', headers: {'content-type': 'application/json'}, body: JSON.stringify(body)});
  if (!response.ok) throw new Error((await response.json()).error || response.status);
  return response.json();
}

async function open(id) {
  const job = await api('/api/jobs/' + id);
  current = job; shown = job.id; shownState = job.state; listed = '';
  $('title').textContent = 'Request ' + job.id + ' (' + job.state + ')' + (job.maxTokens ? ', reply limit about ' + job.maxTokens + ' tokens' : '');
  $('context').replaceChildren(...job.messages.map((message, index) => {
    const box = document.createElement('details');
    box.open = index === job.messages.length - 1;
    const head = document.createElement('summary');
    head.textContent = (message.role === 'system' ? 'Instructions' : message.role === 'assistant' ? 'Your earlier reply' : 'Task and context') +
      ' (' + message.content.length + ' characters)';
    const body = document.createElement('pre');
    body.textContent = message.content;
    box.append(head, body);
    return box;
  }));
  const waiting = job.state === 'waiting';
  $('answer').value = waiting ? localStorage.getItem(draftKey(job)) || '' : job.answer;
  $('answer').disabled = $('submit').disabled = !waiting;
  $('note').textContent = job.state === 'gone' ? 'The harness stopped waiting for this one.' : '';
  refresh();
}

async function refresh() {
  let jobs;
  try { jobs = await api('/api/jobs'); } catch { $('note').textContent = 'The inbox server is not answering.'; return; }
  const waiting = jobs.filter((job) => job.state === 'waiting');
  if (window.parent !== window) window.parent.postMessage({waiting: waiting.length}, '*');   // only a count: the portal's dock shows it
  document.title = (waiting.length ? '(' + waiting.length + ') ' : '') + 'You are the model';
  const mine = jobs.find((job) => job.id === shown);
  if (mine && mine.state !== shownState) return open(mine.id);
  if ((!shown || shownState !== 'waiting') && waiting.length) return open(waiting[0].id);
  const state = JSON.stringify([jobs, shown]);
  if (state === listed) return;
  listed = state;
  $('list').replaceChildren(...jobs.slice().reverse().map((job) => {
    const button = document.createElement('button');
    button.type = 'button';
    button.className = job.id === shown ? 'on' : '';
    const small = document.createElement('small');
    small.textContent = '#' + job.id + ' ' + job.state;
    button.append(small, document.createElement('br'), job.title);
    button.onclick = () => open(job.id);
    return button;
  }));
}

$('answer').oninput = () => localStorage.setItem(draftKey(current), $('answer').value);
$('answer').onkeydown = (event) => { if (event.key === 'Enter' && (event.ctrlKey || event.metaKey)) $('reply').requestSubmit(); };
$('reply').onsubmit = async (event) => {
  event.preventDefault();
  if (!$('answer').value.trim()) { $('note').textContent = 'Write a reply first.'; return; }
  try {
    await api('/api/jobs/' + shown + '/answer', {text: $('answer').value});
    localStorage.removeItem(draftKey(current));
    await open(shown);
    $('note').textContent = 'Sent.';
  } catch (error) { $('note').textContent = 'Not sent: ' + error.message; }
};
setInterval(refresh, 1000);
refresh();
</script>
"""


def handler(inbox, slots, context, portal=8780):
    class Human(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def reply(self, status, value, kind="application/json"):
            data = value.encode() if isinstance(value, str) else json.dumps(value).encode()
            self.send_response(status)
            self.send_header("Content-Type", kind + "; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            # Framed by the portal alone: any other page over the inbox could steer a click on Submit.
            self.send_header("Content-Security-Policy", f"frame-ancestors http://127.0.0.1:{portal} http://localhost:{portal}")
            self.end_headers()
            self.wfile.write(data)

        def local(self):
            """Refuses a name that is not this machine's, so a web page cannot reach the inbox by rebinding its own name to 127.0.0.1."""
            host = self.headers.get("Host", "").rsplit(":", 1)[0]
            if host in ("127.0.0.1", "localhost"):
                return True
            self.reply(403, {"error": "local only"})
            return False

        def do_GET(self):
            if not self.local():
                return
            parts = self.path.strip("/").split("/")
            if self.path == "/":
                self.reply(200, PAGE, "text/html")
            elif self.path == "/props":
                self.reply(200, {"total_slots": slots, "model_alias": "human", "default_generation_settings": {"n_ctx": context}})
            elif self.path == "/slots":
                busy = inbox.busy()
                self.reply(200, [{"id": i, "is_processing": i < busy} for i in range(slots)])
            elif self.path == "/v1/models":
                self.reply(200, {"data": [{"id": "human"}]})
            elif self.path == "/api/jobs":
                self.reply(200, inbox.summaries())
            elif len(parts) == 3 and parts[:2] == ["api", "jobs"] and parts[2].isdigit() and (job := inbox.get(int(parts[2]))):
                self.reply(200, inbox.public(job))
            else:
                self.reply(404, {"error": "not served"})

        def do_POST(self):
            if not self.local():
                return
            # A JSON content type cannot be sent across origins without a preflight, which is not answered: no other page can submit for you.
            if self.headers.get("Content-Type", "").split(";")[0].strip() != "application/json":
                return self.reply(415, {"error": "application/json only"})
            try:
                request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                if self.path == "/v1/chat/completions":
                    return self.ask(request)
                parts = self.path.strip("/").split("/")
                if len(parts) == 4 and parts[:2] == ["api", "jobs"] and parts[3] == "answer" and parts[2].isdigit():
                    if inbox.answer(int(parts[2]), str(request["text"])):
                        return self.reply(200, {"ok": True})
                    return self.reply(409, {"error": "no longer waiting"})
            except (ValueError, TypeError, KeyError, AttributeError):
                return self.reply(400, {"error": "unreadable request"})
            self.reply(404, {"error": "not served"})

        def gone(self):
            readable, _, _ = select.select([self.connection], [], [], 0)
            return bool(readable) and not self.connection.recv(1, socket.MSG_PEEK)

        def ask(self, request):
            job = inbox.add(request)
            stream = bool(request.get("stream"))
            print(f"request {job['id']}: {title_of(job['messages'])}", flush=True)
            try:
                if stream:
                    self.send_response(200)
                    self.send_header("Content-Type", "text/event-stream")
                    self.end_headers()
                while not job["done"].wait(KEEPALIVE_SEC):
                    if self.gone():
                        return inbox.drop(job)
                    if stream:
                        self.wfile.write(b": waiting\n\n")
                        self.wfile.flush()
                usage = usage_of(job)
                if not stream:
                    return self.reply(200, {"choices": [{"index": 0, "finish_reason": "stop", "message": {"role": "assistant", "content": job["answer"]}}], "usage": usage})
                events = [{"choices": [{"index": 0, "delta": {"content": job["answer"]}}]},
                          {"choices": [{"index": 0, "delta": {}, "finish_reason": "stop"}]},
                          {"choices": [], "usage": usage}]
                for event in events:
                    self.wfile.write(f"data: {json.dumps(event)}\n\n".encode())
                self.wfile.write(b"data: [DONE]\n\n")
            except OSError:
                inbox.drop(job)

    return Human


def serve(port, slots=4, context=131072, log=None, portal=8780):
    """A bound server and its inbox; the caller runs `serve_forever`."""
    inbox = Inbox(log)
    server = ThreadingHTTPServer(("127.0.0.1", port), handler(inbox, slots, context, portal))
    server.daemon_threads = True
    return server, inbox


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", type=int, default=8790)
    parser.add_argument("--slots", type=int, default=4, help="requests that may wait at once")
    parser.add_argument("--context", type=int, default=131072)
    parser.add_argument("--portal-port", type=int, default=8780, help="the portal that may show the inbox inside its page")
    parser.add_argument("--log", default=str(Path(__file__).resolve().parent.parent / "out" / "human"), help="directory for one JSON file per exchange; empty: none")
    args = parser.parse_args()
    server, _ = serve(args.port, args.slots, args.context, args.log, args.portal_port)
    print(f"inbox: http://127.0.0.1:{server.server_port}/\nengine: me=http://127.0.0.1:{server.server_port}/v1,model=human,ctx={args.context},slots={args.slots}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
