"""Export the Echoes Blender catalog for the game's isometric renderer."""

import argparse
from contextlib import contextmanager
import json
from pathlib import Path
import struct
import sys
import tempfile

import bpy
from mathutils import Matrix


def pack(fmt, *values):
    return struct.pack("<" + fmt, *values)


def string(value):
    encoded = value.encode("ascii")
    if not 0 < len(encoded) <= 255:
        raise ValueError(f"Invalid asset key: {value!r}")
    return pack("I", len(encoded)) + encoded


def material_values(material):
    if material is None:
        return (.6, .6, .6, 1.0, 0.0)
    principled = next(
        (node for node in material.node_tree.nodes if node.type == "BSDF_PRINCIPLED"),
        None,
    ) if material.node_tree else None
    if principled is None:
        return (*material.diffuse_color, 0.0)
    rgb = tuple(principled.inputs["Base Color"].default_value)[:3]
    alpha = principled.inputs["Alpha"].default_value
    emission = principled.inputs["Emission Strength"].default_value
    return (*rgb, alpha, min(8.0, emission))


def mesh_parts(objects, rig, colors):
    materials = []
    material_ids = {}
    vertices = []
    triangles = []
    parts = []
    bones = list(rig.data.bones) if rig else []
    joints = {bone.name: i for i, bone in enumerate(bones)}
    inverse = rig.matrix_world.inverted() if rig else Matrix.Identity(4)
    for obj in objects:
        if obj.type != "MESH":
            raise ValueError(f"Expected a mesh for {obj.name}")
        mesh = obj.data
        mesh.calc_loop_triangles()
        transform = inverse @ obj.matrix_world
        mirrored = transform.to_3x3().determinant() < 0
        offset = len(vertices)
        groups = {g.index: joints[g.name] for g in obj.vertex_groups if g.name in joints}
        rigid = joints.get(obj.parent_bone) if obj.parent_type == "BONE" else None
        for vertex in mesh.vertices:
            point = transform @ vertex.co
            weights = sorted(
                ((groups[g.group], g.weight) for g in vertex.groups if g.group in groups and g.weight > 0),
                key=lambda pair: -pair[1],
            )[:4]
            if not weights and rigid is not None:
                weights = [(rigid, 1.0)]
            if rig and not weights:
                raise ValueError(f"{obj.name}: vertex {vertex.index} has no rig influence")
            total = sum(w for _, w in weights) or 1.0
            ids = [joint for joint, _ in weights] + [0] * (4 - len(weights))
            values = [weight / total for _, weight in weights] + [0] * (4 - len(weights))
            vertices.append(pack("3f4H4f", *point, *ids, *values))
        first_triangle = len(triangles)
        for face in mesh.loop_triangles:
            index = face.material_index
            material = obj.material_slots[index].material if index < len(obj.material_slots) else None
            if material not in material_ids:
                material_ids[material] = len(materials)
                values = material_values(material)
                if material is not None and material.name in colors:
                    values = (*colors[material.name], *values[3:])
                materials.append(pack("5f", *values))
            a, b, c = face.vertices
            if mirrored:
                b, c = c, b
            triangles.append(pack("4I", a + offset, b + offset, c + offset, material_ids[material]))
        parts.append(string(mesh.name) + pack("II3f", first_triangle, len(triangles) - first_triangle,
                                              *transform.translation))
    if not triangles:
        raise ValueError("Model contains no triangles")
    return materials, vertices, triangles, bones, parts


@contextmanager
def asset_scene(obj):
    def layers(layer):
        yield layer
        for child in layer.children:
            yield from layers(child)

    window = bpy.context.window
    previous_scene = window.scene
    scene = next(scene for scene in obj.users_scene if obj.name in scene.objects)
    window.scene = scene
    # The authoring library is excluded from its preview view layer by design.
    settings = [(layer, layer.exclude, layer.hide_viewport)
                for layer in layers(bpy.context.view_layer.layer_collection)]
    try:
        for layer, _, _ in settings:
            layer.exclude = False
            layer.hide_viewport = False
        bpy.context.view_layer.update()
        yield scene
    finally:
        for layer, excluded, hidden in settings:
            layer.exclude = excluded
            layer.hide_viewport = hidden
        window.scene = previous_scene


@contextmanager
def pose_scene(rig, scene):
    frame = scene.frame_current
    pose_position = rig.data.pose_position
    animation = rig.animation_data_create()
    action, slot, use_nla = animation.action, animation.action_slot, animation.use_nla
    try:
        animation.use_nla = False
        rig.data.pose_position = "REST"
        bpy.context.view_layer.update()
        yield animation
    finally:
        animation.action = action
        if action and slot:
            animation.action_slot = slot
        animation.use_nla = use_nla
        rig.data.pose_position = pose_position
        scene.frame_set(frame)


def sample_actions(rig, bones, clips, scene, animation):
    rig.data.pose_position = "POSE"
    inverse_bind = [bone.matrix_local.inverted() for bone in bones]
    result = []
    for name, clip in clips.items():
        action = bpy.data.actions[clip["action"]]
        start, end = clip["frames"]
        fps = clip["fps"]
        if not (0 < fps <= 240 and 0 <= end - start < 4096):
            raise ValueError(f"Invalid sample range for {action.name}")
        candidates = [slot for slot in action.slots if slot.target_id_type == "OBJECT"]
        if len(candidates) != 1:
            raise ValueError(f"{action.name}: expected one object action slot")
        animation.action = None
        for bone in rig.pose.bones:
            bone.matrix_basis = Matrix.Identity(4)
        animation.action = action
        animation.action_slot = candidates[0]
        flags = sum(
            bit for bit, key in ((1, "loop"), (2, "planar_root_motion"), (4, "vertical_root_motion"))
            if clip.get(key)
        )
        payload = bytearray(string(name) + pack("IfIf", end - start + 1, fps, flags, clip.get("turn_degrees", 0)))
        for frame in range(start, end + 1):
            scene.frame_set(frame)
            evaluated = rig.evaluated_get(bpy.context.evaluated_depsgraph_get())
            for bone, inverse in zip(bones, inverse_bind):
                skin = evaluated.pose.bones[bone.name].matrix @ inverse
                payload += pack("12f", *(skin[r][c] for r in range(3) for c in range(4)))
        result.append(payload)
    return result


def describe_models(catalog):
    for entry in catalog["world_assets"]:
        collection = bpy.data.collections[entry["collection"]]
        parts = [collection.all_objects[part["mesh"]] for part in entry["parts"]]
        aliases = ["world:" + key for key in entry.get("prototype_ids", [])]
        yield "world:" + entry["id"], aliases, parts, None, {}, {}
    jobs = set()
    for entry in catalog["npc_presets"]:
        rig = bpy.data.objects[entry["armature_object"]]
        parts = [obj for obj in rig.children_recursive if obj.type == "MESH"]
        selected = {
            slot["mesh"] for key, index in entry["part_indices"].items()
            for slot in catalog["slots"][key]
            if slot["index"] == index and slot.get("mesh")
        }
        if {obj.data.name for obj in parts} != selected:
            raise ValueError(f"{entry['id']}: Blender preset parts do not match catalog slots")
        aliases = [
            prefix + str(entry["binding"][key])
            for key, prefix in (("quest_target", "quest:"), ("resident_id", "resident:"),
                                ("archetype", "archetype:"))
            if key in entry["binding"]
        ]
        job = entry["binding"].get("job")
        if job and job not in jobs:
            aliases.append("job:" + job)
            jobs.add(job)
        if entry["binding"].get("player"):
            aliases.append("player:default")
        yield "npc:" + entry["id"], aliases, parts, rig, catalog["npc_rig"]["animations"], {}
    if not any(entry["binding"].get("player") for entry in catalog["npc_presets"]):
        slots = {"body": 1, "hair": 4, "upper": 1, "lower": 0}
        parts = [
            bpy.data.objects[next(slot["mesh"] for slot in catalog["slots"][name] if slot["index"] == index)]
            for name, index in slots.items()
        ]
        colors = {
            "NPC_Common_hair": (.20, .049, .025), "NPC_Common_hair_light": (.47, .14, .063),
            "NPC_Common_hair_dark": (.076, .019, .012), "NPC_Common_main": (.52, .14, .090),
            "NPC_Common_side": (.26, .07, .053), "NPC_Common_inner": (.029, .048, .10),
            "NPC_Common_trim": (.78, .56, .32), "NPC_Common_pants": (.058, .086, .14),
        }
        yield "player:default", [], parts, bpy.data.objects[catalog["npc_rig"]["armature_object"]], catalog["npc_rig"]["animations"], colors
    for entry in catalog["monsters"]:
        rig = bpy.data.objects[entry["armature_object"]]
        collection = bpy.data.collections[entry["collection"]]
        parts = [collection.all_objects[part["mesh"]] for part in entry["parts"]]
        yield "monster:" + entry["id"], ["monster-kind:" + str(entry["monster_kind"])], parts, rig, entry["animations"], {}


def export(catalog_path, output):
    catalog = json.loads(catalog_path.read_text(encoding="utf-8-sig"))
    if catalog["version"] != 2:
        raise ValueError("Expected Asset_Catalog.json version 2")
    if Path(bpy.data.filepath).resolve() != (catalog_path.parent / catalog["blend_file"]).resolve():
        raise ValueError("Open the Blender file named in the catalog before exporting")
    conventions = catalog["conventions"]
    if (conventions["unit"], conventions["up"], conventions["front"]) != ("meter", "+Z", "-Y"):
        raise ValueError("Expected meter, +Z up, -Y front")

    models = list(describe_models(catalog))
    output.parent.mkdir(parents=True, exist_ok=True)
    # Replace only after all models and clips have been sampled successfully.
    handle = tempfile.NamedTemporaryFile(dir=output.parent, suffix=".tmp", delete=False)
    temporary = Path(handle.name)
    try:
        with handle as file:
            file.write(b"ECHOAS01" + pack("I", len(models)))
            for name, aliases, parts, rig, clips, colors in models:
                with asset_scene(rig or parts[0]) as scene:
                    if rig:
                        with pose_scene(rig, scene) as animation:
                            materials, vertices, triangles, bones, part_table = mesh_parts(parts, rig, colors)
                            animations = sample_actions(rig, bones, clips, scene, animation)
                    else:
                        materials, vertices, triangles, bones, part_table = mesh_parts(parts, None, colors)
                        animations = []
                aliases = list(dict.fromkeys(aliases))
                file.write(string(name) + pack("I", len(aliases)))
                for alias in aliases:
                    file.write(string(alias))
                file.write(pack("6I", len(materials), len(vertices), len(triangles), len(bones),
                                len(animations), len(part_table)))
                for group in (materials, vertices, triangles, animations, part_table):
                    file.writelines(group)
                print(f"[Assets] {name}: {len(triangles)} triangles, {len(bones)} bones, {len(animations)} clips", flush=True)
        temporary.replace(output)
    finally:
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    export(args.catalog, args.output)
