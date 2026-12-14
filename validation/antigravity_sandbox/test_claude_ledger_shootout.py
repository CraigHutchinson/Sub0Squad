#!/usr/bin/env python3
"""Model-free checks of the Claude runner's stream parser and command construction."""

from __future__ import annotations

import argparse
import json
import tempfile
import unittest
from pathlib import Path

import claude_ledger_shootout as runner
import scale_scenario


def stream(*events: dict) -> Path:
    path = Path(tempfile.mkdtemp()) / "stdout.jsonl"
    path.write_text("\n".join(json.dumps(e) for e in events) + "\n", encoding="utf-8")
    return path


def assistant(mid: str, usage: dict, *blocks: dict) -> dict:
    return {"type": "assistant", "message": {"id": mid, "usage": usage, "content": list(blocks)}}


class SummarizeStream(unittest.TestCase):
    def test_final_totals_come_from_result_and_peak_from_requests(self) -> None:
        use = {"input_tokens": 2, "cache_creation_input_tokens": 1000, "cache_read_input_tokens": 500, "output_tokens": 1}
        path = stream(
            {"type": "system", "subtype": "init", "session_id": "s"},
            assistant("m1", use, {"type": "tool_use", "id": "t1", "name": "mcp__sub0canvas__canvas_fold", "input": {}}),
            assistant("m1", use, {"type": "text", "text": "x"}),  # repeated block of the same message
            {"type": "user", "message": {"content": [{"type": "tool_result", "tool_use_id": "t1", "is_error": True}]}},
            assistant("m2", {**use, "cache_read_input_tokens": 1500}),
            {"type": "result", "subtype": "success", "is_error": False, "num_turns": 3, "total_cost_usd": 0.01,
             "usage": {"input_tokens": 4, "cache_creation_input_tokens": 1000, "cache_read_input_tokens": 2000, "output_tokens": 77}},
        )
        got = runner.summarize_stream(path)
        self.assertEqual(got["requests"], 2)
        self.assertEqual(got["output_tokens"], 77)
        self.assertEqual(got["input_tokens"], 3004)
        self.assertEqual(got["peak_request_input_tokens"], 2502)
        self.assertEqual((got["tool_calls"], got["tool_failures"], got["mcp_calls"], got["native_calls"]), (1, 1, 1, 0))
        self.assertTrue(got["complete"])

    def test_missing_result_is_incomplete(self) -> None:
        self.assertFalse(runner.summarize_stream(stream({"type": "system", "subtype": "init"}))["complete"])


class Command(unittest.TestCase):
    def args(self) -> argparse.Namespace:
        return argparse.Namespace(claude="claude", model="m", effort="low")

    def test_control_has_only_read_and_edit(self) -> None:
        argv = runner.command(self.args(), "control", None, "p")
        self.assertEqual(argv[argv.index("--tools") + 1], "Read,Edit")
        self.assertIn("--strict-mcp-config", argv)
        self.assertNotIn("--mcp-config", argv)

    def test_canvas_has_no_builtin_tool(self) -> None:
        argv = runner.command(self.args(), "canvas", Path("c.json"), "p")
        self.assertEqual(argv[argv.index("--tools") + 1], "")
        self.assertIn("--mcp-config", argv)


class ScaleScenario(unittest.TestCase):
    def args(self, profile: str) -> argparse.Namespace:
        return argparse.Namespace(scenario="scale", canvas_profile=profile, fixture=scale_scenario.generate(2, 5))

    def test_one_worker_per_target_and_prompts_name_the_target_file(self) -> None:
        for profile in ("neutral", "targeted-text"):
            args = self.args(profile)
            work = runner.tasks(args)
            self.assertEqual(len(work), scale_scenario.TARGET_COUNT)
            for arm in ("control", "canvas"):
                for worker, target in work:
                    info = next(t for t in args.fixture["targets"] if t["name"] == target)
                    prompt = runner.render_prompt(args, arm, Path("/w"), worker, target)
                    self.assertIn(target, prompt)
                    self.assertIn(info["file"], prompt)

    def test_selftest_of_the_generator_passes(self) -> None:
        self.assertEqual(scale_scenario.selftest(), 0)


if __name__ == "__main__":
    unittest.main()
