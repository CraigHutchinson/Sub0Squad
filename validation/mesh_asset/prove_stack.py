"""Prove primitive geometry with an independent contract, or run a live single-owner workflow."""
import argparse
from copy import deepcopy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time

from prove_kit import invoke, record_plan, stage, write_json


def fixture(with_capsule=False):
    """Given contract uses the exported metre-scale, Y-up coordinates."""
    parts = {
        "Base": {"shape": "box", "material": "Teal print", "initialBounds": [[-1, 0, -.75], [1, .55, .75]]},
        "Middle": {"shape": "box", "material": "Ochre", "initialBounds": [[-.7, .55, -.5], [.7, 1.1, .5]]},
        "Top": {"shape": "box", "material": "Violet", "initialBounds": [[-.45, 1.1, -.3], [.45, 1.65, .3]]},
    }
    for part in parts.values():
        part["revisedBounds"] = deepcopy(part["initialBounds"])
    parts["Top"]["revisedBounds"][1][1] = 1.9
    maximum_x = 1
    if with_capsule:
        parts["Capsule"] = {"shape": "capsule", "material": "Ochre",
                            "initialBounds": [[1.2, 0, -.25], [1.7, 1, .25]],
                            "revisedBounds": [[1.2, 0, -.25], [1.7, 1, .25]]}
        maximum_x = 1.7
    return {
        "schema": "mesh-fixture-1", "assetId": "example/primitive-stack", "slotId": "test-yard/stack-01",
        "basis": "metres, right-handed, Y-up", "pivot": [0, 0, 0],
        "socket": {"name": "base-anchor", "position": [0, 0, 0], "xAxis": [1, 0, 0]},
        "initialBounds": [[-1, 0, -.75], [maximum_x, 1.65, .75]],
        "revisedBounds": [[-1, 0, -.75], [maximum_x, 1.9, .75]],
        "materials": ["Ochre", "Teal print", "Violet"], "mappedMaterial": "Teal print",
        "texture": {"dimensions": [64, 64], "seed": 17}, "parts": parts,
        "placement": {"translation": [0, 0, 0], "yawDegrees": 0, "scale": 1,
                      "worldSocket": [0, 0, 0], "worldForward": [0, 0, 1]},
        "provenance": {"licence": "MIT", "source": "Original procedural fixture", "externalAssets": []},
    }


def reference_recipe(with_capsule=False):
    """Scripted control only, never installed in a live Qwen workflow."""
    recipe = {"schema": "mesh-recipe-1", "materials": [
        {"name": "Ochre", "colour": [.86, .36, .055], "metallic": 0},
        {"name": "Violet", "colour": [.32, .11, .65], "metallic": 0}], "blocks": [],
        "revision": {"block": "Top", "above": 1.4, "offset": [0, 0, .25]}}
    for name, part in fixture()["parts"].items():
        lo, hi = part["initialBounds"]
        recipe["blocks"].append({"name": name, "low": [lo[0], -hi[2], lo[1]], "high": [hi[0], -lo[2], hi[1]],
                                 "material": part["material"], "inset": 0})
    if with_capsule:
        recipe["capsules"] = [{"name": "Capsule", "center": [1.45, 0, .5], "radius": .25, "height": 1,
                               "material": "Ochre"}]
    return recipe


def stage_stack(output, with_capsule=False):
    stage(output, "stack", "Primitive stack", fixture(with_capsule), None)
    plan = json.loads((output / "plan.json").read_text())
    plan["items"][0]["card"].update(
        contract="Author three centred cuboids touching face to face. Use the exact named part bounds and materials in the given contract. Revise only the top face of Top upwards.",
        acceptance=["The initial and revised GLB meet every named part bound, shape and material in the supplied contract."])
    write_json(output / "plan.json", plan)


def verify_delivery(output):
    product = output / "product" / "mesh"
    report = json.loads((product / "artefacts.json").read_text())
    chrome = json.loads((product / "browser-report.json").read_text())
    checksum = hashlib.sha256((product / "revised.glb").read_bytes()).hexdigest()
    assert report["status"] == "accepted" and checksum == report["acceptedGlbSha256"] == chrome["glbSha256"]
    assert (product / "initial.blend").is_file() and (product / "revised.blend").is_file()
    assert (product / "browser-preview.png").is_file()
    assert "delivery-evidence" in (output / "store" / "segments" / "delivery-evidence.ndjson").read_text()
    stored = list((output / "store" / "artefacts").glob("*/revised.glb"))
    assert len(stored) == 1 and hashlib.sha256(stored[0].read_bytes()).hexdigest() == checksum
    print(f"Verified editable source, GLB, Chrome preview and delivery evidence at {product}")


def scripted(binary, output):
    stage_stack(output, with_capsule=True)
    record_plan(binary, output)
    good = reference_recipe(with_capsule=True)
    malformed = deepcopy(good)
    malformed["capsules"][0]["height"] = .2
    gap = deepcopy(good)
    gap["blocks"][1]["low"][2] = .65
    for attempt, recipe, status in ((1, malformed, 1), (2, gap, 1), (3, good, 0)):
        path = output / "nodes" / "stack" / f"pass-{attempt}" / "out" / "src" / "asset.mesh.json"
        write_json(path, recipe)
        invoke(binary, "kit-gate", "--workflow-dir", output, "--item", "stack", "--attempt", attempt, expect=status)
        verdict = json.loads((path.parents[2] / "verdict.json").read_text())
        assert verdict["outcome"] == ("fail" if status else "pass"), verdict
        if attempt == 1:
            assert "outside its allowed range" in verdict["forWorker"], verdict
        if attempt == 2:
            assert "Middle: expected bounds" in verdict["forWorker"], verdict
    invoke(binary, "kit-integrate", "--workflow-dir", output)
    verify_delivery(output)


def live(binary, output, endpoint):
    staging = output / "staging"
    workflow = output / "workflow"
    home = output / "home"
    stage_stack(staging)
    environment = dict(os.environ, SUB0SQUAD_HOME=str(home), SUB0SQUAD_CAPTURE="1")
    model = "qwen4-35b-a3b"
    sandbox = Path(__file__).resolve().parents[1] / "antigravity_sandbox"
    if endpoint == "http://127.0.0.1:8096/v1":
        adapter = sandbox / "qwen_token_plan_adapter.py"
    elif endpoint == "http://127.0.0.1:8095/v1":
        adapter = sandbox / "squad_adapter.py"
    else:
        raise ValueError("Use the Qwen Token Plan bridge on http://127.0.0.1:8096/v1 (preferred) or PAYG fallback on http://127.0.0.1:8095/v1")
    engine = f"qwen={adapter},kind=cli-adapter,model={model},ctx=65536,slots=1,offmachine=1"
    started = time.monotonic()

    def command(*args, timeout=60):
        result = subprocess.run([str(binary), *map(str, args)], env=environment, text=True,
                                capture_output=True, timeout=timeout)
        with (output / "workflow-cli.log").open("a") as log:
            log.write(f"{args[0]} {' '.join(map(str, args[1:]))}\n{result.stdout}{result.stderr}\n")
        print(result.stdout, end="", flush=True)
        if result.returncode:
            raise RuntimeError(f"{args[0]} failed: {result.stderr}")
        return result.stdout

    command("up", "--no-portal", "--frontier", "owner_approved_run", "--approve-workflow", "w-000001",
            "--approve-engine", f"qwen={adapter}", "--approve-data", "public", "--approve-calls", 20)
    try:
        command("project", "submit", "--task", "custom", "--sandbox", workflow, "--process", "standard",
                "--agent", "llm", "--engine", engine, "--allow-off-machine", "--data-class", "public",
                "--max-local", 1, "--repair-turns", 3, "--max-tokens", 4096,
                "--budget-tokens", 120000, "--budget-wall", 600)
        command("project", "plan", "w-000001", "--file", staging / "plan.json")
        command("project", "wait", "w-000001", "--timeout", 620, timeout=650)
        verify_delivery(workflow)
    finally:
        try:
            write_json(output / "workflow-status.json", json.loads(command("project", "status", "w-000001", "--json")))
        finally:
            try:
                command("down", timeout=90)
            finally:
                write_json(output / "run.json", {"engine": model, "endpoint": endpoint, "elapsedSeconds": time.monotonic() - started})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--live-qwen", help="Owner-approved existing Qwen bridge URL, including /v1")
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    if args.live_qwen:
        live(args.exe.resolve(), output, args.live_qwen)
    else:
        scripted(args.exe.resolve(), output)


if __name__ == "__main__":
    main()
