"""A captured module consumed by a second project, with no producer or live catalogue."""
from contextlib import contextmanager
import copy
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_part import EXE, ROOT, accept, part, put, record, refused, run

REF = "team/stats@1"
CHILD = "team/longest@1"
MODULE = "src/stats.js"
FIXTURE = ROOT / "registry/fixtures/text-stats-web"
JOURNEY = """import test from 'node:test';
import assert from 'node:assert/strict';
import { withPage } from './helpers/browser.mjs';
test('the actual page counts the supplied words', async () => {
  await withPage({ path: '/index.html' }, async page => {
    await page.fill('#text', 'one seven');
    assert.equal(await page.eval(() => document.querySelector('#stats').textContent),
                 '2 words, 9 characters, longest: seven');
    await page.setContent('<title>Journey complete</title>');
  });
});
"""


@contextmanager
def daemon(home, *consent):
    log = home / "daemon.log"
    with log.open("a") as stream:
        server = subprocess.Popen([EXE, "serve", "--max-jobs", "2", *(consent or ("--frontier", "off")),
                                   "--exit-with", str(os.getpid())], stdout=stream, stderr=subprocess.STDOUT)
        try:
            for _ in range(150):
                if server.poll() is not None:
                    raise RuntimeError(log.read_text())
                if subprocess.run([EXE, "ping"], capture_output=True, timeout=5).returncode == 0:
                    break
                time.sleep(.1)
            else:
                raise RuntimeError(log.read_text())
            yield
        finally:
            if server.poll() is None:
                server.terminate()
            server.wait(timeout=30)


def wait(wf, state):
    for _ in range(450):
        output = run("project", "status", wf, "--json")
        current = json.loads(output)["workflows"][0]
        if current["state"] == state:
            return
        if current["state"] != "running":
            raise AssertionError(output[:1500] + output[-650:])
        time.sleep(.2)
    raise AssertionError(output[-1600:])


def produce(home):
    producer = home / "producer"
    for kit in ("web/library@1", "web/app@1"):
        shutil.copytree(ROOT / "registry/kits" / kit, producer / "kits" / kit)
    plan = json.loads((FIXTURE / "plan.json").read_text())
    producing = copy.deepcopy(plan)
    helper = "src/longest.js"
    suite = "tests/longest.test.mjs"
    producing["given"] = [{"path": suite, "content": """import test from 'node:test';
import assert from 'node:assert/strict';
import { longest } from '../src/longest.js';
test('first of ties', () => assert.equal(longest(['aa', 'bb']), 'aa'));
"""}]
    producing["items"][1]["deps"].append("longest")
    producing["items"].insert(0, {"id": "longest", "kit": "web/library@1", "title": "Find longest",
                                  "goal": "First longest value", "complexity": 1, "files": [helper], "deps": [],
                                  "card": {"contract": "longest(values)", "acceptance": ["first of ties"]},
                                  "gate": {"tests": [suite], "minTests": 1}})
    record(producer, producing)
    accept(producer, "longest", {helper: """export function longest(values) {
  return values.reduce((best, value) => value.length > best.length ? value : best, '');
}
"""})
    part("capture", producer, "longest", "--name", CHILD, "--licence", "MIT")
    test = "tests/stats.test.mjs"
    accept(producer, "test-stats", {test: (FIXTURE / "files" / test).read_text()})
    stats = (FIXTURE / "files" / MODULE).read_text()
    reduce = next(line for line in stats.splitlines() if "longest: found.reduce" in line)
    accept(producer, "dev-stats", {MODULE: "import { longest } from './longest.js';\n" +
                                   stats.replace(reduce, "    longest: longest(found),")})
    result = part("capture", producer, "dev-stats", "--name", REF, "--licence", "MIT",
                  "--dependency", "longest=" + CHILD)
    part("promote", REF, "--project", "producer", "--personal")
    shutil.rmtree(producer)
    plan["scaffold"] = [f for f in plan["scaffold"] if f["path"] != MODULE]
    plan["items"] = plan["items"][2:]
    dev = plan["items"][-1]
    dev["deps"].remove("dev-stats")
    dev["parts"] = [{"ref": REF, "sha256": result["sha256"], "decision": "reuse", "origin": "local",
                     "module": MODULE, "test": "tests/journey.test.mjs", "contract": result["manifest"]["contract"],
                     "examples": result["manifest"].get("examples", []), "reason": "Counting API matches",
                     "rejected": ["Building fresh duplicates the accepted contract"]}]
    plan["given"] = [{"path": "tests/journey.test.mjs", "content": JOURNEY}]
    dev["gate"]["tests"].append(plan["given"][0]["path"])
    return plan, result["sha256"]


def submit(box, *flags):
    return run("project", "submit", "--task", "custom", "--sandbox", box, *flags).split()[0]


def supply(home, wf, plan, fail=False):
    path = home / "supplied.json"
    put(path, json.dumps(plan))
    return run("project", "plan", wf, "--file", path, fail=fail)


def alternatives(home):
    plan = json.loads((FIXTURE / "plan.json").read_text())
    dev = plan["items"][1]
    dev["parts"] = [{"module": MODULE, "origin": "project", "decision": "build",
                     "contract": dev["card"]["contract"], "reason": "Optional version unavailable",
                     "rejected": ["team/stats@2 is missing"]}]
    fresh = home / "fresh"
    wf = submit(fresh, "--parts", "--stop-after", "dev-stats")
    supply(home, wf, plan)
    wait(wf, "paused")
    lock = json.loads((fresh / "parts.lock.json").read_text())
    assert not lock["revisions"] and lock["bindings"][0]["decision"] == "build"
    run("project", "cancel", wf)
    plan["limitations"] = [{"need": "Exact revision", "missing": "team/stats@2",
                            "proposal": "Allow a local implementation", "blocking": True}]
    blocked = submit(home / "mandatory", "--parts")
    supply(home, blocked, plan)
    status = json.loads(run("project", "status", blocked, "--json"))["workflows"][0]
    assert any(r["blocking"] and "team/stats@2" in r["detail"] for r in status["requests"]), status
    assert not any(i["attempts"] for i in status["items"])
    run("project", "cancel", blocked)


def prove(home):
    plan, digest = produce(home)
    # A hand-edited release map cannot authorise a cycle or an absent transitive pin.
    catalogue = home / "state/parts"
    refs = catalogue / "personal/releases/refs.json"
    saved_refs = refs.read_bytes()
    pins = json.loads(saved_refs)
    manifest = (catalogue / "objects" / digest / "manifest.json").read_bytes()
    cyclic = manifest.replace(CHILD.encode(), REF.encode())
    pins[REF] = hashlib.sha256(cyclic).hexdigest()
    put(catalogue / "objects" / pins[REF] / "manifest.json", cyclic.decode())
    put(refs, json.dumps(pins))
    assert "cyclic" in refused("verify", REF)
    put(refs, json.dumps({REF: digest}))
    assert "unknown part" in refused("verify", REF)
    refs.write_bytes(saved_refs)
    box = home / "consumer"
    frozen = ("--workflow-dir", box)
    with daemon(home):
        remote = home / "remote"
        denial = run("project", "submit", "--task", "custom", "--sandbox", remote, "--agent", "llm",
                     "--parts", "--engine", "fake=http://127.0.0.1:9/v1,model=m,offmachine=1",
                     "--allow-off-machine", fail=True)
        assert "local engines" in denial and not (remote / "parts").exists(), denial
        for engine in ("unmarked=http://127.0.0.1:8096/v1,model=m", "cli=/bin/true,kind=cli-adapter,model=m"):
            denial = run("project", "submit", "--task", "custom", "--sandbox", remote, "--agent", "llm",
                         "--parts", "--engine", engine, fail=True)
            assert "local engines" in denial and not (remote / "parts").exists(), denial
        plain = home / "disabled"
        disabled = submit(plain)
        assert "--parts" in supply(home, disabled, plan, fail=True)
        assert not (plain / "parts").exists() and REF not in (plain / "needs-plan.md").read_text()
        run("project", "cancel", disabled)
        alternatives(home)
        wf = submit(box, "--parts", "--stop-after", "dev-page")
        assert REF in (box / "needs-plan.md").read_text()
        assert part("list", *frozen, "--query", "words")[0]["sha256"] == digest
        assert part("show", REF, *frozen)["sha256"] == digest
        child = part("show", CHILD, *frozen)
        refused("list", *frozen, "--project", "producer")
        for mismatch in ({"contract": "different"}, {"sha256": "0" * 64}, {"ref": "team/missing@1"},
                         {"module": "src/other.js"}, {"origin": "external"}, {"decision": "extend"},
                         {"test": "tests/missing.test.mjs"}, {"examples": ["wrong"]}):
            bad = copy.deepcopy(plan)
            bad["items"][-1]["parts"][0].update(mismatch)
            supply(home, wf, bad, fail=True)
        bad = copy.deepcopy(plan)
        bad["items"][-1]["files"].append(MODULE)
        supply(home, wf, bad, fail=True)
        bad = copy.deepcopy(plan)
        bad["kit"] = "web/3d@1"
        assert "incompatible part target" in supply(home, wf, bad, fail=True)
        bad = copy.deepcopy(plan)
        bad["items"][-1]["parts"].append(dict(bad["items"][-1]["parts"][0], module="src/longest.js",
                                                ref=CHILD, sha256="0" * 64))
        assert "conflicting pin" in supply(home, wf, bad, fail=True)
        bad = copy.deepcopy(plan)
        bad["scaffold"][0]["content"] = "import { unknown } from './stats.js';\n" + bad["scaffold"][0]["content"]
        assert "does not export" in supply(home, wf, bad, fail=True)
        assert not (box / "parts.lock.json").exists()
        supply(home, wf, plan)
        wait(wf, "paused")
        lock = box / "parts.lock.json"
        saved = lock.read_bytes()
        assert json.loads(saved)["revisions"][REF]["sha256"] == digest
        assert json.loads(saved)["revisions"][REF]["dependencies"] == {CHILD: child["sha256"]}
        for name, sha in ((REF, digest), (CHILD, child["sha256"])):
            assert part("consumers", name, "--workflow-dir", box) == [
                dict(workflow=str(box), ref=name, sha256=sha)]
        status = json.loads(run("project", "status", wf, "--json"))["workflows"][0]
        assert status["partsId"] == json.loads(saved)["catalogue"]
        assert next(i for i in status["items"] if i["id"] == "dev-page")["parts"][0]["sha256"] == digest
        assert not (box / "nodes/dev-stats").exists()
        assert not (box / "nodes/dev-page/pass-1/out" / MODULE).exists()
        # A passing Node test file cannot supply browser evidence, even when another test opens the page.
        other = home / "node-only"
        unproven = submit(other, "--parts", "--stop-after", "dev-page")
        bad = copy.deepcopy(plan)
        bad["items"][-1]["parts"][0]["test"] = "tests/page.test.mjs"
        supply(home, unproven, bad)
        wait(unproven, "paused")
        refusal = run("kit-integrate", "--workflow-dir", other, fail=True)
        assert "did not exercise" in refusal, refusal
        run("project", "cancel", unproven)

    # Neither a new process nor a repair decision can silently replace a frozen revision.
    shutil.rmtree(home / "state/parts")
    assert part("list") == [] and part("verify", REF, *frozen)["sha256"] == digest
    with daemon(home):
        target = box / "parts/objects" / digest / "files" / MODULE
        source = target.read_bytes()
        put(target, "export const wrong = true;")
        assert "restore the frozen parts" in run("project", "resume", wf, fail=True)
        accepted = box / "nodes/dev-page/accepted.files"
        original = accepted.read_bytes()
        assert "restore the frozen parts" in run("project", "retry", wf, "dev-page", fail=True)
        assert accepted.read_bytes() == original
        refused("verify", REF, *frozen)
        target.write_bytes(source)
        put(lock, "{}")
        assert "parts.lock.json" in run("project", "resume", wf, fail=True)
        lock.write_bytes(saved)
        run("project", "resume", wf)
        wait(wf, "succeeded")
        assert (box / "product" / MODULE).read_bytes() == source
        assert digest in (box / "report.md").read_text()
        assert lock.read_bytes() == saved

    # Deliberately break only the browser consumer. The original Node checks must still pass.
    put(box / "repairs" / MODULE, "throw Error('must not replace a pin');")
    assert "repair would overwrite locked part" in run("kit-integrate", "--workflow-dir", box, fail=True)
    assert (box / "product" / MODULE).read_bytes() == source
    (box / "repairs" / MODULE).unlink()
    attempt = box / "nodes/dev-page/pass-2/out"
    put(attempt / "src/page.js", (FIXTURE / "files/src/page.js").read_text())
    put(attempt / "index.html", (FIXTURE / "files/index.html").read_text().replace("mount(document);", "void mount;"))
    run("kit-gate", "--workflow-dir", box, "--item", "dev-page", "--attempt", "2", fail=True)
    verdict = json.loads((attempt.parent / "verdict.json").read_text())
    assert verdict["outcome"] == "fail" and verdict["failed"] == 1, verdict
    print(f"Verified offline {REF} {digest} and rejected a browser-only failure.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        os.environ["SUB0SQUAD_HOME"] = temp
        os.environ["SUB0SQUAD_WEB_NETWORK"] = "0"
        try:
            prove(Path(temp))
        except Exception:
            log = Path(temp) / "daemon.log"
            if log.exists():
                print(log.read_text()[-2000:], file=sys.stderr)
            raise
