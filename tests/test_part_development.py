"""Author in-house releases through the actual planner handoff, workers, gates and catalogue."""
from contextlib import contextmanager
import copy
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import threading
import time
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_part import CODE, SOURCE, SUITE, TEST, part, put, record, refused, run
from test_part_workflow import daemon, submit, supply

BASE = "studio/scale@1"
NEXT = "studio/scale@2"
FORK = "vendor/scale@1"
PROJECT = ("--project", "studio")
CONTRACT = "Named export twice(x) returns twice the input number."
CHANGED = CONTRACT + " Named export triple(x) returns three times the input number."
MIGRATION = "Existing callers keep twice. Import triple for the new operation."
ADD = "export function triple(x) { return 3 * x; }\n"
MORE = SUITE.replace("twice", "triple").replace("doubles", "triples").replace("(3), 6", "(7), 21")


class Worker(BaseHTTPRequestHandler):
    """A loopback chat server with deterministic replies and no provider access."""

    def log_message(self, *args):
        pass

    def send(self, data, mime="application/json"):
        body = data.encode()
        self.send_response(200)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        self.send('[{"is_processing":false}]' if self.path.endswith("/slots") else "{}")

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if not self.path.endswith("/chat/completions"):
            self.send_error(404)
            return
        request = json.loads(body)
        self.server.prompts.append("\n".join(m["content"] for m in request["messages"]))
        replies = self.server.replies
        text = replies.pop(0) if len(replies) > 1 else replies[0]
        content = text if text.startswith(("=== READ:", "{", "=== FILE:")) else f"=== FILE: {SOURCE} ===\n{text}=== END FILE ===\n"
        usage = dict(prompt_tokens=800, completion_tokens=40)
        if request.get("stream"):
            chunk = {"choices": [{"delta": {"content": content}, "finish_reason": None}]}
            end = {"choices": [{"delta": {}, "finish_reason": "stop"}], "usage": usage}
            self.send(f"data: {json.dumps(chunk)}\n\ndata: {json.dumps(end)}\n\ndata: [DONE]\n\n", "text/event-stream")
        else:
            self.send(json.dumps(dict(choices=[dict(message=dict(role="assistant", content=content),
                                                   finish_reason="stop")], usage=usage)))


@contextmanager
def engine():
    with ThreadingHTTPServer(("127.0.0.1", 0), Worker) as server:
        server.prompts = []
        server.replies = [CODE]
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join()


def start(home, server, name, executor="session", *extra):
    profile = f"fixture=http://127.0.0.1:{server.server_port}/v1,model=fixture,ctx=32768,slots=1"
    return submit(home / name, "--agent", "llm", "--engine", profile, "--executor", executor, "--repair-turns", "1",
                  "--parts", "--parts-project", "studio", *extra)


def finish(wf, expected="succeeded"):
    until = time.monotonic() + 45
    while True:
        state = json.loads(run("project", "status", wf, "--json"))["workflows"][0]
        if state["state"] == expected:
            return state
        if (state["state"] != "running" or any(r["blocking"] for r in state["requests"]) or time.monotonic() > until):
            raise AssertionError((state["state"], state["note"], state["items"], state["requests"]))
        time.sleep(.15)


def check_gate(home, adopted):
    # Re-run just the proposal gate in an independent workspace with a green predecessor.
    folder = home / "skipped"
    for name in ("kits", "parts"):
        shutil.copytree(home / "second" / name, folder / name)
    shutil.copyfile(home / "second/parts.lock.json", folder / "parts.lock.json")
    put(folder / "nodes/component/pass-1/out" / SOURCE, CODE + ADD)
    supplied = next(f for f in adopted["given"] if f["path"] == "tests/more.test.mjs")
    for content in (MORE.replace("test('triples'", "test.skip('triples'"), "// No test cases.\n"):
        supplied["content"] = content
        record(folder, adopted)
        failure = run("kit-gate", "--workflow-dir", folder, "--item", "component", "--attempt", "1", fail=True)
        assert "no passing change test" in failure, failure
    with patch.dict(os.environ, SUB0SQUAD_WEB_NETWORK="1"):
        assert "disable SUB0SQUAD_WEB_NETWORK" in run("kit-integrate", "--workflow-dir", folder, fail=True)


def planned(home, worker, old):
    """The planner reads its snapshot before proposing an improvement with an independent tester."""
    box = home / "planned"
    profile = f"fixture=http://127.0.0.1:{worker.server_port}/v1,model=fixture,ctx=32768,slots=1"
    name = "studio/scale@3"
    goal = "Improve the ES module studio/scale@1 to reject strings with TypeError"
    contract = CONTRACT + " Reject strings with TypeError."
    path = "tests/strings.test.mjs"
    test = SUITE[:SUITE.index("test('doubles'")] + "test('strings', () => assert.throws(() => twice('3'), TypeError));\n"
    code = CODE.replace("return", "if (typeof x === 'string') throw new TypeError(); return")
    cases = [(2, 4), (0, 0), (-3, -6)]
    examples = [f"twice({x}) = {y}" for x, y in cases]
    for x, y in cases:
        test += f"// intent: preserve\ntest('twice {x}', () => assert.equal(twice({x}), {y}));\n"
    card = dict(contract=contract, acceptance=["twice('3') throws TypeError"], examples=examples)
    gate = dict(tests=[path], minTests=1)
    choice = dict(module=SOURCE, origin="local", decision="improve", ref=BASE, sha256=old["sha256"], outputRef=name,
                  reason=goal, contract=contract, examples=examples, migration="Convert numeric strings before calling twice.", test=path)
    tester = dict(id="test-scale", title="Test scale", goal="Test rejection of strings", files=[path], deps=[],
                  complexity=1, card=card, gate=gate)
    dev = dict(id="dev-scale", title="Scale", goal=goal, files=[SOURCE], deps=["test-scale"], complexity=1,
               card=dict(card, include=[path]), gate=gate, parts=[choice])
    plan = dict(schema="plan-4", task=goal, kit="web/library@1", project="scale", items=[tester, dev])
    worker.prompts.clear()
    worker.replies = ["=== READ: @brief/parts.md ===\n", json.dumps(plan), f"=== FILE: {path} ===\n{test}=== END FILE ===\n", code]
    reply = run("do", goal, "--sandbox", box, "--parts", "--parts-project", "studio", "--process", "planned",
                "--agent", "llm", "--engine", profile, "--executor", "session")
    wf = next(line.split()[1] for line in reply.splitlines() if line.startswith("workflow "))
    try:
        finish(wf)
    except AssertionError:
        for gate_file in box.glob("nodes/*/pass-1/gate.txt"):
            print(gate_file.read_text()[:900], file=sys.stderr)
        print(worker.prompts[-1][-800:], file=sys.stderr)
        raise
    assert "outputRef" in worker.prompts[0] and old["sha256"] in worker.prompts[1]
    assert CODE.strip() in worker.prompts[-1]
    improved = part("capture", wf, "dev-scale", "--name", name, *PROJECT)
    assert improved["manifest"]["change"]["mode"] == "improve" and improved["manifest"]["tests"] == 5


def prove(home, worker):
    base_test = home / TEST
    more = home / "more.test.mjs"
    put(base_test, SUITE)
    put(more, MORE)
    create = ("create", BASE, "--module", SOURCE, "--contract", CONTRACT, "--request", "Make the doubling library",
              "--test", base_test)
    develop = ("develop", BASE, "--request", "Add triple and keep twice", "--test", more,
               "--contract", CHANGED, "--migration", MIGRATION)
    capture = lambda wf, ref: part("capture", wf, "component", "--name", ref, *PROJECT)
    with daemon(home):
        wf = start(home, worker, "first")
        assert "outputRef" in (home / "first/needs-plan.md").read_text()
        assert part(*create)["items"][0]["parts"][0]["outputRef"] == BASE
        part(*create, "--submit", wf)
        finish(wf)
        assert not part("list", *PROJECT), "a worker published a release"
        refused("capture", wf, "component", "--name", "other", *PROJECT)
        old = part("capture", wf, "component", "--name", BASE, "--licence", "MIT", *PROJECT)
        assert old["manifest"]["change"]["mode"] == "create"
        assert "Part proposal " + BASE in worker.prompts[0]
        assert not part("list"), "project work leaked into personal releases"
        assert "local" in run("project", "submit", "--task", "custom", "--parts", "--parts-project", "studio",
                              "--parts-from", "studio", fail=True)
        run("project", "submit", "--task", "custom", "--parts", "--parts-project", "../studio", fail=True)
        refused(*develop, "--mode", "refine", "--name", BASE, *PROJECT)
        refused(*develop, "--mode", "refine", "--name", FORK, *PROJECT)
        refused(*develop, "--mode", "fork", "--name", NEXT, *PROJECT)
        refused(*develop, "--mode", "unknown", "--name", NEXT, *PROJECT)
        refused("develop", BASE, "--mode", "improve", "--name", NEXT, "--test", base_test,
                "--request", "reuse old test", *PROJECT)
        for mode in ("improve", "extend"):
            name = NEXT if mode == "improve" else FORK
            assert part(*develop, "--mode", mode, "--name", name, *PROJECT)["items"][0]["parts"][0]["decision"] == mode

        wf = start(home, worker, "second", "session", "--stop-after", "component")
        candidate = part(*develop, "--mode", "refine", "--name", NEXT, "--workflow-dir", home / "second")
        for change in ({"sha256": "0" * 64}, {"migration": ""}, {"contract": "different"}, {"outputRef": BASE}):
            invalid = copy.deepcopy(candidate)
            invalid["items"][0]["parts"][0].update(change)
            supply(home, wf, invalid, fail=True)
        for key, path in (("given", TEST), ("scaffold", SOURCE)):
            invalid = copy.deepcopy(candidate)
            invalid[key].append(dict(path=path, content="altered"))
            supply(home, wf, invalid, fail=True)
        invalid = copy.deepcopy(candidate)
        invalid["items"][0]["files"].append("README.md")
        supply(home, wf, invalid, fail=True)
        assert not (home / "second/parts.lock.json").exists()
        worker.prompts.clear()
        worker.replies = [CODE.replace("2 * x", "x") + ADD, CODE + ADD]
        supply(home, wf, candidate)
        finish(wf, "paused")
        assert len(worker.prompts) >= 2 and CODE.strip() in worker.prompts[0], worker.prompts[0][-1700:]
        assert "doubles" in worker.prompts[0] and "triples" in worker.prompts[0]
        assert len(part("list", *PROJECT)) == 1
        adopted = json.loads((home / "second/plan.json").read_text())
        assert adopted["scaffold"] == [dict(path=SOURCE, content=CODE)]
        assert TEST in adopted["items"][0]["card"]["include"]
        lock = home / "second/parts.lock.json"
        good = lock.read_bytes()
        assert json.loads(good)["bindings"][0]["outputRef"] == NEXT
        check_gate(home, adopted)

    with daemon(home):
        put(lock, "{}")
        run("project", "resume", wf, fail=True)
        lock.write_bytes(good)
        run("project", "resume", wf)
        finish(wf)
        refused("capture", wf, "component", "--name", NEXT, "--licence", "internal", *PROJECT)
        result = capture(wf, NEXT)
        assert result["manifest"]["licence"] == "MIT" and result["manifest"]["tests"] >= 2
        assert result["manifest"]["change"]["sha256"] == old["sha256"]
        assert result == capture(wf, NEXT)
        comparison = part("diff", BASE, NEXT, *PROJECT)
        assert comparison["directPredecessor"] and comparison["interfaceChanged"]
        assert {entry["path"] for entry in comparison["files"]} == {SOURCE, "tests/more.test.mjs"}
        assert comparison["new"]["change"]["migration"] == MIGRATION
        assert part("consumers", BASE, "--workflow-dir", home / "second") == []
        assert part("verify", BASE, *PROJECT) == old

        for mode, output in (("fork", FORK), ("extend", "studio/expanded@1"), ("replace", "vendor/alternative@1")):
            worker.prompts.clear()
            worker.replies = [CODE.replace("2 * x", "x + x") + ADD]
            wf = start(home, worker, mode, "canvas" if mode == "fork" else "session")
            part(*develop, "--mode", mode, "--name", output, "--submit", wf)
            finish(wf)
            released = capture(wf, output)
            assert released["manifest"]["change"]["parent"] == BASE
            assert released["manifest"]["dependencies"] == {}
            assert (CODE.strip() in worker.prompts[0]) == (mode != "replace"), worker.prompts[0][-1500:]
        assert (home / "first/product" / SOURCE).read_text() == CODE
        planned(home, worker, old)
        assert not part("list")
        print("Created and refined", BASE, "with retained tests, a separate fork and an independent replacement.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp, engine() as worker:
        os.environ["SUB0SQUAD_HOME"] = temp
        os.environ["SUB0SQUAD_WEB_NETWORK"] = "0"
        try:
            prove(Path(temp), worker)
        except Exception:
            log = Path(temp) / "daemon.log"
            if log.exists():
                print(log.read_text()[-2000:], file=sys.stderr)
            raise
