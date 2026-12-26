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
import time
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

STAND_IN = """import fcntl, json, os, sys
args = sys.argv[1:]
state_path = os.environ['STAND_IN_STATE']
lock_path = state_path + '.lock'

def with_state(fn):
    with open(lock_path, 'a+', encoding='utf-8') as lf:
        fcntl.flock(lf.fileno(), fcntl.LOCK_EX)
        try:
            state = json.load(open(state_path, encoding='utf-8')) if os.path.exists(state_path) else {'next': 0, 'convs': {}}
        except ValueError:
            state = {'next': 0, 'convs': {}}
        out = fn(state)
        with open(state_path, 'w', encoding='utf-8') as sf:
            json.dump(state, sf)
        return out

if args[:3] == ['conversations', 'clean', '--yes']:
    ids = args[3:]
    with open(os.environ['STAND_IN_CLEANED'], 'a', encoding='utf-8') as f:
        f.write('\\n'.join(ids) + '\\n')
    def mark_deleted(state):
        for cid in ids:
            if cid in state['convs']:
                state['convs'][cid]['deleted'] = True
    with_state(mark_deleted)
    sys.exit(0)
if '--effort' in args:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': '', 'status': 'ERROR', 'response': '', 'error': 'conflicts with --effort'}}))
    sys.exit(1)
if '--agent' not in args:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': '', 'status': 'ERROR', 'response': '', 'error': 'missing --agent'}}))
    sys.exit(1)
raw = sys.stdin.buffer.read().decode('utf-8')
msg = json.loads(raw.splitlines()[0])
prompt = msg['message']['content']
settings = json.load(open(args[args.index('--settings') + 1], encoding='utf-8'))
model = args[args.index('--model') + 1]
agent_name = args[args.index('--agent') + 1]
agent_path = os.path.join('.agents', 'agents', agent_name + '.md')
agent_file = open(agent_path, encoding='utf-8').read() if os.path.exists(agent_path) else ''
conv_arg = args[args.index('--conversation') + 1] if '--conversation' in args else None

with open(os.environ['STAND_IN_CALLS'], 'a', encoding='utf-8') as f:
    f.write(model + '\\n')

def allocate(state):
    if conv_arg is not None:
        entry = state['convs'].get(conv_arg)
        if not entry or entry.get('deleted'):
            return None, None
        entry['input'] += 200
        entry['cacheRead'] += 900
        entry['output'] += 300
        entry['thinking'] += 100
        entry['turns'] += 1
        return conv_arg, dict(entry)
    state['next'] += 1
    cid = 'conv-' + str(state['next'])
    entry = {'input': 1000, 'cacheRead': 0, 'output': 400, 'thinking': 150, 'turns': 1, 'deleted': False}
    state['convs'][cid] = entry
    return cid, dict(entry)

conv, totals = with_state(allocate)
if conv is None:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv_arg, 'status': 'ERROR', 'response': '', 'error': 'conversation not found'}}))
    sys.exit(1)

usage = {
    'input_tokens': totals['input'],
    'cache_read_tokens': totals['cacheRead'],
    'output_tokens': totals['output'],
    'thinking_tokens': totals['thinking'],
    'total_tokens': totals['input'] + totals['output'],
}
print(json.dumps({'event': 'init', 'conversation_id': conv, 'init': {'model': model, 'cwd': os.getcwd(), 'permission_mode': settings['toolPermission']}}))
if 'QUOTA' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'quota exceeded', 'usage': usage, 'num_turns': totals['turns']}}))
    sys.exit(1)
if 'HOURS' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'Gemini Models Five Hour Limit reached · resets 15:30', 'usage': usage, 'num_turns': totals['turns']}}))
    sys.exit(1)
if 'RESOURCE_EXHAUSTED' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'RESOURCE_EXHAUSTED: try again later', 'usage': usage, 'num_turns': totals['turns']}}))
    sys.exit(1)
if 'RATELIMIT' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': '429 rate limit exceeded', 'usage': usage, 'num_turns': totals['turns']}}))
    sys.exit(1)
if 'AUTH' in prompt:
    print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'ERROR', 'response': '', 'error': 'authentication required', 'usage': usage, 'num_turns': totals['turns']}}))
    sys.exit(1)
if 'TOOL_DENIED' in prompt:
    print(json.dumps({'event': 'step_update', 'step_update': {'conversation_id': conv, 'step_index': 1, 'state': 'ERROR', 'step_type': 'tool', 'tool_name': 'run_command', 'tool_info': {'error': {'type': 'PERMISSION_DENIED', 'message': 'denied'}}}}))
finish = 'refusal' if 'REFUSE' in prompt else 'max_tokens' if 'LONG' in prompt else 'stop'
payload = json.dumps({
    'args': args,
    'model': model,
    'conversationId': conv,
    'agentName': agent_name,
    'agentFile': agent_file,
    'settings': settings,
    'prompt': prompt,
    'cwd': os.getcwd(),
    'files': sorted(f for f in os.listdir('.') if f != '.agents'),
    'settingsInCwd': os.path.basename(args[args.index('--settings') + 1]) in os.listdir('.'),
})
print(json.dumps({'event': 'step_update', 'step_update': {'conversation_id': conv, 'step_index': 2, 'state': 'DONE', 'step_type': 'agent_response', 'text_delta': payload}}))
print(json.dumps({'event': 'result', 'result': {'conversation_id': conv, 'status': 'SUCCESS', 'response': payload, 'duration_seconds': 0.5, 'num_turns': totals['turns'], 'finished_reason': finish, 'usage': usage}}))
"""
# What one Turn-1 stand-in reply costs at gemini-4-hydrogen list price: (1000 * 1.50 + 0 * 0.075 + 400 * 7.50) / 1e6.
ONE_CALL = (1000 * 1.50 + 400 * 7.50) / 1e6
# What one resumed Turn-2+ delta costs: (200 * 1.50 + 900 * 0.075 + 300 * 7.50) / 1e6.
DELTA_CALL = (200 * 1.50 + 900 * 0.075 + 300 * 7.50) / 1e6
PNG_B64 = base64.b64encode(b"\x89PNG\r\n\x1a\nfake").decode("ascii")
PNG_B64_ALT = base64.b64encode(b"\x89PNG\r\n\x1a\nother").decode("ascii")


class Fixture(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        (self.root / "stand_in.py").write_text(STAND_IN, encoding="utf-8")
        self.calls = self.root / "calls"
        self.cleaned = self.root / "cleaned"
        self.state = self.root / "state.json"
        self.calls.write_text("", encoding="utf-8")
        self.cleaned.write_text("", encoding="utf-8")
        os.environ["STAND_IN_CALLS"] = str(self.calls)
        os.environ["STAND_IN_CLEANED"] = str(self.cleaned)
        os.environ["STAND_IN_STATE"] = str(self.state)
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

    def test_text_call_uses_minimal_agent_strict_deny_usage_math_and_cleans_conversation(self):
        result = gemini_cli.call(self.cli, "gemini-4-hydrogen", "rules é", "task ü", effort="low", timeout=90)
        given = json.loads(result["text"])
        self.assertNotIn("--effort", given["args"])
        self.assertEqual(given["model"], "gemini-4-hydrogen-low")
        self.assertEqual(given["agentName"], "squad-text")
        self.assertIn("tools: []", given["agentFile"])
        self.assertIn("skills: []", given["agentFile"])
        self.assertIn("commandExecutionPolicy: off", given["agentFile"])
        self.assertIn("rules é", given["agentFile"])
        self.assertEqual(given["files"], [])
        self.assertFalse(given["settingsInCwd"])
        self.assertEqual(given["settings"]["toolPermission"], "strict")
        self.assertIn("read_file(*)", given["settings"]["permissions"]["deny"])
        self.assertEqual(given["prompt"], "task ü")
        self.assertFalse(result["reused"])
        self.assertEqual(result["usage"], {"input": 1000, "cacheWrite": 0, "cacheRead": 0, "output": 400})
        self.assertEqual(result["thinkingTokens"], 150)
        self.assertAlmostEqual(result["listUsd"], ONE_CALL)
        self.assertEqual(gemini_cli.charge_of(result)["tokens_in"], 1000)
        self.assertEqual(self.cleaned_ids(), ["conv-1"])

    def test_image_call_uses_vision_agent_writes_image_and_allows_read_file_only(self):
        result = gemini_cli.call(self.cli, "gemini-4-hydrogen-low", "look", "describe", images=[("image/png", PNG_B64)])
        given = json.loads(result["text"])
        self.assertEqual(given["agentName"], "squad-vision")
        self.assertIn("tools:\n  - read_file", given["agentFile"])
        self.assertIn("skills: []", given["agentFile"])
        self.assertIn("look", given["agentFile"])
        self.assertEqual(given["files"], ["image-1.png"])
        self.assertEqual(given["settings"]["toolPermission"], "request-review")
        self.assertFalse(given["settings"]["allowNonWorkspaceAccess"])
        self.assertNotIn("read_file(*)", given["settings"]["permissions"]["deny"])
        self.assertIn("command(*)", given["settings"]["permissions"]["deny"])
        self.assertIn("image-1.png", given["prompt"])
        self.assertIn(os.path.join(given["cwd"], "image-1.png"), given["prompt"])
        self.assertEqual(self.cleaned_ids(), ["conv-1"])

    def test_session_resume_subtracts_cumulative_usage_and_keeps_turn_one_images(self):
        session = gemini_cli.Session(self.cli, "gemini-4-hydrogen-low", "sys", has_images=True)
        try:
            r1 = session.send("first", images=[("image/png", PNG_B64)])
            r2 = session.send("second", images=[("image/png", PNG_B64_ALT)])
        finally:
            session.close()
        g1, g2 = json.loads(r1["text"]), json.loads(r2["text"])
        self.assertEqual(g1["conversationId"], g2["conversationId"])
        self.assertFalse(r1["reused"])
        self.assertTrue(r2["reused"])
        self.assertEqual(g2["files"], ["image-1.png", "image-2.png"])
        self.assertIn("image-2.png", g2["prompt"])
        self.assertEqual(r2["usage"], {"input": 200, "cacheWrite": 0, "cacheRead": 900, "output": 300})
        self.assertEqual(r2["thinkingTokens"], 100)
        self.assertEqual(r2["turns"], 1)
        self.assertAlmostEqual(r2["listUsd"], DELTA_CALL)
        self.assertEqual(self.cleaned_ids(), [g1["conversationId"]])

    def test_delta_usage_fallback_when_counters_decrease(self):
        prev = {"input": 1000, "cacheWrite": 0, "cacheRead": 500, "output": 200, "thinking": 80, "turns": 1}
        d_usage, d_think, d_turns, new_cum = gemini_cli.delta_usage(
            {"input": 300, "cacheWrite": 0, "cacheRead": 100, "output": 50}, 20, 1, prev
        )
        self.assertEqual(d_usage, {"input": 300, "cacheWrite": 0, "cacheRead": 100, "output": 50})
        self.assertEqual(d_think, 20)
        self.assertEqual(d_turns, 1)
        self.assertEqual(new_cum["input"], 1300)
        self.assertEqual(new_cum["cacheRead"], 600)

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
        self.start(cap=ONE_CALL * 4.0, max_calls=10)

    def start(self, cap, max_calls, session_ttl=240, max_sessions=16):
        args = SimpleNamespace(
            cli=self.cli,
            model="gemini-4-hydrogen",
            effort="medium",
            slots=2,
            context=200000,
            timeout=60,
            log=str(self.root),
            keep_conversations=False,
            session_ttl=session_ttl,
            max_sessions=max_sessions,
        )
        self.meter = bridge_core.Meter(self.root / "ledger.sqlite3", cap, max_calls, 2, port=8195)
        self.bridge = gemini_bridge.Bridge(args, self.meter)
        self.server = bridge_core.BridgeServer(("127.0.0.1", 0), gemini_bridge.handler_for(self.bridge), 2)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_port}"

    def stop(self):
        self.bridge.close()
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
        self.assertEqual(given["agentName"], "squad-text")
        self.assertNotIn("--effort", given["args"])
        usage = reply["usage"]
        self.assertEqual((usage["prompt_tokens"], usage["completion_tokens"]), (1000, 400))
        self.assertEqual(usage["prompt_tokens_details"], {"cached_tokens": 0, "cache_write_tokens": 0})
        self.assertEqual(reply["choices"][0]["finish_reason"], "stop")

    def test_multiturn_extension_reuses_session_and_bills_delta_only(self):
        m1 = [{"role": "system", "content": "planner rules"}, {"role": "user", "content": "draft cards"}]
        r1 = json.loads(self.post({"messages": m1}))
        a1 = r1["choices"][0]["message"]["content"]
        g1 = json.loads(a1)
        m2 = [*m1, {"role": "assistant", "content": a1}, {"role": "user", "content": "fix card 1"}]
        r2 = json.loads(self.post({"messages": m2}))
        a2 = r2["choices"][0]["message"]["content"]
        g2 = json.loads(a2)
        self.assertEqual(g1["conversationId"], g2["conversationId"])
        self.assertEqual(g2["prompt"], "fix card 1")
        self.assertEqual(r2["usage"]["prompt_tokens"], 1100)
        self.assertEqual(r2["usage"]["completion_tokens"], 300)
        self.assertEqual(r2["usage"]["prompt_tokens_details"]["cached_tokens"], 900)
        self.assertAlmostEqual(r2["usage"]["cost_usd"], round(DELTA_CALL, 6))
        # Third turn chain
        m3 = [*m2, {"role": "assistant", "content": a2}, {"role": "user", "content": "fix card 2"}]
        r3 = json.loads(self.post({"messages": m3}))
        g3 = json.loads(r3["choices"][0]["message"]["content"])
        self.assertEqual(g3["conversationId"], g1["conversationId"])
        self.assertEqual(g3["prompt"], "fix card 2")
        self.assertEqual(r3["usage"]["prompt_tokens_details"]["cached_tokens"], 900)
        # Log records reused flags accurately
        rows = [json.loads(line) for line in (self.root / "calls.jsonl").read_text(encoding="utf-8").splitlines()]
        self.assertEqual([row["reused"] for row in rows], [False, True, True])
        self.assertEqual(rows[1]["thinkingTokens"], 100)
        # Total metered spend is exactly ONE_CALL + 2 * DELTA_CALL (meter.report() rounds usd to 4 decimal places)
        self.assertAlmostEqual(self.meter.report()["usd"], ONE_CALL + 2 * DELTA_CALL, places=4)
        self.bridge.close()
        self.assertEqual(self.cleaned_ids(), [g1["conversationId"]])

    def test_assistant_last_continuation_reuses_session(self):
        m1 = [{"role": "system", "content": "rules"}, {"role": "user", "content": "write file"}]
        a1 = json.loads(self.post({"messages": m1}))["choices"][0]["message"]["content"]
        g1 = json.loads(a1)
        m_cont = [*m1, {"role": "assistant", "content": a1}]
        r2 = json.loads(self.post({"messages": m_cont}))
        g2 = json.loads(r2["choices"][0]["message"]["content"])
        self.assertEqual(g1["conversationId"], g2["conversationId"])
        self.assertEqual(g2["prompt"], gemini_bridge.CONTINUE_PROMPT)
        self.assertEqual(r2["usage"]["prompt_tokens_details"]["cached_tokens"], 900)

    def test_unrelated_calls_never_share_conversation(self):
        r1 = json.loads(self.post({"messages": [{"role": "system", "content": "same"}, {"role": "user", "content": "task A"}]}))
        r2 = json.loads(self.post({"messages": [{"role": "system", "content": "same"}, {"role": "user", "content": "task B"}]}))
        g1 = json.loads(r1["choices"][0]["message"]["content"])
        g2 = json.loads(r2["choices"][0]["message"]["content"])
        self.assertNotEqual(g1["conversationId"], g2["conversationId"])
        rows = [json.loads(line) for line in (self.root / "calls.jsonl").read_text(encoding="utf-8").splitlines()]
        self.assertEqual([row["reused"] for row in rows], [False, False])
        self.bridge.close()
        self.assertCountEqual(self.cleaned_ids(), [g1["conversationId"], g2["conversationId"]])

    def test_vision_image_hash_prevents_collision_on_identical_text(self):
        pic1 = {"type": "image_url", "image_url": {"url": f"data:image/png;base64,{PNG_B64}"}}
        pic2 = {"type": "image_url", "image_url": {"url": f"data:image/png;base64,{PNG_B64_ALT}"}}
        m1 = [{"role": "system", "content": "rev"}, {"role": "user", "content": [{"type": "text", "text": "inspect"}, pic1]}]
        a1 = json.loads(self.post({"messages": m1}))["choices"][0]["message"]["content"]
        g1 = json.loads(a1)
        m2_wrong_pic = [
            {"role": "system", "content": "rev"},
            {"role": "user", "content": [{"type": "text", "text": "inspect"}, pic2]},
            {"role": "assistant", "content": a1},
            {"role": "user", "content": "follow up"},
        ]
        r2 = json.loads(self.post({"messages": m2_wrong_pic}))
        g2 = json.loads(r2["choices"][0]["message"]["content"])
        self.assertNotEqual(g1["conversationId"], g2["conversationId"])

    def test_dead_session_falls_back_cleanly_to_fresh_conversation(self):
        m1 = [{"role": "system", "content": "sys"}, {"role": "user", "content": "one"}]
        a1 = json.loads(self.post({"messages": m1}))["choices"][0]["message"]["content"]
        g1 = json.loads(a1)
        # Simulate external deletion of the pooled conversation before Turn 2.
        state = json.loads(self.state.read_text(encoding="utf-8"))
        state["convs"][g1["conversationId"]]["deleted"] = True
        self.state.write_text(json.dumps(state), encoding="utf-8")
        m2 = [*m1, {"role": "assistant", "content": a1}, {"role": "user", "content": "two"}]
        r2 = json.loads(self.post({"messages": m2}))
        g2 = json.loads(r2["choices"][0]["message"]["content"])
        self.assertNotEqual(g1["conversationId"], g2["conversationId"])
        self.assertIn("two", g2["prompt"])

    def test_resumed_turn_error_charges_delta_only(self):
        m1 = [{"role": "system", "content": "sys"}, {"role": "user", "content": "one"}]
        a1 = json.loads(self.post({"messages": m1}))["choices"][0]["message"]["content"]
        m2 = [*m1, {"role": "assistant", "content": a1}, {"role": "user", "content": "HOURS"}]
        self.assertEqual(self.refusal({"messages": m2}), 402)
        report = self.meter.report()
        self.assertEqual(report["tokens_cached"], 900)
        self.assertEqual(report["tokens_in"], 1000 + 1100)
        self.assertAlmostEqual(report["usd"], ONE_CALL + DELTA_CALL, places=4)

    def test_ttl_eviction_and_disabled_pooling(self):
        self.stop()
        self.start(cap=ONE_CALL * 5.0, max_calls=10, session_ttl=1, max_sessions=16)
        r1 = json.loads(self.post({"messages": [{"role": "system", "content": "sys"}, {"role": "user", "content": "a"}]}))
        cid1 = json.loads(r1["choices"][0]["message"]["content"])["conversationId"]
        time.sleep(1.1)
        r2 = json.loads(self.post({"messages": [{"role": "system", "content": "sys"}, {"role": "user", "content": "b"}]}))
        cid2 = json.loads(r2["choices"][0]["message"]["content"])["conversationId"]
        self.assertIn(cid1, self.cleaned_ids())
        self.stop()
        self.assertIn(cid2, self.cleaned_ids())
        # Disabled pooling cleans every call immediately
        self.start(cap=ONE_CALL * 5.0, max_calls=10, session_ttl=0, max_sessions=16)
        r3 = json.loads(self.post({"messages": [{"role": "system", "content": "sys"}, {"role": "user", "content": "c"}]}))
        cid3 = json.loads(r3["choices"][0]["message"]["content"])["conversationId"]
        self.assertIn(cid3, self.cleaned_ids())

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
        self.assertEqual(given["agentName"], "squad-vision")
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
        self.assertEqual(json.loads(events[1][6:])["usage"]["prompt_tokens_details"]["cached_tokens"], 0)

    def test_browser_origin_and_foreign_host_are_refused(self):
        for headers in ({"Origin": "http://example.test"}, {"Host": "example.test:80"}):
            self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}, headers), 403)
        self.assertEqual(self.made(), 0)

    def test_spend_cap_survives_restart_and_never_logs_prompt_text(self):
        self.stop()
        self.start(cap=ONE_CALL * 2.5, max_calls=5)
        for _ in range(3):
            self.post({"messages": [{"role": "user", "content": "SECRET-TEXT"}]})
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}), 402)
        self.assertEqual(self.made(), 3)
        log = (self.root / "calls.jsonl").read_text(encoding="utf-8")
        self.assertNotIn("SECRET-TEXT", log)
        self.assertEqual(json.loads(log.splitlines()[0])["thinkingTokens"], 150)
        self.assertFalse(json.loads(log.splitlines()[0])["reused"])
        self.stop()
        self.start(cap=None, max_calls=None)
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}), 402)
        bridge_core.BridgeBudget(self.root / "ledger.sqlite3", 8195).configure(cap=1.0)
        self.post({"messages": [{"role": "user", "content": "x"}]})
        self.assertEqual(self.meter.report()["calls"], 4)

    def test_provider_quota_returns_402_and_charges_usage(self):
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "HOURS"}]}), 402)
        self.assertEqual(self.meter.report()["tokens_in"], 1000)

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
        self.assertIn("need-tool", given["agentFile"])
        self.assertEqual(outcome["failureClass"], "format_error")
        self.assertEqual({k: outcome["usage"][k] for k in ("promptTokens", "cachedTokens", "cacheWriteTokens")},
                         {"promptTokens": 1000, "cachedTokens": 0, "cacheWriteTokens": 0})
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
