"""Local catalogue through the installed CLI and real kit gate. No model or external source."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(sys.argv[1]).resolve()
SOURCE = "src/scale.js"
TEST = "tests/scale.test.mjs"
CODE = "export function twice(x) { return 2 * x; }\n"
SUITE = """import test from 'node:test';
import assert from 'node:assert/strict';
import { twice } from '../src/scale.js';
test('doubles', () => assert.equal(twice(3), 6));
"""


def run(*args, fail=False):
    result = subprocess.run([EXE, *args], capture_output=True, text=True, timeout=120)
    if (result.returncode != 0) != fail:
        raise AssertionError((args, result.returncode, result.stdout, result.stderr))
    return result.stderr + result.stdout if fail else result.stdout


def part(*args):
    return json.loads(run("part", *args, "--json"))


def refused(*args):
    return run("part", *args, fail=True)


def put(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def record(workflow, plan):
    path = workflow / "plan.json"
    put(path, json.dumps(plan))
    run("mock-planner", "--plan", path, "--out", path)


def verified(home, result):
    root = home / "state" / "parts" / "objects" / result["sha256"]
    manifest = (root / "manifest.json").read_bytes()
    assert hashlib.sha256(manifest).hexdigest() == result["sha256"]
    assert json.loads(manifest) == result["manifest"]
    for file in result["manifest"]["files"]:
        content = (root / "files" / file["path"]).read_bytes()
        assert len(content) == file["bytes"] and hashlib.sha256(content).hexdigest() == file["sha256"]
    return root


def capture(home):
    workflow = home / "producer"
    kit = "web/library@1"
    shutil.copytree(ROOT / "registry/kits" / kit, workflow / "kits" / kit)
    plan = {"schema": "plan-4", "task": "double a number", "kit": kit, "project": "example",
            "given": [{"path": TEST, "content": SUITE}],
            "items": [{"id": "scale", "title": "Scale", "goal": "Double an input",
                       "files": [SOURCE], "deps": [], "complexity": 1,
                       "card": {"contract": "twice(number) returns its double", "acceptance": ["twice(3) is 6"]},
                       "gate": {"tests": [TEST], "minTests": 1}}]}
    record(workflow, plan)
    args = ("capture", workflow, "scale", "--name", "studio/scale@1", "--licence", "MIT")
    refused(*args)
    put(workflow / "nodes/scale/pass-1/out" / SOURCE, CODE)
    run("kit-gate", "--workflow-dir", workflow, "--item", "scale", "--attempt", "1")
    result = part(*args)
    assert result == part(*args)
    assert result["scope"] == "producer"
    assert str(home) not in json.dumps(result)
    assert {f["path"] for f in result["manifest"]["files"]} == {SOURCE, TEST}
    root = verified(home, result)
    assert not part("list") and not part("list", "--project", "other")
    scope = ("--project", "producer")
    ref = "studio/scale@1"
    assert part("show", ref, *scope) == result
    assert "twice" in part("show", ref, *scope, "--fold")["fold"]
    assert "twice" in run("part", "show", ref, *scope)
    assert not part("list", *scope, "--target", "native")
    assert part("list", *scope, "--theme", "TRANSFORMS", "--target", "node",
                "--kit", kit, "--query", "double", "--task", "geometry")[0]["ref"] == ref
    assert part("list", "--helpers", "--query", "node-test") == [{"kind": "kit-helper", "name": "node-test"}]
    other = part("capture", workflow, "scale", "--name", "another/scale@1")
    assert [p["ref"] for p in part("list", *scope)] == [other["manifest"]["ref"], ref]
    assert "version" in refused("capture", workflow, "scale", "--name", ref)
    refused("capture", workflow, "scale", "--name", "../escape")
    refused("promote", ref, *scope)
    assert part("promote", ref, *scope, "--personal")["sha256"] == result["sha256"]
    plan["given"][0]["content"] += "// revised\n"
    record(workflow, plan)
    assert "stale" in refused(*args)
    (workflow / "nodes/scale/accepted.files").unlink()
    assert "acceptance" in refused(*args)
    shutil.rmtree(workflow)
    put(home / "state/parts/.stage-interrupted/digest", "partial")
    assert part("list")[0]["ref"] == ref and len(part("list")) == 1
    assert part("verify", ref)["manifest"] == result["manifest"]
    target = root / "files" / SOURCE
    put(target, CODE.replace("2", "3"))
    assert "digest" in refused("verify", ref)
    target.unlink()
    refused("verify", ref)
    put(target, CODE)
    assert part("verify", ref)["sha256"] == result["sha256"]
    put(root / "manifest.json", "{}")
    refused("show", ref)


def accept(workflow, item, files, attempt=1):
    for path, content in files.items():
        put(workflow / "nodes" / item / f"pass-{attempt}" / "out" / path, content)
    run("kit-gate", "--workflow-dir", workflow, "--item", item, "--attempt", str(attempt))


def test_first(home):
    workflow = home / "count"
    fixture = ROOT / "registry/fixtures/text-stats-web"
    plan = json.loads((fixture / "plan.json").read_text())
    for kit in ("web/app@1", "web/library@1"):
        shutil.copytree(ROOT / "registry/kits" / kit, workflow / "kits" / kit)
    record(workflow, plan)
    for item in plan["items"][:2]:
        accept(workflow, item["id"], {p: (fixture / "files" / p).read_text() for p in item["files"]})
    args = ("capture", workflow, "dev-stats", "--name", "stats")
    result = part(*args)
    retained = verified(home, result) / "files"
    test = "tests/stats.test.mjs"
    assert (retained / test).read_text() == (fixture / "files" / test).read_text()
    assert not (retained / "src/page.js").exists()
    plan["scaffold"].append({"path": "src/helper.js", "content": "export const x = 1;"})
    record(workflow, plan)
    assert "stale contract" in refused(*args)
    plan["scaffold"].pop()
    original = plan["items"][1]["card"]["contract"]
    plan["items"][1]["card"]["contract"] += " Return null on empty input."
    record(workflow, plan)
    assert "stale contract" in refused(*args)
    plan["items"][1]["card"]["contract"] = original
    record(workflow, plan)
    path = "src/stats.js"
    for attempt, gap in enumerate((" ", " /* side effect */ "), 2):
        accept(workflow, "dev-stats", {path: f"import{gap}'./page.js';\n" + (fixture / "files" / path).read_text()}, attempt)
        assert "unpackaged import" in refused(*args)


def dependencies(home):
    workflow = home / "math"
    kit = "web/library@1"
    shutil.copytree(ROOT / "registry/kits" / kit, workflow / "kits" / kit)
    source, test = "src/four.js", "tests/four.test.mjs"
    suite = SUITE.replace("twice", "four").replace("scale.js", "four.js").replace(", 6", ", 12")
    plan = {"schema": "plan-4", "task": "scale", "kit": kit, "project": "math",
            "given": [{"path": TEST, "content": SUITE}, {"path": test, "content": suite}],
            "items": [{"id": name, "title": name, "goal": goal, "card": {"contract": goal, "acceptance": [goal]},
                       "files": [src], "deps": deps, "complexity": 1, "gate": {"tests": [case], "minTests": 1}}
                      for name, goal, src, deps, case in (("scale", "double", SOURCE, [], TEST),
                                                        ("four", "quadruple", source, ["scale"], test))]}
    plan["items"].insert(1, {"id": "merged", "title": "Merged", "goal": "Check scaling",
                             "card": {"contract": "Double an input", "acceptance": ["Check the merged API"]},
                             "files": [], "deps": ["scale"], "complexity": 1, "gate": {"tests": [TEST], "minTests": 1}})
    plan["items"][-1]["deps"] = ["merged"]
    record(workflow, plan)
    accept(workflow, "scale", {SOURCE: CODE})
    accept(workflow, "merged", {})
    accept(workflow, "four", {source: "import { twice } from './scale.js';\nexport function four(x) { return twice(twice(x)); }\n"})
    scope = ("--project", "math")
    promote = (*scope, "--personal")
    part("capture", workflow, "scale", "--name", "taken", "--project", "other")
    part("promote", "taken", "--project", "other", "--personal")
    before = part("list")
    dep = part("capture", workflow, "scale", "--name", "scale")
    args = ("capture", workflow, "four", "--name")
    assert "dependency" in refused(*args, "four")
    other = home / "other-producer"
    shutil.copytree(ROOT / "registry/kits" / kit, other / "kits" / kit)
    changed = {**plan, "given": [{"path": TEST, "content": SUITE.replace("twice(3), 6", "twice(4), 8")}, plan["given"][1]]}
    record(other, changed)
    accept(other, "scale", {SOURCE: CODE})
    part("capture", other, "scale", "--name", "different-suite", *scope)
    assert "dependency differs" in refused(*args, "four", "--dependency", "scale=different-suite")
    pin = ("--dependency", "scale=scale")
    part(*args, "taken", *pin)
    assert "version" in refused("promote", "taken", *promote)
    assert part("list") == before
    result = part(*args, "four", *pin)
    assert result["manifest"]["dependencies"] == {"local/scale@1": dep["sha256"]}
    part("promote", "four", *promote)
    accept(workflow, "scale", {SOURCE: CODE.replace("2 * x", "x + x")}, 2)
    part("capture", workflow, "scale", "--name", "scale@2")
    assert "stale dependency" in refused(*args, "four@2", "--dependency", "scale=scale@2")
    shutil.rmtree(workflow)
    assert part("verify", "four")["sha256"] == result["sha256"]
    put(verified(home, dep) / "files" / SOURCE, "changed")
    assert "digest" in refused("verify", "four")


def imports(home):
    directory = home / "input"
    ref = "local/demo@1"
    scope = ("--project", "demo")
    descriptor = {"ref": ref, "kit": "web/library@1", "purpose": "scale", "contract": "twice(x)",
                  "licence": "internal", "sources": [SOURCE], "tests": [TEST]}
    put(directory / SOURCE, CODE)
    put(directory / TEST, SUITE)
    put(directory / "part.json", json.dumps(descriptor))
    refused("import", directory, *scope)
    args = ("import", directory, *scope, "--in-house")
    for bad in ({"sources": [SOURCE, SOURCE]}, {"sources": ["src/../../escape"]}, {"sources": ["/outside"]},
                {"sources": ["src/missing.js"]}, {"command": "run a command"}, {"origin": "external"}):
        put(directory / "part.json", json.dumps({**descriptor, **bad}))
        refused(*args)
    if os.name != "nt":
        (directory / "src/link.js").symlink_to(directory / SOURCE)
        put(directory / "part.json", json.dumps({**descriptor, "sources": ["src/link.js"]}))
        assert "link" in refused(*args)
    put(directory / "part.json", json.dumps(descriptor))
    draft = part(*args)
    assert draft["manifest"]["tests"] == 0 and not part("list", *scope)
    assert part("verify", ref, *scope, "--drafts") == draft
    refused("check", ref, *scope)
    put(directory / SOURCE, "throw Error('use the retained bytes');")
    checked = part("check", ref, *scope, "--in-house")
    assert checked["manifest"]["tests"] > 0 and part("list", *scope)[0]["ref"] == ref
    marker = home / "should-not-exist"
    put(directory / SOURCE, "import {writeFileSync} from 'node:fs'; writeFileSync(" + json.dumps(str(marker)) + ", 'x');")
    put(directory / "part.json", json.dumps({**descriptor, "ref": "other"}))
    part(*args)
    part("show", "other", *scope, "--drafts")
    assert not marker.exists()
    put(directory / SOURCE, CODE.replace("2", "3"))
    put(directory / "part.json", json.dumps({**descriptor, "ref": "broken"}))
    part(*args)
    refused("check", "broken", *scope, "--in-house")
    assert not part("list", *scope, "--query", "broken")


if __name__ == "__main__":
    for scenario in (capture, imports, test_first, dependencies):
        with tempfile.TemporaryDirectory() as temp:
            os.environ["SUB0SQUAD_HOME"] = temp
            os.environ["SUB0SQUAD_WEB_NETWORK"] = "0"
            scenario(Path(temp))
    print("Local catalogue capture, retention, integrity and draft gates passed.")
