"""Mock the network boundary, keeping the real persistent budget."""
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone, timedelta
import json
from pathlib import Path
import sqlite3
import tempfile
import unittest
from unittest.mock import Mock, patch

import qwen_smoke as smoke
import matrix_state as state


class Smoke(unittest.TestCase):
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

    def test_read_loop_stops(self):
        import matrix_tools as tools
        from types import SimpleNamespace
        def answer(body, trace):
            return {"tool_calls": [{"id": "r", "function": {"name": "read_files",
                    "arguments": json.dumps({"files": ["missing"]})}}]}
        trace = tools.worker(SimpleNamespace(files=set()), self.path.parent, "control",
                             "w", "f", "stage.py", "read", answer, journal=state.Journal(self.path))
        self.assertFalse(trace["edited"])
        self.assertEqual(len(trace["calls"]), tools.TURN_CAP)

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
