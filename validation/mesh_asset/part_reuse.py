"""Resolve an accepted mesh part from the existing delivery evidence of one workflow."""
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import re


class ReuseRefused(ValueError):
    """A failed reuse check with a stable reason code."""

    def __init__(self, code, detail):
        super().__init__(detail)
        self.code = code


def require(condition, code, detail):
    if not condition:
        raise ReuseRefused(code, detail)


def sha256(content):
    return hashlib.sha256(content).hexdigest()


def regular_bytes(path):
    require(not path.is_symlink() and path.is_file(), "integrity", f"Expected a regular retained file at {path.name}")
    return path.read_bytes()


def flat_filename(name):
    return (isinstance(name, str) and name not in {"", ".", ".."} and
            all(character not in name for character in ("/", "\\", "\0", ":")))


@dataclass(frozen=True)
class AcceptedPart:
    manifest_id: str
    asset_id: str
    glb_sha256: str
    glb: bytes


def published_manifests(workflow):
    store = workflow / "store"
    for directory in (store, store / "segments", store / "artefacts"):
        require(not directory.is_symlink() and directory.is_dir(), "integrity", f"Expected a retained {directory.name} directory")
    segment = store / "segments" / "delivery-evidence.ndjson"
    seen = set()
    for line in regular_bytes(segment).splitlines():
        if not line.strip():
            continue
        event = json.loads(line)
        payload = event.get("payload", {})
        if event.get("kind") != "item.put@1" or payload.get("kind") != "delivery-evidence":
            continue
        record = payload["data"]
        manifest_id = record["manifestId"]
        require(isinstance(manifest_id, str) and re.fullmatch(r"[0-9a-f]{40}", manifest_id),
                "integrity", "Invalid Canvas manifest identity")
        relative_bundle = f"artefacts/{manifest_id}"
        require(record["bundle"] == relative_bundle and record["manifest"] == "artefacts.json" and
                event.get("subject") == f"delivery/evidence/{manifest_id}" and
                payload.get("source") == "squad-kit" and payload.get("layer") == "control",
                "integrity", "Delivery evidence does not name its published bundle")
        if manifest_id in seen:
            continue
        seen.add(manifest_id)
        directory = store / relative_bundle
        require(not directory.is_symlink() and directory.is_dir(), "integrity", "Published bundle is missing")
        manifest_bytes = regular_bytes(directory / "artefacts.json")
        # Canvas contentId uses the Git blob representation of the exact manifest bytes.
        content_id = hashlib.sha1(f"blob {len(manifest_bytes)}\0".encode() + manifest_bytes).hexdigest()
        require(content_id == manifest_id, "integrity", "Retained manifest no longer matches the published Canvas identity")
        yield manifest_id, directory, json.loads(manifest_bytes)


def verified_files(directory, manifest):
    files = {}
    for entry in manifest["files"]:
        name = entry["path"]
        require(flat_filename(name) and name != "artefacts.json" and name not in files,
                "integrity", "Manifest files must be unique flat paths")
        content = regular_bytes(directory / name)
        require(len(content) == entry["bytes"] and sha256(content) == entry["sha256"],
                "integrity", f"Retained file {name} differs from its recorded SHA-256 or length")
        files[name] = content
    required = {"revised.glb", "fixture.json", "adapter-report.json"}
    require(required <= files.keys(), "integrity", "Manifest omits required mesh delivery evidence")
    return files


def require_vector(actual, expected, label):
    require(len(actual) == len(expected) and all(math.isclose(left, right, rel_tol=0, abs_tol=2e-5)
              for left, right in zip(actual, expected)), "placement", f"Delivered {label} differs from the requested placement")


def check_placement(manifest, contract, adapter, slot, placement):
    require(contract["slotId"] == adapter["identity"]["slotId"] == slot,
            "slot", "Accepted mesh belongs to another slot")
    handoff = manifest["handoff"]["placement"]
    require(contract["placement"] == handoff["input"] == placement and handoff == adapter["placement"],
            "placement", "Accepted placement differs from the reuse request")
    angle = math.radians(placement["yawDegrees"])
    scale = placement["scale"]
    cosine, sine = math.cos(angle) * scale, math.sin(angle) * scale
    x, y, z = placement["translation"]
    expected_matrix = [[cosine, 0, sine, x], [0, scale, 0, y], [-sine, 0, cosine, z], [0, 0, 0, 1]]
    matrix = handoff["matrix"]
    require(len(matrix) == 4, "placement", "Delivered placement matrix must have four rows")
    for actual, expected in zip(matrix, expected_matrix):
        require_vector(actual, expected, "transform")
    socket = handoff["socketMatrix"]
    require_vector([row[3] for row in socket[:3]], placement["worldSocket"], "socket")
    orientation = manifest["handoff"]["orientation"]
    require(orientation == adapter["orientation"], "placement", "Delivered orientation evidence is inconsistent")
    require_vector(orientation["worldForward"], placement["worldForward"], "forward axis")


def reuse_part(workflow: Path, *, asset_id: str, glb_sha256: str, slot: str, placement: dict, visual_brief: dict):
    """Read a single exact accepted part and return its verified GLB bytes."""
    require(re.fullmatch(r"[0-9a-f]{64}", glb_sha256), "pin", "An exact accepted GLB SHA-256 pin is required")
    require(set(visual_brief) == {"path", "revision", "sha256"} and bool(visual_brief["path"]) and
            bool(visual_brief["revision"]) and re.fullmatch(r"[0-9a-f]{64}", visual_brief["sha256"]),
            "brief", "The mood board needs its path, revision and SHA-256 pin")
    found = [
        (manifest_id, directory, manifest) for manifest_id, directory, manifest in published_manifests(workflow)
        if manifest.get("schema") == "mesh-fixture-artefacts-1" and manifest.get("status") == "accepted" and
        manifest.get("assetId") == asset_id and manifest.get("acceptedGlbSha256") == glb_sha256
    ]
    require(len(found) == 1, "lookup", "Expected one accepted delivery with the exact asset ID and GLB SHA-256")
    manifest_id, directory, manifest = found[0]
    files = verified_files(directory, manifest)
    glb = files["revised.glb"]
    contract = json.loads(files["fixture.json"])
    adapter = json.loads(files["adapter-report.json"])
    identity = adapter["identity"]
    require(adapter["status"] == "accepted" and identity["placeholder"] is False and
            contract["assetId"] == identity["assetId"] == asset_id and
            identity["acceptedGlbSha256"] == sha256(glb) == glb_sha256,
            "integrity", "Accepted mesh identity differs across delivery evidence")
    check_placement(manifest, contract, adapter, slot, placement)
    require(manifest["provenance"].get("visualBrief") == contract["provenance"].get("visualBrief") == visual_brief,
            "brief", "Accepted mesh was produced for a different mood-board revision")
    return AcceptedPart(manifest_id, asset_id, glb_sha256, glb)
