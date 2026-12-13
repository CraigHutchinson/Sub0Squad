#!/usr/bin/env python3
"""Model-free regression tests for the standalone Codex ledger runner."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import codex_ledger_shootout as runner


FAKE_CODEX = '''
import ast
import json
import os
import sys
import time
import uuid
from pathlib import Path

if sys.argv[1:] == ["--version"]:
    print("codex-cli 0.0.0-fixture")
    raise SystemExit(0)

import ledger_harness
root = Path.cwd()
assert root == Path(sys.argv[sys.argv.index("-C") + 1])
arm = root.parent.name
prompt = sys.argv[-1]
targets = {
    "validate_order_lines": ledger_harness.REF_VALIDATE,
    "PricingEngine.price_order": "".join(
        "    " + line if line.strip() else line
        for line in ledger_harness.REF_PRICE_DEDENTED.splitlines(keepends=True)
    ),
    "build_shipment_manifest": ledger_harness.REF_MANIFEST,
}
target = next(target for target in targets if f"implement only {target.lower()} in ledger.py" in prompt.lower())
thread_id = str(uuid.uuid5(uuid.NAMESPACE_URL, str(root) + target))
print(json.dumps({"type": "thread.started", "thread_id": thread_id}))
markers = root.parent / "arrivals"
markers.mkdir(exist_ok=True)
(markers / target).touch()
deadline = time.monotonic() + 5
while len(list(markers.iterdir())) != 3:
    if time.monotonic() > deadline:
        raise RuntimeError("workers were not concurrent")
    time.sleep(0.01)

if target == "validate_order_lines":
    ledger = root / "ledger.py"
    source = ledger.read_text()
    lines = source.splitlines(keepends=True)
    tree = ast.parse(source)
    functions = {node.name: node for node in tree.body if isinstance(node, ast.FunctionDef)}
    pricing = next(node for node in tree.body if isinstance(node, ast.ClassDef) and node.name == "PricingEngine")
    functions["PricingEngine.price_order"] = next(
        node for node in pricing.body if isinstance(node, ast.FunctionDef) and node.name == "price_order"
    )
    for name in sorted(targets, key=lambda name: functions[name].lineno, reverse=True):
        node = functions[name]
        lines[node.lineno - 1:node.end_lineno] = [targets[name]]
    if "tamper" in root.parent.parent.name and arm == "canvas":
        lines.append("# change outside assigned definitions\\n")
    ledger.write_text("".join(lines))

if arm == "canvas":
    def mcp(tool, arguments, failed=False):
        workspace = {} if "targeted-text" in root.parent.parent.name else {"workspaceRoot": str(root)}
        if "wrong-root" in root.parent.parent.name:
            workspace = {"workspaceRoot": str(root.parent)}
        print(json.dumps({"type": "item.completed", "item": {
            "type": "mcp_tool_call", "server": "canvas", "tool": tool,
            "status": "failed" if failed else "completed", "arguments": {**workspace, **arguments},
            "result": {"content": [{
                "type": "text", "text": "Cannot resolve workspace file" if failed else "fixture receipt",
            }]},
        }}))
    edit_target = target
    if "unrelated" in root.parent.parent.name and target == "validate_order_lines":
        edit_target = "process_order"
    edit = {"file": "ledger.py", "target": edit_target}
    if "retry" in root.parent.parent.name and target == "validate_order_lines":
        mcp("canvas_edit_section", edit, failed=True)
        mcp("canvas_batch", {"ops": [
            {"op": "fold", "files": ["design.md", "ledger.py"]},
            {"op": "edit", **edit},
        ]})
    else:
        mcp("canvas_fold", {"files": ["design.md", "ledger.py"]})
        if target == "PricingEngine.price_order":
            mcp("canvas_edit_section", {"edits": [edit]})
        else:
            mcp("canvas_edit_section", edit)
    if "fallback" in root.parent.parent.name and target == "validate_order_lines":
        print(json.dumps({"type": "item.completed", "item": {"type": "command_execution", "status": "completed"}}))
elif "no-control-tool" not in root.parent.parent.name or target != "validate_order_lines":
    print(json.dumps({"type": "item.completed", "item": {"type": "file_change", "status": "completed"}}))
usage = {
    "input_tokens": 10, "cached_input_tokens": 4, "output_tokens": 7, "reasoning_output_tokens": 2,
    "cache_write_input_tokens": 3,
}
first = {
    "input_tokens": 4, "cached_input_tokens": 2, "output_tokens": 2,
    "reasoning_output_tokens": 1, "cache_write_input_tokens": 1,
}
last = {field: usage[field] - value for field, value in first.items()}
rollout_total = {**usage, "total_tokens": 17}
if "mismatched-rollout" in root.parent.parent.name and arm == "canvas":
    rollout_total["input_tokens"] += 1
def token_count(total, request):
    return {"type": "event_msg", "payload": {"type": "token_count", "rate_limits": "fixture private value", "info": {
        "total_token_usage": total, "last_token_usage": request, "model_context_window": 475000,
    }}}
finished = token_count(rollout_total, last)
if "missing-rollout" not in root.parent.parent.name or arm != "canvas":
    sessions = Path(os.environ["CODEX_HOME"]) / "sessions" / "2026" / "12" / "12"
    sessions.mkdir(parents=True, exist_ok=True)
    rollout = sessions / f"rollout-2026-12-12T12-59-01-{thread_id}.jsonl"
    rollout.write_text("\\n".join(map(json.dumps, [
        {"type": "session_meta", "payload": {"id": thread_id, "instructions": "fixture private value"}},
        token_count(first, first),
        {"type": "event_msg", "payload": {"type": "token_count", "info": None}},
        {"type": "response_item", "payload": {
            "type": "custom_tool_call", "name": "functions.exec", "input": "text(ALL_TOOLS)", "call_id": "fixture-call",
        }},
        {"type": "response_item", "payload": {
            "type": "custom_tool_call_output", "output": "fixture private value", "call_id": "fixture-call",
        }},
        {"type": "event_msg", "payload": {
            "type": "raw_response_completed", "guardian": {}, "response_id": "fixture-review", "token_usage": first,
        }},
        finished,
        finished,
    ])) + "\\n")
if "incomplete" in root.parent.parent.name and arm == "canvas":
    del usage["reasoning_output_tokens"]
print(json.dumps({"type": "turn.completed", "usage": usage}))
print("fixture stderr", file=sys.stderr)
'''


@unittest.skipUnless(os.name == "posix" and sys.version_info >= (3, 11), "fake CLI requires POSIX and Python 3.11")
class CodexLedgerShootoutTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.codex = self.root / "fake codex"
        self.codex.write_text(
            f"#!{sys.executable}\n"
            f"import sys\nsys.path.insert(0, {str(Path(runner.__file__).parent)!r})\n"
            + FAKE_CODEX,
            encoding="utf-8",
        )
        self.codex.chmod(0o700)
        self.mcp = self.root / 'server "with spaces" \\ λ.py'
        self.mcp.touch()
        (self.root / "canvas_script.py").touch()
        self.canvas = self.root / 'canvas "with spaces" \\ λ'
        self.canvas.touch()
        self.canvas.chmod(0o700)

    def run_pair(self, name, *extra_args, environment=None):
        out = self.root / name
        process = subprocess.run(
            [
                sys.executable, runner.__file__, "run", "--out", str(out), "--codex", str(self.codex),
                "--model", "gpt-6.1-terra", "--reasoning-effort", "low", "--mcp-script", str(self.mcp),
                "--canvas-exe", str(self.canvas), "--timeout", "8",
                *extra_args,
            ],
            env={**os.environ, "CODEX_HOME": str(self.root / "fake codex home"), **(environment or {})},
            capture_output=True, text=True, timeout=20, check=False,
        )
        summary = json.loads((out / "result.json").read_text()) if (out / "result.json").exists() else None
        return out, process, summary

    def test_pair_is_concurrent_and_uses_safe_config(self):
        import tomllib

        out, process, summary = self.run_pair("paired")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertTrue(summary["manifest_parity"])
        self.assertTrue(summary["usage_complete"])
        self.assertTrue(summary["canvas_tool_trace_complete"])
        self.assertTrue(summary["request_usage_complete"])
        self.assertEqual(summary["peak_request_input_tokens"], 6)
        self.assertNotIn("fixture private value", json.dumps(summary))
        provenance = json.loads((out / "provenance.json").read_text())
        self.assertEqual(provenance["codex_version"], "codex-cli 0.0.0-fixture")
        self.assertEqual(provenance["workspace_sources"]["control"], provenance["workspace_sources"]["canvas"])
        self.assertIsNone(provenance["provider_attested_model"])
        self.assertEqual(provenance["approval_mode"], "approve-for-me")
        self.assertIsNone(provenance["independent_approval_review_tokens_included"])
        self.assertEqual(provenance["sources"]["canvas_script"]["sha256"], runner.sha256(self.root / "canvas_script.py"))
        prompts = {}
        for arm in runner.ARMS:
            self.assertEqual(summary["arms"][arm]["usage"], {
                "input_tokens": 30, "cached_input_tokens": 12, "output_tokens": 21,
                "reasoning_output_tokens": 6, "cache_write_input_tokens": 9, "complete": True,
            })
            for worker, _ in runner.TASKS:
                logs = out / arm / worker
                argv = json.loads((logs / "argv.json").read_text())
                prompt = (logs / "prompt.txt").read_text()
                self.assertEqual(prompt, argv[-1])
                self.assertEqual(argv[-2], "--")
                self.assertNotIn("--ephemeral", argv)
                self.assertIn("--ignore-user-config", argv)
                self.assertIn("--approve-for-me", argv)
                self.assertNotIn("-s", argv)
                self.assertEqual(argv[argv.index("-m") + 1], "gpt-6.1-terra")
                self.assertEqual((logs / "stderr.txt").read_text(), "fixture stderr\n")
                request_usage = json.loads((logs / "result.json").read_text())["request_usage"]
                self.assertTrue(request_usage["complete"])
                self.assertEqual(request_usage["model_context_window"], 475000)
                wrapper = request_usage["wrapper_metrics"]
                self.assertEqual(wrapper["calls"][0]["category"], "discovery")
                self.assertEqual(wrapper["calls"][0]["visible_text_bytes"], len("fixture private value"))
                self.assertEqual(wrapper["reviewer_usage"]["observed_totals"]["input_tokens"], 4)
                self.assertEqual([entry["last_token_usage"]["input_tokens"] for entry in request_usage["requests"]], [4, 6])
                prompts[arm] = prompt.replace(str(out / arm / "workspace"), "WORKSPACE")
                configs = [argv[index + 1] for index, value in enumerate(argv) if value == "-c"]
                config = tomllib.loads("\n".join(configs))
                self.assertEqual(config["model_reasoning_effort"], "low")
                if arm == "control":
                    self.assertNotIn("mcp_servers", config)
                else:
                    mcp = config["mcp_servers"]["canvas"]
                    self.assertEqual(mcp["command"], sys.executable)
                    self.assertEqual(mcp["args"], [str(self.mcp)])
                    self.assertEqual(mcp["env"]["SUB0CANVAS_EXE"], str(self.canvas))
        self.assertEqual(
            prompts["control"].split("Use ordinary file")[0],
            prompts["canvas"].split("Use only the canvas")[0],
        )
        _, existing, _ = self.run_pair("paired")
        self.assertEqual(existing.returncode, 2)
        self.assertIn("output already exists", existing.stderr)

    def test_rejects_unassigned_changes_and_flags_canvas_fallback(self):
        _, process, summary = self.run_pair("tamper-fallback")
        self.assertEqual(process.returncode, 1, process.stdout + process.stderr)
        self.assertEqual(
            summary["arms"]["canvas"]["ledger_verdict"]["verification_skipped"],
            "workspace integrity check failed",
        )
        self.assertFalse(summary["ledger_pair_passed"])
        self.assertFalse(summary["canvas_tool_trace_complete"])
        self.assertEqual(summary["arms"]["canvas"]["native_tool_workers"], ["validate"])
        self.assertEqual(summary["arms"]["canvas"]["protected_changes"], ["ledger.py: outside assigned definitions"])

    def test_verified_pair_with_incomplete_usage_exits_nonzero(self):
        _, process, summary = self.run_pair("incomplete")
        self.assertEqual(process.returncode, 1, process.stdout + process.stderr)
        self.assertTrue(summary["ledger_pair_passed"])
        self.assertTrue(summary["canvas_tool_trace_complete"])
        self.assertFalse(summary["usage_complete"])
        self.assertIsNone(summary["arms"]["canvas"]["usage"]["reasoning_output_tokens"])
        self.assertEqual(summary["arms"]["canvas"]["usage"]["input_tokens"], 30)

    def test_batch_attribution_survives_a_failed_retry(self):
        out, process, summary = self.run_pair("retry")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertTrue(summary["canvas_tool_trace_complete"])
        self.assertFalse(summary["zero_mcp_failures"])
        mcp = summary["mcp"]["canvas"]
        self.assertEqual((mcp["calls"], mcp["passes"], mcp["fails"]), (6, 5, 1))
        self.assertEqual(mcp["failDetails"][0]["worker"], "validate")
        self.assertTrue(mcp["failDetails"][0]["id"].startswith("F03-"))
        report = subprocess.run(
            [sys.executable, runner.__file__, "mcp-report", str(out)],
            capture_output=True, text=True, check=True,
        )
        self.assertEqual(json.loads(report.stdout), summary["mcp"])
        canvas = summary["arms"]["canvas"]
        self.assertEqual(canvas["mcp_failure_workers"], ["validate"])
        self.assertEqual(canvas["canvas_attribution"]["validate"], {
            "read_lines": [3], "assigned_edit_lines": [3], "unattributed_write_lines": [],
        })
        call = canvas["workers"][0]["mcp_calls"][1]
        self.assertEqual(call["arguments"]["workspaceRoot"], str(out / "canvas" / "workspace"))

    def test_rejects_unrelated_canvas_edit_and_missing_control_tool(self):
        _, process, summary = self.run_pair("unrelated-no-control-tool")
        self.assertEqual(process.returncode, 1, process.stdout + process.stderr)
        self.assertTrue(summary["ledger_pair_passed"])
        self.assertFalse(summary["canvas_tool_trace_complete"])
        self.assertEqual(summary["arms"]["control"]["successful_native_workers"], ["price", "manifest"])
        audit = summary["arms"]["canvas"]["canvas_attribution"]["validate"]
        self.assertEqual(audit["assigned_edit_lines"], [])
        self.assertEqual(audit["unattributed_write_lines"], [3])

    def test_missing_or_mismatched_request_usage_preserves_verdict(self):
        for mode, expected in (
            ("missing-rollout", "missing_or_ambiguous_rollout"),
            ("mismatched-rollout", "turn_rollout_usage_mismatch"),
        ):
            with self.subTest(mode=mode):
                _, process, summary = self.run_pair(mode)
                self.assertEqual(process.returncode, 1, process.stdout + process.stderr)
                self.assertTrue(summary["ledger_pair_passed"])
                self.assertTrue(summary["canvas_tool_trace_complete"])
                self.assertTrue(summary["turn_usage_complete"])
                self.assertFalse(summary["request_usage_complete"])
                self.assertIsNone(summary["peak_request_input_tokens"])
                diagnostic = summary["arms"]["canvas"]["workers"][0]["request_usage"]["diagnostics"][0]
                self.assertEqual(diagnostic["kind"], expected)

    def test_reuses_control_for_compact_canvas_with_historical_paths_and_usage(self):
        original, process, first = self.run_pair("original")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        out, process, reused = self.run_pair(
            "compact", "--canvas-profile", "compact", "--compact-mcp-responses",
        )
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertFalse((out / "control" / "arrivals").exists())
        self.assertFalse((out / runner.CONTROL_MANIFEST).exists())
        self.assertEqual(reused["control_baseline"], {
            "mode": "reused",
            "source_run": str(original),
            "source_workspace": str(original / "control" / "workspace"),
            "artifact_source_run": str(original),
            "fingerprint": first["control_baseline"]["fingerprint"],
            "source_control_wall_seconds": first["arms"]["control"]["wall_seconds"],
            "current_run_control_wall_seconds": None,
        })
        self.assertEqual(reused["arms"]["control"], first["arms"]["control"])
        self.assertEqual(reused["newly_executed_arms"], ["canvas"])
        self.assertEqual(reused["current_run_turn_usage"]["input_tokens"], 30)
        self.assertEqual(reused["current_run_arm_wall_seconds"], {"canvas": reused["arms"]["canvas"]["wall_seconds"]})
        self.assertEqual(first["current_run_turn_usage"]["input_tokens"], 60)
        self.assertEqual(reused["canvas_profile"], "compact")
        self.assertTrue(json.loads((out / "provenance.json").read_text())["compact_mcp_responses"])
        self.assertIn(
            'mcp_servers.canvas.env.SUB0CANVAS_MCP_COMPACT_RESPONSES="1"',
            json.loads((out / "canvas" / "price" / "argv.json").read_text()),
        )
        self.assertIn("result.content", (out / "canvas" / "price" / "prompt.txt").read_text())
        self.assertNotIn("result.content", (original / "canvas" / "price" / "prompt.txt").read_text())
        for file in ("prompt.txt", "argv.json", "stdout.jsonl"):
            artifact = Path("control") / "validate" / file
            self.assertEqual((original / artifact).read_bytes(), (out / artifact).read_bytes())

    def test_targeted_text_uses_configured_root_and_rejects_other_roots(self):
        out, process, result = self.run_pair("targeted-text", "--canvas-profile", "targeted-text")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertTrue(result["canvas_tool_trace_complete"])
        artifact = out / "canvas" / "price"
        prompt = (artifact / "prompt.txt").read_text()
        self.assertIn('"*#PricingEngine.price_order"', prompt)
        self.assertNotIn("workspaceRoot", prompt)
        argv = json.loads((artifact / "argv.json").read_text())
        self.assertIn('mcp_servers.canvas.env.SUB0CANVAS_MCP_COMPACT_RESPONSES="text"', argv)
        self.assertIn(f'mcp_servers.canvas.env.SUB0CANVAS_WORKSPACE="{out / "canvas" / "workspace"}"', argv)
        _, process, result = self.run_pair("targeted-text-wrong-root", "--canvas-profile", "targeted-text")
        self.assertEqual(process.returncode, 1, process.stdout + process.stderr)
        self.assertFalse(result["canvas_tool_trace_complete"])

    def test_forced_fresh_environment_change_and_corruption_reject_reuse(self):
        original, process, initial = self.run_pair("original")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        forced, process, fresh = self.run_pair("forced", "--fresh-control")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertEqual(fresh["control_baseline"]["mode"], "fresh")
        self.assertEqual(initial["control_baseline"]["fingerprint"], fresh["control_baseline"]["fingerprint"])
        _, process, environment = self.run_pair(
            "changed", environment={"OPENAI_BASE_URL": "https://fake.invalid/new-provider"},
        )
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertEqual(environment["control_baseline"]["mode"], "fresh")
        self.assertNotEqual(initial["control_baseline"]["fingerprint"], environment["control_baseline"]["fingerprint"])
        for source in (original, forced):
            (source / "control" / "validate" / "stdout.jsonl").write_text("damaged evidence")
        _, process, repaired = self.run_pair("repaired")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertEqual(repaired["control_baseline"]["mode"], "fresh")
        self.assertEqual(repaired["newly_executed_arms"], ["control", "canvas"])

    def test_legacy_control_is_ineligible_without_source_environment(self):
        legacy, process, _ = self.run_pair("legacy")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        (legacy / runner.CONTROL_MANIFEST).unlink()
        _, process, fresh = self.run_pair("following-legacy")
        self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
        self.assertEqual(fresh["control_baseline"]["mode"], "fresh")

    def test_parser_preserves_missing_counts_and_reports_errors(self):
        path = self.root / "stdout.jsonl"
        events = [
            {"type": "turn.completed", "usage": {
                "input_tokens": 16, "cached_input_tokens": 6, "output_tokens": 10, "reasoning_output_tokens": 0,
            }},
            {"type": "turn.completed", "usage": {
                "input_tokens": 12, "cached_input_tokens": False, "output_tokens": 4,
            }},
            {"type": "turn.failed", "error": {"message": "fixture failure"}},
            {"type": "error", "message": "fixture error"},
        ]
        path.write_text("\n".join(map(json.dumps, events)) + "\ninvalid JSON\n", encoding="utf-8")
        result = runner.summarize_usage(path)
        self.assertEqual(result["totals"], {
            "input_tokens": 28, "cached_input_tokens": None, "output_tokens": 14,
            "reasoning_output_tokens": None, "cache_write_input_tokens": None, "complete": False,
        })
        self.assertEqual(result["turns"][0]["reasoning_output_tokens"], 0)
        self.assertFalse(result["event_stream_ok"])
        self.assertEqual([entry["kind"] for entry in result["diagnostics"]], [
            "missing_or_invalid_usage", "missing_or_invalid_usage", "turn.failed", "error", "invalid_json",
        ])
        path.write_text('{"type":"thread.started"}\n', encoding="utf-8")
        empty = runner.summarize_usage(path)
        self.assertFalse(empty["event_stream_ok"])
        self.assertFalse(empty["totals"]["complete"])
        self.assertTrue(all(empty["totals"][field] is None for field in runner.USAGE_FIELDS))
        path.write_text(json.dumps({"type": "turn.completed", "usage": {
            "input_tokens": 2, "cached_input_tokens": 3, "output_tokens": 2, "reasoning_output_tokens": 0,
        }}) + "\n", encoding="utf-8")
        inconsistent = runner.summarize_usage(path)
        self.assertFalse(inconsistent["totals"]["complete"])
        self.assertIsNone(inconsistent["totals"]["cached_input_tokens"])
        self.assertEqual(inconsistent["diagnostics"][0]["kind"], "cached_input_exceeds_input")


if __name__ == "__main__":
    unittest.main()
