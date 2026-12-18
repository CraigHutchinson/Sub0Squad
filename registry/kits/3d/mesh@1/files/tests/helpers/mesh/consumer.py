"""Independent consumer of the fixture's static GLB profile. Does not import bpy."""
from dataclasses import dataclass
import hashlib
import io
import json
import math
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw


class Refusal(ValueError):
    """A failed interchange check with a stable report code."""

    def __init__(self, code, detail):
        super().__init__(detail)
        self.code = code


def require(condition, code, detail):
    if not condition:
        raise Refusal(code, detail)


def close(actual, expected):
    return np.allclose(actual, expected, rtol=0, atol=2e-5)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def decode_glb(data):
    require(len(data) >= 28, "profile", "GLB header or chunks are absent")
    magic, version, length = struct.unpack_from("<4sII", data)
    require((magic, version, length) == (b"glTF", 2, len(data)), "profile", "Invalid GLB v2 header")
    offset = 12
    chunks = []
    while offset < len(data):
        require(offset + 8 <= len(data), "profile", "Truncated GLB chunk header")
        size, kind = struct.unpack_from("<I4s", data, offset)
        offset += 8
        require(size % 4 == 0 and offset + size <= len(data), "profile", "Invalid GLB chunk extent")
        chunks.append((kind, data[offset:offset + size]))
        offset += size
    require([kind for kind, _ in chunks] == [b"JSON", b"BIN\0"], "profile", "Expected one JSON and one BIN chunk")
    return json.loads(chunks[0][1]), chunks[1][1]


def encode_glb(doc, binary):
    """Repack JSON-only fault mutations with the unchanged exported BIN chunk."""
    encoded = json.dumps(doc, separators=(",", ":")).encode()
    encoded += b" " * (-len(encoded) % 4)
    chunks = struct.pack("<I4s", len(encoded), b"JSON") + encoded + struct.pack("<I4s", len(binary), b"BIN\0") + binary
    return struct.pack("<4sII", b"glTF", 2, len(chunks) + 12) + chunks


def transform(node):
    require("matrix" not in node, "profile", "The fixture uses node TRS")
    x, y, z, w = node.get("rotation", [0, 0, 0, 1])
    require(close(x*x + y*y + z*z + w*w, 1), "profile", "Node quaternion is not normalised")
    rotation = np.array([
        [1 - 2*(y*y + z*z), 2*(x*y - z*w), 2*(x*z + y*w)],
        [2*(x*y + z*w), 1 - 2*(x*x + z*z), 2*(y*z - x*w)],
        [2*(x*z - y*w), 2*(y*z + x*w), 1 - 2*(x*x + y*y)],
    ])
    matrix = np.eye(4)
    matrix[:3, :3] = rotation @ np.diag(node.get("scale", [1, 1, 1]))
    matrix[:3, 3] = node.get("translation", [0, 0, 0])
    return matrix


def place(points, matrix):
    return points @ matrix[:3, :3].T + matrix[:3, 3]


def bounds(points):
    return np.stack((points.min(axis=0), points.max(axis=0)))


@dataclass
class Surface:
    name: str
    colour: np.ndarray
    texture: np.ndarray | None = None


@dataclass
class Triangle:
    points: np.ndarray
    surface: Surface
    uv: np.ndarray | None = None


@dataclass
class Prop:
    asset_id: str
    triangles: list
    socket: np.ndarray
    local_bounds: np.ndarray
    sha256: str
    materials: list
    maps: dict


def bytes_view(doc, binary, index):
    view = doc["bufferViews"][index]
    offset = view.get("byteOffset", 0)
    length = view["byteLength"]
    require(view["buffer"] == 0 and 0 <= offset <= offset + length <= len(binary), "profile", "Buffer view outside BIN")
    return view, binary[offset:offset + length]


def accessor(doc, binary, index, shape, components):
    spec = doc["accessors"][index]
    component = spec["componentType"]
    require(spec["type"] == shape and component in components and "sparse" not in spec and
            not spec.get("normalized", False), "profile", "Unsupported accessor layout")
    dtype = np.dtype({5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[component])
    width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[shape]
    view, payload = bytes_view(doc, binary, spec["bufferView"])
    item_bytes = width * dtype.itemsize
    stride = view.get("byteStride", item_bytes)
    offset = spec.get("byteOffset", 0)
    count = spec["count"]
    require(stride >= item_bytes and count > 0 and offset >= 0 and
            offset + (count - 1)*stride + item_bytes <= len(payload), "profile", "Accessor outside buffer view")
    values = np.ndarray((count, width), dtype=dtype, buffer=payload, offset=offset, strides=(stride, dtype.itemsize))
    require(np.isfinite(values).all(), "profile", "Non-finite accessor value")
    return values


def root_index(doc):
    roots = doc["scenes"][doc.get("scene", 0)]["nodes"]
    require(len(roots) == 1, "identity", "The GLB must contain exactly one asset root")
    return roots[0]


def surfaces(doc, binary, fixture):
    result = []
    maps = {}
    for material in doc["materials"]:
        name = material["name"]
        pbr = material.get("pbrMetallicRoughness", {})
        reference = pbr.get("baseColorTexture")
        colour = np.power(pbr.get("baseColorFactor", [1, 1, 1, 1])[:3], 1 / 2.2)
        surface = Surface(name, colour)
        if reference is not None:
            require(reference.get("texCoord", 0) == 0, "map", "Base-colour map must use TEXCOORD_0")
            tex = doc["textures"][reference["index"]]
            image = doc["images"][tex["source"]]
            require(image.get("mimeType") == "image/png" and "bufferView" in image and "uri" not in image,
                    "map", "Base-colour map must be an embedded PNG")
            _, payload = bytes_view(doc, binary, image["bufferView"])
            with Image.open(io.BytesIO(payload)) as decoded:
                require(decoded.format == "PNG" and list(decoded.size) == fixture["texture"]["dimensions"],
                        "map", "Unexpected base-colour map format or dimensions")
                rgb = np.array(decoded.convert("RGB"))
            unique = len(np.unique(rgb.reshape(-1, 3), axis=0))
            require(unique > 4, "map", "Base-colour map has no usable pattern")
            surface.texture = rgb
            maps[name] = {"sha256": digest(payload), "dimensions": list(decoded.size), "uniqueColours": unique,
                          "colourSpace": "sRGB base colour"}
        result.append(surface)
    require(sorted(s.name for s in result) == fixture["materials"], "materials", "Unexpected material slots")
    require(set(maps) == {fixture["mappedMaterial"]}, "map", "Required base-colour map missing or misassigned")
    return result, maps


def check_parts(parts, fixture, revision):
    """Check an optional owner-supplied part contract against decoded GLB geometry."""
    expected = fixture.get("parts")
    if expected is None:
        return
    require(set(parts) == set(expected), "parts", f"Expected mesh parts {sorted(expected)}, decoded {sorted(parts)}")
    for name, spec in expected.items():
        triangles = parts[name]
        points = np.concatenate([triangle.points for triangle in triangles])
        lo, hi = np.array(spec[f"{revision}Bounds"])
        require(close(bounds(points), [lo, hi]), "parts", f"{name}: expected bounds {[lo.tolist(), hi.tolist()]}, decoded {bounds(points).tolist()}")
        require({triangle.surface.name for triangle in triangles} == {spec["material"]},
                "parts", f"{name}: expected material {spec['material']}")
        if spec["shape"] == "box":
            # An exact cuboid has eight corners and two triangles on each face.
            corners = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
            require(len(triangles) == 12 and all(any(close(point, corner) for corner in corners) for point in points)
                    and all(any(close(corner, point) for point in points) for corner in corners),
                    "parts", f"{name}: expected eight box corners and twelve triangles")
            for axis in range(3):
                for level in (lo[axis], hi[axis]):
                    face = [t for t in triangles if close(t.points[:, axis], level)]
                    require(len(face) == 2, "parts", f"{name}: incomplete box face")
        elif spec["shape"] == "capsule":
            center = (lo + hi) / 2
            radius = (hi[0] - lo[0]) / 2
            half = (hi[1] - lo[1]) / 2 - radius
            local = points - center
            local[:, 1] -= np.clip(local[:, 1], -half, half)
            require(radius > 0 and half >= 0 and close(hi[2] - lo[2], 2 * radius)
                    and len(triangles) > 12 and close(np.linalg.norm(local, axis=1), radius),
                    "parts", f"{name}: expected a Y-up capsule of the specified radius and height")
        else:
            raise Refusal("parts", f"{name}: unknown contract shape {spec['shape']}")


def load_prop(data, fixture, revision):
    doc, binary = decode_glb(data)
    require(doc["asset"]["version"] == "2.0" and not doc.get("extensionsUsed") and
            not doc.get("extensionsRequired") and not doc.get("animations") and not doc.get("skins"),
            "profile", "Only extension-free static glTF is supported")
    buffers = doc.get("buffers", [])
    require(len(buffers) == 1 and "uri" not in buffers[0] and
            0 <= len(binary) - buffers[0]["byteLength"] <= 3, "profile", "The entire buffer must be embedded")
    root = root_index(doc)
    asset = doc["nodes"][root]
    require(asset.get("extras", {}).get("assetId") == fixture["assetId"], "identity", "Asset ID mismatch")
    require(close(asset.get("translation", [0, 0, 0]), fixture["pivot"]), "pivot", "Asset pivot moved")
    require(close(asset.get("scale", [1, 1, 1]), [1, 1, 1]), "units", "Asset is not authored at metre scale")
    require(close(transform(asset)[:3, :3], np.eye(3)), "axis", "Asset root basis changed")

    materials, maps = surfaces(doc, binary, fixture)
    triangles = []
    parts = {}
    sockets = []
    seen = set()

    def visit(index, parent):
        require(index not in seen, "profile", "A node is instanced or cyclic")
        seen.add(index)
        node = doc["nodes"][index]
        matrix = parent @ transform(node)
        if node.get("extras", {}).get("socketId") == fixture["socket"]["name"]:
            sockets.append(matrix)
        if "mesh" in node:
            start = len(triangles)
            for primitive in doc["meshes"][node["mesh"]]["primitives"]:
                require(primitive.get("mode", 4) == 4 and "indices" in primitive, "profile", "Expected indexed triangles")
                attr = primitive["attributes"]
                points = place(accessor(doc, binary, attr["POSITION"], "VEC3", {5126}), matrix)
                indices = accessor(doc, binary, primitive["indices"], "SCALAR", {5121, 5123, 5125})
                require(int(indices.max()) < len(points) and len(indices) % 3 == 0, "profile", "Invalid triangle indices")
                surface = materials[primitive["material"]]
                uv = accessor(doc, binary, attr["TEXCOORD_0"], "VEC2", {5126}) if "TEXCOORD_0" in attr else None
                require(uv is None or len(uv) == len(points), "profile", "UV count does not match positions")
                require(surface.texture is None or uv is not None, "map", "Mapped primitive is missing UVs")
                for triple in indices.reshape(-1, 3):
                    triangles.append(Triangle(points[triple], surface, None if uv is None else uv[triple]))
            if "parts" in fixture:
                name = node.get("name")
                require(name and name not in parts, "parts", "Mesh part names must be unique")
                parts[name] = triangles[start:]
        for child in node.get("children", []):
            visit(child, matrix)

    visit(root, np.eye(4))
    require(bool(triangles), "geometry", "The imported asset contains no triangles")
    check_parts(parts, fixture, revision)
    local_bounds = bounds(np.concatenate([t.points for t in triangles]))
    expected = fixture[f"{revision}Bounds"]
    require(close(local_bounds, expected), "bounds", f"Expected {expected}, decoded {local_bounds.tolist()}")
    require(len(sockets) == 1, "socket", "Expected exactly one named socket")
    socket = sockets[0]
    require(close(socket[:3, 3], fixture["socket"]["position"]) and close(socket[:3, 0], fixture["socket"]["xAxis"]),
            "socket", f"Socket transform mismatch: {socket.tolist()}")
    require(sorted({t.surface.name for t in triangles}) == fixture["materials"], "materials", "A material is unused")
    return Prop(fixture["assetId"], triangles, socket, local_bounds, digest(data), fixture["materials"], maps)


def placement_matrix(placement):
    angle = math.radians(placement["yawDegrees"])
    rotation = [0, math.sin(angle / 2), 0, math.cos(angle / 2)]
    return transform({"translation": placement["translation"], "rotation": rotation,
                      "scale": [placement["scale"]] * 3})


def proxy_triangles(extents):
    low, high = extents
    points = np.array([[x, y, z] for x in (low[0], high[0]) for y in (low[1], high[1]) for z in (low[2], high[2])])
    faces = ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3))
    surface = Surface("Reserved volume proxy", np.array([0.39, 0.5, 0.62]))
    return [Triangle(points[list(triple)], surface) for a, b, c, d in faces for triple in ((a, b, c), (a, c, d))]


def review_camera(proxy, matrix):
    world = place(np.concatenate([triangle.points for triangle in proxy]), matrix)
    low, high = world.min(axis=0), world.max(axis=0)
    target = (low + high) / 2
    width = float(np.linalg.norm(high - low))
    eye = target + width * np.array([1.3, 0.7, 1.02])
    return {"eye": eye.tolist(), "target": target.tolist(), "frame": [720, 576], "orthoWidth": 1.52 * width}


def unit(vector):
    return vector / np.linalg.norm(vector)


def render(triangles, matrix, mode, target, camera, label):
    width, height = camera["frame"]
    eye = np.array(camera["eye"])
    forward = unit(np.array(camera["target"]) - eye)
    right = unit(np.cross(forward, [0, 1, 0]))
    up = np.cross(right, forward)
    scale = width / camera["orthoWidth"]
    light = unit(np.array([1.2, 1.8, 0.7]))
    camera_axes = np.stack([right * scale, -up * scale, forward])
    shade = np.linspace(34, 18, height, dtype=np.uint8)[:, None]
    pixels = np.empty((height, width, 3), dtype=np.uint8)
    pixels[:] = np.stack([shade, shade + 8, shade + 13], axis=-1)
    depth = np.full((height, width), np.inf)

    for triangle in triangles:
        world = place(triangle.points, matrix)
        projected = (world - camera["target"]) @ camera_axes.T + [width / 2, height / 2, 0]
        a, b, c = projected
        lower = np.maximum(np.floor(projected[:, :2].min(axis=0)).astype(int), [0, 0])
        upper = np.minimum(np.ceil(projected[:, :2].max(axis=0)).astype(int), [width - 1, height - 1])
        left, top = lower
        right_edge, bottom = upper
        if left > right_edge or top > bottom:
            continue
        denominator = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(denominator) < 1e-9:
            continue
        y, x = np.mgrid[top:bottom + 1, left:right_edge + 1] + 0.5
        wa = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / denominator
        wb = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / denominator
        wc = 1 - wa - wb
        z = wa * a[2] + wb * b[2] + wc * c[2]
        depth_window = depth[top:bottom + 1, left:right_edge + 1]
        hit = (wa >= -1e-9) & (wb >= -1e-9) & (wc >= -1e-9) & (z < depth_window)
        depth_window[hit] = z[hit]
        normal = unit(np.cross(world[1] - world[0], world[2] - world[0]))
        intensity = 0.40 + 0.60 * max(0, float(normal @ light))
        colour = triangle.surface.colour
        if mode == "clay":
            colour = np.array([0.84, 0.80, 0.75])
        elif triangle.surface.texture is not None:
            tex = triangle.surface.texture
            uv = np.stack([wa[hit], wb[hit], wc[hit]], axis=1) @ triangle.uv
            u, v = np.clip(uv, 0, 1).T
            colour = colour * tex[(v * (tex.shape[0] - 1)).astype(int), (u * (tex.shape[1] - 1)).astype(int)] / 255
        pixels[top:bottom + 1, left:right_edge + 1][hit] = np.uint8(255 * intensity * colour)

    coverage = np.isfinite(depth)
    covered = int(coverage.sum())
    require(covered > width * height // 40, "preview", "Imported geometry is not visible in frame")
    geometry_pixels = digest(pixels[coverage].tobytes())
    image = Image.fromarray(pixels)
    title = ImageDraw.Draw(image)
    title.text((24, 24), label.upper(), fill=(218, 229, 231))
    title.text((24, height - 32), target.stem.replace("-", " ").upper(), fill=(155, 177, 180))
    image.save(target)
    return {
        "sha256": digest(target.read_bytes()),
        "visiblePixels": covered,
        "coverageSha256": digest(np.packbits(coverage).tobytes()),
        "geometryPixelsSha256": geometry_pixels,
    }


@dataclass
class Slot:
    slot_id: str
    asset_id: str
    placement: np.ndarray
    triangles: list
    content: str
    placeholder: bool = True

    def replace(self, prop):
        require(prop.asset_id == self.asset_id, "identity", "The imported asset does not fit the assembly slot")
        self.triangles = prop.triangles
        self.content = prop.sha256
        self.placeholder = False


def fault_checks(data, fixture, output):
    def shift_pivot(doc):
        doc["nodes"][root_index(doc)]["translation"] = [0.2, 0, 0]

    def shrink_units(doc):
        doc["nodes"][root_index(doc)]["scale"] = [0.01] * 3

    def remove_map(doc):
        material = next(m for m in doc["materials"] if m["name"] == fixture["mappedMaterial"])
        del material["pbrMetallicRoughness"]["baseColorTexture"]

    results = {}
    for name, code, mutate in (("centimetre-scale", "units", shrink_units),
                               ("missing-base-colour-map", "map", remove_map),
                               ("shifted-pivot", "pivot", shift_pivot)):
        doc, binary = decode_glb(data)
        mutate(doc)
        bad = encode_glb(doc, binary)
        path = output / f"rejected-{name}.glb"
        path.write_bytes(bad)
        try:
            load_prop(bad, fixture, "revised")
        except Refusal as failure:
            require(failure.code == code, "fault-check", f"{name} should reject as {code}, got {failure.code}")
            results[name] = {"status": "rejected", "code": failure.code, "detail": str(failure),
                             "path": path.name, "sha256": digest(bad)}
        else:
            raise Refusal("fault-check", f"Consumer accepted injected failure: {name}")
    return results


def prove(output, fixture):
    initial_bytes = (output / "initial.glb").read_bytes()
    revised_bytes = (output / "revised.glb").read_bytes()
    initial = load_prop(initial_bytes, fixture, "initial")
    revised = load_prop(revised_bytes, fixture, "revised")
    require(initial.maps == revised.maps and initial.materials == revised.materials,
            "revision", "The edit changed material slots or embedded texture bytes")
    require(close(initial.socket, revised.socket), "revision", "The edit changed the socket")
    require(initial.sha256 != revised.sha256 and not close(initial.local_bounds, revised.local_bounds),
            "revision", "The imported revision did not change the reserved bounds")

    proxy = proxy_triangles(fixture["revisedBounds"])
    matrix = placement_matrix(fixture["placement"])
    camera = review_camera(proxy, matrix)
    proxy_spec = {"slotId": fixture["slotId"], "assetId": fixture["assetId"],
                  "bounds": fixture["revisedBounds"], "socket": fixture["socket"], "placeholder": True}
    proxy_hash = digest(json.dumps(proxy_spec, sort_keys=True).encode())
    assembly = {fixture["slotId"]: Slot(fixture["slotId"], fixture["assetId"], matrix, proxy, proxy_hash)}
    slot = assembly[fixture["slotId"]]
    previews = {}

    def preview(label, mode):
        path = output / f"{label}.png"
        previews[path.name] = {"mode": mode, "renderedContentSha256": slot.content,
                               **render(slot.triangles, slot.placement, mode, path, camera, fixture["assetId"])}

    preview("proxy", "colour")
    slot.replace(initial)
    preview("initial-colour", "colour")
    slot.replace(revised)
    require(assembly[fixture["slotId"]] is slot and slot.placement is matrix and not slot.placeholder and
            slot.content == revised.sha256, "identity", "The proxy swap changed the slot, placement or accepted identity")
    socket = matrix @ revised.socket
    require(close(socket[:3, 3], fixture["placement"]["worldSocket"]), "socket", "Target world socket moved")
    local_forward = np.array([0, 0, 1])
    forward = unit(matrix[:3, :3] @ local_forward)
    require(close(forward, fixture["placement"]["worldForward"]), "orientation", "Target forward axis changed")
    world_bounds = bounds(np.concatenate([place(t.points, matrix) for t in slot.triangles]))
    reserved_bounds = bounds(np.concatenate([place(t.points, matrix) for t in proxy]))
    require(close(world_bounds, reserved_bounds), "clearance", "Imported geometry no longer fits the reserved placement")
    preview("revised-colour", "colour")
    preview("revised-clay", "clay")
    colour = previews["revised-colour.png"]
    clay = previews["revised-clay.png"]
    require(colour["coverageSha256"] == clay["coverageSha256"] and
            colour["coverageSha256"] != previews["initial-colour.png"]["coverageSha256"],
            "preview", "Expected one revised silhouette shared by both modes and a visible edit from the initial prop")
    require(colour["geometryPixelsSha256"] != clay["geometryPixelsSha256"],
            "preview", "Colour and clay have identical rendered geometry pixels")

    return {
        "profile": "static, extension-free GLB v2 with embedded PNG",
        "identity": {"slotId": slot.slot_id, "assetId": slot.asset_id, "acceptedGlbSha256": slot.content,
                     "placeholder": slot.placeholder,
                     "proxySha256": proxy_hash, "proxy": proxy_spec},
        "basis": fixture["basis"],
        "orientation": {"localUp": [0, 1, 0], "localForward": local_forward.tolist(),
                        "worldForward": forward.tolist()},
        "articulation": {"joints": [], "clips": []},
        "pivot": fixture["pivot"],
        "placement": {"input": fixture["placement"], "matrix": matrix.tolist(),
                      "worldPivot": place(np.array(fixture["pivot"]), matrix).tolist(),
                      "socketMatrix": socket.tolist(), "worldBounds": world_bounds.tolist()},
        "socket": {"name": fixture["socket"]["name"], "localMatrix": revised.socket.tolist()},
        "revisions": {
            "initial": {"sha256": initial.sha256, "bounds": initial.local_bounds.tolist(), "triangles": len(initial.triangles)},
            "revised": {"sha256": revised.sha256, "bounds": revised.local_bounds.tolist(), "triangles": len(revised.triangles)}
        },
        "materials": revised.materials,
        "maps": revised.maps,
        "previews": previews,
        "camera": camera,
        "faults": fault_checks(revised_bytes, fixture, output),
    }


def main():
    import argparse
    import platform
    import PIL

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output
    fixture = json.loads((output / "fixture.json").read_text(encoding="utf-8"))
    report = {"schema": "mesh-adapter-report-1", "status": "rejected",
              "consumer": {"name": "independent CPU GLB fixture consumer", "python": platform.python_version(),
                           "numpy": np.__version__, "pillow": PIL.__version__}}
    try:
        report.update(prove(output, fixture))
        report["status"] = "accepted"
    except Refusal as failure:
        report["refusal"] = {"code": failure.code, "detail": str(failure)}
        raise
    finally:
        (output / "adapter-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
