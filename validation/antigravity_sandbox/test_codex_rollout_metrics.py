#!/usr/bin/env python3
"""Model-free checks for privacy-preserving Codex rollout metrics."""

import json
import tempfile
import unittest
from pathlib import Path

from codex_rollout_metrics import extract_rollout_metrics


class RolloutTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name) / "rollout.jsonl"

    def extract(self, records, thread="known"):
        self.path.write_text("\n".join(json.dumps(x) for x in records), encoding="utf-8")
        return extract_rollout_metrics(self.path, thread)

    def test_detects_wrappers_duplication_and_deduplicates_review_usage(self):
        private = "secret-é"
        result = {"content": [{"type": "text", "text": private}], "structuredContent": {"rendered": private}}
        records = [
            {"type": "session_meta", "payload": {"id": "known", "private": private}},
            {"type": "token_usage_record", "payload": {"model": "model-v1"}},
            {"type": "response_item", "payload": {"type": "custom_tool_call", "call_id": "x", "name": "exec", "input": "text(ALL_TOOLS)"}},
            {"type": "response_item", "payload": {"type": "custom_tool_call_output", "call_id": "x", "output": [{"text": private}]}},
            {"type": "response_item", "payload": {"type": "custom_tool_call", "call_id": "y", "name": "exec", "input": "tools.mcp__canvas__fold()"}},
            {"type": "response_item", "payload": {"type": "custom_tool_call_output", "call_id": "y", "output": [{"text": json.dumps(result)}]}},
            {"type": "response_item", "payload": {"type": "custom_tool_call", "call_id": "z", "name": "exec", "input": "tools.exec_command({})"}},
            {"type": "response_item", "payload": {"type": "custom_tool_call_output", "call_id": "z", "output": [{"text": "ok"}]}},
        ]
        review = {"type": "event_msg", "payload": {"type": "raw_response_completed", "response_id": "r", "guardian": {"model": "review"}, "token_usage": {"input_tokens": 10, "cached_input_tokens": 2, "output_tokens": 4, "reasoning_output_tokens": 1}}}
        metrics = self.extract(records + [review, review])
        self.assertEqual([x["category"] for x in metrics["calls"]], ["discovery", "mcp", "command"])
        self.assertEqual(metrics["calls"][1]["mcp_duplicate_rendered_text_bytes"], len(private.encode()))
        self.assertEqual(metrics["reviewer_usage"]["observed_request_count"], 1)
        self.assertEqual(metrics["reviewer_usage"]["observed_totals"]["input_tokens"], 10)
        self.assertNotIn(private, json.dumps(metrics))
        self.assertEqual(metrics["recorded_models"], ["model-v1"])

    def test_absent_reviewer_usage_is_unknown(self):
        metrics = self.extract([{"type": "session_meta", "payload": {"id": "known"}}])
        self.assertIsNone(metrics["reviewer_usage"]["observed_totals"])
        self.assertFalse(metrics["reviewer_usage"]["completeness_known"])

    def test_rejects_wrong_or_ambiguous_session(self):
        with self.assertRaises(ValueError):
            self.extract([{"type": "session_meta", "payload": {"id": "wrong"}}])
        with self.assertRaises(ValueError):
            self.extract([{"type": "session_meta", "payload": {"id": "known"}}] * 2)


if __name__ == "__main__":
    unittest.main()
