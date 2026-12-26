#!/usr/bin/env python3
"""The Gemini (`agy`) bridge and its call without a model: a stand-in for `agy` records what it was given. No call leaves the machine.
Run: python3 validation/engines/test_gemini_bridge.py"""

import base64
import json
import os
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).parent))
import bridge_core  # noqa: E402
import gemini_bridge  # noqa: E402
import gemini_cli  # noqa: E402
import prices  # noqa: E402

STAND_IN = """import json, os, sys
args = sys.argv[1:]
if args[:3] == ['conversations', 'clean', '--yes']:
    with open(os.environ['STAND_IN_CLEANED'], 'a', encoding='utf-8') as f:
        f.write('\\n'.join(args[3:]) + '\\n')
    sys.exit(0)
if '--effort' in args:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': '', 'status': 'ERROR', 'response': '', 'error': 'conflicts with --effort'}}))
    sys.exit(1)
raw = sys.stdin.buffer.read().decode('utf-8')
msg = json.loads(raw.splitlines()[0])
prompt = msg['message']['content']
settings = json.load(open(args[args.index('--settings') + 1], encoding='utf-8'))
model = args[args.index('--model') + 1]
with open(os.environ['STAND_IN_CALLS'], 'a', encoding='utf-8') as f:
    f.write(model + '\\n')
conv = 'conv-' + str(len(open(os.environ['STAND_IN_CALLS'], encoding='utf-8').read().splitlines()))
usage = {'input_tokens': 1000, 'cache_read_tokens': 2000, 'output_tokens': 400, 'thinking_tokens': 150, 'total_tokens': 1400}
print(json.dumps({'event': 'init', 'conversation_id': conv, 'init': {'model': model, 'cwd': os.getcwd(), 'permission_mode': settings['toolPermission']}}))
if 'QUOTA' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'quota exceeded', 'usage': usage}}))
    sys.exit(1)
if 'HOURS' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'Gemini Models Five Hour Limit reached · resets 15:30', 'usage': usage}}))
    sys.exit(1)
if 'RESOURCE_EXHAUSTED' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'RESOURCE_EXHAUSTED: try again later', 'usage': usage}}))
    sys.exit(1)
if 'RATELIMIT' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': '429 rate limit exceeded', 'usage': usage}}))
    sys.exit(1)
if 'AUTH' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'authentication required', 'usage': usage}}))
    sys.exit(1)
if 'TOOL_DENIED' in prompt:
    print(json.dumps({'event': 'step_update', 'step_update': {'conversation_id': conv, 'step_index': 1, 'state': 'ERROR', 'step_type': 'tool', 'tool_name': 'run_command', 'tool_info': {'error': {'type': 'PERMISSION_DENIED', 'message': 'denied'}}}}))
finish = 'refusal' if 'REFUSE' in prompt else 'max_tokens' if 'LONG' in prompt else 'stop'
payload = json.dumps({'args': args, 'model': model, 'settings': settings, 'prompt': prompt, 'cwd': os.getcwd(), 'files': sorted(os.listdir('.')), 'settingsInCwd': os.path.basename(args[args.index('--settings') + 1]) in os.listdir('.')})
print(json.dumps({'event': 'step_update', 'step_update': {'conversation_id': conv, 'step_index': 2, 'state': 'DONE', 'step_type': 'agent_response', 'text_delta': payload}}))
print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'SUCCESS', 'response': payload, 'duration_seconds': 0.5, 'num_turns': 1, 'finished_reason': finish, 'usage': usage}}))
"""
# What one stand-in reply costs at gemini-4-hydrogen list price: (1000 * 1.50 + 2000 * 0.075 + 400 * 7.50) / 1e6.
ONE_CALL = (1000 * 1.50 + 2000 * 0.075 + 400 * 7.50) / 1e6
PNG_B64 = base64.b64encode(b"\x89PNG\r\n\x1a\nfake").decode("ascii")


class Fixture(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        (self.root / "stand_in.py").write_text(STAND_IN, encoding="utf-8")
        self.calls = self.root / "calls"
        self.cleaned = self.root / "cleaned"
        self.calls.write_text("", encoding="utf-8")
        self.cleaned.write_text("", encoding="utf-8")
        os.environ["STAND_IN_CALLS"] = str(self.calls)
        os.environ["STAND_IN_CLEANED"] = str(self.cleaned)
        self.cli = [sys.executable, str(self.root / "stand_in.py")]

    def tearDown(self):
        self.temp.cleanup()

    def made(self):
        return len(self.calls.read_text(encoding="utf-8").splitlines())

    def cleaned_ids(self):
        return [line for line in self.cleaned.read_text(encoding="utf-8").splitlines() if line]


class CallTest(Fixture):
    def test_normalize_model_resolves_slugs_and_clamps_carbon_effort(self):
        self.assertEqual(gemini_cli.normalize_model("gemini-4-hydrogen", "low"), ("gemini-4-hydrogen", "low", "gemini-4-hydrogen-low"))
        self.assertEqual(gemini_cli.normalize_model("gemini-4-hydrogen-medium", "low"), ("gemini-4-hydrogen", "low", "gemini-4-hydrogen-low"))
        self.assertEqual(gemini_cli.normalize_model("gemini-helium-xhigh"), ("gemini-helium", "xhigh", "gemini-helium-xhigh"))
        self.assertEqual(gemini_cli.normalize_model("gemini-4-neon", "max"), ("gemini-4-neon", "xhigh", "gemini-4-neon-xhigh"))
        self.assertEqual(gemini_cli.normalize_model("gemini-4-carbon", "xhigh"), ("gemini-4-carbon", "high", "gemini-4-carbon-high"))
        self.assertEqual(gemini_cli.normalize_model("gemini-4-carbon", "max"), ("gemini-4-carbon", "high", "gemini-4-carbon-high"))
        self.assertEqual(gemini_cli.normalize_model("gemini-4-carbon-high"), ("gemini-4-carbon", "high", "gemini-4-carbon-high"))
        for bad in ("", "claude-haiku-5-5", "qwen4-35b-a3b", "gemini-unknown-9"):
            with self.assertRaises(ValueError):
                gemini_cli.normalize_model(bad)

    def test_prices_support_suffixed_gemini_slugs_and_reject_unknown(self):
        self.assertAlmostEqual(prices.cost("gemini-4-hydrogen-low", {"input": 1e6, "cacheRead": 1e6, "output": 1e6}), 9.075)
        self.assertAlmostEqual(prices.cost("gemini-helium", {"input": 1e6, "output": 1e6}), 9.0)
        self.assertAlmostEqual(prices.cost("gemini-4-neon-high", {"input": 1e6, "cacheRead": 1e6, "output": 1e6}), 18.15)
        self.assertAlmostEqual(prices.cost("gemini-4-carbon-high", {"input": 1e6, "output": 1e6}), 24.0)
        self.assertIsNone(prices.price_of("unknown-model"))
        self.assertIsNone(prices.price_of("unknown-model-high"))
        self.assertIsNone(prices.price_of("claude-unknown-9"))

    def test_text_call_uses_strict_deny_stdin_usage_math_and_cleans_conversation(self):
        result = gemini_cli.call(self.cli, "gemini-4-hydrogen", "rules é", "task ü", effort="low", timeout=90)
        given = json.loads(result["text"])
        self.assertNotIn("--effort", given["args"])
        self.assertEqual(given["model"], "gemini-4-hydrogen-low")
        self.assertEqual(given["files"], [])
        self.assertFalse(given["settingsInCwd"])
        self.assertEqual(given["settings"]["toolPermission"], "strict")
        self.assertIn("read_file(*)", given["settings"]["permissions"]["deny"])
        self.assertIn("rules é", given["prompt"])
        self.assertIn("task ü", given["prompt"])
        self.assertEqual(result["usage"], {"input": 1000, "cacheWrite": 0, "cacheRead": 2000, "output": 400})
        self.assertEqual(result["thinkingTokens"], 150)
        self.assertAlmostEqual(result["listUsd"], ONE_CALL)
        self.assertEqual(gemini_cli.charge_of(result)["tokens_in"], 3000)
        self.assertEqual(self.cleaned_ids(), ["conv-1"])

    def test_image_call_writes_image_in_cwd_and_allows_read_file_only(self):
        result = gemini_cli.call(self.cli, "gemini-4-hydrogen-low", "look", "describe", images=[("image/png", PNG_B64)])
        given = json.loads(result["text"])
        self.assertEqual(given["files"], ["image-1.png"])
        self.assertEqual(given["settings"]["toolPermission"], "request-review")
        self.assertFalse(given["settings"]["allowNonWorkspaceAccess"])
        self.assertNotIn("read_file(*)", given["settings"]["permissions"]["deny"])
        self.assertIn("command(*)", given["settings"]["permissions"]["deny"])
        self.assertIn("image-1.png", given["prompt"])
        self.assertIn(os.path.join(given["cwd"], "image-1.png"), given["prompt"])
        self.assertEqual(self.cleaned_ids(), ["conv-1"])

    def test_keep_conversation_skips_cleanup(self):
        gemini_cli.call(self.cli, "gemini-4-hydrogen-low", "", "ok", keep_conversation=True)
        self.assertEqual(self.cleaned_ids(), [])

    def test_outcomes_and_provider_faults_are_classified(self):
        self.assertEqual(gemini_cli.call(self.cli, "gemini-4-hydrogen-low", "", "LONG")["finish"], "length")
        self.assertEqual(gemini_cli.call(self.cli, "gemini-4-hydrogen-low", "", "REFUSE")["finish"], "content_filter")
        denied = gemini_cli.call(self.cli, "gemini-4-hydrogen-low", "", "TOOL_DENIED")
        self.assertEqual(denied["denied"], 1)
        self.assertEqual(denied["toolErrors"], ["run_command:PERMISSION_DENIED"])
        for prompt, kind in (
            ("QUOTA", "quota_exhausted"),
            ("HOURS", "quota_exhausted"),
            ("RESOURCE_EXHAUSTED", "quota_exhausted"),
            ("RATELIMIT", "rate_limited"),
            ("AUTH", "auth_required"),
        ):
            with self.assertRaises(gemini_cli.GeminiError) as caught:
                gemini_cli.call(self.cli, "gemini-4-hydrogen-low", "", prompt)
            self.assertEqual(caught.exception.kind, kind)
            self.assertEqual(caught.exception.usage["input"], 1000)


class Served(Fixture):
    def setUp(self):
        super().setUp()
        self.start(cap=ONE_CALL * 2.5, max_calls=5)

    def start(self, cap, max_calls):
        args = SimpleNamespace(cli=self.cli, model="gemini-4-hydrogen", effort="medium", slots=2, context=200000, timeout=60,
                               log=str(self.root), keep_conversations=False)
        self.meter = bridge_core.Meter(self.root / "ledger.sqlite3", cap, max_calls, 2, port=8195)
        self.bridge = gemini_bridge.Bridge(args, self.meter)
        self.server = bridge_core.BridgeServer(("127.0.0.1", 0), gemini_bridge.handler_for(self.bridge), 2)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_port}"

    def stop(self):
        self.server.shutdown()
        self.server.server_close()

    def tearDown(self):
        self.stop()
        super().tearDown()

    def post(self, body, headers=None):
        request = urllib.request.Request(self.url + "/v1/chat/completions", json.dumps(body).encode(),
                                         {"Content-Type": "application/json", **(headers or {})})
        with urllib.request.urlopen(request, timeout=60) as response:
            return response.read().decode()

    def refusal(self, body, headers=None):
        with self.assertRaises(urllib.error.HTTPError) as caught:
            self.post(body, headers)
        return caught.exception.code


class BridgeTest(Served):
    def test_chat_completions_usage_effort_and_ladder_routing(self):
        reply = json.loads(self.post({
            "model": "gemini-4-neon",
            "reasoning_effort": "high",
            "messages": [{"role": "system", "content": "rules"}, {"role": "user", "content": [{"type": "text", "text": "task"}]}],
        }))
        given = json.loads(reply["choices"][0]["message"]["content"])
        self.assertEqual(given["model"], "gemini-4-neon-high")
        self.assertNotIn("--effort", given["args"])
        usage = reply["usage"]
        self.assertEqual((usage["prompt_tokens"], usage["completion_tokens"]), (3000, 400))
        self.assertEqual(usage["prompt_tokens_details"], {"cached_tokens": 2000, "cache_write_tokens": 0})
        self.assertEqual(reply["choices"][0]["finish_reason"], "stop")

    def test_unpriced_and_non_gemini_models_are_refused_before_charging(self):
        self.assertEqual(self.refusal({"model": "claude-haiku-5-5", "messages": [{"role": "user", "content": "x"}]}), 400)
        self.assertEqual(self.refusal({"model": "gemini-unknown-9", "messages": [{"role": "user", "content": "x"}]}), 400)
        self.assertEqual(self.made(), 0)
        self.assertEqual(self.meter.report()["calls"], 0)

    def test_image_part_works_and_remote_image_is_refused(self):
        picture = {"type": "image_url", "image_url": {"url": f"data:image/png;base64,{PNG_B64}"}}
        reply = json.loads(self.post({"messages": [{"role": "user", "content": [{"type": "text", "text": "look"}, picture]}]}))
        given = json.loads(reply["choices"][0]["message"]["content"])
        self.assertEqual(given["files"], ["image-1.png"])
        remote = {"type": "image_url", "image_url": {"url": "https://example.test/a.png"}}
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": [remote]}]}), 400)
        self.assertEqual(self.made(), 1)

    def test_template_effort_and_streaming_sse(self):
        events = [e for e in self.post({
            "stream": True,
            "model": "gemini-4-carbon",
            "chat_template_kwargs": {"enable_thinking": True, "reasoning_effort": "xhigh"},
            "messages": [{"role": "user", "content": "x"}],
        }).split("\n\n") if e]
        self.assertEqual(events[-1], "data: [DONE]")
        given = json.loads(json.loads(events[0][6:])["choices"][0]["delta"]["content"])
        self.assertEqual(given["model"], "gemini-4-carbon-high")
        self.assertEqual(json.loads(events[1][6:])["usage"]["prompt_tokens_details"]["cached_tokens"], 2000)

    def test_browser_origin_and_foreign_host_are_refused(self):
        for headers in ({"Origin": "http://example.test"}, {"Host": "example.test:80"}):
            self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}, headers), 403)
        self.assertEqual(self.made(), 0)

    def test_spend_cap_survives_restart_and_never_logs_prompt_text(self):
        for _ in range(3):
            self.post({"messages": [{"role": "user", "content": "SECRET-TEXT"}]})
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}), 402)
        self.assertEqual(self.made(), 3)
        log = (self.root / "calls.jsonl").read_text(encoding="utf-8")
        self.assertNotIn("SECRET-TEXT", log)
        self.assertEqual(json.loads(log.splitlines()[0])["thinkingTokens"], 150)
        self.stop()
        self.start(cap=None, max_calls=None)
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}), 402)
        bridge_core.BridgeBudget(self.root / "ledger.sqlite3", 8195).configure(cap=1.0)
        self.post({"messages": [{"role": "user", "content": "x"}]})
        self.assertEqual(self.meter.report()["calls"], 4)

    def test_provider_quota_returns_402_and_charges_usage(self):
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "HOURS"}]}), 402)
        self.assertEqual(self.meter.report()["tokens_cached"], 2000)

    def test_status_endpoints(self):
        with urllib.request.urlopen(self.url + "/props", timeout=10) as response:
            self.assertEqual(json.loads(response.read())["total_slots"], 2)
        with urllib.request.urlopen(self.url + "/slots", timeout=10) as response:
            self.assertEqual(len(json.loads(response.read())), 2)
        with urllib.request.urlopen(self.url + "/ready", timeout=10) as response:
            self.assertTrue(json.loads(response.read())["ready"])
        with urllib.request.urlopen(self.url + "/health", timeout=10) as response:
            self.assertEqual(json.loads(response.read())["status"], "ok")
        with urllib.request.urlopen(self.url + "/usage", timeout=10) as response:
            self.assertEqual(json.loads(response.read())["calls"], 0)


class AdapterTest(Served):
    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "antigravity_sandbox"))
        import squad_adapter
        self.adapter = squad_adapter
        self.adapter.BRIDGES["gemini"] = self.url + "/v1"
        self.attempt = self.root / "wf/nodes/dev-a/pass-1"
        (self.attempt / "out").mkdir(parents=True)

    def task(self, prompt):
        return dict(artifactsDir=str(self.attempt), workspaceDir=str(self.attempt / "out"), promptText=prompt,
                    model="gemini-4-hydrogen-low", allowedWritePaths=["a.txt"], offMachine=True)

    def test_gemini_worker_uses_bridge_need_tool_and_reports_usage(self):
        outcome = self.adapter.run(self.task("write a.txt"))
        given = json.loads((self.attempt / "reply.txt").read_text(encoding="utf-8"))
        self.assertIn("need-tool", given["prompt"])
        self.assertEqual(outcome["failureClass"], "format_error")
        self.assertEqual({k: outcome["usage"][k] for k in ("promptTokens", "cachedTokens", "cacheWriteTokens")},
                         {"promptTokens": 3000, "cachedTokens": 2000, "cacheWriteTokens": 0})
        self.assertAlmostEqual(outcome["usage"]["costUsd"], round(ONE_CALL, 6))
        self.assertEqual(self.meter.report()["calls"], 1)

    def test_refusal_and_quota_pause(self):
        self.assertIn("refusal", self.adapter.run(self.task("REFUSE"))["errorDetail"])
        self.assertEqual(self.adapter.run(self.task("QUOTA"))["failureClass"], "quota_exhausted")


class CommandLineTest(unittest.TestCase):
    def run_bridge(self, *args):
        with tempfile.TemporaryDirectory() as temp:
            return subprocess.run([sys.executable, str(Path(gemini_bridge.__file__)), "--ledger", str(Path(temp) / "l.sqlite3"), *args],
                                  capture_output=True, text=True, timeout=60)

    def test_refuses_without_send_off_machine(self):
        done = self.run_bridge()
        self.assertEqual(done.returncode, 2)
        self.assertIn("--send-off-machine", done.stderr)

    def test_new_budget_needs_cap_and_max_calls(self):
        done = self.run_bridge("--send-off-machine", "--cli", "true")
        self.assertEqual(done.returncode, 2)
        self.assertIn("needs --cap", done.stderr)

    def test_budget_status_without_call(self):
        done = self.run_bridge("--budget-status")
        self.assertEqual(done.returncode, 2)
        self.assertIn("start the bridge first", done.stderr)


if __name__ == "__main__":
    unittest.main()
