"""Verify template characters by sampling their exported skin and clip in Chrome."""
import argparse
import json
from pathlib import Path
import struct
import mesh_tools  # Locate the registered mesh instruments.

from consumer import decode_glb, digest, encode_glb
from run import capture_in_chrome, run_stage


HERE = Path(__file__).resolve().parent


def wrong_weights(data):
    doc, binary = decode_glb(data)
    skin = doc["meshes"][0]["primitives"][0]["attributes"]["WEIGHTS_0"]
    accessor = doc["accessors"][skin]
    if accessor["componentType"] != 5126:
        raise ValueError("Test mutation expects float skin weights")
    view = doc["bufferViews"][accessor["bufferView"]]
    binary = bytearray(binary)
    struct.pack_into("<ffff", binary, view.get("byteOffset", 0) + accessor.get("byteOffset", 0), 0, 0, 0, 0)
    return encode_glb(doc, binary)


def prove(kind, blender, chrome, output):
    output.mkdir()
    run_stage([str(blender.absolute()), "--background", "--factory-startup", "--disable-autoexec",
               "--threads", "1", "--python-exit-code", "1", "--python", str(HERE / "character.py"),
               "--", kind, str(output)], output / "author.log", 90)
    glb = (output / f"{kind}.glb").read_bytes()
    facts = {}
    for pose in ("rest", "posed"):
        info, image = capture_in_chrome(chrome, output, glb, pose)
        if info["assetId"] != kind or info["glbSha256"] != digest(glb):
            raise ValueError("Chrome reported a different character")
        if abs(info["footBottom"]) > .035:
            raise ValueError(f"Character misses ground contact in {pose}: {info['footBottom']}")
        (output / f"{pose}.png").write_bytes(image)
        facts[pose] = {**info, "pngSha256": digest(image)}
    if facts["rest"]["pngSha256"] == facts["posed"]["pngSha256"]:
        raise ValueError("The sampled animation does not change the preview")
    joint = "left-arm" if kind == "humanoid" else "tail"
    if facts["rest"]["jointTransforms"][joint] == facts["posed"]["jointTransforms"][joint]:
        raise ValueError(f"The expected joint {joint} did not move")
    if not (facts["rest"]["clip"]["name"] and facts["rest"]["clip"]["durationSeconds"] > 0):
        raise ValueError("The browser did not verify a named animation clip with a duration")
    facts["handoff"] = {"assetId": kind, "glbSha256": digest(glb),
        "metresPerUnit": 1, "localUp": [0, 1, 0], "localForward": [0, 0, 1], "localOrigin": [0, 0, 0],
        "joints": facts["rest"]["jointTransforms"], "clips": [facts["rest"]["clip"]]}
    try:
        capture_in_chrome(chrome, output, wrong_weights(glb), "rest")
    except ValueError as fault:
        if str(fault) != "Skin weights must sum to one":
            raise
        facts["badWeights"] = {"rejected": True, "message": str(fault)}
    else:
        raise ValueError("Chrome accepted the zero-weight fault")
    (output / "character-report.json").write_text(json.dumps(facts, indent=2) + "\n", encoding="utf-8")
    print(f"{kind}: sampled rest and posed frames, kept foot contact, rejected invalid skin weights")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blender", type=Path, required=True)
    parser.add_argument("--chrome", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    for kind in ("humanoid", "quadruped"):
        prove(kind, args.blender, args.chrome, output / kind)


if __name__ == "__main__":
    main()
