"""Install the opt-in proving kit and drive its real gate and integrator."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess


HERE = Path(__file__).resolve().parent


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def invoke(binary, *args, expect=0):
    result = subprocess.run([str(binary), *map(str, args)], capture_output=True, text=True, timeout=160)
    print(result.stdout, end="")
    if result.returncode != expect:
        raise RuntimeError(f"{args[0]} exited {result.returncode}, expected {expect}\n{result.stderr}")
    return result.stdout


def stage(output):
    kit = output / "kits" / "3d" / "mesh@1"
    instruments = kit / "files" / "tests" / "helpers" / "mesh"
    instruments.mkdir(parents=True)
    shutil.copyfile(HERE / "kit.json", kit / "kit.json")
    for name in ("author.py", "consumer.py", "run.py", "preview.html"):
        shutil.copyfile(HERE / name, instruments / name)
    write_json(output / "plan.json", {
        "schema": "plan-4", "task": "Produce the signal relay mesh",
        "kit": "3d/mesh@1", "project": "Signal relay",
        "given": [{"path": "tests/relay.mesh-test.json", "content": (HERE / "fixture.json").read_text(encoding="utf-8")}],
        "items": [{"id": "relay", "title": "Signal relay", "goal": "Make and revise the relay",
                   "files": ["src/asset.mesh.json"], "deps": [], "complexity": 1,
                   "card": {"contract": "Deliver the signal relay in the reserved placement.",
                            "acceptance": ["Meet the given mesh contract."]},
                   "gate": {"tests": ["tests/relay.mesh-test.json"], "minTests": 1}}],
    })


def prove(binary, output):
    stage(output)
    recipe = json.loads((HERE / "recipe.json").read_text(encoding="utf-8"))
    invalid = {**recipe, "command": "unexpected field"}
    for number, value, status in ((1, invalid, 1), (2, recipe, 0)):
        attempt = output / "nodes" / "relay" / f"pass-{number}"
        write_json(attempt / "out" / "src" / "asset.mesh.json", value)
        invoke(binary, "kit-gate", "--workflow-dir", output, "--item", "relay", "--attempt", number, expect=status)
        verdict = json.loads((attempt / "verdict.json").read_text(encoding="utf-8"))
        assert verdict["outcome"] == ("fail" if status else "pass"), verdict
    invoke(binary, "kit-integrate", "--workflow-dir", output)
    product = output / "product" / "mesh"
    manifest = json.loads((product / "artefacts.json").read_text(encoding="utf-8"))
    chrome = json.loads((product / "browser-report.json").read_text(encoding="utf-8"))
    digest = hashlib.sha256((product / "revised.glb").read_bytes()).hexdigest()
    assert digest == manifest["acceptedGlbSha256"] == chrome["glbSha256"]
    assert all(abs(a - b) < 1e-6 for a, b in zip(manifest["handoff"]["orientation"]["worldForward"], [1, 0, 0]))
    assert manifest["handoff"]["articulation"] == {"joints": [], "clips": []}
    assert manifest["handoff"]["socket"]["name"] == "power-out"
    segment = output / "store" / "segments" / "delivery-evidence.ndjson"
    assert "delivery-evidence" in segment.read_text(encoding="utf-8")
    stored = list((output / "store" / "artefacts").glob("*/revised.glb"))
    assert len(stored) == 1 and stored[0].read_bytes() == (product / "revised.glb").read_bytes()
    print(f"Verified the Kit gate, independent Chrome import and retained evidence at {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    prove(args.exe.resolve(), output)


if __name__ == "__main__":
    main()
