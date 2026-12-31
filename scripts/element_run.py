#!/usr/bin/env python3
"""Run one element test of the hosted-model smoke checks and keep one record directory for it.

docs/proving/qwen-element-tests.md is the recipe and defines the elements E1 to E7. This script is its harness, standard library only:

  1. refuses to start unless the identity checks pass: the binary is the one built from the commit, the process, the kits and the prompt census are
     the ones pinned in docs/proving/element-runs/identity.json;
  2. launches the run through the command line of the program (a daemon of its own in a fresh state directory, or one tool job against a fixture);
  3. WATCHES it while it goes (`project status --json`, the ledger, the journal): tokens and cost against the caps given on the command line, and
     progress; a run over a cap or without progress is stopped with `project cancel`, never by killing a process the script did not start;
  4. writes out/element-runs/<date>-<element>-<n>/ with record.json (metrics, access, provenance), copies of the ledger, verdicts and decisions,
     and appends a row to docs/proving/element-runs/results.csv.

`--dry-run` runs the same path against the MOCK engine: nothing is sent anywhere and the record is marked not_comparable. Without it a run needs
`--hosted-qwen` and the owner's approval for this session (`--authorised-by`, `--session-id`): the Qwen permission is session-scoped.
"""
from __future__ import annotations

import argparse
import csv
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "validation"))
import run_record  # noqa: E402
RUNS = REPO / "out" / "element-runs"
RESULTS = REPO / "docs" / "proving" / "element-runs" / "results.csv"
PINS = REPO / "docs" / "proving" / "element-runs" / "identity.json"
REQUEST_FILE = REPO / "docs" / "proving" / "element-runs" / "request-calculator-tiny.txt"
CENSUS = REPO / "tests" / "data" / "prompts" / "census"
ADAPTER = REPO / "validation" / "antigravity_sandbox" / "squad_adapter.py"
TOKEN_PLAN_ADAPTER = REPO / "validation" / "antigravity_sandbox" / "qwen_token_plan_adapter.py"
MODEL = "qwen4-35b-a3b"
PRICE = dict(input=0.06, cached=0.003, output=0.36)   # USD per million tokens: validation/antigravity_sandbox/qwen_smoke.py PRICE, the model card's list price
PROCESSES = ("standard", "planned", "iterative")       # the processes whose identity is pinned
PLANNED_FILE = REPO / "registry" / "processes" / "planned@2.json"
PLAN_ONLY = "plan-only"                                # `planned` cut off after its plan stage, written into the run's own state (`plan_only_process`)
TERMINAL = {"succeeded", "failed", "cancelled", "canceled", "stopped"}
INTERFACE_GAP = ("The page tests call engine.evaluate(text) and expect a number back, and expect it to throw on text it cannot read. The contract does not say "
                 "what evaluate returns or whether it throws. Revise the contract so the page and its tests agree.")

# What each element is. `caps` are the harness's limits (tokens in plus out, USD at the model card's list price, wall seconds, seconds without progress);
# `submit` how the run is made; `stop_on` when the run has shown what the element measures. The recipe prints the same numbers: test_element_run checks it.
ELEMENTS = {
    "E1": dict(title="planner writes a valid plan-4", kind="workflow", submit="do", process=PLAN_ONLY, stop_on="workflow_end", max_tokens=12000,
               caps=dict(tokens=40000, cost=0.012, wall=300, stall=150), bridge=dict(cap=0.02, calls=12)),
    "E2": dict(title="architect revises a contract after an interface gap", kind="tool", tool="architect", item="dev-engine",
               caps=dict(tokens=20000, cost=0.006, wall=240, stall=200), bridge=dict(cap=0.01, calls=4)),
    "E3": dict(title="test-intent rule on model-written tests", kind="workflow", submit="blueprint", process="standard", stop_on="node_settled:test-engine", max_tokens=8000,
               caps=dict(tokens=60000, cost=0.015, wall=420, stall=200), bridge=dict(cap=0.03, calls=12)),
    "E4": dict(title="retry after a gate failure and the moves used", kind="workflow", submit="blueprint", process="standard", stop_on="node_settled:dev-engine", max_tokens=8000,
               max_local=3, caps=dict(tokens=110000, cost=0.02, wall=600, stall=240), bridge=dict(cap=0.04, calls=20)),
    "E5": dict(title="reviewer critique of a finished pass", kind="tool", tool="reviewer", item="dev-engine",
               caps=dict(tokens=25000, cost=0.008, wall=240, stall=200), bridge=dict(cap=0.012, calls=4)),
    "E6": dict(title="visual inspection of a screenshot", kind="blocked",
               blocked="no path carries an image to a model: the engine request, the adapter and the bridge forward text messages only, and no job captures "
                       "a screenshot as evidence (docs/core/backlog.md, 'Interaction and image capture')",
               caps=dict(tokens=0, cost=0.0, wall=0, stall=0), bridge=dict(cap=0.0, calls=0)),
    "E7": dict(title="budgets and termination records", kind="workflow", submit="blueprint", process="standard", stop_on="workflow_end", max_tokens=8000, budget_tokens=12000, dry_budget_tokens=1500,
               caps=dict(tokens=40000, cost=0.01, wall=300, stall=200), bridge=dict(cap=0.02, calls=10)),
}

CSV_COLUMNS = [   # the names and meanings of the shootout's arms.csv where they apply (docs/proving/shootout/results/columns.md); the others are in element-runs/columns.md
    "id", "date", "scenario", "fixture_sha256", "fixture_provenance", "runner", "runner_version", "model", "model_class", "profile", "harness",
    "requests", "tool_calls", "tool_failures", "input_total", "input_uncached", "cache_read", "output", "peak_request_input", "cost_usd", "wall_s",
    "tests_passed", "validity", "void_reason", "evidence", "raw", "notes",
    "element", "mode", "comparable", "squad_commit", "squad_dirty", "process_hash", "kits_hash", "prompt_census_sha256", "request_sha256",
    "jobs", "gate_pass", "gate_fail", "gate_skip", "tests_run", "tests_failed", "tests_skipped", "retries", "moves", "budget_allowed_tokens",
    "budget_spent_tokens", "stop_reason", "authorised_by", "session_scoped",
]


class Refused(Exception):
    """The run must not start: the message says which check failed."""


def sha256(data: bytes | str) -> str:
    return hashlib.sha256(data if isinstance(data, bytes) else data.encode()).hexdigest()


def file_sha256(path: Path) -> str:
    return sha256(path.read_bytes())


def now_utc() -> datetime.datetime:
    return datetime.datetime.now(datetime.timezone.utc)


def git(*args: str) -> str:
    done = subprocess.run(["git", "-C", str(REPO), *args], capture_output=True, text=True, timeout=60)
    return done.stdout.strip() if done.returncode == 0 else ""


class Squad:
    """The program under test, run in one state directory and with every command line kept."""

    def __init__(self, exe: Path, home: Path):
        self.exe, self.home, self.commands = exe, home, []

    def env(self, extra: dict | None = None) -> dict:
        env = dict(os.environ, SUB0SQUAD_HOME=str(self.home))
        env.pop("SUB0SQUAD_BUILD_ID", None)
        env.update(extra or {})
        return env

    def run(self, *args: str, timeout: float = 120, extra_env: dict | None = None) -> subprocess.CompletedProcess:
        self.commands.append([str(self.exe), *args])
        self.home.mkdir(parents=True, exist_ok=True)
        return subprocess.run([str(self.exe), *args], capture_output=True, text=True, timeout=timeout, env=self.env(extra_env), stdin=subprocess.DEVNULL)

    def status(self, wf: str = "w-000001") -> dict:
        done = self.run("project", "status", wf, "--json", timeout=30)
        try:
            return json.loads(done.stdout)["workflows"][0]
        except (ValueError, KeyError, IndexError):
            return {}


# ---------------------------------------------------------------------------------------------------------------------------------- identity

def binary_identity(exe: Path) -> dict:
    """The binary's own version line against the commit of this checkout: a build of another commit, or of a dirty tree, is not what the recipe pins."""
    done = subprocess.run([str(exe), "--version"], capture_output=True, text=True, timeout=30)
    version = done.stdout.strip().splitlines()[0] if done.stdout.strip() else ""
    built = re.search(r"-g([0-9a-f]{7,40})", version)
    head = git("rev-parse", "HEAD")
    dirty_tree = bool(git("status", "--porcelain", "--untracked-files=no"))
    return dict(version=version, built_from=built.group(1) if built else "", commit=head, binary_dirty=version.split(" ")[1].endswith("-dirty") if " " in version else False,
                tree_dirty=dirty_tree, binary_sha256=file_sha256(exe),
                matches_commit=bool(built) and bool(head) and head.startswith(built.group(1)))


def process_hashes(squad: Squad) -> dict:
    out = {}
    for name in PROCESSES:
        done = squad.run("process", "show", name, timeout=30)
        out[name] = sha256(done.stdout) if done.returncode == 0 and done.stdout.strip() else ""
    return out


def kit_hashes(squad: Squad) -> dict:
    listed = squad.run("kit", "list", "--json", timeout=30)
    out = {}
    for kit in json.loads(listed.stdout or "[]"):
        shown = squad.run("kit", "show", kit["id"], timeout=30)
        found = re.search(r"^content: (\w+)$", shown.stdout, re.M)
        out[kit["id"]] = found.group(1) if found else ""
    return out


def census_hash() -> str:
    """One hash over every census file (name and bytes, in name order): the prompt text the tests prove the code produces."""
    h = hashlib.sha256()
    for path in sorted(CENSUS.glob("*.txt")):
        h.update(path.name.encode() + b"\0" + path.read_bytes() + b"\0")
    return h.hexdigest()


def identity(squad: Squad) -> dict:
    kits = kit_hashes(squad)
    return dict(process_hashes=process_hashes(squad), kits=kits, kits_hash=sha256(json.dumps(kits, sort_keys=True)), prompt_census_sha256=census_hash())


def check_pins(found: dict, pins: dict) -> list[str]:
    """What differs from the pinned identity (empty: the same)."""
    problems = []
    for name, want in pins.get("process_hashes", {}).items():
        if found["process_hashes"].get(name) != want:
            problems.append(f"process '{name}' differs from the pin")
    if not pins.get("process_hashes"):
        problems.append("no process is pinned")
    for kit, want in pins.get("kits", {}).items():
        if found["kits"].get(kit) != want:
            problems.append(f"kit {kit} differs from the pin")
    if set(found["kits"]) != set(pins.get("kits", {})):
        problems.append("the installed kits are not the pinned kits")
    if found["prompt_census_sha256"] != pins.get("prompt_census_sha256"):
        problems.append("the prompt census differs from the pin")
    return problems


# ---------------------------------------------------------------------------------------------------------------------------------- reading a run

def jsonl(path: Path) -> list[dict]:
    out = []
    try:
        for line in path.read_text(errors="replace").splitlines():
            try:
                out.append(json.loads(line))
            except ValueError:
                pass
    except OSError:
        pass
    return out


def workflow_dir(home: Path, wf: str = "w-000001") -> Path:
    return home / "state" / "workflows" / wf


def ledger_records(home: Path, wf: str = "w-000001") -> list[dict]:
    if not (workflow_dir(home, wf) / "store").is_dir():
        return []
    return [item["data"] for item in run_record.items(workflow_dir(home, wf), "bench") if item.get("data", {}).get("schema") == "ledger-1"]


def model_calls(root: Path) -> list[dict]:
    calls = []
    for path in sorted(root.rglob("model-calls.ndjson")):
        calls += [c for c in jsonl(path) if c.get("schema") == "model-call-1"]
    return calls


def usd(tokens_in: float, tokens_out: float, cached: float = 0.0) -> float:
    return ((tokens_in - cached) * PRICE["input"] + cached * PRICE["cached"] + tokens_out * PRICE["output"]) / 1e6


def spend(home: Path, wf: str = "w-000001") -> dict:
    """Tokens and cost so far, from the workflow's own ledger; cached input only where the capture of the model calls is kept."""
    records = ledger_records(home, wf)
    tin, tout = sum(r.get("tokensIn", 0) for r in records), sum(r.get("tokensOut", 0) for r in records)
    calls = model_calls(home / "state" / "jobs")
    cached = sum(c.get("cachedTokens", 0) for c in calls) if calls else None
    return dict(tokens_in=tin, tokens_out=tout, cached=cached, tokens=tin + tout, cost=usd(tin, tout, cached or 0), records=len(records), calls=len(calls))


def tree_bytes(*roots: Path) -> int:
    """The size of what a run writes while it goes (job events and logs, the journal, the ledger): it changes whenever anything progresses."""
    total = 0
    for root in roots:
        for path in root.rglob("*") if root.is_dir() else []:
            try:
                total += path.stat().st_size if path.is_file() else 0
            except OSError:
                pass
    return total


def gate_counts(home: Path, wf: str = "w-000001") -> dict:
    gates = dict(pass_=0, fail=0, skip=0, tests=0, failed=0, skipped=0, retries=0, verdicts=[])
    nodes = workflow_dir(home, wf) / "nodes"
    for path in sorted(nodes.glob("*/pass-*/verdict.json")) if nodes.is_dir() else []:
        try:
            v = json.loads(path.read_text())
        except ValueError:
            continue
        gates["verdicts"].append(path)
        outcome = v.get("outcome", "")
        gates["pass_" if outcome == "pass" else "skip" if outcome in ("skip", "skipped") else "fail"] += 1
        gates["tests"] += int(v.get("tests", 0) or 0)
        gates["failed"] += int(v.get("failed", 0) or 0)
        obs = path.parent / "observation.json"
        try:
            run = json.loads(json.loads(obs.read_text()).get("run", "{}"))
            gates["skipped"] += sum(1 for t in run.get("tests", []) if t.get("outcome") in ("skipped", "skip"))
        except (OSError, ValueError, AttributeError):
            pass
    return gates


def intent_counts(home: Path, wf: str = "w-000001") -> dict:
    """The intents the model-written tests declare (new, preserve, fix, guard, none stated) and how many tests the rule refused."""
    counts = dict(new=0, preserve=0, fix=0, guard=0, unstated=0, mismatch=0)
    nodes = workflow_dir(home, wf) / "nodes"
    for path in nodes.glob("*/pass-*/out/**/*.test.*") if nodes.is_dir() else []:
        text = path.read_text(errors="replace")
        tests = len(re.findall(r"^\s*(?:test|it)\s*\(", text, re.M))
        said = re.findall(r"intent:\s*(new|preserve|fix|guard)", text)
        for word in said:
            counts[word] += 1
        counts["unstated"] += max(tests - len(said), 0)
    for path in nodes.glob("*/pass-*/verdict.json") if nodes.is_dir() else []:
        try:
            v = json.loads(path.read_text())
        except ValueError:
            continue
        found = re.search(r"(\d+) of \d+ tests do not do what their intent says", json.dumps(v))
        counts["mismatch"] += int(found.group(1)) if found else 0
    return counts


def plan_only_process(planned: str) -> str:
    """The `planned` process with its plan stage alone: no delegate and no later stage, so no worker can start once the plan is written. Stopping such a run from
    outside is too late: the daemon starts the item jobs as the plan arrives, between two polls."""
    process = json.loads(planned)
    process.pop("delegate", None)
    process["root"] = [step for step in process["root"] if step["name"] == "plan"]
    process["name"] = PLAN_ONLY
    process["description"] = "The plan stage of 'planned' alone: an element that measures the planner ends when its plan does."
    return json.dumps(process)


def install_process(home: Path, name: str) -> None:
    """Put a process the harness derives where the run's own daemon and command line look for it."""
    if name != PLAN_ONLY:
        return
    target = home / "state" / "processes" / f"{name}.json"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(plan_only_process(PLANNED_FILE.read_text()) + "\n")


def settled(status: dict, node: str) -> bool:
    return any(i.get("id") == node and i.get("status") in ("accepted", "failed") for i in status.get("items", []))


def stop_condition(stop_on: str, status: dict, home: Path) -> bool:
    if not stop_on or stop_on == "workflow_end":
        return False
    if stop_on == "plan_present":
        return (workflow_dir(home) / "plan.json").is_file()
    if stop_on.startswith("node_settled:"):
        return settled(status, stop_on.split(":", 1)[1])
    raise ValueError(f"unknown stop condition {stop_on}")


# ---------------------------------------------------------------------------------------------------------------------------------- watching

class Progress:
    """Notices a run that stopped moving: the measure (bytes written, tokens, jobs finished) is unchanged for `stall` seconds."""

    def __init__(self, stall: float):
        self.stall, self.last, self.since = stall, None, None

    def seen(self, measure, now: float) -> bool:
        """True while the run progresses, False once it has not for `stall` seconds."""
        if measure != self.last or self.since is None:
            self.last, self.since = measure, now
            return True
        return self.stall <= 0 or now - self.since < self.stall


def over_cap(spent: dict, caps: dict, wall: float) -> str:
    """The first cap passed, as a sentence, or ''. A cap of 0 is off."""
    if caps["tokens"] and spent["tokens"] > caps["tokens"]:
        return f"tokens {spent['tokens']:.0f} over the cap {caps['tokens']}"
    if caps["cost"] and spent["cost"] > caps["cost"]:
        return f"cost ${spent['cost']:.4f} over the cap ${caps['cost']}"
    if caps["wall"] and wall > caps["wall"]:
        return f"wall {wall:.0f}s over the cap {caps['wall']}s"
    return ""


def watch(squad: Squad, element: dict, caps: dict, poll: float, wf: str = "w-000001") -> tuple[str, dict]:
    """Poll the run until it ends, shows what the element measures, or is stopped. Returns (stop reason, last status)."""
    home = squad.home
    began, progress, status, reason = time.monotonic(), Progress(caps["stall"]), {}, ""
    while True:
        time.sleep(poll)
        status = squad.status(wf)
        now = time.monotonic()
        spent = spend(home, wf)
        measure = (tree_bytes(home / "state" / "jobs", home / "state" / "journal", workflow_dir(home, wf) / "store"), spent["tokens"], status.get("jobs"), status.get("state"))
        if status.get("state") in TERMINAL:
            return f"ended: {status.get('state')} ({status.get('note', '')})", status
        reason = over_cap(spent, caps, now - began)
        if not reason and not progress.seen(measure, now):
            reason = f"no progress for {caps['stall']}s"
        if not reason and stop_condition(element.get("stop_on", ""), status, home):
            reason = f"shown: {element['stop_on']}"
        if reason:
            squad.run("project", "cancel", wf, timeout=60)
            for _ in range(30):
                status = squad.status(wf)
                if status.get("state") in TERMINAL:
                    break
                time.sleep(1)
            prefix = "completed" if reason.startswith("shown") else "stopped by the harness"
            return f"{prefix}: {reason}", status


# ---------------------------------------------------------------------------------------------------------------------------------- the run

def engines_for(args) -> dict:
    """The engine specs, approvals and the access record of a hosted Qwen run (empty for the mock engine)."""
    if args.dry_run:
        return dict(engines=[], approve=[], engine_for=[], plan="", access=dict(endpoint="mock", model="mock", bridge="none", authorised_by="", session_id="", session_scoped=False))
    port = args.bridge_port
    token_plan = port == 8096
    adapter = TOKEN_PLAN_ADAPTER if token_plan else ADAPTER
    slots = 2 if token_plan else 4
    url = f"http://127.0.0.1:{port}/v1"
    plan = f"plan={url},model={MODEL},ctx=131072,slots={slots},offmachine=1"
    worker = f"qwen={adapter},kind=cli-adapter,model={MODEL},ctx=65536,slots={slots},offmachine=1"
    return dict(engines=[worker, plan], approve=[f"qwen={adapter}", f"plan={url}"], engine_for=["planner=plan"], plan=plan,
                access=dict(endpoint=url, model=MODEL, bridge=f"qwen_bridge.py on 127.0.0.1:{port}", authorised_by=args.authorised_by, session_id=args.session_id, session_scoped=True))


def bridge_usage(port: int) -> dict:
    try:
        with urllib.request.urlopen(f"http://127.0.0.1:{port}/usage", timeout=5) as r:   # loopback only: the bridge's own meter, no model call
            return json.loads(r.read())
    except (OSError, ValueError):
        return {}


def approved_calls(asked: int | None, element: dict) -> int:
    """The daemon's limit on hosted worker calls: what was asked for, else the element's bridge `--max-calls`, so the record never claims more than the bridge allows."""
    return element["bridge"]["calls"] if asked is None else asked


def daemon_args(hosted: dict, approve_calls: int) -> list[str]:
    """`up` for one run: its own daemon without a portal; a hosted run arms the launch lock for the one workflow, each engine once, public data, a call limit."""
    up = ["up", "--no-portal"]
    if hosted["engines"]:
        up += ["--frontier", "owner_approved_run", "--approve-workflow", "w-000001", "--approve-data", "public", "--approve-calls", str(approve_calls)]
        for engine in hosted["approve"]:
            up += ["--approve-engine", engine]
    return up


def start_daemon(squad: Squad, hosted: dict, approve_calls: int) -> None:
    done = squad.run(*daemon_args(hosted, approve_calls), timeout=90)
    if done.returncode != 0:
        raise Refused(f"the daemon did not start: {done.stdout.strip()} {done.stderr.strip()}")


def workflow_command(element: dict, hosted: dict, request: str, budget_tokens: int, budget_wall: int) -> list[str]:
    mock = not hosted["engines"]
    budgets = ["--budget-tokens", str(budget_tokens), "--budget-wall", str(budget_wall)]
    if mock:
        budgets[1] = str(element.get("dry_budget_tokens", budget_tokens))
        return ["project", "submit", "--task", "calculator-web", "--agent", "mock", "--process", "standard", *budgets]
    engines = [a for e in hosted["engines"] for a in ("--engine", e)]
    routing = [a for r in hosted["engine_for"] for a in ("--engine-for", r)]
    common = ["--agent", "llm", *engines, *routing, "--allow-off-machine", "--data-class", "public", "--process", element["process"],
              "--max-tokens", str(element["max_tokens"]), "--repair-turns", "2", *budgets]
    if element["submit"] == "do":
        return ["do", request, *common]
    return ["project", "submit", "--task", "calculator-web", *common, "--max-local", str(element.get("max_local", 2))]


def build_fixture(squad: Squad, dest: Path) -> Path:
    """A finished mock workflow of the calculator blueprint (plan, kits, accepted passes with their verdicts): what the tool elements read. No model."""
    start_daemon(squad, dict(engines=[], approve=[]), 0)
    try:
        done = squad.run("project", "submit", "--task", "calculator-web", "--agent", "mock", "--process", "standard", timeout=60)
        if done.returncode != 0:
            raise Refused(f"the fixture workflow did not start: {done.stdout} {done.stderr}")
        squad.run("project", "wait", "w-000001", "--timeout", "120", timeout=150)
        shutil.copytree(workflow_dir(squad.home), dest)   # with its store: the tools read the recorded plan and verdicts
    finally:
        squad.run("down", timeout=60)
    return dest


def tool_command(element: dict, hosted: dict, fixture: Path, timeout_s: int) -> list[str]:
    mock = not hosted["engines"]
    engine = [] if mock else ["--engine", hosted["plan"]]
    if element["tool"] == "architect":
        return ["mock-architect" if mock else "llm-architect", "--mode", "revise", "--workflow-dir", str(fixture), "--item", element["item"], "--attempt", "1",
                "--request", INTERFACE_GAP, *engine, "--timeout", str(timeout_s)]
    return ["mock-reviewer" if mock else "llm-reviewer", "--workflow-dir", str(fixture), "--item", element["item"], "--attempt", "1", "--independence", "fresh-context",
            *engine, "--timeout", str(timeout_s)]


def run_tool(squad: Squad, element: dict, command: list[str], caps: dict, run_dir: Path, poll: float) -> tuple[str, int]:
    """One tool job, as a child this script started: stopped (terminate, then kill the child only) when a cap or the stall is passed."""
    out_dir = run_dir / "tool-run"
    out_dir.mkdir(parents=True, exist_ok=True)
    squad.commands.append([str(squad.exe), *command])
    log = (out_dir / "output.log").open("w")
    child = subprocess.Popen([str(squad.exe), *command], stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                             env=squad.env({"SUB0SQUAD_RUN_DIR": str(out_dir)}))
    began, progress, reason = time.monotonic(), Progress(caps["stall"]), ""
    try:
        while child.poll() is None:
            time.sleep(poll)
            now = time.monotonic()
            calls = model_calls(out_dir)
            spent = dict(tokens=sum(c.get("tokensIn", 0) + c.get("tokensOut", 0) for c in calls),
                         cost=usd(sum(c.get("tokensIn", 0) for c in calls), sum(c.get("tokensOut", 0) for c in calls), sum(c.get("cachedTokens", 0) for c in calls)))
            reason = over_cap(spent, caps, now - began)
            if not reason and not progress.seen((tree_bytes(out_dir), len(calls)), now):
                reason = f"no progress for {caps['stall']}s"
            if reason:
                break
    finally:
        if child.poll() is None:
            child.terminate()
            try:
                child.wait(30)
            except subprocess.TimeoutExpired:
                child.kill()
        child.wait()
        log.close()
    return (f"stopped by the harness: {reason}" if reason else f"ended: exit {child.returncode}"), child.returncode


def oracle(element_id: str, element: dict, home: Path, fixture: Path | None, squad: Squad, status: dict, exit_code: int | None) -> tuple[object, str]:
    """Did the element show what it measures: (True, False or None when it cannot be told, the sentence)."""
    if element_id == "E1":
        plan = workflow_dir(home) / "plan.json"
        if not plan.is_file():
            return False, "no plan was written"
        try:
            schema = json.loads(plan.read_text()).get("schema")
        except ValueError:
            return False, "plan.json is not JSON"
        lint = squad.run("plan-lint", str(plan), timeout=60)
        return (schema == "plan-4" and lint.returncode == 0), f"schema {schema}, plan-lint exit {lint.returncode}"
    if element_id == "E2":
        contract = jsonl_one(fixture / "nodes" / element["item"] / "pass-1" / "contract.json") if fixture else {}
        ok = contract.get("schema") == "contract-1" and contract.get("decision") in ("revised", "declined") and bool(contract.get("answer"))
        return (ok if exit_code == 0 else False), f"decision {contract.get('decision', 'none')}, exit {exit_code}"
    if element_id == "E5":
        review = jsonl_one(fixture / "nodes" / element["item"] / "pass-1" / "review.json") if fixture else {}
        findings = review.get("findings", [])
        traced = sum(1 for f in findings if f.get("anchor"))
        return (bool(review) and exit_code == 0), f"verdict {review.get('verdict', 'none')}, {len(findings)} findings, {traced} with an anchor"
    if element_id == "E3":
        counts = intent_counts(home)
        return (gate_counts(home)["verdicts"] != []), f"intents {counts}"
    if element_id == "E4":
        attempts = [i.get("attempts", 0) for i in status.get("items", [])]
        return (any(a > 1 for a in attempts) if attempts else None), f"attempts per item {attempts}" + ("" if any(a > 1 for a in attempts) else "; no gate failure happened, so the retry was not exercised")
    if element_id == "E7":
        allowed = element.get("budget_tokens") or 0
        root = next((n for n in status.get("nodes", []) if n.get("id") == ""), {})
        spent = root.get("tokens", 0)
        recorded = "budget" in (json.dumps(status.get("decisions", [])) + str(status.get("note", ""))).lower()
        if recorded:
            return True, f"a budget stop is recorded; spent {spent:.0f} of {allowed} tokens"
        if allowed and spent > allowed * 1.25:
            return False, f"spent {spent:.0f} of {allowed} tokens and no budget stop was recorded"
        return None, f"spent {spent:.0f} of {allowed} tokens: the budget was not reached, so no stop was asked for"
    return None, ""


def request_text(element: dict, request: str) -> str:
    """The text the model is asked: the request file, the interface-gap question, or the blueprint the build is run from."""
    if element["kind"] == "tool":
        return INTERFACE_GAP if element["tool"] == "architect" else f"review of {element['item']}, pass 1, of the calculator-web fixture"
    return request if element.get("submit") == "do" else "blueprint calculator-web"


def jsonl_one(path: Path) -> dict:
    try:
        return json.loads(path.read_text())
    except (OSError, ValueError):
        return {}


def moves_and_retries(status: dict) -> tuple[int, int]:
    attempts = sum(max(i.get("attempts", 1) - 1, 0) for i in status.get("items", []))
    moves = sum(1 for d in status.get("decisions", []) if d.get("action") not in ("accept", "handUp", ""))
    return attempts, moves


def collect(record_dir: Path, home: Path, fixture: Path | None) -> None:
    """Copies of the ledger, the verdicts and the decisions beside the record."""
    wf = workflow_dir(home)
    ledger = ledger_records(home)
    if ledger:
        (record_dir / "ledger.ndjson").write_text("".join(json.dumps(r) + "\n" for r in ledger))
    verdicts = record_dir / "verdicts"
    for path in sorted((wf / "nodes").glob("*/pass-*/verdict.json")) if (wf / "nodes").is_dir() else []:
        verdicts.mkdir(exist_ok=True)
        shutil.copy2(path, verdicts / f"{path.parts[-3]}-{path.parts[-2]}.json")
    journals = sorted((home / "state" / "journal").glob("*.ndjson")) if (home / "state" / "journal").is_dir() else []
    if journals:
        (record_dir / "journal.ndjson").write_bytes(b"".join(p.read_bytes() for p in journals))
    calls = model_calls(home / "state" / "jobs") + (model_calls(record_dir / "tool-run") if (record_dir / "tool-run").is_dir() else [])
    if calls:
        (record_dir / "model-calls.ndjson").write_text("".join(json.dumps(c) + "\n" for c in calls))


def next_id(root: Path, date: str, element: str) -> tuple[str, Path]:
    n = 1
    while (root / f"{date}-{element}-{n}").exists():
        n += 1
    return f"{date}-{element}-{n}", root / f"{date}-{element}-{n}"


def not_comparable_reasons(prov: dict, ident: dict, binary: dict, dry_run: bool) -> list[str]:
    reasons = []
    if dry_run:
        reasons.append("dry run on the mock engine")
    for key in ("commit", "process_hash", "kits_hash", "prompt_census_sha256", "command_line", "request_sha256", "fixture_sha256", "date"):
        if not prov.get(key):
            reasons.append(f"provenance lacks {key}")
    if not binary["matches_commit"]:
        reasons.append("the binary was not built from this commit")
    if binary["binary_dirty"] or binary["tree_dirty"]:
        reasons.append("the binary or the tree has uncommitted changes")
    return reasons


def metrics_of(home: Path, record_dir: Path, status: dict, wall: float, bridge_before: dict, bridge_after: dict, element: dict, stop_reason: str) -> dict:
    spent = spend(home)
    calls = model_calls(home / "state" / "jobs") + (model_calls(record_dir / "tool-run") if (record_dir / "tool-run").is_dir() else [])
    gates = gate_counts(home)
    retries, moves = moves_and_retries(status)
    tin = sum(c.get("tokensIn", 0) for c in calls) if calls else (spent["tokens_in"] or None)
    tout = sum(c.get("tokensOut", 0) for c in calls) if calls else (spent["tokens_out"] or None)
    cached = sum(c.get("cachedTokens", 0) for c in calls) if calls else None
    used = (bridge_after.get("usd") - bridge_before.get("usd", 0)) if bridge_after.get("usd") is not None else None
    return dict(tokens_in=tin, tokens_out=tout, tokens_cached=cached, wall_s=round(wall, 2), jobs=status.get("jobs"), model_calls=len(calls) or None,
                peak_request_input=max((c.get("tokensIn", 0) for c in calls), default=None),
                gate=dict(passed=gates["pass_"], failed=gates["fail"], skipped=gates["skip"]), tests=dict(run=gates["tests"], failed=gates["failed"], skipped=gates["skipped"]),
                retries=retries, moves=moves,
                budget=dict(allowed_tokens=element.get("budget_tokens") or element["caps"]["tokens"], spent_tokens=spent["tokens"] or (tin or 0) + (tout or 0),
                            cap_cost_usd=element["caps"]["cost"], spent_cost_usd=round(used if used is not None else spent["cost"], 6),
                            cost_source="bridge /usage" if used is not None else "ledger tokens at the model card's list price"),
                stop_reason=stop_reason)


def append_row(row: dict, results: Path = RESULTS) -> None:
    results.parent.mkdir(parents=True, exist_ok=True)
    fresh = not results.is_file() or results.stat().st_size == 0
    with results.open("a", newline="") as out:
        writer = csv.DictWriter(out, fieldnames=CSV_COLUMNS, extrasaction="ignore")
        if fresh:
            writer.writeheader()
        writer.writerow({k: ("" if v is None else v) for k, v in row.items()})


def refuse_unless_ready(args, element: dict) -> None:
    if args.element not in ELEMENTS:
        raise Refused(f"unknown element {args.element}: {', '.join(ELEMENTS)}")
    if args.dry_run or element.get("kind") == "blocked":
        return
    if not args.hosted_qwen:
        raise Refused("a real run needs --hosted-qwen (or --dry-run for the mock engine)")
    if not args.authorised_by or not args.session_id:
        raise Refused("a hosted run needs --authorised-by and --session-id: the Qwen permission is session-scoped and each session asks the owner again")


def refuse_unless_bridge(args, element: dict) -> None:
    if args.dry_run or element.get("kind") == "blocked":
        return
    if not bridge_usage(args.bridge_port):
        raise Refused(f"the bridge on 127.0.0.1:{args.bridge_port} does not answer /usage: start qwen_bridge.py with this element's --cap and --max-calls (recipe, step 3)")


def preflight(squad: Squad, hosted: dict) -> None:
    """The no-model readiness check of the program itself: `preflight` with every engine, which reads the engines' own endpoints and sends no prompt."""
    done = squad.run("preflight", *[a for e in hosted["engines"] for a in ("--engine", e)], timeout=90)
    if done.returncode != 0:
        raise Refused("preflight is not clear:\n" + done.stdout.strip())


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("element", nargs="?", help="E1 to E7")
    ap.add_argument("--exe", type=Path, default=REPO / "out" / "build" / "dev" / "sub0squad")
    ap.add_argument("--dry-run", action="store_true", help="the mock engine: nothing is sent, the record is not comparable")
    ap.add_argument("--hosted-qwen", action="store_true", help="the hosted Qwen endpoint through the loopback bridge (needs the owner's approval for this session)")
    ap.add_argument("--authorised-by", default="", help="who approved the hosted run, as the owner said it in this session")
    ap.add_argument("--session-id", default="", help="the session the approval was given in; it does not carry over")
    ap.add_argument("--bridge-port", type=int, default=8096, help="loopback bridge port (default: 8096 Token Plan; 8095 for PAYG fallback)")
    ap.add_argument("--approve-calls", type=int, default=None, help="default: the element's bridge --max-calls")
    for cap in ("tokens", "cost", "wall", "stall"):
        ap.add_argument(f"--cap-{cap}", type=float, default=None, help=f"override the element's {cap} cap (0 turns it off)")
    ap.add_argument("--poll", type=float, default=2.0)
    ap.add_argument("--out", type=Path, default=RUNS, help="where the record directories go")
    ap.add_argument("--results", type=Path, default=RESULTS)
    ap.add_argument("--pins", type=Path, default=PINS)
    ap.add_argument("--allow-binary-mismatch", action="store_true", help="record, and mark not comparable, a binary not built from this commit (a dry run always may)")
    ap.add_argument("--pin", action="store_true", help="write the identity of this binary as the pinned identity and stop")
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args(argv)
    args.out, args.results, args.pins = args.out.resolve(), args.results.resolve(), args.pins.resolve()

    if args.list:
        for key, el in ELEMENTS.items():
            print(f"{key}  {el['kind']:8} caps {el['caps']}  {el['title']}")
        return 0
    exe = args.exe.resolve()
    if not exe.is_file():
        print(f"refused: no program at {exe}", file=sys.stderr)
        return 2
    scratch = args.out / ".identity-home"
    squad = Squad(exe, scratch)
    try:
        if args.pin:
            found = identity(squad)
            args.pins.parent.mkdir(parents=True, exist_ok=True)
            args.pins.write_text(json.dumps(dict(schema="element-identity-1", pinned_at=git("rev-parse", "HEAD"), **found), indent=2, sort_keys=True) + "\n")
            print(f"pinned {args.pins}")
            return 0
        if not args.element:
            ap.error("name an element (--list shows them)")
        element = ELEMENTS.get(args.element)
        refuse_unless_ready(args, element or {})
        element = dict(element)
        args.approve_calls = approved_calls(args.approve_calls, element)
        element["caps"] = {k: (getattr(args, f"cap_{k}") if getattr(args, f"cap_{k}") is not None else v) for k, v in element["caps"].items()}
        binary = binary_identity(exe)
        if not binary["matches_commit"] and not (args.dry_run or args.allow_binary_mismatch):
            raise Refused(f"the binary ({binary['version']}) was not built from commit {binary['commit'][:9]}: build the current commit, or pass --allow-binary-mismatch to record a run that is not comparable")
        if (binary["binary_dirty"] or binary["tree_dirty"]) and not (args.dry_run or args.allow_binary_mismatch):
            raise Refused("the binary or the tree has uncommitted changes: commit and rebuild, or pass --allow-binary-mismatch to record a run that is not comparable")
        found = identity(squad)
        pins = json.loads(args.pins.read_text()) if args.pins.is_file() else {}
        problems = check_pins(found, pins)
        if problems:
            raise Refused("the identity differs from the pin (" + "; ".join(problems) + "): a change to a prompt, kit or process needs the run recipe re-read and `element_run.py --pin` after review")
        refuse_unless_bridge(args, element)
        hosted = engines_for(args)
        if element["kind"] == "blocked":
            return record_blocked(args, element, binary, found, hosted)
        date = now_utc().strftime("%Y-%m-%d")
        run_id, run_dir = next_id(args.out, date, args.element)
        run_dir.mkdir(parents=True)
        squad = Squad(exe, run_dir / "home")
        if hosted["engines"]:
            preflight(squad, hosted)
    except Refused as why:
        print(f"refused: {why}", file=sys.stderr)
        return 2
    except subprocess.TimeoutExpired as why:
        print(f"refused: a check timed out: {why}", file=sys.stderr)
        return 2

    request = REQUEST_FILE.read_text().strip()
    fixture = None
    bridge_before = bridge_usage(args.bridge_port) if hosted["engines"] else {}
    began = time.monotonic()
    exit_code, started, status = None, now_utc(), {}
    try:
        if element["kind"] == "tool":
            fixture = build_fixture(squad, run_dir / "fixture")
            stop_reason, exit_code = run_tool(squad, element, tool_command(element, hosted, fixture, int(element["caps"]["wall"] or 240)), element["caps"], run_dir, args.poll)
        else:
            if hosted["engines"]:
                install_process(squad.home, element["process"])
            start_daemon(squad, hosted, args.approve_calls)
            budget_tokens = element.get("budget_tokens") or int(element["caps"]["tokens"] or 0)
            command = workflow_command(element, hosted, request, budget_tokens, int(element["caps"]["wall"] or 0))
            done = squad.run(*command, timeout=180)
            if done.returncode != 0:
                (run_dir / "submit.log").write_text(done.stdout + done.stderr)
                raise Refused(f"the run was not accepted: {(done.stdout + done.stderr).strip()[:400]}")
            stop_reason, status = watch(squad, element, element["caps"], args.poll)
            status = squad.status() or status
    except Refused as why:
        print(f"refused: {why}", file=sys.stderr)
        return 2
    finally:   # whatever ended the run, a time-out or a Ctrl-C included, leaves no daemon
        wall = time.monotonic() - began
        if element["kind"] == "workflow":
            squad.run("down", timeout=60)
    bridge_after = bridge_usage(args.bridge_port) if hosted["engines"] else {}
    verdict, evidence = oracle(args.element, element, squad.home, fixture, squad, status, exit_code)
    return write_record(args, element, run_id, run_dir, squad, hosted, binary, found, request, fixture, started, wall, stop_reason, status, verdict, evidence, bridge_before, bridge_after)


def record_blocked(args, element: dict, binary: dict, found: dict, hosted: dict) -> int:
    date = now_utc().strftime("%Y-%m-%d")
    run_id, run_dir = next_id(args.out, date, args.element)
    run_dir.mkdir(parents=True)
    record = dict(schema="element-run-1", id=run_id, element=args.element, title=element["title"], status="BLOCKED", blocked=element["blocked"], date=date,
                  access=hosted["access"], provenance=dict(commit=binary["commit"], date=date), comparable="not_comparable", not_comparable_reasons=["blocked: nothing ran"])
    (run_dir / "record.json").write_text(json.dumps(record, indent=2) + "\n")
    append_row(dict(id=run_id, date=date, scenario=f"element-{args.element}", element=args.element, mode="blocked", comparable="not_comparable", validity="",
                    evidence=element["blocked"], raw=str(run_dir.relative_to(REPO)) if run_dir.is_relative_to(REPO) else str(run_dir),
                    squad_commit=binary["commit"], notes="BLOCKED: " + element["title"]), args.results)
    print(f"{run_id}: BLOCKED, {element['blocked']}")
    return 0


def write_record(args, element, run_id, run_dir, squad, hosted, binary, found, request, fixture, started, wall, stop_reason, status, verdict, evidence, bridge_before, bridge_after) -> int:
    home = squad.home
    metrics = metrics_of(home, run_dir, status, wall, bridge_before, bridge_after, element, stop_reason)
    collect(run_dir, home, fixture)
    if status:
        (run_dir / "decisions.json").write_text(json.dumps(status.get("decisions", []), indent=2) + "\n")
        (run_dir / "status.json").write_text(json.dumps(status, indent=2) + "\n")
    elif fixture:
        wanted = "contract.json" if element["tool"] == "architect" else "review.json"
        for path in (fixture / "nodes" / element["item"]).glob(f"pass-1/{wanted}"):
            shutil.copy2(path, run_dir / ("decisions.json" if element["tool"] == "architect" else "decisions-review.json"))
    plan = workflow_dir(home) / "plan.json"
    fixture_hash = file_sha256(plan) if plan.is_file() else (file_sha256(fixture / "plan.json") if fixture and (fixture / "plan.json").is_file() else "")
    prov = dict(commit=binary["commit"], binary_version=binary["version"], binary_sha256=binary["binary_sha256"], process_ids=list(found["process_hashes"]),
                process_hash=sha256(json.dumps(found["process_hashes"], sort_keys=True)), process_hashes=found["process_hashes"], kit_ids=list(found["kits"]), kits=found["kits"],
                kits_hash=found["kits_hash"], prompt_census_sha256=found["prompt_census_sha256"], command_line=[" ".join(c) for c in squad.commands],
                harness_command=[sys.executable, *sys.argv], request_sha256=sha256(request_text(element, request)),
                fixture_sha256=fixture_hash, date=started.strftime("%Y-%m-%d"), binary_matches_commit=binary["matches_commit"], binary_dirty=binary["binary_dirty"], tree_dirty=binary["tree_dirty"])
    reasons = not_comparable_reasons(prov, found, binary, args.dry_run)
    breach = over_cap(dict(tokens=(metrics["tokens_in"] or 0) + (metrics["tokens_out"] or 0), cost=metrics["budget"]["spent_cost_usd"]), element["caps"], wall)
    if breach and not stop_reason.startswith("stopped by the harness"):
        stop_reason = f"stopped by the harness: {breach} (found when the run ended)"
        metrics["stop_reason"] = stop_reason
    stopped_by_cap = stop_reason.startswith("stopped by the harness")
    valid = not stopped_by_cap   # a model that fails the oracle is a valid record with passed false, as in the shootout
    record = dict(schema="element-run-1", id=run_id, element=args.element, title=element["title"], mode="dry-run" if args.dry_run else "hosted", date=prov["date"],
                  metrics=metrics, access=dict(hosted["access"], approved_calls=None if args.dry_run else args.approve_calls,
                                               bridge_report=bridge_after or None), provenance=prov,
                  caps=element["caps"], oracle=dict(passed=verdict, exercised=verdict is True, evidence=evidence), validity="valid" if valid else "invalid",
                  comparable="not_comparable" if reasons else "comparable", not_comparable_reasons=reasons)
    (run_dir / "record.json").write_text(json.dumps(record, indent=2) + "\n")
    m, g = metrics, metrics["gate"]
    tin, cached = m["tokens_in"], m["tokens_cached"]
    append_row(dict(id=run_id, date=prov["date"], scenario=f"element-{args.element}", fixture_sha256=fixture_hash, fixture_provenance="hashed" if fixture_hash else "",
                    runner="element_run.py", runner_version=binary["version"], model=hosted["access"]["model"], model_class="cloud-qwen4-35b" if not args.dry_run else "mock",
                    profile=element.get("process", element.get("tool", "")), harness="scripts/element_run.py@" + (git("log", "-1", "--format=%h", "--", "scripts/element_run.py") or "uncommitted"),
                    requests=m["model_calls"], tool_calls=m["jobs"], tool_failures=g["failed"], input_total=tin, input_uncached=(tin - cached) if tin is not None and cached is not None else None,
                    cache_read=cached, output=m["tokens_out"], peak_request_input=m["peak_request_input"], cost_usd=m["budget"]["spent_cost_usd"], wall_s=m["wall_s"],
                    tests_passed=verdict if verdict is not None else "", validity="valid" if valid else "void",
                    void_reason="" if valid else ("timeout" if ("wall" in stop_reason or "no progress" in stop_reason) else "quota_interrupt"),
                    evidence="" if valid else f"{stop_reason}; {evidence}",
                    raw=str(run_dir.relative_to(REPO)) if run_dir.is_relative_to(REPO) else str(run_dir), notes=evidence,
                    element=args.element, mode=record["mode"], comparable=record["comparable"], squad_commit=binary["commit"], squad_dirty=binary["binary_dirty"] or binary["tree_dirty"],
                    process_hash=prov["process_hash"], kits_hash=prov["kits_hash"], prompt_census_sha256=prov["prompt_census_sha256"], request_sha256=prov["request_sha256"],
                    jobs=m["jobs"], gate_pass=g["passed"], gate_fail=g["failed"], gate_skip=g["skipped"], tests_run=m["tests"]["run"], tests_failed=m["tests"]["failed"],
                    tests_skipped=m["tests"]["skipped"], retries=m["retries"], moves=m["moves"], budget_allowed_tokens=m["budget"]["allowed_tokens"],
                    budget_spent_tokens=m["budget"]["spent_tokens"], stop_reason=stop_reason, authorised_by=hosted["access"]["authorised_by"],
                    session_scoped=hosted["access"]["session_scoped"]), args.results)
    print(f"{run_id}: {record['validity']}, {record['comparable']}; {stop_reason}; {evidence}")
    return 0 if valid and verdict is not False else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
