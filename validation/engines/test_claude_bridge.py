#!/usr/bin/env python3
"""The Claude bridge and its call without a model: a stand-in for `claude` records what it was given. No call leaves the machine.
Run: python validation/engines/test_claude_bridge.py"""

import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import threading
import unittest
import unittest.mock
import urllib.error
import urllib.request
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).parent))
import bridge_core  # noqa: E402
import claude_bridge  # noqa: E402
import claude_cli  # noqa: E402
import prices  # noqa: E402

# Usage is 1000 fresh, 2000 written to the cache, 3000 read from it and 400 out; a prompt with a word in capitals asks for that outcome.
STAND_IN = """import json, os, sys
args = sys.argv[1:]
system = open(args[args.index('--system-prompt-file') + 1], encoding='utf-8').read()
prompt = sys.stdin.buffer.read().decode('utf-8')
streamed, images = '--input-format' in args, []
if streamed:
    blocks = json.loads(prompt)['message']['content']
    prompt, images = blocks[0]['text'], [b['source'] for b in blocks[1:]]
with open(os.environ['STAND_IN_CALLS'], 'a') as calls: calls.write('x')
turn = 0
usage = {'input_tokens': 1000, 'cache_creation_input_tokens': 2000, 'cache_read_input_tokens': 3000, 'output_tokens': 400}
def said(text, model='claude-haiku-5-5'):
    global turn
    turn += 1
    print(json.dumps({'type': 'assistant', 'message': {'id': 'msg%d' % turn, 'model': model, 'content': [{'type': 'thinking', 'thinking': 'hm'}, {'type': 'text', 'text': text}]}}))
if 'BUDGET' in prompt:
    print(json.dumps({'type': 'result', 'is_error': True, 'subtype': 'error_max_budget_usd', 'usage': usage})); sys.exit(1)
if 'OVER' in prompt:
    said('the first part, '); said('the second'); said('API Error', '<synthetic>')
    print(json.dumps({'type': 'result', 'is_error': True, 'subtype': 'success', 'usage': usage,
                      'result': "API Error: Claude's response exceeded the 2500 output token maximum. To configure this behavior, set the CLAUDE_CODE_MAX_OUTPUT_TOKENS environment variable."}))
    sys.exit(1)
if 'HOURS' in prompt or 'WEEKLY' in prompt:
    said = "You've hit your 5-hour limit \u00b7 resets 12:30am (Europe/London)" if 'HOURS' in prompt else "You've hit your weekly limit \u00b7 resets Mon 9am"
    print(json.dumps({'type': 'result', 'is_error': True, 'subtype': 'success', 'result': said})); sys.exit(1)
if 'LIMIT' in prompt:
    print('Claude AI usage limit reached'); sys.exit(1)
if 'POLICY' in prompt:
    print(json.dumps({'type': 'result', 'is_error': True, 'subtype': 'success', 'usage': usage, 'total_cost_usd': 0.25,
                      'result': "API Error: the model can't help with this. Learn more: https://www.anthropic.com/legal/aup Details: `[general_harms]`"}))
    sys.exit(1)
if 'BIG' in prompt:
    usage = {'input_tokens': 101434, 'output_tokens': 400}
stop = 'refusal' if 'REFUSE' in prompt else 'max_tokens' if 'LONG' in prompt else 'end_turn'
print(json.dumps({'type': 'system'}))
if 'TURNS' in prompt:
    said('## one\\nfirst half, '); print(json.dumps({'type': 'user', 'message': {'content': [{'type': 'text', 'text': 'Output token limit hit.'}]}})); said('second half')
print(json.dumps({'type': 'result', 'is_error': False, 'stop_reason': stop, 'total_cost_usd': 0.0001, 'num_turns': 1, 'modelUsage': {'claude-haiku-5-5': {}},
                  'result': json.dumps({'args': args, 'images': images, 'system': system, 'prompt': prompt, 'files': os.listdir('.'),
                                        'maxOutput': os.environ.get('CLAUDE_CODE_MAX_OUTPUT_TOKENS'),
                                        'cache5m': os.environ.get('FORCE_PROMPT_CACHING_5M')}),
                  'usage': usage}))
"""
# What one stand-in reply costs at Haiku 5.5's list price, in USD.
ONE_CALL = (1000 * 0.10 + 2000 * 0.125 + 3000 * 0.01 + 400 * 0.50) / 1e6


class Fixture(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        (self.root / "stand_in.py").write_text(STAND_IN, encoding="utf-8")
        self.calls = self.root / "calls"
        self.calls.write_text("")
        os.environ["STAND_IN_CALLS"] = str(self.calls)
        self.cli = [sys.executable, str(self.root / "stand_in.py")]

    def tearDown(self):
        self.temp.cleanup()

    def made(self):
        return len(self.calls.read_text())


class CallTest(Fixture):
    def test_a_call_has_no_tools_no_settings_and_an_empty_directory_and_reports_the_cache(self):
        result = claude_cli.call(self.cli, "claude-haiku-5-5", "rules é", "task ü", effort="low", max_output=900, budget_usd=0.5)
        given = json.loads(result["text"])
        self.assertEqual((given["system"], given["prompt"], given["files"], given["maxOutput"]), ("rules é", "task ü", [], "900"))
        args = given["args"]
        for flag, value in (("--tools", ""), ("--setting-sources", ""), ("--model", "claude-haiku-5-5"), ("--effort", "low"), ("--max-budget-usd", "0.5000")):
            self.assertEqual(args[args.index(flag) + 1], value)
        self.assertIn("--strict-mcp-config", args)
        self.assertEqual(result["usage"], {"input": 1000, "cacheWrite": 2000, "cacheRead": 3000, "output": 400})
        self.assertAlmostEqual(result["listUsd"], ONE_CALL)
        self.assertEqual(claude_cli.charge_of(result)["tokens_in"], 6000)

    def test_the_five_minute_cache_is_asked_for_and_a_cost_that_differs_from_list_is_said(self):
        said = io.StringIO()
        with contextlib.redirect_stderr(said):
            result = claude_cli.call(self.cli, "claude-haiku-5-5", "", "task")   # the stand-in's own cost is $0.0001, its list price more
        self.assertEqual(json.loads(result["text"])["cache5m"], "1")
        self.assertIn("differ by more than 2%", said.getvalue())
        with unittest.mock.patch.dict(os.environ, {"SUB0SQUAD_CLAUDE_CACHE_1H": "1"}), contextlib.redirect_stderr(io.StringIO()):
            os.environ.pop("FORCE_PROMPT_CACHING_5M", None)
            self.assertIsNone(json.loads(claude_cli.call(self.cli, "claude-haiku-5-5", "", "task")["text"])["cache5m"])

    def test_cut_offs_refusals_and_failures_are_named(self):
        self.assertEqual(claude_cli.call(self.cli, "claude-haiku-5-5", "", "LONG")["finish"], "length")
        self.assertEqual(claude_cli.call(self.cli, "claude-haiku-5-5", "", "REFUSE")["finish"], "content_filter")
        over = claude_cli.call(self.cli, "claude-haiku-5-5", "", "OVER")   # the command line's error for a reply past its limit is a cut-off, and is charged
        self.assertEqual((over["finish"], over["text"], over["usage"]["output"]), ("length", "the first part, the second", 400))
        for prompt, kind in (("BUDGET", "quota_exhausted"), ("LIMIT", "quota_exhausted"), ("HOURS", "quota_exhausted"), ("WEEKLY", "quota_exhausted")):
            with self.assertRaises(claude_cli.ClaudeError) as caught:
                claude_cli.call(self.cli, "claude-haiku-5-5", "", prompt)
            self.assertEqual(caught.exception.kind, kind)
            self.assertFalse(prompt == "LIMIT" and caught.exception.usage)

    def test_a_reply_the_command_line_continued_is_all_its_turns(self):
        whole = claude_cli.call(self.cli, "claude-haiku-5-5", "", "TURNS")   # its `result` is the last turn's text alone
        self.assertEqual((whole["finish"], whole["text"]), ("continued", "## one\nfirst half, second half"))

    def test_a_continued_reply_is_priced_by_the_prompt_of_each_turn(self):
        # Two turns whose prompts pass Haiku's long-prompt step only when added together: neither is long (run 23: $0.179 listed for $0.041).
        result = claude_cli.call(self.cli, "claude-haiku-5-5", "", "TURNS BIG")
        self.assertAlmostEqual(result["listUsd"], (101434 * 0.10 + 400 * 0.50) / 1e6)

    def test_a_file_block_begun_again_replaces_the_cut_one(self):
        done = "=== FILE: a.js ===\nlet a;\n=== END FILE ===\n"
        cut, whole = "=== FILE: b.js ===\nlet b;\nlet", "=== FILE: b.js ===\nlet b;\nlet c;\n=== END FILE ===\n"
        for partial, turn, reply in (
                (done + cut, " c;\n=== END FILE ===\n", done + whole),                                  # it goes on
                (done + cut, whole, done + whole),                                                       # it begins the file again
                (done + cut, "Continuing:\n" + whole, done + whole),
                (done + cut, "=== FILE: b.js ===\n c;\n=== END FILE ===\n", done + whole),              # only the header is said again
                (done + "=== FILE: b.j", whole, done + whole),                                           # cut inside the header
                (cut, done, cut + "\n" + done),                                                          # another file: its header begins a line
                (done.strip(), whole, done + whole),
                (cut, " c;\n=== END FILE ===\n" + done, whole + done),
                ("first half, ", "second half", "first half, second half")):
            self.assertEqual(claude_cli.resumed(partial, turn), reply)

    def test_prices_follow_the_table_and_haikus_long_prompt_tier(self):
        self.assertAlmostEqual(prices.cost("claude-sonnet-5-6", {"input": 1e6, "cacheRead": 1e6, "output": 1e6}), 12.10)
        self.assertAlmostEqual(prices.cost("claude-haiku-5-5", {"input": 100001, "output": 1000}), (100001 * 0.5 + 1000 * 2.5) / 1e6)
        self.assertIsNone(prices.cost("unknown-model", {"input": 1}))


class PrefixTest(unittest.TestCase):
    def test_a_shared_prefix_moves_to_the_system_prompt_and_stays_while_messages_keep_it(self):
        prefixes = claude_bridge.Prefixes()
        shared = "project line\n" * 400
        self.assertEqual(prefixes.split("rules", shared + "ask one"), ("rules", shared + "ask one"))   # nothing to compare with yet
        system, message = prefixes.split("rules", shared + "ask two")
        self.assertEqual((system, message), ("rules" + claude_bridge.MARK + shared, "ask two"))
        self.assertEqual(prefixes.split("rules", shared + "more\nask three"), (system, "more\nask three"))   # the kept prefix, so the cache still hits
        self.assertEqual(prefixes.split("other rules", shared + "x"), ("other rules", shared + "x"))   # per system prompt
        self.assertEqual(prefixes.split("rules", shared)[1], "project line\n")   # a message is never moved whole

    def test_a_message_asked_again_word_for_word_keeps_something_to_say(self):
        for tail in ("last line\n\n", "last line\n \n", "last line"):
            prefixes = claude_bridge.Prefixes()
            for _ in range(3):
                system, message = prefixes.split("rules", "project line\n" * 400 + tail)
                self.assertTrue(message.strip(), repr(tail))
            self.assertIn("project line", system)

    def test_a_short_or_unshared_prefix_stays_in_the_message(self):
        prefixes = claude_bridge.Prefixes()
        prefixes.split("rules", "short\nshared\na")
        self.assertEqual(prefixes.split("rules", "short\nshared\nb"), ("rules", "short\nshared\nb"))

    def test_a_flattened_conversation_reads_its_earlier_turns_from_the_cache(self):
        prefixes = claude_bridge.Prefixes()
        turns = [{"role": "system", "content": "rules"}, {"role": "user", "content": "task\n" * 1000}]
        prefixes.split(*claude_bridge.render(turns))
        turns += [{"role": "assistant", "content": "a reply"}, {"role": "user", "content": "the gate failed"}]
        system, message = prefixes.split(*claude_bridge.render(turns))
        self.assertIn("task\n" * 1000, system)
        self.assertTrue(message.endswith("the gate failed"))


class Served(Fixture):
    """A bridge on a free loopback port over the stand-in."""
    def setUp(self):
        super().setUp()
        self.start(cap=ONE_CALL * 2.5, max_calls=5)

    def start(self, cap, max_calls):
        args = SimpleNamespace(cli=self.cli, model="claude-haiku-5-5", effort="medium", slots=2, context=200000, timeout=60, log=str(self.root))
        self.meter = bridge_core.Meter(self.root / "ledger.sqlite3", cap, max_calls, 2, port=8193)
        self.bridge = claude_bridge.Bridge(args, self.meter)
        self.server = bridge_core.BridgeServer(("127.0.0.1", 0), claude_bridge.handler_for(self.bridge), 2)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_port}"

    def stop(self):
        self.server.shutdown()
        self.server.server_close()

    def tearDown(self):
        self.stop()
        super().tearDown()

    def post(self, body, headers=None):
        request = urllib.request.Request(self.url + "/v1/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json", **(headers or {})})
        with urllib.request.urlopen(request, timeout=60) as response:
            return response.read().decode()

    def refusal(self, body, headers=None):
        with self.assertRaises(urllib.error.HTTPError) as caught:
            self.post(body, headers)
        self.refused_body = json.loads(caught.exception.read() or b"{}")
        return caught.exception.code


class BridgeTest(Served):
    def test_the_roles_rules_go_in_the_system_prompt_and_the_request_sets_effort_and_reply_limit(self):
        reply = json.loads(self.post({"messages": [{"role": "system", "content": "rules"}, {"role": "user", "content": [{"type": "text", "text": "task"}]}],
                                      "reasoning_effort": "high", "max_tokens": 1234, "temperature": 0.7}))
        given = json.loads(reply["choices"][0]["message"]["content"])
        self.assertEqual((given["system"], given["prompt"], given["maxOutput"]), ("rules", "task", "1234"))
        self.assertEqual(given["args"][given["args"].index("--effort") + 1], "high")
        usage = reply["usage"]
        self.assertEqual((usage["prompt_tokens"], usage["completion_tokens"]), (6000, 400))
        self.assertEqual(usage["prompt_tokens_details"], {"cached_tokens": 3000, "cache_write_tokens": 2000})
        self.assertAlmostEqual(usage["cost_usd"], round(ONE_CALL, 6))
        self.assertEqual(reply["choices"][0]["finish_reason"], "stop")

    def test_the_model_a_request_names_is_the_one_called_and_an_unpriced_one_is_refused(self):
        reply = json.loads(self.post({"model": "claude-sonnet-5-6", "messages": [{"role": "user", "content": "x"}]}))
        given = json.loads(reply["choices"][0]["message"]["content"])
        self.assertEqual(given["args"][given["args"].index("--model") + 1], "claude-sonnet-5-6")
        self.assertEqual(self.refusal({"model": "claude-unknown-9", "messages": [{"role": "user", "content": "x"}]}), 400)
        self.assertEqual(self.refusal({"model": "qwen4-35b-a3b", "messages": [{"role": "user", "content": "x"}]}), 400)   # not answered by --model instead
        self.assertEqual(self.made(), 1)

    def test_a_picture_reaches_the_model_and_what_cannot_be_passed_on_is_refused(self):
        picture = {"type": "image_url", "image_url": {"url": "data:image/png;base64,iVBORw0KGgo="}}
        reply = json.loads(self.post({"messages": [{"role": "user", "content": [{"type": "text", "text": "look"}, picture]}]}))
        given = json.loads(reply["choices"][0]["message"]["content"])
        self.assertEqual(given["images"], [{"type": "base64", "media_type": "image/png", "data": "iVBORw0KGgo="}])
        self.assertIn("look\n[image 1, attached after this message]", given["prompt"])
        remote = {"type": "image_url", "image_url": {"url": "https://example.test/a.png"}}
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": [remote]}]}), 400)
        self.assertEqual(self.made(), 1)

    def test_the_effort_the_squad_sends_in_its_template_settings_is_used(self):
        reply = json.loads(self.post({"messages": [{"role": "user", "content": "x"}], "chat_template_kwargs": {"enable_thinking": False, "reasoning_effort": "low"}}))
        given = json.loads(reply["choices"][0]["message"]["content"])
        self.assertEqual(given["args"][given["args"].index("--effort") + 1], "low")

    def test_an_unknown_effort_falls_back_and_a_stream_is_a_delta_then_the_end_then_done(self):
        events = [e for e in self.post({"stream": True, "reasoning_effort": "turbo", "messages": [{"role": "user", "content": "x"}]}).split("\n\n") if e]
        self.assertEqual(events[-1], "data: [DONE]")
        given = json.loads(json.loads(events[0][6:])["choices"][0]["delta"]["content"])
        self.assertEqual(given["args"][given["args"].index("--effort") + 1], "medium")
        self.assertEqual(json.loads(events[1][6:])["usage"]["prompt_tokens_details"]["cached_tokens"], 3000)

    def test_an_unfinished_reply_is_shown_and_asked_to_continue(self):
        _, prompt = claude_bridge.render([{"role": "user", "content": "task"}, {"role": "assistant", "content": "int ma"}])
        self.assertIn("[your earlier reply]\nint ma", prompt)
        self.assertIn("unfinished", prompt)

    def test_a_browser_and_a_foreign_host_name_are_refused_without_a_call(self):
        for headers in ({"Origin": "http://example.test"}, {"Host": "example.test:80"}):
            self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}, headers), 403)
        self.assertEqual(self.made(), 0)

    def test_the_spend_cap_stops_calls_before_they_are_made_and_survives_a_restart(self):
        for _ in range(3):   # the third is allowed: the cap is reached by what was spent, not by an estimate of the next call
            self.post({"messages": [{"role": "user", "content": "SECRET-TEXT"}]})
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}), 402)
        self.assertEqual(self.made(), 3)
        log = (self.root / "calls.jsonl").read_text(encoding="utf-8")
        self.assertEqual(len(log.splitlines()), 3)
        self.assertNotIn("SECRET-TEXT", log)
        self.assertEqual(json.loads(log.splitlines()[0])["cacheRead"], 3000)
        self.stop()
        self.start(cap=None, max_calls=None)   # a restart keeps what was spent, so the run stays stopped until the owner raises the cap
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "x"}]}), 402)
        bridge_core.BridgeBudget(self.root / "ledger.sqlite3", 8193).configure(cap=1.0)
        self.post({"messages": [{"role": "user", "content": "x"}]})
        report = self.meter.report()
        self.assertEqual((report["calls"], report["tokens_cached"], report["tokens_cache_write"]), (4, 12000, 8000))
        self.assertAlmostEqual(report["usd"], round(ONE_CALL * 4, 4))

    def test_a_provider_stop_is_a_402_and_its_usage_is_still_charged(self):
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "BUDGET"}]}), 402)
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "HOURS"}]}), 402)   # a spent subscription limit pauses a run, as a used-up cap does
        self.assertEqual(self.meter.report()["tokens_cached"], 3000)
        self.assertEqual(json.loads((self.root / "calls.jsonl").read_text().splitlines()[-1])["error"], "quota_exhausted")

    def test_a_providers_refusal_is_its_own_status_and_is_logged_with_what_it_cost(self):
        self.assertEqual(self.refusal({"messages": [{"role": "user", "content": "POLICY"}]}), 422)
        self.assertEqual(self.refused_body["usage"]["cost_usd"], 0.25)   # the squad counts it against its job
        row = json.loads((self.root / "calls.jsonl").read_text().splitlines()[-1])
        self.assertEqual((row["error"], row["input"], row["cacheWrite"], row["cacheRead"], row["output"]), ("provider_refused", 1000, 2000, 3000, 400))
        self.assertIn("provider refused", row["detail"])
        self.assertAlmostEqual(row["listUsd"], ONE_CALL)
        self.assertEqual((row["costUsd"], row["chargedUsd"]), (0.25, 0.25))   # the higher figure, as for a reply
        self.assertEqual(self.meter.report()["usd"], 0.25)
        self.assertEqual(self.made(), 1)

    def test_the_status_pages_the_squad_reads(self):
        with urllib.request.urlopen(self.url + "/props", timeout=10) as response:
            self.assertEqual(json.loads(response.read())["total_slots"], 2)
        with urllib.request.urlopen(self.url + "/slots", timeout=10) as response:
            self.assertEqual(len(json.loads(response.read())), 2)
        with urllib.request.urlopen(self.url + "/ready", timeout=10) as response:
            self.assertTrue(json.loads(response.read())["ready"])


class AdapterTest(Served):
    """A hosted worker's call, squad_adapter.py to this bridge to the stand-in: the run's one budget, and its usage in the worker's outcome."""
    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "antigravity_sandbox"))
        import squad_adapter
        self.adapter = squad_adapter
        self.adapter.BRIDGES["claude"] = self.url + "/v1"
        self.attempt = self.root / "wf/nodes/dev-a/pass-1"
        (self.attempt / "out").mkdir(parents=True)

    def task(self, prompt):
        return dict(artifactsDir=str(self.attempt), workspaceDir=str(self.attempt / "out"), promptText=prompt, model="claude-haiku-5-5",
                    allowedWritePaths=["a.txt"], offMachine=True)

    def test_a_claude_worker_goes_through_the_bridge_with_its_usage_and_the_need_tool_channel(self):
        outcome = self.adapter.run(self.task("write a.txt"))
        given = json.loads((self.attempt / "reply.txt").read_text())
        self.assertIn("need-tool", given["system"])
        self.assertEqual(outcome["failureClass"], "format_error")   # the stand-in writes no file
        self.assertEqual({k: outcome["usage"][k] for k in ("promptTokens", "cachedTokens", "cacheWriteTokens")}, {"promptTokens": 6000, "cachedTokens": 3000, "cacheWriteTokens": 2000})
        self.assertAlmostEqual(outcome["usage"]["costUsd"], round(ONE_CALL, 6))
        self.assertEqual(self.meter.report()["calls"], 1)

    def test_a_refusal_is_said_and_a_used_up_cap_pauses(self):
        self.assertIn("refusal", self.adapter.run(self.task("REFUSE"))["errorDetail"])
        self.assertEqual(self.adapter.run(self.task("BUDGET"))["failureClass"], "quota_exhausted")


class CommandLineTest(unittest.TestCase):
    def run_bridge(self, *args):
        with tempfile.TemporaryDirectory() as temp:
            return subprocess.run([sys.executable, str(Path(claude_bridge.__file__)), "--ledger", str(Path(temp) / "l.sqlite3"), *args],
                                  capture_output=True, text=True, timeout=60)

    def test_it_does_not_start_without_the_flag(self):
        done = self.run_bridge()
        self.assertEqual(done.returncode, 2)
        self.assertIn("--send-off-machine", done.stderr)

    def test_a_new_budget_needs_a_cap_and_a_call_ceiling(self):
        done = self.run_bridge("--send-off-machine", "--cli", "true")
        self.assertEqual(done.returncode, 2)
        self.assertIn("needs --cap", done.stderr)

    def test_the_budget_can_be_read_without_a_call(self):
        done = self.run_bridge("--budget-status")
        self.assertEqual(done.returncode, 2)
        self.assertIn("start the bridge first", done.stderr)


if __name__ == "__main__":
    unittest.main()
