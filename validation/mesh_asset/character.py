"""Author original humanoid and quadruped templates with Blender's embedded Python."""
import math
from pathlib import Path
import sys

import bpy


def definitions(kind):
    """Rest landmarks and the ellipsoids bound to each limb."""
    if kind == "humanoid":
        joints = [
            ("root", None, (0, 0, .7), (0, 0, .95)),
            ("spine", "root", (0, 0, .95), (0, 0, 1.4)),
            ("head", "spine", (0, 0, 1.4), (0, 0, 1.76)),
        ]
        body = [
            ("root", (0, 0, .87), (.25, .17, .19)),
            ("spine", (0, 0, 1.2), (.28, .16, .33)),
            ("head", (0, -.02, 1.58), (.19, .16, .24)),
        ]
        for side, i in (("left", 1), ("right", -1)):
            joints += [
                (f"{side}-arm", "spine", (.24*i, 0, 1.35), (.56*i, 0, 1.26)),
                (f"{side}-hand", f"{side}-arm", (.56*i, 0, 1.26), (.78*i, 0, 1.19)),
                (f"{side}-leg", "root", (.14*i, 0, .83), (.16*i, 0, .42)),
                (f"{side}-foot", f"{side}-leg", (.16*i, 0, .42), (.16*i, -.09, .08)),
            ]
            body += [
                (f"{side}-arm", (.4*i, 0, 1.3), (.22, .085, .09)),
                (f"{side}-hand", (.64*i, 0, 1.23), (.21, .08, .085)),
                (f"{side}-leg", (.15*i, 0, .63), (.105, .1, .26)),
                (f"{side}-foot", (.16*i, -.01, .27), (.095, .09, .25)),
                (f"{side}-foot", (.16*i, -.08, .058), (.105, .15, .058)),
            ]
        return joints, body, "left-arm"

    joints = [
        ("root", None, (0, .35, .57), (0, -.24, .6)),
        ("neck", "root", (0, -.24, .6), (0, -.58, .83)),
        ("head", "neck", (0, -.58, .83), (0, -.83, .83)),
        ("tail", "root", (0, .61, .59), (0, 1.02, .73)),
    ]
    body = [
        ("root", (0, .13, .58), (.23, .51, .24)),
        ("neck", (0, -.36, .69), (.17, .27, .2)),
        ("head", (0, -.65, .83), (.17, .25, .17)),
        ("tail", (0, .82, .68), (.075, .28, .07)),
    ]
    for name, i, y in (("front-left", 1, -.25), ("front-right", -1, -.25),
                       ("back-left", 1, .42), ("back-right", -1, .42)):
        joints += [(name, "root", (.16*i, y, .55), (.17*i, y, .28)),
                   (name + "-paw", name, (.17*i, y, .28), (.17*i, y - .04, .05))]
        body += [(name, (.16*i, y, .43), (.09, .1, .22)),
                 (name + "-paw", (.17*i, y - .025, .17), (.075, .08, .16)),
                 (name + "-paw", (.17*i, y - .05, .047), (.09, .118, .047))]
    return joints, body, "tail"


def make_character(kind, output):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    joints, body, moving = definitions(kind)
    collection = bpy.context.collection
    data = bpy.data.armatures.new("Template skeleton")
    armature = bpy.data.objects.new("Template rig", data)
    collection.objects.link(armature)
    armature["assetId"] = kind
    bpy.context.view_layer.objects.active = armature
    armature.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    for name, parent, head, tail in joints:
        bone = data.edit_bones.new(name)
        bone.head = head
        bone.tail = tail
        if parent:
            bone.parent = data.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")

    main = bpy.data.materials.new("Court blue" if kind == "humanoid" else "Warm coat")
    main.diffuse_color = (0.07, .44, .65, 1) if kind == "humanoid" else (.46, .21, .09, 1)
    trim = bpy.data.materials.new("Warm contrast")
    trim.diffuse_color = (.72, .41, .15, 1)
    for material in (main, trim):
        material.use_nodes = True
        shader = material.node_tree.nodes.get("Principled BSDF")
        shader.inputs["Base Color"].default_value = material.diffuse_color
        shader.inputs["Roughness"].default_value = 0.72
    for index, (joint, centre, radii) in enumerate(body):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8, location=centre)
        obj = bpy.context.object
        obj.name = f"{joint} shape {index}"
        obj.scale = radii
        bpy.ops.object.transform_apply(location=True, rotation=False, scale=True)
        obj.data.materials.append(trim if joint == "head" or "foot" in joint or "paw" in joint else main)
        for polygon in obj.data.polygons:
            polygon.use_smooth = True
        obj.parent = armature
        modifier = obj.modifiers.new("Template skin", "ARMATURE")
        modifier.object = armature
        primary = obj.vertex_groups.new(name=joint)
        parent_name = next(parent for name, parent, _, _ in joints if name == joint)
        adjacent = obj.vertex_groups.new(name=parent_name) if parent_name else None
        for vertex in obj.data.vertices:
            blend = 0.20 if adjacent and vertex.co.z >= centre[2] else 0.0
            primary.add([vertex.index], 1 - blend, "REPLACE")
            if blend:
                adjacent.add([vertex.index], blend, "REPLACE")

    bone = armature.pose.bones[moving]
    bone.rotation_mode = "QUATERNION"
    for frame, angle in ((1, 0), (13, .70)):
        bone.rotation_quaternion = (math.cos(angle / 2), math.sin(angle / 2), 0, 0)
        bone.keyframe_insert(data_path="rotation_quaternion", frame=frame)
    bpy.context.scene.frame_set(1)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(output / f"{kind}.blend"))
    bpy.ops.export_scene.gltf(filepath=str(output / f"{kind}.glb"), export_format="GLB",
                              export_yup=True, export_extras=True, export_animations=True)


if __name__ == "__main__":
    kind, output = sys.argv[sys.argv.index("--") + 1:]
    if kind not in {"humanoid", "quadruped"}:
        raise ValueError("Expected a humanoid or quadruped template")
    make_character(kind, Path(output))
