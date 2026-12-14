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
            self.assertEqual(self.check(lambda: answer(value)), "unexpected response")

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

    def test_competing_runners(self):
        with ThreadPoolExecutor(6) as pool:
            outcomes = list(pool.map(lambda _: self.check(lambda: (403, b"")), range(24)))
        self.assertEqual(outcomes.count("HTTP 403"), 12)

    def test_corruption(self):
        self.path.write_bytes(b"corrupt ledger")
        post = Mock()
        with self.assertRaises(sqlite3.Error):
            self.check(post)
        post.assert_not_called()


if __name__ == "__main__":
    unittest.main()
