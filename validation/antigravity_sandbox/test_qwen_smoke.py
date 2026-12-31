"""Mock the network boundary, keeping the real persistent budget."""
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone, timedelta
import hashlib
import json
from pathlib import Path
import runpy
import sqlite3
import sys
import tempfile
import time
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import qwen_smoke as smoke
import matrix_state as state
from qwen_profiles import PAYG, PROFILE_HEADER, TOKEN_PLAN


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
        """The tools read the real writer's record of accepted work, and a hand-built record is the same shape (row 197: a test that built the folder itself
        passed while the writer wrote another)."""
        import run_record
        workflow = GOLDEN / "sandbox"
        nodes = sorted(p.name for p in (workflow / "nodes").iterdir() if (p / "accepted.files").is_file())
        self.assertTrue(nodes)
        for node in nodes:
            files = run_record.accepted(workflow, node)[node]
            lines = (workflow / "nodes" / node / "accepted.files").read_text().splitlines()
            self.assertEqual(sorted(files), sorted(line.split("\t", 1)[1] for line in lines))
            self.assertEqual(sorted(content_id(text.encode()) for text in files.values()), sorted(line.split("\t", 1)[0] for line in lines))
        with tempfile.TemporaryDirectory() as folder:
            mine = Path(folder)
            name, text = next(iter(run_record.accepted(workflow, nodes[0])[nodes[0]].items()))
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

    def test_qwen_billing_profiles_keep_keys_endpoints_and_ledgers_separate(self):
        self.assertTrue(PAYG.valid_key("sk-ws-example-fake-key"))
        self.assertTrue(PAYG.valid_key("sk-example-fake-key"))
        self.assertFalse(PAYG.valid_key("sk-sp-example-fake-key"))
        self.assertTrue(TOKEN_PLAN.valid_key("sk-sp-example-fake-key"))
        self.assertFalse(TOKEN_PLAN.valid_key("sk-ws-example-fake-key"))
        self.assertFalse(TOKEN_PLAN.valid_key("sk-sp-example key"))
        for field in ("keyring_id", "host", "port", "ledger"):
            self.assertNotEqual(getattr(PAYG, field), getattr(TOKEN_PLAN, field))

    def test_qwen_bridge_slot_defaults_follow_profile_and_allow_override(self):
        import io
        import qwen_bridge as bridge
        for arguments, expected in (([], 4), (["--profile", "token-plan"], 2),
                                    (["--profile", "token-plan", "--slots", "3"], 3)):
            with patch.object(sys, "argv", ["qwen_bridge.py", *arguments]), patch("sys.stdout", new_callable=io.StringIO) as output:
                self.assertEqual(bridge.main(), 0)
                self.assertIn(f",slots={expected},offmachine=1", output.getvalue())

    @patch("qwen_bridge.http.client.HTTPSConnection")
    def test_token_plan_bridge_routes_once_to_its_endpoint(self, connection):
        import qwen_bridge as bridge
        bridge.upstream("fake", b"{}", TOKEN_PLAN)
        connection.assert_called_once_with("token-plan.maas.qwencloudapi.com", timeout=bridge.SOCKET_TIMEOUT)
        connection.return_value.request.assert_called_once_with("POST", "/compatible-mode/v1/chat/completions", b"{}",
            {"Authorization": "Bearer fake", "Content-Type": "application/json"})

    def test_token_plan_meter_does_not_charge_payg_bucket(self):
        import qwen_bridge as bridge
        usage = dict(prompt_tokens=10, completion_tokens=20)
        smoke.bucket(self.path, add=5)
        meter = bridge.Meter(self.path, cap=smoke.cost(usage), max_calls=9, slots=1, profile=TOKEN_PLAN)
        self.assertEqual(meter.begin(), 200)
        meter.end(usage)
        self.assertEqual(meter.begin(), 402)
        self.assertEqual(smoke.bucket(self.path)[0], 5)
        report = meter.report()
        self.assertEqual(report["tokens_in"], 10)
        self.assertEqual(report["billing_profile"], TOKEN_PLAN.name)
        self.assertEqual(report["usd_basis"], "payg_list_price_estimate")
        with self.assertRaisesRegex(ValueError, "different billing profile"):
            bridge.Meter(self.path, cap=1, max_calls=10, slots=1, carry=report)

    def test_token_plan_worker_uses_the_separate_bridge_and_exact_model(self):
        import squad_adapter as adapter
        wrapper = Path(adapter.__file__).with_name("qwen_token_plan_adapter.py")
        with patch.dict(adapter.PROVIDERS), patch.object(adapter, "ask_bridge") as ask:
            adapter.provider(smoke.MODEL)(smoke.MODEL, "payg prompt")
            self.assertEqual(ask.call_args.args[0], PAYG.loopback_url)
            self.assertEqual(ask.call_args.kwargs["billing_profile"], PAYG)
            with patch.object(sys, "argv", [str(wrapper), "probe"]), patch.object(adapter, "main", return_value=0):
                with self.assertRaises(SystemExit):
                    runpy.run_path(str(wrapper), run_name="__main__")
            adapter.provider(smoke.MODEL)(smoke.MODEL, "token plan prompt")
            url, body = ask.call_args.args
            self.assertEqual(url, TOKEN_PLAN.loopback_url)
            self.assertEqual(body["model"], smoke.MODEL)
            self.assertEqual(ask.call_args.kwargs["billing_profile"], TOKEN_PLAN)
            with self.assertRaisesRegex(ValueError, "no provider"):
                adapter.provider("claude-haiku")

    def test_token_plan_worker_refuses_bridge_with_wrong_or_missing_profile(self):
        import io
        import squad_adapter as adapter
        for props in ({}, {"billing_profile": PAYG.name}):
            with patch.object(adapter.urllib.request, "urlopen", return_value=io.BytesIO(json.dumps(props).encode())) as open_url:
                with self.assertRaisesRegex(ValueError, "billing profile mismatch"):
                    adapter.ask_qwen(smoke.MODEL, "prompt", profile=TOKEN_PLAN)
                open_url.assert_called_once_with(TOKEN_PLAN.loopback_url.removesuffix("/v1") + "/props", timeout=5)

    def test_bridge_refuses_a_mismatched_profile_before_reserving(self):
        import threading
        import urllib.error
        import urllib.request
        import qwen_bridge as bridge
        meter = bridge.Meter(self.path, cap=1, max_calls=9, slots=1, profile=TOKEN_PLAN)
        upstream = Mock()
        with bridge.BridgeServer(("127.0.0.1", 0), bridge.handler(meter, upstream, 4096), meter.slots) as server:
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                url = f"http://127.0.0.1:{server.server_port}"
                request = urllib.request.Request(url + "/v1/chat/completions", data=b'{"messages":[]}',
                                                 headers={PROFILE_HEADER: PAYG.name})
                with self.assertRaises(urllib.error.HTTPError) as refused:
                    urllib.request.urlopen(request, timeout=5)
                with refused.exception as response:
                    self.assertEqual(response.code, 400)
                upstream.assert_not_called()
                self.assertEqual(meter.report()["calls"], 0)
            finally:
                server.shutdown()
                thread.join()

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

    def test_adapter_sends_squads_prompt_as_it_is_and_writes_only_allowed_files(self):
        """The adapter once added its own view of the project from the plan: the scaffold's stub beside the draft Squad showed, both as current, and an
        accepted file the gate does not use (calc-haiku-full-6)."""
        import squad_adapter as adapter
        workflow = self.path.parent / "wf"
        attempt = workflow / "nodes/dev-a/pass-2"
        (attempt.parent / "pass-1/out/src").mkdir(parents=True)
        attempt.mkdir()
        (attempt.parent / "pass-1/out/src/a.mjs").write_text("another draft")
        (workflow / "plan.json").write_text(json.dumps(dict(task="an OS", scaffold=[dict(path="src/a.mjs", content="stub")],
            items=[dict(id="dev-a", files=["src/a.mjs"], card=dict(contract="export a", include=[]))])))
        seen = []
        def ask(model, prompt):
            seen.append(prompt)
            return "=== EDIT: src/a.mjs ===\n<<<<<<< SEARCH\nlet a = 0;\n=======\nlet a = 1;\n>>>>>>> REPLACE\n=== END EDIT ===\n=== FILE: /etc/x ===\nno\n=== END ===\n", {}
        out = adapter.run(dict(artifactsDir=str(attempt), workspaceDir=str(attempt / "out"), promptText="all there is to say", model="qwen4", offMachine=True,
                               allowedWritePaths=["src/a.mjs"], currentFiles={"src/a.mjs": "let a = 0;\r\nlet b = 0;\r\n"}), ask)
        self.assertEqual(out["status"], "ok")
        self.assertEqual((attempt / "out/src/a.mjs").read_text(), "let a = 1;\nlet b = 0;\n")   # the edit applies to the file as Squad showed it
        self.assertEqual(out["nativeArtifacts"], ["src/a.mjs"])
        self.assertEqual(seen, ["all there is to say"])

    def test_a_finished_reply_keeps_the_earlier_work_it_does_not_mention(self):
        """A worker that mended one file of two was refused for the other, which was right as it stood (calc-haiku-full-9)."""
        import squad_adapter as adapter
        page = "=== FILE: index.html ===\nnew\n=== END ===\n"
        bad_edit = "=== EDIT: src/a.js ===\n<<<<<<< SEARCH\nabsent\n=======\nx\n>>>>>>> REPLACE\n=== END EDIT ===\n"
        cases = [(page, "stop", ["src/a.js"], "ok"), (page, "continued", ["src/a.js"], "ok"), (page, "stop", [], "failed"), (page, "length", ["src/a.js"], "failed"), (page + bad_edit, "stop", ["src/a.js"], "failed"),
                 ("nothing to do", "stop", ["index.html", "src/a.js"], "failed")]
        for number, (reply, finish, earlier, status) in enumerate(cases):
            with self.subTest(number):
                attempt = self.path.parent / f"kept-{number}"
                attempt.mkdir()
                out = adapter.run(dict(artifactsDir=str(attempt), workspaceDir=str(attempt / "out"), promptText="p", model="qwen4", offMachine=True, earlierWork=earlier,
                                       allowedWritePaths=["index.html", "src/a.js"], currentFiles={"index.html": "old", "src/a.js": "mine\r\n"}),
                                  lambda model, prompt: (reply, dict(finish=finish)))
                self.assertEqual(out["status"] == "ok", status == "ok")
                self.assertEqual(out["usage"]["finish"], finish)
                if status == "ok":
                    self.assertEqual((attempt / "out/src/a.js").read_text(), "mine\n")
                    self.assertEqual((attempt / "out/index.html").read_text().strip(), "new")

    def test_worker_system_builds_the_card_and_never_widens_it(self):
        """The card carries the run's scope (the planner was told it); the shared worker text widening it made `asked` build past the request (calc-haiku-3)."""
        import squad_adapter as adapter
        self.assertIn("Build all the card asks", adapter.SYSTEM)
        self.assertIn("nothing it does not", adapter.SYSTEM)
        for wrong in ("full scope", "polish", "node:test", "ES modules"):   # what a project type asks is its brief's to say
            self.assertNotIn(wrong, adapter.SYSTEM)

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

    def test_adapter_names_failed_edit_search_blocks_and_clears_superseded_errors(self):
        """C4: failed EDIT blocks report the specific file and reason in errorDetail; a later valid FILE block supersedes the error."""
        import squad_adapter as adapter

        def run_case(tag, reply, current_files):
            attempt = self.path.parent / f"c4-{tag}"
            attempt.mkdir()
            return attempt, adapter.run(
                dict(artifactsDir=str(attempt), workspaceDir=str(attempt / "out"), promptText="p", model="qwen4", offMachine=True,
                     allowedWritePaths=["src/a.js"], currentFiles=current_files),
                lambda model, prompt: (reply, dict(finish="stop")),
            )

        # 1. Unmatched SEARCH block names the file and the missing SEARCH line.
        _, out = run_case(
            "unmatched",
            "=== EDIT: src/a.js ===\n<<<<<<< SEARCH\nconst nonexistentValue = 999;\n=======\nconst v = 1;\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            {"src/a.js": "const realValue = 1;\n"},
        )
        self.assertEqual(out["status"], "failed")
        self.assertEqual(out["failureClass"], "format_error")
        self.assertIn("src/a.js: SEARCH block not found: 'const nonexistentValue = 999;'", out["errorDetail"])

        # 2. EDIT block with no SEARCH/REPLACE hunks names the failure.
        _, out = run_case(
            "no-hunks",
            "=== EDIT: src/a.js ===\nexport const x = 1;\n=== END EDIT ===\n",
            {"src/a.js": "export const x = 0;\n"},
        )
        self.assertEqual(out["status"], "failed")
        self.assertIn("src/a.js: edit block had no SEARCH/REPLACE hunks", out["errorDetail"])

        # 3. EDIT block with no base file and edit producing an empty file report their reasons.
        _, out = run_case(
            "no-base",
            "=== EDIT: src/a.js ===\n<<<<<<< SEARCH\na\n=======\nb\n>>>>>>> REPLACE\n=== END EDIT ===\n",
            {},
        )
        self.assertEqual(out["status"], "failed")
        self.assertIn("src/a.js: edit has no base file", out["errorDetail"])

        _, out = run_case(
            "empty-result",
            "=== EDIT: src/a.js ===\n<<<<<<< SEARCH\nonly line\n=======\n   \n>>>>>>> REPLACE\n=== END EDIT ===\n",
            {"src/a.js": "only line"},
        )
        self.assertEqual(out["status"], "failed")
        self.assertIn("src/a.js: edit produced an empty file", out["errorDetail"])

        # 4. A subsequent valid FILE block for the same file succeeds without reporting the superseded edit failure.
        superseded = (
            "=== EDIT: src/a.js ===\n<<<<<<< SEARCH\nmissing line\n=======\nreplaced\n>>>>>>> REPLACE\n=== END EDIT ===\n"
            "=== FILE: src/a.js ===\nexport const fixed = true;\n=== END FILE ===\n"
        )
        attempt, out = run_case("superseded", superseded, {"src/a.js": "export const fixed = false;\n"})
        self.assertEqual(out["status"], "ok")
        self.assertNotIn("errorDetail", out)
        self.assertEqual((attempt / "out/src/a.js").read_text(), "export const fixed = true;\n")
        errors = []
        self.assertEqual(adapter.write_files(superseded, ["src/a.js"], attempt / "out2", {"src/a.js": "old"}, errors=errors), ["src/a.js"])
        self.assertEqual(errors, [])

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
