"""Run through Blender's embedded Python, once for authoring and once for revision."""
import json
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


def printed_panel(recipe):
    width, height = recipe["dimensions"]
    image = bpy.data.images.new("Procedural relay panel", width, height, alpha=False)
    pixels = []
    for y in range(height):
        for x in range(width):
            # Screen-printed borders, diagonal ink marks and a smooth teal field.
            edge = min(x, y, width - 1 - x, height - 1 - y)
            if edge < 3 or y in (8, 9, 54, 55):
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
    mat = material("Panel print", (1, 1, 1))
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = image
    mat.node_tree.links.new(node.outputs["Color"], mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"])
    return mat


def block(name, low, high, mat, root, inset=0):
    x0, y0, z0 = low
    x1, y1, z1 = high
    vertices = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
                (x0 + inset, y0 + inset, z1), (x1 - inset, y0 + inset, z1),
                (x1 - inset, y1 - inset, z1), (x0 + inset, y1 - inset, z1)]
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


def author(fixture):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1
    root = bpy.data.objects.new("Signal relay pivot", None)
    root["assetId"] = fixture["assetId"]
    bpy.context.collection.objects.link(root)
    socket = bpy.data.objects.new(fixture["socket"]["name"], None)
    socket["socketId"] = fixture["socket"]["name"]
    bpy.context.collection.objects.link(socket)
    socket.parent = root
    x, y, z = fixture["socket"]["position"]
    socket.location = (x, -z, y)
    socket.rotation_euler.z = 0.35

    alloy = material("Graphite alloy", (0.055, 0.08, 0.09), 0.25)
    steel = material("Steel fittings", (0.33, 0.42, 0.43), 0.65)
    amber = material("Amber enamel", (0.76, 0.23, 0.028))
    panel = printed_panel(fixture["texture"])
    block("Mounting shoe", (-0.5, -0.32, 0), (0.5, 0.32, 0.12), alloy, root, 0.035)
    block("Rear strain relief", (-0.32, 0.21, 0.08), (0.10, 0.43, 0.24), alloy, root, 0.015)
    block("Relay housing", (-0.38, -0.27, 0.12), (0.38, 0.27, 0.64), panel, root, 0.035)
    block("Lid", (-0.38, -0.25, 0.64), (0.36, 0.25, 0.71), steel, root, 0.025)
    block("Power arm", (0.30, 0.02, 0.52), (0.91, 0.23, 0.70), alloy, root, 0.012)
    block("Power coupling", (0.80, 0.03, 0.53), (0.90, 0.22, 0.69), steel, root)
    block("Vane foot", (-0.39, -0.02, 0.70), (-0.12, 0.22, 0.78), alloy, root)
    block("Amber vane", (-0.36, 0.02, 0.77), (-0.16, 0.18, 1.02), amber, root, 0.015)
    for x in (-0.41, 0.36):
        block(f"Foot fastener {x}", (x, -0.295, 0.11), (x + 0.047, -0.244, 0.15), steel, root, 0.009)
    for offset in range(4):
        y = -0.20 + offset * 0.10
        block(f"Lid fin {offset + 1}", (-0.09, y, 0.70), (0.29, y + 0.035, 0.76), alloy, root, 0.009)


def retained_contract():
    root = bpy.data.objects["Signal relay pivot"]
    socket = bpy.data.objects["power-out"]
    return {
        "pivot": list(root.location),
        "socket": list(socket.location),
        "socketRotation": list(socket.rotation_euler),
        "materials": sorted((obj.name, [mat.name for mat in obj.data.materials])
                            for obj in root.children if obj.type == "MESH"),
        "texturePacked": bool(bpy.data.images["Procedural relay panel"].packed_file),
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
    if stage == "author":
        author(fixture)
        save_and_export(output, "initial")
    elif stage == "revise":
        before = retained_contract()
        if not before["texturePacked"]:
            raise RuntimeError("Reopened source is missing its packed procedural texture")
        vane = bpy.data.objects["Amber vane"]
        for vertex in vane.data.vertices:
            if vertex.co.z > 0.95:
                vertex.co.x -= 0.065
                vertex.co.z += 0.24
        vane.data.update()
        if before != retained_contract():
            raise RuntimeError("The revision changed the native pivot, socket or material contract")
        save_and_export(output, "revised")
    else:
        raise ValueError(f"Unknown stage {stage}")
    (output / f"{stage}-native.json").write_text(json.dumps({
        "stage": stage, "blender": bpy.app.version_string,
        "blenderBuild": bpy.app.build_hash.decode("ascii"), "retained": retained_contract()
    }, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
