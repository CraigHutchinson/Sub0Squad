"""Prove exact, placement-safe reuse of a real Kit delivery from the same run store."""
import argparse
import json
from pathlib import Path

from part_reuse import ReuseRefused, reuse_part, sha256
from prove_kit import prove as prove_kit, write_json


def prove(binary, output):
    prove_kit(binary, output, racket=True)
    product = output / "product"
    contract = json.loads((product / "mesh" / "fixture.json").read_bytes())
    pin = contract["provenance"]["visualBrief"]
    board_bytes = (product / pin["path"]).read_bytes()
    board = json.loads(board_bytes)
    if sha256(board_bytes) != pin["sha256"] or board["revision"] != pin["revision"]:
        raise RuntimeError("The delivered board differs from the original brief pin")

    # The caller pins a specific prior export. The resolver obtains its own bytes from the run store.
    delivered = (output / "product" / "mesh" / "revised.glb").read_bytes()
    request = {"asset_id": contract["assetId"], "glb_sha256": sha256(delivered),
               "slot": contract["slotId"], "placement": contract["placement"], "visual_brief": pin}
    part = reuse_part(output, **request)
    if part.glb != delivered:
        raise RuntimeError("Reuse did not return the exact accepted GLB")
    results = {}

    def reject(case, reason, **changes):
        try:
            reuse_part(output, **(request | changes))
        except ReuseRefused as refusal:
            if refusal.code != reason:
                raise RuntimeError(f"{case} rejected as {refusal.code}, expected {reason}") from refusal
            results[case] = {"code": refusal.code, "detail": str(refusal)}
        else:
            raise RuntimeError(f"Reuse accepted {case}")

    reject("wrong-digest", "lookup", glb_sha256="0" * 64)
    reject("wrong-logical-id", "lookup", asset_id="tennis/another-racket")
    reject("wrong-slot", "slot", slot="far-player/dominant-hand")
    reject("moved-placement", "placement", placement=request["placement"] | {"translation": [0.3, 0.91, -0.4]})
    changed = json.dumps(board | {"direction": "Unshaded concrete court"}, sort_keys=True).encode()
    reject("changed-brief-content", "brief", visual_brief=pin | {"sha256": sha256(changed)})
    reject("changed-brief-revision", "brief", visual_brief=pin | {"revision": "hard-court-2"})

    bundle = output / "store" / "artefacts" / part.manifest_id
    for member, case in (("revised.glb", "tampered-glb"), ("revised.blend", "tampered-native-source"),
                         ("artefacts.json", "tampered-manifest")):
        path = bundle / member
        before = path.read_bytes()
        try:
            path.write_bytes(bytes([before[0] ^ 1]) + before[1:])
            reject(case, "integrity")
        finally:
            path.write_bytes(before)

    # Recheck the original published bundle once the fault injections have been undone.
    if reuse_part(output, **request) != part:
        raise RuntimeError("Restored store did not resolve to the same accepted part")
    write_json(output / "reuse-report.json", {
        "schema": "mesh-reuse-proof-1", "status": "accepted", "manifestId": part.manifest_id,
        "assetId": part.asset_id, "acceptedGlbSha256": part.glb_sha256, "slotId": request["slot"],
        "placement": request["placement"], "visualBrief": pin, "refusals": results,
    })
    print(f"Verified accepted mesh reuse and {len(results)} refusals at {output / 'reuse-report.json'}")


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
