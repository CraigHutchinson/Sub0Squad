"""Verify that revising the mood board changes the fresh reviewer's criteria."""
import argparse
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "mesh_asset"))

import mesh_tools  # Locate the registered mesh instruments.
from consumer import digest
from prove_kit import invoke, scripted_completion, stage, write_json


def prove(binary, baseline, output):
    source = baseline / "product" / "mesh"
    candidate = (source / "recipe.json").read_bytes()
    report = json.loads((source / "artefacts.json").read_bytes())
    glb = (source / "revised.glb").read_bytes()
    if digest(glb) != report["acceptedGlbSha256"]:
        raise ValueError("Review briefing proof expects an accepted baseline candidate")
    base = HERE / "mood-board.json"
    variant = output / "new-mood-board.json"
    changed_board = json.loads(base.read_bytes())
    changed_board["revision"] = "hard-court-2-review-fixture"
    edited = next(ref for ref in changed_board["references"] if ref["id"] == "racket-at-a-glance")
    edited["criterion"] = "The open string bed and dark grip remain distinct in the lower-contrast evening preview."
    write_json(variant, changed_board)
    result = {"candidateSha256": digest(candidate), "glbSha256": digest(glb), "reviews": []}
    prompts = []
    for name, board in (("baseline", base), ("changed-theme", variant)):
        workflow = output / name
        contract = json.loads((HERE / "racket.mesh-test.json").read_bytes())
        stage(workflow, "racket", "Tennis racket", contract, board)
        passed = workflow / "nodes" / "racket" / "pass-1"
        draft = passed / "out" / "src" / "asset.mesh.json"
        draft.parent.mkdir(parents=True)
        draft.write_bytes(candidate)
        (passed / "gate.txt").write_text(
            "Baseline mesh evidence exists. Visual judgement requires a render-capable reviewer.\n", encoding="utf-8")
        reply = ("VERDICT: revise\nSTATEMENT | a1 | unmet |\nSTATEMENT | a2 | unmet |\n"
                 "FINDING | evidence | a2 | 3 | S | now | contract | A rendered view is required for the visual statement.\n")
        with scripted_completion((reply,)) as (endpoint, conversations):
            invoke(binary, "llm-reviewer", "--workflow-dir", workflow, "--item", "racket", "--attempt", 1,
                   "--engine", f"scripted-brief-reviewer={endpoint}", "--independence", "other-engine", "--timeout", 15)
        review = json.loads((passed / "review.json").read_bytes())
        if len(conversations) != 1 or review["verdict"] != "revise":
            raise ValueError("Expected one independent review that holds the visual statement for evidence")
        prompts.append(conversations[0])
        pin = contract["provenance"]["visualBrief"]
        if pin["sha256"] not in prompts[-1]:
            raise ValueError("Review omitted the exact board revision")
        result["reviews"].append({"brief": pin, "outcome": review["verdict"]})
    original = "A continuous warm hoop, open string bed and dark wrapped grip read at the play camera."
    changed = edited["criterion"]
    if original not in prompts[0] or original in prompts[1] or changed in prompts[0] or changed not in prompts[1]:
        raise ValueError("The review did not use only its current theme criterion")
    write_json(output / "review-brief-report.json", result)
    print(f"Verified that a mood-board revision changes review criteria for the same asset at {output}")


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
