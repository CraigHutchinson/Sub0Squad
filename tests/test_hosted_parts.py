"""One approved in-house interface. CTest always uses the local, recording adapter."""
import json
import os
from pathlib import Path
import sys
import tempfile
import time
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_part import ROOT, part, put, run
from test_part_workflow import CHILD, REF, daemon, produce, supply

WF = "w-000001"
PIN = "demo/step@1"
MODULE = "src/step.js"
SOURCE = "export function step(x) { return x + 7; }\n"
CONTRACT = "step(x) returns x plus seven for every finite number x."
OUTPUT = "src/advance.js"
TEST = "tests/advance.test.mjs"
CHECK = """import test from 'node:test';
import assert from 'node:assert/strict';
import { advance } from '../src/advance.js';
test('zero', () => assert.equal(advance(0), 14));
test('negative', () => assert.equal(advance(-15), -1));
test('fraction', () => assert.equal(advance(1.25), 15.25));
"""

ADAPTER = r"""#!/usr/bin/env python3
import json, sys
from pathlib import Path
if sys.argv[1] == 'probe':
    print(json.dumps(dict(schema='adapter-probe-1', vendor='fixture', ready=True, missingPrereqs=[])))
    raise SystemExit(0)
task = json.loads(Path(sys.argv[3]).read_text())
with Path(__file__).with_suffix('.calls').open('a') as f:
    print(json.dumps(task), file=f)
Path(task['workspaceDir'], 'src').mkdir(exist_ok=True)
Path(task['workspaceDir'], 'src/advance.js').write_text(
    "import { step } from './step.js';\nexport function advance(x) { return step(step(x)); }\n")
Path(sys.argv[5]).write_text(json.dumps(dict(schema='agent-outcome-1', status='ok',
    identity=dict(vendor='fixture', model=task['model']), nativeArtifacts=['src/advance.js'])))
"""


def approve(endpoint, *pins):
    args = ["--frontier", "owner_approved_run", "--approve-workflow", WF, "--approve-engine", endpoint,
            "--approve-data", "synthetic", "--approve-calls", "1"]
    for pin in pins:
        args += ["--approve-part", pin]
    return args


def submit(engine, project="demo", *extra, fail=False):
    flags = ["--parts-from", project] if project else []
    return run("project", "submit", "--task", "custom", "--agent", "llm", "--parts", *flags,
               "--engine", engine, "--allow-off-machine", "--data-class", "synthetic", *extra, fail=fail).strip()


def status():
    return json.loads(run("project", "status", WF, "--json"))["workflows"][0]


def release(home, ref, licence):
    folder = home / "input"
    suite = "tests/step.test.mjs"
    put(folder / MODULE, SOURCE)
    put(folder / suite, """import test from 'node:test';
import assert from 'node:assert/strict';
import { step } from '../src/step.js';
test('producer only', () => assert.equal(step(2), 9));
""")
    put(folder / "part.json", json.dumps(dict(ref=ref, kit="web/library@1", purpose="Single step",
                                             contract=CONTRACT, licence=licence, sources=[MODULE], tests=[suite])))
    scope = ("--project", "demo", "--in-house")
    part("import", folder, *scope)
    return part("check", ref, *scope)


def plan(revision):
    choice = dict(module=MODULE, origin="local", decision="reuse", ref=PIN, sha256=revision["sha256"],
                  contract=revision["manifest"]["contract"], examples=revision["manifest"].get("examples", []),
                  reason="Use the tested single step twice", rejected=["Duplicating the increment"], test=TEST)
    item = dict(id="dev-advance", title="Two steps", goal="Advance a number by two steps", files=[OUTPUT],
                complexity=1, deps=[], parts=[choice], gate=dict(tests=[TEST], minTests=3),
                card=dict(contract="Export function advance(x). Import the named step function from './step.js' "
                                   "and call it twice, passing the first result into the second call.",
                          acceptance=["Pass all three supplied tests."]))
    return dict(schema="plan-4", task="Make an ES module to apply a single step twice.", project="two-steps",
                kit="web/library@1", items=[item], given=[dict(path=TEST, content=CHECK)])


def offline_denials(home, endpoint, engine, grant):
    # The producer also has a personal copy. It must never fill in an unapproved dependency.
    _, digest = produce(home)
    child = part("show", CHILD, "--project", "producer")["sha256"]
    missing = "producer:" + REF + "=" + digest
    with daemon(home, *approve(endpoint, missing)):
        denied = submit(engine, "producer", fail=True)
        assert "dependency pins" in denied and CHILD not in denied, denied
    internal = release(home, "demo/internal@1", "internal")
    for pins in [[], [grant[:-64] + "0" * 64], ["demo:demo/internal@1=" + internal["sha256"]]]:
        with daemon(home, *approve(endpoint, *pins)):
            denied = submit(engine, fail=True)
            assert "approval" in denied or "licences" in denied, denied
    # A successful closure uses the same default workflow directory after the earlier refusals.
    with daemon(home, *approve(endpoint, missing, "producer:" + CHILD + "=" + child)):
        assert submit(engine, "producer") == WF
        frozen = Path(status()["sandbox"])
        assert {p["ref"] for p in part("list", "--workflow-dir", frozen)} == {REF, CHILD}
        run("project", "cancel", WF)


def changed_lock(home, endpoint, engine):
    revision = release(home, PIN, "MIT")
    consent = approve(endpoint, "demo:" + PIN + "=" + revision["sha256"])
    # Hold the approved worker between reservation and shim launch.
    with patch.dict(os.environ, SUB0SQUAD_TEST_LAUNCH_DELAY_MS="1500"), daemon(home, *consent):
        assert submit(engine) == WF
        box = Path(status()["sandbox"])
        supply(home, WF, plan(revision))
        put(box / "parts.lock.json", "{}")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            records = [json.loads(line) for path in (home / "state/journal").glob("*.ndjson")
                       for line in path.read_text().splitlines(keepends=True) if line.endswith("\n")]
            assert not any(r["type"] == "jobStarted" for r in records)
            if any(r["type"] == "jobFinished" and "parts.lock.json" in r["d"]["note"] for r in records):
                return
            time.sleep(.1)
        raise AssertionError("queued worker failed to detect a changed lock")


def exercise(home, live):
    adapter = ROOT / "validation/antigravity_sandbox/qwen_token_plan_adapter.py" if live else home / "fixture.py"
    if not live:
        put(adapter, ADAPTER)
        adapter.chmod(0o700)
    endpoint = "qwen-token-plan=" + str(adapter)
    engine = endpoint + ",kind=cli-adapter,model=qwen4-35b-a3b,ctx=65536,slots=2,offmachine=1"
    revision = release(home, PIN, "MIT")
    grant = "demo:" + PIN + "=" + revision["sha256"]
    consent = approve(endpoint, grant)
    if live:
        print(run("preflight", "--engine", engine, "--engine",
                  "plan-token-plan=http://127.0.0.1:8096/v1,model=qwen4-35b-a3b,ctx=131072,slots=2,offmachine=1"))
    else:
        # Run the independent closure proof in its own installation with its own ID sequence.
        with tempfile.TemporaryDirectory() as temp, patch.dict(os.environ, SUB0SQUAD_HOME=temp):
            offline_denials(Path(temp), endpoint, engine, grant)
        with tempfile.TemporaryDirectory() as temp, patch.dict(os.environ, SUB0SQUAD_HOME=temp):
            changed_lock(Path(temp), endpoint, engine)
        release(home, "demo/private-sentinel@1", "MIT")
        put(home / "state/parts/personal/releases/refs.json", "must never be opened")
    with daemon(home, *consent):
        if not live:
            local = engine.removesuffix(",offmachine=1")
            for worker, project, flags in [(local, "demo", []), (engine, "wrong", []), (engine, "", []),
                                           (engine.replace("fixture.py", "other.py"), "demo", []),
                                           (engine, "demo", ["--data-class", "private"]),
                                           (engine, "demo", ["--task", "calculator-web"]),
                                           (engine, "demo", ["--process", "planned"]),
                                           (engine, "demo", ["--start-from", "plan"]),
                                           (engine, "demo", ["--sandbox", home / "input"])]:
                submit(worker, project, *flags, fail=True)
        assert submit(engine) == WF
        state = status()
        box = Path(state["sandbox"])
        assert state["partsProject"] == "demo"
        assert [p["ref"] for p in part("list", "--workflow-dir", box)] == [PIN]
        assert "private-sentinel" not in (box / "needs-plan.md").read_text()
        assert "outputRef" not in (box / "needs-plan.md").read_text()
    if not live:
        for args in [[], approve(endpoint, grant[:-64] + "1" * 64)]:
            with daemon(home, *args):
                assert "approval" in supply(home, WF, plan(revision), fail=True)
                assert not (box / "parts.lock.json").exists()
        assert not adapter.with_suffix(".calls").exists()
    with daemon(home, *consent):
        if not live:
            proposal = part("create", "demo/extra@1", "--module", MODULE, "--contract", CONTRACT,
                            "--request", "Make a module", "--test", home / "input/tests/step.test.mjs")
            assert "local workflow" in supply(home, WF, proposal, fail=True)
            assert not adapter.with_suffix(".calls").exists()
        supply(home, WF, plan(revision))
        deadline = time.monotonic() + (600 if live else 60)
        while (current := status())["state"] != "succeeded":
            if current["state"] != "running" or any(r["blocking"] for r in current["requests"]) or time.monotonic() > deadline:
                outcome = box / "nodes/dev-advance/pass-1/outcome.json"
                raise AssertionError((current.get("note"), current.get("requests"), outcome.read_text() if outcome.exists() else ""))
            time.sleep(.25)
        assert (box / "product" / MODULE).read_text() == SOURCE
        assert "./step.js" in (box / "product" / OUTPUT).read_text()
        lock = json.loads((box / "parts.lock.json").read_text())
        assert lock["revisions"][PIN]["sha256"] == revision["sha256"]
        print("Verified", PIN, revision["sha256"], lock["kitHash"], status()["state"])
        if not live:
            task = json.loads(adapter.with_suffix(".calls").read_text())
            assert task["offMachine"] and task["allowedWritePaths"] == [OUTPUT]
            prompt = task["promptText"]
            assert CONTRACT in prompt and MODULE in prompt
            assert all(s not in prompt for s in ("private-sentinel", "producer only", SOURCE.strip()))


if __name__ == "__main__":
    assert sys.argv[2:] in ([], ["--live-token-plan"])
    with tempfile.TemporaryDirectory() as temp:
        os.environ["SUB0SQUAD_HOME"] = temp
        os.environ["SUB0SQUAD_WEB_NETWORK"] = "0"
        try:
            exercise(Path(temp), sys.argv[2:] == ["--live-token-plan"])
        except Exception:
            log = Path(temp) / "daemon.log"
            if log.exists():
                print(log.read_text()[-2400:], file=sys.stderr)
            raise
