"""Mock the network boundary, keeping the real persistent budget."""
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone, timedelta
import hashlib
import json
from pathlib import Path
import sqlite3
import tempfile
import time
import unittest
from unittest.mock import Mock, patch

import qwen_smoke as smoke
import matrix_state as state


GOLDEN = Path(__file__).resolve().parents[2] / "tests" / "data" / "golden-run"   # a run the real writer wrote (validation/golden_run.py)


def content_id(data):
    """The id the harness stores a body under: git's blob id (sub0canvas::contentId)."""
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def record_accepted(workflow, owner, name, text):
    """A node's accepted file as the harness records it: a stored body, and a line of the node's `accepted.files`. `test_record_is_the_writers` holds
    it to what the real writer wrote."""
    identity = content_id(text.encode())
    body = workflow / "store" / ".bodies" / identity
    body.parent.mkdir(parents=True, exist_ok=True)
    body.write_text(text)
    node = workflow / "nodes" / owner
    node.mkdir(parents=True, exist_ok=True)
    with (node / "accepted.files").open("a") as record:
        record.write(f"{identity}\t{name}\n")


class Smoke(unittest.TestCase):
    def test_record_is_the_writers(self):
        """The adapter reads the real writer's record of accepted work, and the hand-built record below is the same shape (row 197: a test that built the
        folder itself passed while the writer wrote another)."""
        import squad_adapter as adapter
        workflow = GOLDEN / "sandbox"
        nodes = sorted(p.name for p in (workflow / "nodes").iterdir() if (p / "accepted.files").is_file())
        self.assertTrue(nodes)
        for node in nodes:
            files = adapter.accepted_files(workflow, node)[node]
            lines = (workflow / "nodes" / node / "accepted.files").read_text().splitlines()
            self.assertEqual(sorted(files), sorted(line.split("\t", 1)[1] for line in lines))
            self.assertEqual(sorted(content_id(text.encode()) for text in files.values()), sorted(line.split("\t", 1)[0] for line in lines))
        with tempfile.TemporaryDirectory() as folder:
            mine = Path(folder)
            name, text = next(iter(adapter.accepted_files(workflow, nodes[0])[nodes[0]].items()))
            record_accepted(mine, nodes[0], name, text)
            self.assertEqual((mine / "nodes" / nodes[0] / "accepted.files").read_text(), (workflow / "nodes" / nodes[0] / "accepted.files").read_text())

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "budget.db"
        self.day = datetime(2026, 12, 14, tzinfo=timezone.utc)

    def check(self, transport):
        return smoke.check(self.path, transport, lambda: self.day, lambda _: None)

    @patch("qwen_smoke.http.client.HTTPSConnection")
    def test_wire(self, https):
        conn = https.return_value
        response = conn.getresponse.return_value
        response.status = 200
        response.read.return_value = json.dumps({"model": "qwen4-35b-a3b", "choices": [
            {"message": {"content": "120"}, "finish_reason": "stop"}]}).encode()
        self.assertEqual(self.check(lambda: smoke.send("fake")), "pass")
        https.assert_called_once_with("ap-southeast-1.maas.qwencloudapi.com", timeout=20)
        method, url, body, headers = conn.request.call_args.args
        self.assertEqual((method, url), ("POST", "/compatible-mode/v1/chat/completions"))
        self.assertEqual(headers["Authorization"], "Bearer fake")
        self.assertEqual(json.loads(body), {"model": "qwen4-35b-a3b", "enable_thinking": False,
            "max_completion_tokens": 16, "messages": [
                {"role": "user", "content": "Return only the integer value of (17 + 25) * 3 - 6."}]})

    def test_formatted_answer_is_exact(self):
        def answer(value):
            return (200, json.dumps({"model": smoke.MODEL, "choices": [
                {"message": {"content": value}, "finish_reason": "stop"}]}).encode())
        self.assertEqual(self.check(lambda: answer("**120**")), "pass")
        for value in ("**108**", "1200", "maybe 120"):
            self.assertEqual(self.check(lambda: answer(value)), f"pass, but the model answered {value!r} (finish 'stop')")

    def test_billing_reconciliation_preserves_spend_and_daily_attempts(self):
        smoke.bucket(self.path, add=4.9)
        self.assertTrue(smoke.reserve(self.path, lambda: self.day))
        result = smoke.reconcile_billing(self.path, "2026-12", "4.932345678", 10)
        self.assertEqual(result["billed_usd"], "4.932345678")
        self.assertAlmostEqual(result["remaining_usd"], 5.067654322)
        self.assertEqual(smoke.bucket(self.path), (4.932345678, 10))
        smoke.bucket(self.path, add=0.1)
        smoke.reconcile_billing(self.path, "2026-12", "4.932345678")
        self.assertAlmostEqual(smoke.bucket(self.path)[0], 5.032345678)
        with sqlite3.connect(self.path) as db:
            self.assertEqual(db.execute("SELECT used FROM budget").fetchone(), (1,))
            self.assertEqual(db.execute("SELECT COUNT(*) FROM billing_snapshots").fetchone(), (2,))

    def test_shared_pair_budget(self):
        import qwen_ledger as ledger
        from datetime import datetime, timezone
        for _ in range(11):
            self.assertTrue(smoke.reserve(self.path, lambda: datetime.now(timezone.utc)))
        with patch.object(smoke, "send", return_value=(503, b"")) as post, patch.object(ledger.time, "sleep"):
            with self.assertRaisesRegex(RuntimeError, "daily budget"):
                ledger.infer("fake", b"{}", self.path)
            post.assert_called_once()

    def test_single_definition(self):
        import qwen_ledger as ledger
        self.assertEqual(ledger.code_only("```python\ndef foo(): pass\n```", "C.foo"), "def foo(): pass\n")
        for source in ("def bar(): pass", "def foo(): pass\nprint(0)", "@other\ndef foo(): pass"):
            with self.assertRaises(ValueError):
                ledger.code_only(source, "C.foo")

    def test_retry_and_rollover(self):
        post = Mock(side_effect=[TimeoutError(), (429, b""), (503, b"")] * 4)
        for _ in range(4):
            self.assertEqual(self.check(post), "retry limit reached")
        self.assertIn("daily limit", self.check(post))
        self.day -= timedelta(days=1)
        self.assertIn("invalid ledger", self.check(post))
        self.assertEqual(post.call_count, 12)
        self.day += timedelta(days=2)
        for status in (302, 401, 200):
            post = Mock(return_value=(status, b"untrusted"))
            self.assertNotEqual(self.check(post), "pass")
            post.assert_called_once()

    def test_refusal_names_only_the_code(self):
        refusal = json.dumps({"error": {"code": "AllocationQuota.FreeTierOnly", "message": "secret text"}}).encode()
        self.assertEqual(self.check(lambda: (403, refusal)), "HTTP 403 AllocationQuota.FreeTierOnly")
        for body in (b"", b"not json", b"[1]", json.dumps({"code": "sk-abcdefghijkl"}).encode()):
            self.assertEqual(self.check(lambda: (403, body)), "HTTP 403")

    def test_bridge_translates_streams_and_stops_at_its_cap(self):
        import qwen_bridge as bridge
        import io, threading, urllib.error, urllib.request
        self.assertEqual(bridge.translate({"messages": [], "cache_prompt": True, "min_p": 0.1, "top_k": 0, "id_slot": 2,
                                           "stream": True, "chat_template_kwargs": {"enable_thinking": False}}),
                         {"messages": [], "stream": True, "model": smoke.MODEL, "enable_thinking": False,
                          "stream_options": {"include_usage": True}})
        self.assertEqual(bridge.translate({"messages": [], "model": smoke.MODEL})["model"], smoke.MODEL)
        with self.assertRaises(ValueError):   # another model is not answered by this one
            bridge.translate({"messages": [], "model": "qwen3-6"})
        usage = dict(prompt_tokens=10, completion_tokens=20)
        events = b'data: {"choices":[{"delta":{"content":"hi"}}]}\n\ndata: ' + json.dumps({"choices": [], "usage": usage}).encode() + b"\n\ndata: [DONE]\n\n"
        def send(body):
            response = io.BytesIO(events)
            response.status = 200
            return Mock(), response
        meter = bridge.Meter(self.path, cap=smoke.cost(usage), max_calls=9, slots=2)
        server = bridge.BridgeServer(("127.0.0.1", 0), bridge.handler(meter, send, 4096), meter.slots)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            url = f"http://127.0.0.1:{server.server_port}/v1/chat/completions"
            post = lambda: urllib.request.urlopen(urllib.request.Request(url, data=b'{"messages":[],"stream":true}'), timeout=5).read()
            self.assertEqual(post(), events)
            with self.assertRaises(urllib.error.HTTPError) as refused:
                post()
            self.assertEqual(refused.exception.code, 402)
            self.assertEqual((meter.report()["calls"], meter.report()["tokens_out"]), (1, 20))
        finally:
            server.shutdown()
            server.server_close()

    def test_bridge_budget_adjust_reset_and_restart_preserve_usage(self):
        import qwen_bridge as bridge
        usage = dict(prompt_tokens=10, completion_tokens=20)
        price = smoke.cost(usage)
        meter = bridge.Meter(self.path, cap=price, max_calls=1, slots=1, port=8095)
        owner = bridge.BridgeBudget(self.path, 8095)
        self.assertEqual(meter.readiness(), (200, {"ready": True}))
        self.assertEqual(meter.begin(), 200)
        with self.assertRaisesRegex(ValueError, "active calls"):
            owner.configure(reset=True)
        meter.end(usage)
        self.assertEqual(meter.begin(), 402)
        self.assertEqual(meter.readiness(), (402, {"ready": False, "reason": "budget_exhausted"}))
        owner.configure(cap=1, max_calls=2)
        self.assertEqual(meter.begin(), 200)
        meter.end(usage)
        self.assertEqual(meter.begin(), 402)
        self.assertEqual(owner.report()["calls"], 2)
        reset = owner.configure(cap=1, max_calls=1, reset=True)
        self.assertEqual(reset["budget"]["epoch"], 2)
        self.assertEqual(reset["budget"]["calls_remaining"], 1)
        self.assertEqual(reset["tokens_out"], 40)
        self.assertAlmostEqual(smoke.bucket(self.path)[0], 2 * price)
        # A restarted server inherits the adjusted window, plus lifetime totals.
        restarted = bridge.Meter(self.path, None, None, slots=1, port=8095)
        self.assertEqual(restarted.begin(), 200)
        restarted.end(usage)
        self.assertEqual(restarted.begin(), 402)
        self.assertEqual(restarted.report()["calls"], 3)
        self.assertEqual(restarted.report()["budget"]["calls_used"], 1)
        self.assertAlmostEqual(smoke.bucket(self.path)[0], 3 * price)
        # Resetting a window never reopens a spent account bucket.
        smoke.bucket(self.path, add=5)
        owner.configure(reset=True)
        self.assertEqual(restarted.begin(), 402)
        with self.assertRaises(ValueError):
            owner.configure(cap=float("nan"))

    def test_bridge_carries_existing_usage_only_when_initialising(self):
        import qwen_bridge as bridge
        carried = dict(calls=10, tokens_in=100, tokens_out=200, tokens_cached=20, usd=0.25)
        meter = bridge.Meter(self.path, cap=1, max_calls=20, slots=2, port=8095, carry=carried)
        self.assertEqual(meter.report()["calls"], 10)
        self.assertEqual(meter.report()["budget"]["calls_remaining"], 10)
        self.assertEqual(meter.report()["budget"]["usd_remaining"], 0.75)
        self.assertEqual(smoke.bucket(self.path)[0], 0)
        with self.assertRaisesRegex(ValueError, "only be carried"):
            bridge.Meter(self.path, cap=1, max_calls=20, slots=2, port=8095, carry=carried)

    @patch("qwen_bridge.http.client.HTTPSConnection")
    def test_bridge_does_not_repeat_provider_refusal(self, connection):
        import qwen_bridge as bridge
        response = connection.return_value.getresponse.return_value
        response.status = 429
        conn, actual = bridge.upstream("fake", b"{}")
        self.assertIs(actual, response)
        conn.request.assert_called_once()
        self.assertEqual(bridge.retry_after_seconds("30"), 30)
        self.assertIsNone(bridge.retry_after_seconds("nonsense"))

    def test_bridge_returns_typed_response_on_upstream_disconnect(self):
        import http.client
        import qwen_bridge as bridge
        import threading
        import urllib.error
        import urllib.request
        meter = bridge.Meter(self.path, cap=1, max_calls=2, slots=1)
        upstream = Mock(side_effect=http.client.RemoteDisconnected("internal details"))
        with bridge.BridgeServer(("127.0.0.1", 0), bridge.handler(meter, upstream, 4096), meter.slots) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                url = f"http://127.0.0.1:{server.server_port}/v1/chat/completions"
                with self.assertRaises(urllib.error.HTTPError) as error:
                    urllib.request.urlopen(urllib.request.Request(url, data=b'{"messages":[]}'), timeout=5)
                with error.exception as refusal:
                    self.assertEqual(refusal.code, 503)
                    self.assertEqual(json.load(refusal), {"error": "upstream_unavailable"})
                self.assertEqual((meter.report()["calls"], meter.report()["budget"]["active"]), (1, 0))
            finally:
                server.shutdown()
                thread.join()

    def test_bridge_reuses_threads_and_keeps_status_available_at_slot_limit(self):
        import io
        import threading
        import urllib.error
        import urllib.request
        import qwen_bridge as bridge

        entered, release = threading.Event(), threading.Event()
        meter = bridge.Meter(self.path, cap=1, max_calls=10, slots=1)

        def upstream(body):
            entered.set()
            if not release.wait(5):
                raise TimeoutError()
            response = io.BytesIO(b'{"choices": []}')
            response.status = 200
            return Mock(), response

        with bridge.BridgeServer(("127.0.0.1", 0), bridge.handler(meter, upstream, 4096), meter.slots) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            base = f"http://127.0.0.1:{server.server_port}"

            def post():
                request = urllib.request.Request(base + "/v1/chat/completions", data=b'{"messages":[]}')
                with urllib.request.urlopen(request, timeout=5) as response:
                    return json.load(response)

            def released():
                # The bridge frees its slot just after it has sent the reply: wait for that, not for the reply.
                deadline = time.monotonic() + 5
                while meter.report()["budget"]["active"] and time.monotonic() < deadline:
                    time.sleep(0.01)

            try:
                with ThreadPoolExecutor(max_workers=1) as client:
                    pending = client.submit(post)
                    try:
                        self.assertTrue(entered.wait(5))
                        # The old server tried to spawn another thread for every probe.
                        with patch.object(threading.Thread, "start", side_effect=RuntimeError("can't start new thread")):
                            with urllib.request.urlopen(base + "/slots", timeout=5) as response:
                                self.assertEqual(json.load(response), [{"id": 0, "is_processing": True}])
                            with self.assertRaises(urllib.error.HTTPError) as refusal:
                                post()
                            with refusal.exception as error:
                                self.assertEqual(error.code, 429)
                            with urllib.request.urlopen(base + "/usage", timeout=5) as response:
                                self.assertEqual(json.load(response)["calls"], 1)
                            release.set()
                            self.assertEqual(pending.result(timeout=5), {"choices": []})
                            released()
                            self.assertEqual(post(), {"choices": []})
                    finally:
                        release.set()
                released()
                self.assertEqual((meter.report()["calls"], meter.report()["budget"]["active"]), (2, 0))
            finally:
                server.shutdown()
                thread.join()

    def test_adapter_sends_one_card_and_writes_only_allowed_files(self):
        import squad_adapter as adapter
        workflow = self.path.parent/"wf"
        attempt = workflow/"nodes/dev-a/pass-1"
        attempt.mkdir(parents=True)
        (workflow/"plan.json").write_text(json.dumps(dict(task="an OS", scaffold=[dict(path="src/a.mjs", content="stub")],
            items=[dict(id="dev-a", files=["src/a.mjs"], card=dict(contract="export a", include=[]))])))
        seen = []
        def ask(model, prompt):
            seen.append(prompt)
            return "=== FILE: src/a.mjs ===\n```js\nexport const a = 1;\n```\n=== END ===\n=== FILE: /etc/x ===\nno\n=== END ===\n", {}
        out = adapter.run(dict(artifactsDir=str(attempt), workspaceDir=str(attempt/"out"), promptText="title", model="qwen4", offMachine=True), ask)
        self.assertEqual(out["status"], "ok")
        self.assertEqual((attempt/"out/src/a.mjs").read_text(), "export const a = 1;\n")
        self.assertEqual(out["nativeArtifacts"], ["src/a.mjs"])
        self.assertIn("export a", seen[0])
        self.assertIn("stub", seen[0])
        self.assertEqual(len(seen), 1)

    def test_worker_system_builds_the_card_and_never_widens_it(self):
        """The card carries the run's scope (the planner was told it); the shared worker text widening it made `asked` build past the request (calc-haiku-3)."""
        import squad_adapter as adapter
        for system in (adapter.SYSTEM, adapter.SPECIALIST_SYSTEM):
            self.assertIn("Build all the card asks", system)
            self.assertIn("nothing it does not", system)
            self.assertNotIn("full scope", system)
            self.assertNotIn("polish", system)

    def test_adapter_reads_only_declared_accepted_dependency_context(self):
        import squad_adapter as adapter
        workflow = self.path.parent / "wf"
        attempt = workflow / "nodes" / "author" / "pass-1"
        attempt.mkdir(parents=True)
        dependency = "tests/contract.test.mjs"
        unrelated = "src/unrelated.mjs"
        draft = "src/main.mjs"
        given = "tests/review.test.mjs"
        kit_input = "tests/frozen.test.mjs"
        items = [
            dict(id="author", files=[draft], deps=["intermediate"],
                 card=dict(include=[dependency, unrelated, given, kit_input])),
            dict(id="intermediate", files=[], deps=["tester"]),
            dict(id="tester", files=[dependency]),
            dict(id="unrelated", files=[unrelated]),
        ]
        (workflow / "plan.json").write_text(json.dumps(dict(task="public fixture", kit="web/fixture@1", items=items, given=[dict(path=given, content="pinned review test")], scaffold=[
            dict(path=dependency, content="neutral test stub"),
            dict(path=draft, content="starter source"),
        ])))
        for owner, name, value in (("tester", dependency, "accepted failing test"),
                                   ("unrelated", unrelated, "unrelated node contents")):
            record_accepted(workflow, owner, name, value)
        frozen = workflow / "kits" / "web" / "fixture@1" / "files" / kit_input
        frozen.parent.mkdir(parents=True)
        frozen.write_text("workflow-pinned kit test")
        final = workflow / "product" / dependency
        final.parent.mkdir(parents=True)
        final.write_text("stale product test")
        prompt, allowed, system = adapter.prompt_for(dict(artifactsDir=str(attempt), promptText="title"))
        self.assertEqual(system, adapter.SYSTEM)
        self.assertEqual(allowed, [draft])
        self.assertIn("accepted failing test", prompt)
        self.assertIn("starter source", prompt)
        self.assertIn("pinned review test", prompt)
        self.assertIn("workflow-pinned kit test", prompt)
        self.assertNotIn("neutral test stub", prompt)
        self.assertNotIn("stale product test", prompt)
        self.assertNotIn("unrelated node contents", prompt)

    def test_adapter_reads_pinned_specialist_format_and_given_gate(self):
        import squad_adapter as adapter
        workflow = self.path.parent / "mesh-workflow"
        attempt = workflow / "nodes" / "author" / "pass-1"
        attempt.mkdir(parents=True)
        manifest = workflow / "kits" / "3d" / "mesh@1" / "kit.json"
        manifest.parent.mkdir(parents=True)
        manifest.write_text(json.dumps({"authorDiscipline": "modelling", "brief": "Declarative mesh recipe format", "facts": "GLB validation"}))
        (workflow / "plan.json").write_text(json.dumps({"task": "mesh", "kit": "3d/mesh@1", "given": [
            {"path": "tests/stack.mesh-test.json", "content": "pinned bounds"},
            {"path": "tests/unrelated.mesh-test.json", "content": "unrelated contract"}], "items": [
            {"id": "author", "files": ["src/asset.mesh.json"], "gate": {"tests": ["tests/stack.mesh-test.json"]}}]}))
        prompt, allowed, system = adapter.prompt_for({"artifactsDir": str(attempt), "promptText": "title"})
        self.assertEqual(allowed, ["src/asset.mesh.json"])
        self.assertIn("Declarative mesh recipe format", prompt)
        self.assertIn("GLB validation", prompt)
        self.assertIn("pinned bounds", prompt)
        self.assertNotIn("unrelated contract", prompt)
        self.assertEqual(system, adapter.SPECIALIST_SYSTEM)

    def test_adapter_exposes_gate_evidence_without_card_include(self):
        import squad_adapter as adapter
        workflow = self.path.parent / "evidence"
        node = workflow / "nodes" / "author"
        test_path = "tests/part.test.mjs"
        record_accepted(workflow, "tester", test_path, "accepted causal test")
        (workflow / "plan.json").write_text(json.dumps(dict(task="fixture", items=[
            dict(id="tester", files=[test_path]),
            dict(id="author", files=["src/part.js"], deps=["tester"], gate=dict(tests=[test_path]))
        ])))
        for label, failing in (("prior-retry-1/pass-2", ["A", "B"]), ("pass-1", ["B", "C"])):
            attempt = node / label
            attempt.mkdir(parents=True)
            (attempt / "verdict.json").write_text(json.dumps(dict(outcome="fail", failed=2, tests=3, **{"class": "test_failure"})))
            (attempt / "observation.json").write_text(json.dumps(dict(failingTests=failing)))
        prompt, _, _ = adapter.prompt_for(dict(artifactsDir=str(node / "pass-2"), promptText="title"))
        self.assertIn("accepted causal test", prompt)
        self.assertIn("prior-retry-1/pass-2: fail, 2/3 failed", prompt)
        self.assertIn("pass-1: fail, 2/3 failed", prompt)
        self.assertIn("1 resolved, 1 newly failing; new failures: C", prompt)

    def test_large_dependency_set_keeps_interfaces_and_causal_tests(self):
        import squad_adapter as adapter
        workflow = self.path.parent / "large-dependency-workflow"
        attempt = workflow / "nodes" / "integration" / "pass-1"
        attempt.mkdir(parents=True)
        items = []
        for i in range(30):
            name = f"src/module{i}.js"
            owner = f"module{i}"
            items.append(dict(id=owner, files=[name], card=dict(contract=f"Module {i} public contract")))
            record_accepted(workflow, owner, name, f"export function operation{i}() {{\n" + "// implementation detail\n" * 400 + "}\n")
        test_name = "tests/integration.test.mjs"
        items.append(dict(id="tests", files=[test_name]))
        record_accepted(workflow, "tests", test_name, "complete causal integration test")
        items.append(dict(id="integration", files=["src/main.js"], deps=[entry["id"] for entry in items], gate=dict(tests=[test_name])))
        (workflow / "plan.json").write_text(json.dumps(dict(task="large public fixture", items=items)))
        prompt, allowed, _ = adapter.prompt_for(dict(artifactsDir=str(attempt), promptText="integrate all modules"))
        self.assertEqual(allowed, ["src/main.js"])
        self.assertIn("Folded dependency interfaces", prompt)
        self.assertIn("complete causal integration test", prompt)
        self.assertIn("Dependency src/module29.js", prompt)
        self.assertIn("Module 29 public contract", prompt)
        self.assertIn("export function operation29()", prompt)
        self.assertLess(len(prompt), adapter.PROMPT_BUDGET)

    def test_adapter_keeps_the_draft_across_card_rewrite_and_leaves_the_verdict_to_squad(self):
        import squad_adapter as adapter
        workflow = self.path.parent / "wf"
        node = workflow / "nodes" / "author"
        earlier = node / "pass-1"
        draft = earlier / "out" / "src" / "main.mjs"
        draft.parent.mkdir(parents=True)
        draft.write_text("export const nearWinner = 3;")
        (earlier / "gate.txt").write_text("a best-of-three ends at two games")
        (earlier / "out" / "other.txt").write_text("outside the editable scope")
        rewrite = node / "pass-2"
        rewrite.mkdir()
        (rewrite / "contract.json").write_text("{}")
        (workflow / "plan.json").write_text(json.dumps(dict(task="public fixture", items=[
            dict(id="author", files=["src/main.mjs"], card=dict(contract="revised card"))
        ])))
        prompt, _, _ = adapter.prompt_for(dict(artifactsDir=str(node / "pass-3"), promptText="title"))
        self.assertIn("revised card", prompt)
        self.assertNotIn("a best-of-three ends at two games", prompt)
        self.assertIn("export const nearWinner = 3;", prompt)
        self.assertNotIn("outside the editable scope", prompt)

    def test_adapter_compares_only_passes_the_same_tests_judged(self):
        import squad_adapter as adapter
        node = self.path.parent / "nodes" / "author"
        path = "src/main.mjs"
        for number, fails, tests in ((1, 1, "old"), (2, 4, "new"), (3, 5, "new")):
            attempt = node / f"pass-{number}"
            draft = attempt / "out" / path
            draft.parent.mkdir(parents=True)
            draft.write_text(f"draft {number}")
            (attempt / "gate.txt").write_text(f"GATE FAIL: {fails} of 16 tests failed")
            (attempt / "verdict.json").write_text(json.dumps(dict(outcome="fail", failed=fails, tests=16, testIds={"tests/a.test.mjs": tests})))
            (attempt / "observation.json").write_text(json.dumps(dict(failingTests=[f"case {number}"])))
        (node / "pass-3" / "repair-guidance.txt").write_text("repair the closest draft")
        feedback = "\n".join(adapter.repair_context(node / "pass-4", [path]))
        self.assertIn("Best judged draft pass-2", feedback)
        self.assertNotIn("pass-1", feedback)
        self.assertIn("pass-3: fail, 5/16 failed", feedback)
        self.assertEqual(adapter.latest_drafts(node / "pass-4", [path]), {path: "draft 2"})

    def test_retry_recovers_the_archived_edit_base(self):
        import squad_adapter as adapter
        node = self.path.parent / "nodes" / "author"
        path = "src/main.mjs"
        for retry, source in ((2, "old draft"), (10, "newest draft")):
            prior = node / f"prior-retry-{retry}" / "pass-5"
            draft = prior / "out" / path
            draft.parent.mkdir(parents=True)
            draft.write_text(source)
            (prior / "gate.txt").write_text(f"diagnostic {retry}")
        current = node / "pass-1"
        feedback = "\n".join(adapter.repair_context(current, [path]))
        self.assertNotIn("diagnostic", feedback)
        self.assertIn("newest draft", feedback)
        self.assertEqual(adapter.latest_drafts(current, [path]), {path: "newest draft"})

    def test_adapter_gives_a_guided_repair_the_best_coherent_draft(self):
        import squad_adapter as adapter
        workflow = self.path.parent / "wf"
        node = workflow / "nodes" / "author"
        files = ["src/main.mjs", "src/helper.mjs"]
        for number, fails, tag in ((1, 1, "best"), (2, 3, "worse")):
            attempt = node / f"pass-{number}"
            for path in files:
                draft = attempt / "out" / path
                draft.parent.mkdir(parents=True, exist_ok=True)
                draft.write_text(f"{tag}: {path}")
            (attempt / "gate.txt").write_text(f"GATE FAIL: {fails} of 16 tests failed")
        (node / "pass-2" / "repair-guidance.txt").write_text("Preserve the best draft and fix one assertion.")
        (node / "pass-1" / "repair-guidance.txt").write_text("stale guidance")
        (node / "pass-1" / "out" / "outside.txt").write_text("unowned")
        (workflow / "plan.json").write_text(json.dumps(dict(task="public fixture", items=[
            dict(id="author", files=files, card=dict(contract="current card"))
        ])))
        prompt, allowed, _ = adapter.prompt_for(dict(artifactsDir=str(node / "pass-3"), promptText="title"))
        self.assertEqual(allowed, files)
        for path in files:
            self.assertIn(f"Best judged draft pass-1 ({path})", prompt)
            self.assertIn(f"best: {path}", prompt)
        self.assertNotIn("worse:", prompt)
        self.assertNotIn("guidance", prompt)
        self.assertNotIn("unowned", prompt)
        self.assertEqual(adapter.latest_drafts(node / "pass-3", files), {path: f"best: {path}" for path in files})

    def test_a_fence_opened_and_never_closed_is_not_part_of_the_file(self):
        import squad_adapter as adapter
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            reply = "=== FILE: tests/a.test.mjs ===\n```javascript\nimport x from './x.js';\n=== END ===\n=== FILE: notes.md ===\n```js\nkept\n=== END ===\n"
            self.assertEqual(adapter.write_files(reply, ["tests/a.test.mjs", "notes.md"], root), ["tests/a.test.mjs", "notes.md"])
            self.assertEqual((root / "tests" / "a.test.mjs").read_text(), "import x from './x.js';\n")
            self.assertTrue((root / "notes.md").read_text().startswith("```js"))

    def test_a_file_begun_again_replaces_its_earlier_block_and_an_edit_follows_what_was_written(self):
        import squad_adapter as adapter
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            whole = "=== FILE: a.js ===\nlet a = 1;\nlet b = 2;\n=== END FILE ===\n"
            other = "=== FILE: b.js ===\nlet c = 3;\n=== END FILE ===\n"
            half = "=== FILE: a.js ===\nlet a = 1;\nlet\n"
            for reply in (other + half + whole, whole + other + half):   # cut and begun again; a later part never replaces the whole
                self.assertEqual(sorted(adapter.write_files(reply, ["a.js", "b.js"], root)), ["a.js", "b.js"])
                self.assertEqual((root / "a.js").read_text(), "let a = 1;\nlet b = 2;\n")
            edit = "=== EDIT: a.js ===\n<<<<<<< SEARCH\nlet b = 2;\n=======\nlet b = 5;\n>>>>>>> REPLACE\n=== END EDIT ===\n"
            self.assertEqual(adapter.write_files(whole + edit, ["a.js"], root, {"a.js": "an older draft"}), ["a.js"])
            self.assertEqual((root / "a.js").read_text(), "let a = 1;\nlet b = 5;\n")

    def test_adapter_rejects_whitespace_only_file(self):
        import squad_adapter as adapter
        root = self.path.parent / "out"
        self.assertEqual(adapter.write_files("=== FILE: src/main.mjs ===\n  \n=== END ===\n",
                                             ["src/main.mjs"], root), [])
        self.assertFalse((root / "src/main.mjs").exists())

    def test_adapter_reports_concerns_before_work_only(self):
        import squad_adapter as adapter
        reply = ("=== CONCERN: wrong ===\ntests/example.test.mjs needs a browser API.\n=== END CONCERN ===\n"
                 "=== FILE: src/main.mjs ===\n=== CONCERN: missing ===\nexample text\n=== END CONCERN ===\n=== END ===\n")
        self.assertEqual(adapter.reported_concerns(reply), [dict(kind="wrong", text="tests/example.test.mjs needs a browser API.")])
        for nothing in ("None.", "- none", "N/A", "No concerns at this time.", ""):
            self.assertEqual(adapter.reported_concerns(f"=== CONCERN: missing ===\n{nothing}\n=== END CONCERN ===\n"), [], nothing)
        for something in ("None of the tests cover zero.", "No unit is given for the width."):
            self.assertEqual(len(adapter.reported_concerns(f"=== CONCERN: missing ===\n{something}\n=== END CONCERN ===\n")), 1, something)

    def test_adapter_mends_complete_fence_without_reply_footer(self):
        import squad_adapter as adapter
        root = self.path.parent / "out"
        reply = ("=== FILE: src/first.mjs ===\n```js\nexport const answer = 42;\n```\n"
                 "=== FILE: src/partial.mjs ===\n```js\nexport const partial =\n"
                 "=== FILE: src/second.mjs ===\nexport const followUp = true;\n=== END FILE ===\n")
        self.assertEqual(adapter.write_files(reply, ["src/first.mjs", "src/partial.mjs", "src/second.mjs"], root),
                         ["src/first.mjs", "src/second.mjs"])
        self.assertEqual((root / "src/first.mjs").read_text(), "export const answer = 42;\n")
        self.assertEqual((root / "src/second.mjs").read_text(), "export const followUp = true;\n")
        self.assertFalse((root / "src/partial.mjs").exists())

    def test_adapter_classifies_bridge_and_provider_refusals(self):
        import io
        import urllib.error
        import squad_adapter as adapter
        attempt = self.path.parent / "wf" / "nodes" / "author" / "pass-1"
        attempt.mkdir(parents=True)
        task = dict(artifactsDir=str(attempt), workspaceDir=str(attempt / "out"), model="qwen4-35b-a3b", offMachine=True,
                    promptText="tests/file.test.mjs", allowedWritePaths=["tests/file.test.mjs"])
        # Nothing is sent for a task the squad did not approve to leave the machine, or one whose engine names no model.
        ask = Mock()
        for unapproved in (dict(task, offMachine=False), dict(task, model="")):
            self.assertEqual(adapter.run(unapproved, ask)["failureClass"], "protocol_error")
        ask.assert_not_called()
        for status, code, expected in ((402, "spend cap", "quota_exhausted"),
                                       (403, "insufficient_quota", "quota_exhausted"),
                                       (429, "too_many_requests", "rate_limited"),
                                       (401, "invalid_key", "auth_required"),
                                       (503, "upstream_unavailable", "engine_unavailable")):
            with self.subTest(status=status, code=code):
                error = urllib.error.HTTPError("http://127.0.0.1", status, "private provider text", {},
                                               io.BytesIO(json.dumps({"error": code}).encode()))
                result = adapter.run(task, Mock(side_effect=error))
                self.assertEqual(result["failureClass"], expected)
                self.assertIn(f"HTTP {status}", result["errorDetail"])
                self.assertNotIn("private provider text", result["errorDetail"])

    def test_bucket_stops_spend(self):
        usage = dict(prompt_tokens=1_000_000, completion_tokens=1_000_000, prompt_tokens_details=dict(cached_tokens=500_000))
        self.assertAlmostEqual(smoke.cost(usage), 0.03 + 0.0015 + 0.36)
        now = lambda: self.day
        smoke.bucket(self.path, add=smoke.BUCKET_USD)
        self.assertFalse(smoke.reserve(self.path, now))
        self.assertEqual(smoke.bucket(self.path, new=5), (0.0, 5.0))
        self.assertTrue(smoke.reserve(self.path, now))

    def test_competing_runners(self):
        with ThreadPoolExecutor(6) as pool:
            outcomes = list(pool.map(lambda _: self.check(lambda: (403, b"")), range(24)))
        self.assertEqual(outcomes.count("HTTP 403"), 12)

    def test_one_day_matrix_ceiling(self):
        today = self.day.date().isoformat()
        for _ in range(12):
            self.assertTrue(smoke.reserve(self.path, lambda: self.day))
        self.assertFalse(smoke.reserve(self.path, lambda: self.day))
        self.assertTrue(smoke.reserve(self.path, lambda: self.day, matrix_day=today))
        self.assertFalse(smoke.reserve(self.path, lambda: self.day))
        with sqlite3.connect(self.path) as db:
            db.execute("UPDATE budget SET used=599")
        self.assertTrue(smoke.reserve(self.path, lambda: self.day, matrix_day=today))
        self.assertFalse(smoke.reserve(self.path, lambda: self.day, matrix_day=today))
        self.day += timedelta(days=1)
        for _ in range(12):
            self.assertTrue(smoke.reserve(self.path, lambda: self.day, matrix_day=today))
        self.assertFalse(smoke.reserve(self.path, lambda: self.day, matrix_day=today))

    def test_tool_scope(self):
        import matrix_tools as tools
        from types import SimpleNamespace
        cfg = SimpleNamespace(files={"stage.py"})
        file = self.path.parent / "stage.py"
        file.write_text("def f(): pass\n\ndef g(): pass\n")
        def call(name, args):
            return tools.dispatch(cfg, file.parent, "user", "f", file.name, False, name, args)
        with self.assertRaises(ValueError):
            call("read_files", {"files": ["../outside"]})
        with self.assertRaises(ValueError):
            call("replace_function", {"file": file.name, "target": "g", "content": "def g(): return 1"})
        call("replace_function", {"file": file.name, "target": "f", "content": "def f(): return 2"})
        self.assertEqual(file.read_text(), "def f(): return 2\n\ndef g(): pass\n")

    def test_refusals_say_what_to_change_and_end_a_loop(self):
        import matrix_tools as tools
        from types import SimpleNamespace
        file = self.path.parent / "stage.py"
        file.write_text("def f(): pass\n")
        attempts = iter(range(20))
        def answer(body, trace):
            content = f"import re\ndef f(): return {next(attempts)}"
            return {"tool_calls": [{"id": "r", "function": {"name": "replace_function",
                    "arguments": json.dumps({"file": "stage.py", "target": "f", "content": content})}}]}
        cfg = SimpleNamespace(files={"stage.py"})
        with self.assertRaisesRegex(tools.Rejected, "Put any import inside"):
            tools.dispatch(cfg, file.parent, "w", "f", "stage.py", False, "replace_function",
                           {"file": "stage.py", "target": "f", "content": "import re\ndef f(): pass"})
        trace = tools.worker(cfg, file.parent, "control", "w", "f", "stage.py", "edit", answer, journal=state.Journal(self.path))
        self.assertEqual((len(trace["calls"]), trace["stop"]), (tools.REFUSAL_LIMIT, "loop"))

    def test_read_loop_stops(self):
        import matrix_tools as tools
        from types import SimpleNamespace
        def answer(body, trace):
            return {"tool_calls": [{"id": "r", "function": {"name": "read_files",
                    "arguments": json.dumps({"files": ["missing"]})}}]}
        trace = tools.worker(SimpleNamespace(files=set()), self.path.parent, "control",
                             "w", "f", "stage.py", "read", answer, journal=state.Journal(self.path))
        self.assertFalse(trace["edited"])
        self.assertEqual((len(trace["calls"]), trace["stop"]), (tools.LOOP_LIMIT, "loop"))

    def test_store_is_retained(self):
        parent = self.path.parent / "kept"
        with state.store("0.6.4", parent=parent) as first:
            self.assertEqual(first.stat().st_mode & 0o777, 0o700)
            (first/"private").write_text("local")
        with state.store("0.6.5", parent=parent):
            pass
        with state.store("0.6.4", parent=parent) as again:
            self.assertEqual((again/"private").read_text(), "local")

    def test_refused_action_can_run_later(self):
        journal = state.Journal(self.path)
        with self.assertRaises(state.Refused):
            journal.step("a", {}, Mock(side_effect=state.Refused("no quota")))
        self.assertEqual(journal.step("a", {}, lambda: 1), 1)

    def test_interrupted_action_never_reissued(self):
        journal = state.Journal(self.path)
        with self.assertRaises(TimeoutError):
            journal.step("a", {}, Mock(side_effect=TimeoutError()))
        invoke = Mock()
        with self.assertRaisesRegex(RuntimeError, "uncertain"):
            state.Journal(self.path).step("a", {}, invoke)
        invoke.assert_not_called()

    def test_replay_after_read_then_edit(self):
        from types import SimpleNamespace
        import matrix_tools as tools
        cfg = SimpleNamespace(files={"stage.py"})
        root = self.path.parent
        (root/"stage.py").write_text("def f(): pass\n")
        def run(ask, turns):
            return tools.worker(cfg, root, "control", "w", "f", "stage.py", "work", ask,
                                journal=state.Journal(self.path), turns=turns)
        def ask(body, trace):
            trace["attempts"] += 1
            reading = trace["attempts"] == 1
            name = "read_files" if reading else "replace_function"
            args = dict(files=["stage.py"]) if reading else dict(file="stage.py", target="f", content="def f(): return 2")
            return {"tool_calls": [{"id": "t", "function": {"name": name, "arguments": json.dumps(args)}}]}
        first = run(ask, 1)
        self.assertEqual(first["stop"], "turn-limit")
        counted = Mock(side_effect=ask)
        second = run(counted, 2)
        counted.assert_called_once()
        self.assertEqual(second["stop"], "edit")
        with patch.object(tools, "dispatch", side_effect=AssertionError()):
            self.assertEqual(run(Mock(side_effect=AssertionError()), 2), second)
        self.assertEqual((root/"stage.py").read_text(), "def f(): return 2\n")
        self.assertEqual(self.path.stat().st_mode & 0o777, 0o600)

    def test_corruption(self):
        self.path.write_bytes(b"corrupt ledger")
        post = Mock()
        with self.assertRaises(sqlite3.Error):
            self.check(post)
        post.assert_not_called()


if __name__ == "__main__":
    unittest.main()
