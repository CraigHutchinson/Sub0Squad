#!/usr/bin/env python3
"""test_element_run: the element-run harness (scripts/element_run.py) proved without a model.

Every run here is a dry run on the mock engine, a run against a fake engine of its own on loopback, or a refusal before anything starts. SUB0SQUAD_EXE names the program under test (ctest sets it).
"""
import csv
import http.server
import json
import os
import stat
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import element_run as er  # noqa: E402

EXE = Path(os.environ.get("SUB0SQUAD_EXE", er.REPO / "out" / "build" / "dev" / "sub0squad"))
DOC = er.REPO / "docs" / "proving" / "qwen-element-tests.md"
PLAN_REPLY = er.REPO / "tests" / "data" / "plans" / "planner-wordcount.json"


def run(*argv):
    """main() with its output kept: (exit code, directory of the record or None)."""
    return er.main([str(a) for a in argv])


class Pure(unittest.TestCase):
    def test_caps_name_the_first_one_passed(self):
        caps = dict(tokens=100, cost=0.01, wall=60, stall=30)
        self.assertEqual(er.over_cap(dict(tokens=50, cost=0.001), caps, 10), "")
        self.assertIn("tokens", er.over_cap(dict(tokens=101, cost=0.001), caps, 10))
        self.assertIn("cost", er.over_cap(dict(tokens=50, cost=0.02), caps, 10))
        self.assertIn("wall", er.over_cap(dict(tokens=50, cost=0.001), caps, 61))
        self.assertEqual(er.over_cap(dict(tokens=1e9, cost=9), dict(tokens=0, cost=0, wall=0, stall=0), 1e9), "")   # a cap of 0 is off

    def test_a_run_that_stops_moving_is_noticed(self):
        p = er.Progress(30)
        self.assertTrue(p.seen((1, 0), 0))
        self.assertTrue(p.seen((1, 0), 29))
        self.assertFalse(p.seen((1, 0), 31))
        self.assertTrue(p.seen((2, 0), 32))      # it moved: the clock starts again
        self.assertTrue(er.Progress(0).seen((1,), 0) and er.Progress(0).seen((1,), 10**6))   # off

    def test_cost_is_the_model_cards_list_price(self):
        self.assertAlmostEqual(er.usd(1_000_000, 0), 0.06)
        self.assertAlmostEqual(er.usd(1_000_000, 1_000_000, cached=1_000_000), 0.003 + 0.36)

    def test_the_recipe_and_the_harness_agree_on_every_element_and_cap(self):
        text = DOC.read_text()
        for key, el in er.ELEMENTS.items():
            self.assertIn(f"## {key}", text, f"{key} has no section in the recipe")
            if el["kind"] == "blocked":
                self.assertIn("BLOCKED", text)
                continue
            for cap, value in el["caps"].items():
                self.assertIn(f"{value}", text, f"{key}: cap {cap}={value} is not in the recipe")
        self.assertIn("session-scoped", text)

    def test_a_hosted_run_needs_its_bridge_and_a_dry_run_does_not(self):
        hosted = type("A", (), dict(dry_run=False, bridge_port=1))()
        with self.assertRaises(er.Refused):
            er.refuse_unless_bridge(hosted, er.ELEMENTS["E1"])
        er.refuse_unless_bridge(type("A", (), dict(dry_run=True, bridge_port=1))(), er.ELEMENTS["E1"])
        er.refuse_unless_bridge(hosted, er.ELEMENTS["E6"])   # nothing is run for a blocked element

    def test_no_provenance_is_not_comparable(self):
        binary = dict(matches_commit=True, binary_dirty=False, tree_dirty=False)
        whole = dict(commit="c", process_hash="p", kits_hash="k", prompt_census_sha256="s", command_line=["x"], request_sha256="r", fixture_sha256="f", date="d")
        self.assertEqual(er.not_comparable_reasons(whole, {}, binary, False), [])
        for key in whole:
            lacking = dict(whole, **{key: ""})
            self.assertTrue(any(key in r for r in er.not_comparable_reasons(lacking, {}, binary, False)), key)
        self.assertTrue(er.not_comparable_reasons(whole, {}, dict(binary, matches_commit=False), False))
        self.assertTrue(er.not_comparable_reasons(whole, {}, binary, True))   # a dry run never compares

    def test_an_element_that_measures_the_planner_has_nothing_after_the_plan(self):
        planned = json.loads(er.PLANNED_FILE.read_text())
        alone = json.loads(er.plan_only_process(er.PLANNED_FILE.read_text()))
        self.assertEqual(alone["root"], [planned["root"][0]])   # the plan stage is the planned process's own, unchanged
        self.assertNotIn("delegate", alone)
        self.assertEqual(er.ELEMENTS["E1"]["process"], alone["name"])

    def test_the_approved_calls_are_the_bridges_unless_asked(self):
        for element in er.ELEMENTS.values():
            self.assertEqual(er.approved_calls(None, element), element["bridge"]["calls"])
        self.assertEqual(er.approved_calls(3, er.ELEMENTS["E1"]), 3)

    def test_a_hosted_launch_is_armed_for_one_workflow_and_each_engine_once(self):
        for port, adapter_name, slots in ((8096, "qwen_token_plan_adapter.py", 2), (8095, "squad_adapter.py", 4)):
            with self.subTest(port=port):
                args = type("A", (), dict(dry_run=False, bridge_port=port, authorised_by="owner", session_id="s1"))()
                hosted = er.engines_for(args)
                self.assertIn(adapter_name, hosted["engines"][0])
                self.assertIn(f"slots={slots}", hosted["engines"][0])
                self.assertIn(f"slots={slots}", hosted["engines"][1])
                self.assertIn(f"127.0.0.1:{port}/v1", hosted["plan"])
        args = type("A", (), dict(dry_run=False, bridge_port=8096, authorised_by="owner", session_id="s1"))()
        hosted = er.engines_for(args)
        up = er.daemon_args(hosted, 40)
        self.assertEqual(up[:2], ["up", "--no-portal"])
        self.assertIn("owner_approved_run", up)
        self.assertEqual(up[up.index("--approve-workflow") + 1], "w-000001")
        self.assertEqual(up[up.index("--approve-data") + 1], "public")
        self.assertEqual(up.count("--approve-engine"), 2)
        self.assertEqual(up[up.index("--approve-calls") + 1], "40")
        self.assertTrue(hosted["access"]["session_scoped"])
        command = er.workflow_command(er.ELEMENTS["E1"], hosted, "request", 40000, 300)
        for word in ("--allow-off-machine", "--data-class", "public", "--budget-tokens", "--budget-wall", "--engine-for", "planner=plan"):
            self.assertIn(word, command)
        self.assertEqual(er.workflow_command(er.ELEMENTS["E1"], er.engines_for(type("A", (), dict(dry_run=True))()), "r", 1, 1)[:5], ["project", "submit", "--task", "calculator-web", "--agent"])
        for text in (json.dumps(hosted), " ".join(command)):
            self.assertNotRegex(text.lower(), r"api[_-]?key|bearer|sk-")   # no key is ever on a command line or in a record


class FakeSquad(er.Squad):
    """A run that never moves: the daemon is not needed to prove that the watcher stops it by the command line."""

    def __init__(self, home):
        super().__init__(EXE, home)
        self.cancelled = False

    def run(self, *args, **kwargs):
        self.commands.append(list(args))
        self.cancelled = self.cancelled or args[:2] == ("project", "cancel")
        return type("Done", (), dict(returncode=0, stdout="", stderr=""))()

    def status(self, wf="w-000001"):
        return dict(state="cancelled" if self.cancelled else "running", jobs=1)


class Watching(unittest.TestCase):
    def test_a_job_that_does_not_progress_is_cancelled_through_the_cli(self):
        with tempfile.TemporaryDirectory() as tmp:
            squad = FakeSquad(Path(tmp))
            reason, status = er.watch(squad, dict(stop_on=""), dict(tokens=0, cost=0, wall=60, stall=1), 0.2)
        self.assertTrue(squad.cancelled)
        self.assertTrue(reason.startswith("stopped by the harness: no progress for 1"), reason)
        self.assertEqual(status["state"], "cancelled")

    def test_a_run_that_shows_what_it_measures_is_cancelled_and_called_completed(self):
        with tempfile.TemporaryDirectory() as tmp:
            squad = FakeSquad(Path(tmp))
            plan = er.workflow_dir(squad.home) / "plan.json"
            plan.parent.mkdir(parents=True)
            plan.write_text("{}")
            reason, _ = er.watch(squad, dict(stop_on="plan_present"), dict(tokens=0, cost=0, wall=60, stall=30), 0.2)
        self.assertTrue(squad.cancelled)
        self.assertEqual(reason, "completed: shown: plan_present")


class PlanEngine(http.server.BaseHTTPRequestHandler):
    """A loopback engine that answers every chat request with one recorded plan, as a stream."""

    def do_GET(self):
        self.send_error(404)

    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if not self.path.endswith("/chat/completions"):
            self.send_error(404)
            return
        events = [dict(choices=[dict(delta=dict(content=PLAN_REPLY.read_text()), finish_reason=None)]),
                  dict(choices=[dict(delta={}, finish_reason="stop")], usage=dict(prompt_tokens=10, completion_tokens=10))]
        body = ("".join(f"data: {json.dumps(event)}\n\n" for event in events) + "data: [DONE]\n\n").encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


@unittest.skipUnless(EXE.is_file(), "no program to test: set SUB0SQUAD_EXE")
class Against(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.out = Path(self.tmp.name) / "runs"
        self.csv = Path(self.tmp.name) / "results.csv"

    def test_the_plan_only_run_ends_with_its_plan_and_starts_no_worker(self):
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), PlanEngine)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        squad = er.Squad(EXE, Path(self.tmp.name) / "plan-only")
        er.install_process(squad.home, er.PLAN_ONLY)
        er.start_daemon(squad, dict(engines=[], approve=[]), 0)
        self.addCleanup(squad.run, "down", timeout=60)
        engine = f"plan=http://127.0.0.1:{server.server_port}/v1,model=m,ctx=65536"
        done = squad.run("do", "write a word counting library in C++", "--agent", "llm", "--engine", engine, "--process", er.PLAN_ONLY, timeout=60)
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        reason, status = er.watch(squad, er.ELEMENTS["E1"], dict(tokens=0, cost=0, wall=60, stall=40), 0.2)
        self.assertEqual(status["state"], "succeeded", reason)
        self.assertEqual(status["jobs"], 1, reason)          # the planner alone
        self.assertTrue((er.workflow_dir(squad.home) / "plan.json").is_file())

    def test_a_run_that_ends_with_an_error_leaves_no_daemon(self):
        with mock.patch.object(er, "watch", side_effect=KeyboardInterrupt), self.assertRaises(KeyboardInterrupt):
            self.go("E1", "--dry-run")
        home = next(self.out.glob("*-E1-*")) / "home"
        self.assertNotEqual(er.Squad(EXE, home).run("ping", timeout=60).returncode, 0)

    def go(self, element, *extra):
        return run(element, "--exe", EXE, "--out", self.out, "--results", self.csv, "--poll", "0.3", *extra)

    def records(self):
        return sorted(p for p in self.out.glob("*-E*-*") if p.is_dir()) if self.out.is_dir() else []

    def rows(self):
        if not self.csv.is_file():
            return []
        with self.csv.open() as f:
            return list(csv.DictReader(f))

    def test_the_pinned_identity_is_this_programs(self):
        squad = er.Squad(EXE, Path(self.tmp.name) / "id")
        pins = json.loads(er.PINS.read_text())
        self.assertEqual(er.check_pins(er.identity(squad), pins), [], "a prompt, kit or process changed: review it, then `scripts/element_run.py --pin`")
        self.assertEqual(er.check_pins(er.identity(squad), dict(pins, prompt_census_sha256="0")), ["the prompt census differs from the pin"])

    def test_a_real_run_is_refused_before_anything_starts(self):
        self.assertEqual(self.go("E1"), 2)                                   # no --hosted-qwen
        self.assertEqual(self.go("E1", "--hosted-qwen"), 2)                  # no approval of this session
        self.assertEqual(self.go("E1", "--hosted-qwen", "--authorised-by", "owner", "--session-id", "s", "--bridge-port", "1"), 2)   # no bridge
        self.assertEqual(self.go("E9", "--dry-run"), 2)
        self.assertEqual(self.records(), [])
        self.assertEqual(self.rows(), [])

    def test_a_binary_of_another_commit_or_a_changed_pin_is_refused(self):
        fake = Path(self.tmp.name) / "fake"
        fake.write_text(f'#!/bin/sh\nif [ "$1" = "--version" ]; then echo "sub0squad v0.0.0-1-g0000000 (working title)"; exit 0; fi\nexec "{EXE}" "$@"\n')
        fake.chmod(fake.stat().st_mode | stat.S_IEXEC)
        args = ("--hosted-qwen", "--authorised-by", "owner", "--session-id", "s")
        self.assertEqual(run("E1", "--exe", fake, "--out", self.out, "--results", self.csv, *args), 2)
        self.assertEqual(self.records(), [])
        stale = Path(self.tmp.name) / "pins.json"
        stale.write_text(json.dumps(dict(json.loads(er.PINS.read_text()), prompt_census_sha256="0")))
        self.assertEqual(self.go("E1", "--dry-run", "--pins", stale), 2)    # the pin guards a dry run as well
        self.assertEqual(self.records(), [])

    def test_a_dry_run_leaves_one_record_with_everything_in_it(self):
        self.assertEqual(self.go("E1", "--dry-run"), 0)
        (rec,) = self.records()
        record = json.loads((rec / "record.json").read_text())
        self.assertEqual(record["element"], "E1")
        self.assertEqual(record["comparable"], "not_comparable")
        self.assertIn("dry run on the mock engine", record["not_comparable_reasons"])
        for key in ("tokens_in", "tokens_out", "tokens_cached", "wall_s", "jobs", "gate", "tests", "retries", "moves", "budget", "stop_reason"):
            self.assertIn(key, record["metrics"])
        self.assertEqual(record["access"]["endpoint"], "mock")
        self.assertFalse(record["access"]["session_scoped"])
        prov = record["provenance"]
        for key in ("commit", "process_hash", "kits_hash", "prompt_census_sha256", "command_line", "request_sha256", "fixture_sha256", "date", "binary_sha256"):
            self.assertTrue(prov[key], key)
        self.assertTrue(any("project submit" in c for c in prov["command_line"]))
        self.assertTrue(record["oracle"]["passed"])
        for name in ("ledger.ndjson", "decisions.json", "journal.ndjson", "status.json"):
            self.assertTrue((rec / name).is_file(), name)
        self.assertTrue(list((rec / "verdicts").glob("*.json")) or record["metrics"]["gate"]["passed"] == 0)
        (row,) = self.rows()
        self.assertEqual((row["id"], row["element"], row["comparable"], row["validity"]), (rec.name, "E1", "not_comparable", "valid"))
        self.assertEqual(list(row), er.CSV_COLUMNS)
        self.assertEqual(self.go("E1", "--dry-run"), 0)
        self.assertEqual([p.name[-1] for p in self.records()], ["1", "2"])    # one directory per run, numbered
        self.assertEqual(len(self.rows()), 2)

    def test_the_tool_elements_run_against_a_fixture(self):
        for element in ("E2", "E5"):
            self.assertEqual(self.go(element, "--dry-run"), 0, element)
        names = [json.loads((p / "record.json").read_text()) for p in self.records()]
        self.assertEqual([r["element"] for r in names], ["E2", "E5"])
        self.assertTrue(all(r["provenance"]["fixture_sha256"] and r["oracle"]["passed"] for r in names))

    def test_a_run_over_its_cap_is_stopped_and_recorded(self):
        self.assertEqual(self.go("E3", "--dry-run", "--cap-tokens", "1"), 1)
        (rec,) = self.records()
        record = json.loads((rec / "record.json").read_text())
        self.assertEqual(record["validity"], "invalid")
        self.assertIn("stopped by the harness: tokens", record["metrics"]["stop_reason"])
        self.assertEqual(self.rows()[0]["validity"], "void")

    def test_the_blocked_element_is_recorded_without_a_run(self):
        self.assertEqual(self.go("E6", "--dry-run"), 0)
        (rec,) = self.records()
        record = json.loads((rec / "record.json").read_text())
        self.assertEqual(record["status"], "BLOCKED")
        self.assertIn("image", record["blocked"])
        self.assertFalse((rec / "home").exists())


if __name__ == "__main__":
    unittest.main()
