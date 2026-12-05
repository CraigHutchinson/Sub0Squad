#!/usr/bin/env python3
"""The bridge without a model: a stand-in for `claude` records what it was given. Run: python validation/engines/test_claude_bridge.py"""

import json
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from http.server import ThreadingHTTPServer
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).parent))
import claude_bridge  # noqa: E402

STAND_IN = """import json, os, sys
args = sys.argv[1:]
system = open(args[args.index('--system-prompt-file') + 1], encoding='utf-8').read()
prompt = sys.stdin.buffer.read().decode('utf-8')
print(json.dumps({'is_error': False, 'stop_reason': 'end_turn', 'total_cost_usd': 0.5,
                  'result': json.dumps({'args': args, 'system': system, 'prompt': prompt, 'files': os.listdir('.')}),
                  'usage': {'input_tokens': 3, 'cache_read_input_tokens': 4, 'output_tokens': 5}}))
"""


class BridgeTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        stand_in = Path(self.temp.name) / "stand_in.py"
        stand_in.write_text(STAND_IN, encoding="utf-8")
        args = SimpleNamespace(cli=[sys.executable, str(stand_in)], model="claude-haiku-5-5", effort="low", parallel=2, max_calls=3, timeout=60, log=self.temp.name)
        self.bridge = claude_bridge.Bridge(args)
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), claude_bridge.handler_for(self.bridge))
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_port}"

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        self.temp.cleanup()

    def post(self, body, headers=None):
        request = urllib.request.Request(self.url + "/v1/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json", **(headers or {})})
        with urllib.request.urlopen(request, timeout=60) as response:
            return response.read().decode()

    def test_the_model_gets_the_messages_no_tools_and_an_empty_directory(self):
        reply = json.loads(self.post({"messages": [{"role": "system", "content": "rules é"}, {"role": "user", "content": "task ü"}]}))
        given = json.loads(reply["choices"][0]["message"]["content"])
        self.assertEqual((given["system"], given["prompt"], given["files"]), ("rules é", "task ü", []))
        args = given["args"]
        self.assertEqual(args[args.index("--tools") + 1], "")
        self.assertEqual(args[args.index("--setting-sources") + 1], "")
        self.assertEqual((args[args.index("--model") + 1], args[args.index("--effort") + 1]), ("claude-haiku-5-5", "low"))
        self.assertEqual(reply["usage"], {"prompt_tokens": 7, "completion_tokens": 5})
        self.assertEqual(reply["choices"][0]["finish_reason"], "stop")

    def test_a_stream_is_a_delta_then_the_end_then_done(self):
        events = [e for e in self.post({"stream": True, "messages": [{"role": "user", "content": "x"}]}).split("\n\n") if e]
        self.assertEqual(events[-1], "data: [DONE]")
        self.assertIn("content", json.loads(events[0][6:])["choices"][0]["delta"])
        self.assertEqual(json.loads(events[1][6:])["choices"][0]["finish_reason"], "stop")

    def test_an_unfinished_reply_is_shown_and_asked_to_continue(self):
        _, prompt = claude_bridge.render([{"role": "user", "content": "task"}, {"role": "assistant", "content": "int ma"}])
        self.assertIn("[your earlier reply]\nint ma", prompt)
        self.assertIn("unfinished", prompt)

    def test_a_browser_and_a_foreign_host_name_are_refused_without_a_call(self):
        for headers in ({"Origin": "http://example.test"}, {"Host": "example.test:80"}):
            with self.assertRaises(urllib.error.HTTPError) as caught:
                self.post({"messages": [{"role": "user", "content": "x"}]}, headers)
            self.assertEqual(caught.exception.code, 403)
        self.assertEqual(self.bridge.calls, 0)

    def test_the_call_limit_holds_and_the_log_has_no_text(self):
        for _ in range(3):
            self.post({"messages": [{"role": "user", "content": "SECRET-TEXT"}]})
        with self.assertRaises(urllib.error.HTTPError) as caught:
            self.post({"messages": [{"role": "user", "content": "x"}]})
        self.assertEqual(caught.exception.code, 502)
        log = (Path(self.temp.name) / "calls.jsonl").read_text(encoding="utf-8")
        self.assertEqual(len(log.splitlines()), 3)
        self.assertNotIn("SECRET-TEXT", log)
        self.assertAlmostEqual(self.bridge.cost, 1.5)

    def test_it_does_not_start_without_the_flag(self):
        done = subprocess.run([sys.executable, str(Path(claude_bridge.__file__)), "--port", "0"], capture_output=True, text=True, timeout=60)
        self.assertEqual(done.returncode, 2)
        self.assertIn("--send-off-machine", done.stderr)


if __name__ == "__main__":
    unittest.main()
