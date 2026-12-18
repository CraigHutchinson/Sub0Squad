"""Run through Blender's embedded Python, once for authoring and once for revision."""
import json
import math
from pathlib import Path
import sys

import bpy


def material(name, colour, metallic=0.0):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*colour, 1)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*colour, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = 0.42
    return mat


def printed_panel(recipe, name):
    width, height = recipe["dimensions"]
    image = bpy.data.images.new("Procedural base colour", width, height, alpha=False)
    pixels = []
    grip = recipe.get("pattern") == "grip"
    palette = recipe.get("palette", {"base": (.085 * .42, .085 * .93, .085),
                                     "seam": (.036 * .42, .036 * .93, .036)})
    for y in range(height):
        for x in range(width):
            # Screen-printed borders, diagonal ink marks and a smooth teal field.
            edge = min(x, y, width - 1 - x, height - 1 - y)
            if grip:
                seam = (2 * y + x + recipe["seed"]) % 21
                grain = ((x * 13 + y * 37) % 17) / 900
                colour = tuple(channel + grain for channel in palette["seam" if seam < 3 else "base"])
            elif edge < 3 or y in (8, 9, 54, 55):
                colour = (0.051, 0.19, 0.22)
            elif 13 < y < 24 and (x + 2 * y + recipe["seed"]) % 18 < 6:
                colour = (0.93, 0.81, 0.43)
            elif 31 < y < 49 and (x % 9 < 2 or y % 9 < 2):
                colour = (0.32, 0.77, 0.67)
            else:
                colour = (0.12, 0.51 + edge / 400, 0.46)
            pixels.extend((*colour, 1))
    image.pixels.foreach_set(pixels)
    image.pack()
    mat = material(name, (1, 1, 1))
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = image
    mat.node_tree.links.new(node.outputs["Color"], mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"])
    return mat


def block(name, low, high, mat, root, inset=0, angle_degrees=0):
    x0, y0, z0 = low
    x1, y1, z1 = high
    vertices = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
                (x0 + inset, y0 + inset, z1), (x1 - inset, y0 + inset, z1),
                (x1 - inset, y1 - inset, z1), (x0 + inset, y1 - inset, z1)]
    if angle_degrees:
        x_mid, z_mid = (x0 + x1) / 2, (z0 + z1) / 2
        angle = math.radians(angle_degrees)
        cosine, sine = math.cos(angle), math.sin(angle)
        vertices = [(x_mid + cosine * (x - x_mid) - sine * (z - z_mid), y,
                     z_mid + sine * (x - x_mid) + cosine * (z - z_mid))
                    for x, y, z in vertices]
    faces = [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5),
             (2, 3, 7, 6), (3, 0, 4, 7)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.materials.append(mat)
    uv = mesh.uv_layers.new(name="Panel UV")
    for face in mesh.polygons:
        for loop, coordinates in zip(face.loop_indices, ((0, 0), (1, 0), (1, 1), (0, 1))):
            uv.data[loop].uv = coordinates
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.parent = root
    return obj


def capsule(name, center, radius, height, mat, root):
    """Create a closed Z-up capsule with a cylindrical middle and hemispherical ends."""
    segments, steps = 24, 6
    half = height / 2 - radius
    rings = [(radius * math.cos(a), half + radius * math.sin(a))
             for a in (i * math.pi / (2 * steps) for i in range(steps))]
    rings = [(r, -z) for r, z in reversed(rings)] + (rings if half else rings[1:])
    x, y, z = center
    vertices = [(x, y, z - height / 2)]
    for r, level in rings:
        vertices.extend((x + r * math.cos(t), y + r * math.sin(t), z + level)
                        for t in (i * 2 * math.pi / segments for i in range(segments)))
    vertices.append((x, y, z + height / 2))
    faces = []
    for i in range(segments):
        nxt = (i + 1) % segments
        faces.append((0, 1 + nxt, 1 + i))
        for ring in range(len(rings) - 1):
            low = 1 + ring * segments
            high = low + segments
            faces.append((low + i, low + nxt, high + nxt, high + i))
        top = 1 + (len(rings) - 1) * segments
        faces.append((top + i, top + nxt, len(vertices) - 1))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.materials.append(mat)
    uv = mesh.uv_layers.new(name="Capsule UV")
    for face in mesh.polygons:
        face.use_smooth = True
        for loop in face.loop_indices:
            vx, vy, vz = vertices[mesh.loops[loop].vertex_index]
            u = math.atan2(vy - y, vx - x) / (2 * math.pi) % 1
            uv.data[loop].uv = (u, (vz - z) / height + 0.5)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.parent = root
    return obj


def read_recipe(path):
    if path.stat().st_size > 262_144:
        raise ValueError("The mesh recipe exceeds 256 KiB")
    recipe = json.loads(path.read_text(encoding="utf-8"))

    def fields(value, keys):
        if not isinstance(value, dict) or set(value) != set(keys.split()):
            raise ValueError(f"Expected recipe fields {keys}")

    def number(value, lower, upper):
        if type(value) not in (int, float) or not math.isfinite(value) or not lower <= value <= upper:
            raise ValueError("Recipe number is outside its allowed range")

    def vector(value, lower, upper):
        if not isinstance(value, list) or len(value) != 3:
            raise ValueError("Expected a three-component recipe vector")
        for component in value:
            number(component, lower, upper)

    def name(value):
        if (not isinstance(value, str) or not 1 <= len(value) <= 48 or
                not all(c.isascii() and (c.isalnum() or c in " .-_") for c in value)):
            raise ValueError("Invalid recipe object or material name")

    fields(recipe, "schema materials blocks revision capsules" if "capsules" in recipe else
           "schema materials blocks revision")
    if recipe["schema"] != "mesh-recipe-1":
        raise ValueError("Unsupported mesh recipe schema")
    if not isinstance(recipe["materials"], list) or not 1 <= len(recipe["materials"]) <= 32:
        raise ValueError("Expected one to 32 material definitions")
    if not isinstance(recipe["blocks"], list) or not 1 <= len(recipe["blocks"]) <= 160:
        raise ValueError("Expected one to 160 mesh blocks")
    for material_spec in recipe["materials"]:
        fields(material_spec, "name colour metallic")
        name(material_spec["name"])
        vector(material_spec["colour"], 0, 1)
        number(material_spec["metallic"], 0, 1)
    names = set()
    for part in recipe["blocks"]:
        fields(part, "name low high material inset angleDegrees" if "angleDegrees" in part else
               "name low high material inset")
        name(part["name"])
        name(part["material"])
        if part["name"] in names:
            raise ValueError("Duplicate mesh block name")
        names.add(part["name"])
        vector(part["low"], -100, 100)
        vector(part["high"], -100, 100)
        widths = [hi - lo for lo, hi in zip(part["low"], part["high"])]
        if min(widths) <= 0:
            raise ValueError("Mesh block needs positive dimensions")
        number(part["inset"], 0, min(widths[:2]) * 0.49)
        number(part.get("angleDegrees", 0), -180, 180)
    capsules = recipe.get("capsules", [])
    if not isinstance(capsules, list) or len(capsules) + len(recipe["blocks"]) > 160:
        raise ValueError("Expected at most 160 total mesh parts")
    block_names = names.copy()
    for part in capsules:
        fields(part, "name center radius height material")
        name(part["name"])
        name(part["material"])
        if part["name"] in names:
            raise ValueError("Duplicate mesh part name")
        names.add(part["name"])
        vector(part["center"], -100, 100)
        number(part["radius"], 0.0001, 100)
        number(part["height"], 2 * part["radius"], 200)
    revision = recipe["revision"]
    fields(revision, "block above offset")
    name(revision["block"])
    if revision["block"] not in block_names:
        raise ValueError("The revision names an unknown mesh block")
    number(revision["above"], -100, 100)
    vector(revision["offset"], -10, 10)
    return recipe


def author(fixture, recipe):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1
    root = bpy.data.objects.new("Asset pivot", None)
    root["assetId"] = fixture["assetId"]
    bpy.context.collection.objects.link(root)
    socket = bpy.data.objects.new(fixture["socket"]["name"], None)
    socket["socketId"] = fixture["socket"]["name"]
    bpy.context.collection.objects.link(socket)
    socket.parent = root
    x, y, z = fixture["socket"]["position"]
    socket.location = (x, -z, y)
    axis_x, _, axis_z = fixture["socket"]["xAxis"]
    socket.rotation_euler.z = math.atan2(-axis_z, axis_x)

    materials = {fixture["mappedMaterial"]: printed_panel(fixture["texture"], fixture["mappedMaterial"])}
    for definition in recipe["materials"]:
        name = definition["name"]
        if name in materials:
            if name == fixture["mappedMaterial"]:
                raise ValueError(f"Remove {name!r} from recipe materials; the kit produces this mapped material automatically. Keep the name on its geometry.")
            raise ValueError(f"Duplicate material {name!r}")
        materials[name] = material(name, definition["colour"], definition["metallic"])
    if sorted(materials) != fixture["materials"]:
        raise ValueError("The material names do not match the contract")
    for part in recipe["blocks"]:
        block(part["name"], part["low"], part["high"], materials[part["material"]], root,
              part["inset"], part.get("angleDegrees", 0))
    for part in recipe.get("capsules", []):
        capsule(part["name"], part["center"], part["radius"], part["height"],
                materials[part["material"]], root)



def retained_contract(fixture):
    root = bpy.data.objects["Asset pivot"]
    socket = bpy.data.objects[fixture["socket"]["name"]]
    return {
        "pivot": list(root.location),
        "socket": list(socket.location),
        "socketRotation": list(socket.rotation_euler),
        "materials": sorted((obj.name, [mat.name for mat in obj.data.materials])
                            for obj in root.children if obj.type == "MESH"),
        "texturePacked": bool(bpy.data.images["Procedural base colour"].packed_file),
    }


def save_and_export(output, label):
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(output / f"{label}.blend"))
    bpy.ops.export_scene.gltf(filepath=str(output / f"{label}.glb"), export_format="GLB",
                              export_yup=True, export_extras=True, export_animations=False,
                              export_image_format="AUTO")


def main():
    stage, fixture_file, output = sys.argv[sys.argv.index("--") + 1:]
    fixture = json.loads(Path(fixture_file).read_text(encoding="utf-8"))
    output = Path(output)
    recipe = read_recipe(output / "recipe.json")
    if stage == "author":
        author(fixture, recipe)
        save_and_export(output, "initial")
    elif stage == "revise":
        before = retained_contract(fixture)
        if not before["texturePacked"]:
            raise RuntimeError("Reopened source is missing its packed procedural texture")
        revision = recipe["revision"]
        part = bpy.data.objects[revision["block"]]
        moved = False
        for vertex in part.data.vertices:
            if vertex.co.z > revision["above"]:
                for axis, offset in enumerate(revision["offset"]):
                    vertex.co[axis] += offset
                moved = True
        if not moved:
            raise ValueError(f"The revision selects no vertices on {part.name!r}; above must be strictly below its maximum Blender Z ({max(v.co.z for v in part.data.vertices):g})")
        part.data.update()
        if before != retained_contract(fixture):
            raise RuntimeError("The revision changed the native pivot, socket or material contract")
        save_and_export(output, "revised")
    else:
        raise ValueError(f"Unknown stage {stage}")
    (output / f"{stage}-native.json").write_text(json.dumps({
        "stage": stage, "blender": bpy.app.version_string,
        "blenderBuild": bpy.app.build_hash.decode("ascii"), "retained": retained_contract(fixture)
    }, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
