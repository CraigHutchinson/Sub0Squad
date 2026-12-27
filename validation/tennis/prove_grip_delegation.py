"""Prove a scoped texture child and compose it into an accepted racket without changing geometry."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "mesh_asset"))

import mesh_tools  # Locate the registered mesh instruments.
from consumer import load_prop
from prove_kit import invoke, record_plan, scripted_author, stage, write_json

GRIP_PATH = "src/grip.texture.json"


def sha256(value):
    return hashlib.sha256(value).hexdigest()


def geometry_hash(prop):
    checksum = hashlib.sha256()
    for triangle in prop.triangles:
        checksum.update(triangle.points.astype("<f8").tobytes())
        checksum.update(triangle.uv.astype("<f8").tobytes())
        checksum.update(triangle.surface.name.encode() + b"\0")
    return checksum.hexdigest()


def prove(binary, baseline, output):
    source = baseline / "product"
    original = source / "mesh"
    original_contract = json.loads((original / "fixture.json").read_bytes())
    accepted = json.loads((original / "artefacts.json").read_bytes())
    mesh_recipe = (source / "src" / "asset.mesh.json").read_bytes()
    old_glb = (original / "revised.glb").read_bytes()
    if sha256(old_glb) != accepted["acceptedGlbSha256"]:
        raise ValueError("The baseline GLB differs from the accepted proof")
    if mesh_recipe != (original / "recipe.json").read_bytes():
        raise ValueError("The baseline editable recipe differs from the accepted proof")
    contract = json.loads((HERE / "racket.mesh-test.json").read_bytes())
    contract["texture"]["source"] = GRIP_PATH
    stage(output, "racket", "Tennis racket", contract, HERE / "mood-board.json")
    if original_contract["provenance"]["visualBrief"] != contract["provenance"]["visualBrief"]:
        raise ValueError("Texture delegation must use the same pinned style brief as the baseline")
    plan_file = output / "plan.json"
    plan = json.loads(plan_file.read_bytes())
    parent = plan["items"][0]
    parent["files"] = []
    parent["deps"] = ["racket.grip"]
    plan["scaffold"].append({"path": "src/asset.mesh.json", "content": mesh_recipe.decode("utf-8")})
    plan["items"].append({"id": "racket.grip", "title": "Grip texture", "goal": "Make a dark wrapped racket grip.",
                          "complexity": 1, "files": [GRIP_PATH], "deps": [],
                          "gate": parent["gate"], "card": {"acceptance": parent["card"]["acceptance"]}})
    write_json(plan_file, plan)
    record_plan(binary, output)
    invoke(binary, "kit-gate", "--workflow-dir", output, "--item", "racket", "--attempt", 1, expect=1)
    verdict = json.loads((output / "nodes" / "racket" / "pass-1" / "verdict.json").read_bytes())
    if verdict["outcome"] != "fail":
        raise ValueError("Composition should fail when the texture child has no accepted output")
    grip = {"schema": "grip-texture-1", "seed": 44, "base": [.019, .095, .112], "seam": [.012, .02, .025]}
    scripted_author(binary, output, "racket.grip", (grip | {"seed": -1}, grip),
                    brief=contract["provenance"]["visualBrief"], path=GRIP_PATH, label="scripted-texture")
    invoke(binary, "kit-gate", "--workflow-dir", output, "--item", "racket", "--attempt", 2)
    invoke(binary, "kit-integrate", "--workflow-dir", output)
    product = output / "product"
    mesh = product / "mesh"
    if (product / "src" / "asset.mesh.json").read_bytes() != mesh_recipe:
        raise ValueError("Texture authoring changed the accepted mesh recipe")
    child_bytes = (product / GRIP_PATH).read_bytes()
    if child_bytes != (mesh / "grip.texture.json").read_bytes() or json.loads(child_bytes) != grip:
        raise ValueError("The delivered export did not consume the exact accepted texture recipe")
    new = load_prop((mesh / "revised.glb").read_bytes(), contract, "revised")
    old = load_prop(old_glb, original_contract, "revised")
    old_geometry, new_geometry = geometry_hash(old), geometry_hash(new)
    if old_geometry != new_geometry or not (old.socket == new.socket).all():
        raise ValueError("Texture delegation changed the geometry, UVs, material slots or grip transform")
    material = contract["mappedMaterial"]
    if old.maps[material]["sha256"] == new.maps[material]["sha256"]:
        raise ValueError("The grip texture did not change")
    old_browser = json.loads((original / "browser-report.json").read_bytes())
    new_browser = json.loads((mesh / "browser-report.json").read_bytes())
    if old_browser["pngSha256"] == new_browser["pngSha256"]:
        raise ValueError("Chrome did not show a different grip on the same geometry")
    write_json(output / "grip-delegation-report.json", {
        "geometrySha256": new_geometry, "parentGlbSha256": old.sha256,
        "acceptedGlbSha256": new.sha256, "acceptedGripRecipeSha256": sha256(child_bytes),
        "oldBrowserSha256": old_browser["pngSha256"], "newBrowserSha256": new_browser["pngSha256"],
    })
    print(f"Verified the accepted grip child, unchanged racket geometry and new Chrome preview at {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--baseline", type=Path, required=True, help="Accepted racket workflow from prove_kit.py")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    prove(args.exe.resolve(), args.baseline.resolve(), output)


if __name__ == "__main__":
    main()
