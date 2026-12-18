"""Load a retained racket into the named animated hand of the template player in Chrome."""
import argparse
import base64
import json
import math
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "mesh_asset"))

import mesh_tools  # Locate the registered mesh instruments.
from consumer import digest
from part_reuse import reuse_part
from run import capture_in_chrome


def prove(chrome, player, racket, output):
    retained = racket / "product" / "mesh"
    manifest = json.loads((retained / "artefacts.json").read_bytes())
    fixture = json.loads((retained / "fixture.json").read_bytes())
    part = reuse_part(racket, asset_id=fixture["assetId"], glb_sha256=manifest["acceptedGlbSha256"],
                      slot=fixture["slotId"], placement=fixture["placement"],
                      visual_brief=fixture["provenance"]["visualBrief"])
    socket = {"assetId": part.asset_id, "glbSha256": part.glb_sha256, "slot": fixture["slotId"],
              "joint": "left-hand", "handleRollDegrees": 75, "socket": manifest["handoff"]["socket"]}
    if socket["slot"] != "near-player/dominant-hand":
        raise ValueError("Expected the near player's dominant-hand slot")
    script = (HERE / "socket-attachment.js").read_text(encoding="utf-8")
    script = script.replace("__ATTACHMENT_GLB__", base64.b64encode(part.glb).decode("ascii"))

    def script_with(contract):
        return script.replace("__ATTACHMENT_CONTRACT__", json.dumps(contract))

    source = json.loads((player / "character-report.json").read_bytes())
    if source["handoff"]["glbSha256"] != digest((player / "humanoid.glb").read_bytes()):
        raise ValueError("Player bytes differ from the verified native/GLB proof")
    glb = (player / "humanoid.glb").read_bytes()
    report = {"playerSha256": digest(glb), "racketSha256": part.glb_sha256,
              "racketManifestId": part.manifest_id, "poses": {}}
    for pose in ("rest", "posed"):
        stage = output / pose
        stage.mkdir()
        info, image = capture_in_chrome(chrome, stage, glb, pose, script_with(socket))
        if info["glbSha256"] != report["playerSha256"] or info["attachment"]["triangles"] <= 0:
            raise ValueError("Chrome did not draw the accepted player and racket")
        grip = info["attachment"]["gripWorld"]
        joint = info["jointTransforms"][socket["joint"]]
        if any(not math.isclose(a, b, rel_tol=0, abs_tol=1e-6) for a, b in zip(grip[12:15], joint[12:15])):
            raise ValueError("The rendered grip origin does not match the animated joint")
        (stage / "preview.png").write_bytes(image)
        report["poses"][pose] = {"attachment": info["attachment"], "pngSha256": digest(image)}
    rest, posed = (report["poses"][pose] for pose in ("rest", "posed"))
    if rest["pngSha256"] == posed["pngSha256"] or rest["attachment"]["placement"] == posed["attachment"]["placement"]:
        raise ValueError("The held racket did not move with the arm")
    bad = output / "bad-socket"
    bad.mkdir()
    wrong_socket = socket | {"socket": socket["socket"] | {"name": "missing-grip"}}
    try:
        capture_in_chrome(chrome, bad, glb, "rest", script_with(wrong_socket))
    except ValueError as fault:
        if str(fault) != "Held asset must export its named socket":
            raise
        report["badSocket"] = str(fault)
    else:
        raise ValueError("Chrome accepted a racket with the wrong socket")
    (output / "attachment-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified the retained racket follows the animated hand in Chrome at {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chrome", type=Path, required=True)
    parser.add_argument("--player", type=Path, required=True, help="Humanoid output directory from prove_characters.py")
    parser.add_argument("--racket", type=Path, required=True, help="Racket workflow output directory from prove_kit.py")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if any(args.output.iterdir()):
        parser.error("Output directory must be empty")
    prove(args.chrome, args.player, args.racket, args.output)


if __name__ == "__main__":
    main()
