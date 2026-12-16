"""The hand-answered engine: a request waits, the reply submitted in the inbox comes back as the model's, and other origins cannot submit."""
import json
import sys
import threading
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
import human_engine  # noqa: E402


class HumanEngine(unittest.TestCase):
    def setUp(self):
        self.server, self.inbox = human_engine.serve(0)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_port}"

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()

    def post(self, path, body, headers=None):
        request = urllib.request.Request(self.url + path, json.dumps(body).encode(), {"Content-Type": "application/json", **(headers or {})})
        with urllib.request.urlopen(request, timeout=20) as response:
            return response.read().decode()

    def ask(self, stream):
        got = {}
        body = {"messages": [{"role": "system", "content": "## ROLE\nYou plan.\nmore"}, {"role": "user", "content": "Build it"}], "stream": stream}
        thread = threading.Thread(target=lambda: got.update(reply=self.post("/v1/chat/completions", body)))
        thread.start()
        for _ in range(200):
            if self.inbox.busy():
                break
            time.sleep(0.01)
        return thread, got

    def test_the_submitted_reply_is_the_answer(self):
        for number, stream in enumerate((False, True), 1):
            thread, got = self.ask(stream)
            self.assertEqual(self.inbox.summaries()[-1]["title"], "You plan. | Build it")
            self.post(f"/api/jobs/{number}/answer", {"text": "the plan"})
            thread.join(20)
            self.assertIn("the plan", got["reply"])
            self.assertIn("completion_tokens", got["reply"])
            self.assertEqual(got["reply"].rstrip().endswith("data: [DONE]"), stream)

    def test_only_this_machine_and_only_json_may_submit(self):
        for headers, status in (({"Host": "evil.example"}, 403), ({"Content-Type": "text/plain"}, 415)):
            with self.assertRaises(urllib.error.HTTPError) as refused:
                self.post("/api/jobs/1/answer", {"text": "x"}, headers)
            self.assertEqual(refused.exception.code, status)

    def test_an_answered_request_takes_no_second_reply(self):
        thread, _ = self.ask(False)
        self.assertTrue(self.inbox.answer(1, "once"))
        thread.join(20)
        self.assertFalse(self.inbox.answer(1, "twice"))


if __name__ == "__main__":
    unittest.main()
