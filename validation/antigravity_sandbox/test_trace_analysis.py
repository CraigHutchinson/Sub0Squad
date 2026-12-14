#!/usr/bin/env python3
"""Model-free checks of the tool-call analysis and the spot-check gates."""

from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

import shootout_spot
import trace_analysis


def stream(*steps: tuple[str, dict, str, bool]) -> Path:
    """One assistant request per step: (tool, input, result text, is_error)."""
    events = []
    for n, (tool, args, result, error) in enumerate(steps):
        usage = {"input_tokens": 1, "cache_creation_input_tokens": 0, "cache_read_input_tokens": 1000 + n}
        events.append({"type": "assistant", "message": {"id": f"m{n}", "usage": usage, "content": [{"type": "tool_use", "id": f"t{n}", "name": tool, "input": args}]}})
        events.append({"type": "user", "message": {"content": [{"type": "tool_result", "tool_use_id": f"t{n}", "content": result, "is_error": error}]}})
    path = Path(tempfile.mkdtemp()) / "stdout.jsonl"
    path.write_text("\n".join(json.dumps(e) for e in events) + "\n", encoding="utf-8")
    return path


FOLD = "mcp__sub0canvas__canvas_fold"
EDIT = "mcp__sub0canvas__canvas_edit_section"


class Waste(unittest.TestCase):
    def kinds(self, *steps) -> list[list[str]]:
        return [c["waste"] for c in trace_analysis.analyse(stream(*steps))["calls"]]

    def test_an_outline_fold_followed_by_a_section_read_is_wasted(self) -> None:
        got = self.kinds((FOLD, {"files": ["a.py"]}, "outline", False), (FOLD, {"files": ["a.py"], "open": ["*#f"]}, "body", False), (EDIT, {"file": "a.py"}, "ok", False))
        self.assertEqual(got, [["outline"], [], []])

    def test_a_lone_outline_is_not_wasted(self) -> None:
        self.assertEqual(self.kinds((FOLD, {"files": ["a.py"]}, "outline", False), (EDIT, {"file": "a.py"}, "ok", False)), [[], []])

    def test_errors_repeats_and_reads_after_the_last_edit(self) -> None:
        got = self.kinds(("Read", {"file_path": "a"}, "x", False), ("Read", {"file_path": "a"}, "x", False), ("Edit", {"file_path": "a"}, "ok", True), ("Read", {"file_path": "b"}, "y", False))
        self.assertEqual(got, [[], ["repeat", "reread"], ["error"], ["postedit"]])

    def test_zooming_different_targets_of_one_file_is_not_a_reread(self) -> None:
        zoom = "mcp__sub0canvas__canvas_zoom"
        self.assertEqual(self.kinds((zoom, {"file": "a", "target": "f"}, "x", False), (zoom, {"file": "a", "target": "g"}, "y", False), (EDIT, {}, "ok", False)), [[], [], []])


class Summary(unittest.TestCase):
    def test_totals_in_store_units(self) -> None:
        worker = trace_analysis.analyse(stream(("Read", {"file_path": "a"}, "12345", False), ("Edit", {"file_path": "a"}, "ok", False)))
        got = trace_analysis.summarise([worker, worker])
        self.assertEqual((got["calls_by_tool"], got["result_chars"], got["first_request_input"], got["wasted_calls"]), ("Edit:2;Read:2", 14, 1001, 0))


def arm(id_: str, role: str, **cols) -> dict:
    row = {c: None for c in shootout_spot.store.COLUMNS}
    row.update(id=id_, role=role, validity="valid", scenario="s", layout="l", profile="p", workers=3, tests_passed=True, wasted_calls=0)
    row.update(cols)
    return row


class Gates(unittest.TestCase):
    def cell(self, canvas: dict) -> dict:
        control = arm("c", "control", tool_calls=9, requests=9, input_total=100, input_uncached=50, cost_usd=1.0, turn1_input=4000, result_chars=1000)
        base = dict(control_ref="c", tool_calls=9, requests=9, input_total=90, input_uncached=40, cost_usd=0.9, turn1_input=4500, result_chars=900)
        return shootout_spot.evaluate([control, arm("a", "canvas", **{**base, **canvas})], [])[("s", "l", "", "p")]

    def test_a_cheaper_cleaner_arm_passes_every_gate(self) -> None:
        self.assertTrue(all(self.cell({})["gates"].values()))

    def test_each_gate_trips_on_its_own_signal(self) -> None:
        for column, value, gate in (("input_total", 120, "input"), ("cost_usd", 1.5, "cost"), ("requests", 12, "requests"), ("tool_calls", 12, "calls"),
                                    ("turn1_input", 6000, "floor"), ("result_chars", 2000, "results"), ("wasted_calls", 1, "waste"), ("tests_passed", False, "oracle")):
            gates = self.cell({column: value})["gates"]
            self.assertFalse(gates[gate], gate)
            self.assertEqual([g for g, ok in gates.items() if not ok], [gate], gate)


if __name__ == "__main__":
    unittest.main()
