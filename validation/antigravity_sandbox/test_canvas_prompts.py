#!/usr/bin/env python3
"""Unit and live-prefold tests for modular cross-engine canvas_prompts.py."""

from __future__ import annotations

import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import canvas_prompts
import codex_ledger_shootout


def _legacy_codex_prompt(arm: str, root: Path, worker: str, target: str, canvas_profile: str) -> str:
    server_workspace = arm == "canvas" and canvas_profile == "targeted-text"
    tool_instruction = "Use ordinary file reading and editing tools."
    if arm == "canvas":
        tool_instruction = "Use only the canvas MCP tools to read and edit task files. "
        if server_workspace:
            tool_instruction += f"Use actor {worker}. The server is configured with this fixture's workspace."
        else:
            tool_instruction += f"Always pass workspaceRoot explicitly and use a distinct actor {worker}."
        if canvas_profile == "compact":
            tool_instruction += (
                " Discover only the Canvas tools you need by name. Read the relevant design heading and code "
                "section, using declarative batch reads when useful. When displaying a read result through a tool "
                "wrapper, emit only the text from result.content instead of the full response or structuredContent. "
                "Show the edit receipt or any error detail so you can verify the result."
            )
        elif canvas_profile in ("targeted", "targeted-text"):
            workspace_args = {} if server_workspace else {"workspaceRoot": str(root)}
            read_args = {
                **workspace_args,
                "actor": worker,
                "files": ["design.md", "ledger.py"],
                "open": [f"*#{target}"] if server_workspace else [f"design.md#{target}", f"ledger.py#{target}"],
                "level": "context",
                "isolated": True,
            }
            edit_args = {**workspace_args, "actor": worker, "file": "ledger.py", "target": target}
            tool_instruction += (
                " Start with one targeted read. In Codex's tool wrapper, call the already named tool directly "
                "without printing or searching the tool catalogue first. Use this call:\n"
                f"const r = await tools.mcp__canvas__canvas_fold({json.dumps(read_args)}); "
                "for (const item of r.content) if (item.type === 'text') text(item.text);\n"
                "After reading the contract, call tools.mcp__canvas__canvas_edit_section with "
                f"{json.dumps(edit_args)} and a content string containing the complete replacement definition. "
                "Print the text receipt. If the read or edit fails, inspect the error and recover as needed."
            )
    assignment = f"Implement only {target}" if server_workspace else f"In workspace {root}, implement only {target}"
    return (
        "You are one of three concurrent workers on an order ledger task. "
        f"{assignment} in ledger.py according to design.md, "
        "preserving all other code. Other workers are editing the other two functions in "
        "the same file. Do not modify their sections, test_ledger.py, design.md, or ledger_base.py. "
        "Do not run tests while the other workers are active. Work yourself without delegation. "
        "Do not inspect the reference harness or the other arm. "
        + tool_instruction
    )


class TestCanvasPrompts(unittest.TestCase):
    def test_codex_prompt_byte_parity(self) -> None:
        root = Path("/tmp/example-workspace")
        for arm in ("control", "canvas"):
            for prof in ("neutral", "compact", "targeted", "targeted-text"):
                with self.subTest(arm=arm, profile=prof):
                    expected = _legacy_codex_prompt(arm, root, "price", "PricingEngine.price_order", prof)
                    actual = codex_ledger_shootout.render_prompt(arm, root, "price", "PricingEngine.price_order", prof)
                    self.assertEqual(actual, expected)

    def test_cross_engine_and_prefold_rendering(self) -> None:
        root = Path("/tmp/example-workspace")
        for engine in canvas_prompts.SUPPORTED_ENGINES:
            for profile in canvas_prompts.SUPPORTED_PROFILES:
                with self.subTest(engine=engine, profile=profile):
                    kw = {"prefold_text": "=== design.md ===\n49| ## fn"} if profile == "prefold" else {}
                    out = canvas_prompts.render_canvas_prompt(
                        engine, "canvas", root, "w1", "validate_order_lines", profile=profile, **kw
                    )
                    self.assertIn("validate_order_lines", out)
                    if profile == "prefold":
                        self.assertIn("<prefolded-canvas>", out)
                        self.assertIn("49| ## fn", out)
        with self.assertRaises(ValueError):
            canvas_prompts.render_canvas_prompt("antigravity", "canvas", root, "w1", "fn", profile="prefold")

    def test_matrix_codex_argv(self):
        import collection_064 as matrix
        import run_064
        for cfg in matrix.configurations():
            cfg.codex = Path("codex")
            cfg.mcp_script = Path("server.py")
            cfg.canvas_exe = Path("canvas")
            run_064.configure_codex(cfg)
            command = codex_ledger_shootout.command(cfg, "canvas", Path("/task"), "synthetic")
            mode = "0" if cfg.canvas_profile == "neutral" else "text"
            self.assertIn("mcp_servers.canvas.env.SUB0CANVAS_MCP_COMPACT_RESPONSES=" + json.dumps(mode), command)

    def test_codex_transcript_is_required_and_redacted(self):
        import matrix_state
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"stdout.jsonl"
            event = {"type": "item.completed", "item": {"type": "command_execution",
                     "command": "private", "aggregated_output": "private", "exit_code": 0}}
            path.write_text(json.dumps(event) + "\n")
            with self.assertRaises(RuntimeError):
                matrix_state.codex_events(path)
            path.write_text(path.read_text() + json.dumps({"type": "turn.completed"}) + "\n")
            self.assertNotIn("private", json.dumps(matrix_state.codex_events(path)))

    def test_first_pass_previews(self):
        from unittest.mock import patch
        import collection_064 as suite

        def fold(root, files, targets, **kwargs):
            self.assertTrue(all((root / name).is_file() for name in files))
            return {"text": targets[0], "bytes": len(targets[0])}

        with tempfile.TemporaryDirectory() as tmp, patch.object(canvas_prompts, "build_isolated_prefold", fold):
            directory = Path(tmp) / "preview"
            plans = suite.prepare(directory, Path("mock"), Path("mock"))
            self.assertEqual(len(plans), 32)
            for model in suite.MODELS:
                cells = [p for p in plans if p["model"] == model]
                self.assertEqual(len({p["pair"] for p in cells}), 16)
                self.assertEqual(sum(len(p["workers"]) for p in cells), 50)
            for cell in plans:
                self.assertEqual(cell["repeat"], 1)
                for task in cell["workers"]:
                    path = directory / cell["preview"] / (task["worker"] + ".json")
                    preview = json.loads(path.read_text())
                    self.assertNotIn(tmp, json.dumps(preview["qwen"]))
                    for arm in ("control", "canvas"):
                        for prompt in (preview["codex"][arm], preview["qwen"][arm]["messages"][0]["content"]):
                            self.assertIn(task["file"], prompt)
                            self.assertIn(task["target"], prompt)
                            self.assertIn(task["design"], prompt)
                    if cell["profile"] == "targeted-text":
                        self.assertIn(json.dumps([task["design"], task["file"]]), preview["codex"]["canvas"])

    def test_live_isolated_prefold_wildcard_and_doc_claim_filter(self) -> None:
        try:
            mcp_script, canvas_exe = canvas_prompts._discover_sub0canvas_paths()
        except FileNotFoundError as exc:
            self.skipTest(str(exc))

        with tempfile.TemporaryDirectory(prefix="s0q-prefold-test-") as tmp:
            ws = Path(tmp)
            (ws / "design.md").write_text(
                "# Spec\n\n" + "\n".join(f"filler line {i}" for i in range(25)) + "\n\n## validate_order_lines\nSpec body.\n",
                encoding="utf-8",
            )
            (ws / "ledger.py").write_text(
                "def helper():\n    return 0\n\ndef validate_order_lines():\n    return []\n",
                encoding="utf-8",
            )
            unclaimed = canvas_prompts.build_isolated_prefold(
                ws,
                ["design.md", "ledger.py"],
                ["*#validate_order_lines"],
                "w1",
                mcp_script=mcp_script,
                canvas_exe=canvas_exe,
            )
            self.assertIn("Spec body.", unclaimed["text"])
            self.assertIn("def validate_order_lines():", unclaimed["text"])
            self.assertIn("... (28 lines folded)", unclaimed["text"])
            self.assertIn("... (3 lines folded)", unclaimed["text"])
            self.assertNotIn("# active-claims:", unclaimed["text"])

            res = canvas_prompts.build_isolated_prefold(
                ws,
                ["design.md", "ledger.py"],
                ["*#validate_order_lines"],
                "w1",
                claim=True,
                mcp_script=mcp_script,
                canvas_exe=canvas_exe,
            )
            txt = res["text"]
            self.assertIn("# active-claims: ledger.py#validate_order_lines (w1)", txt)
            self.assertNotIn("design.md#validate_order_lines", txt)
            self.assertGreater(res["bytes"], 100)


if __name__ == "__main__":
    unittest.main(verbosity=2)
