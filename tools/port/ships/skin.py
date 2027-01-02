import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy
import numpy as np

import kit
from grain import Coat


def joined(shapes):
    names = sorted({name for shape in shapes.values() for _, name, _, _ in shape.faces})
    whole = kit.Shape()
    for shape in shapes.values():
        whole.join(shape)
    return whole, names


def solid(name, shape, names, sharp=38.0):
    blank = {n: bpy.data.materials.get(n) or bpy.data.materials.new(n) for n in names}
    return kit.build(name, shape, blank, sharp)


def cut(thing, shape, names):
    tool = solid("tool", shape, names)
    change = thing.modifiers.new("cut", "BOOLEAN")
    change.operation, change.solver, change.object = "DIFFERENCE", "EXACT", tool
    change.material_mode = "TRANSFER"
    only(thing)
    bpy.ops.object.modifier_apply(modifier=change.name)
    bpy.data.objects.remove(tool)
    return thing


def only(*things):
    bpy.ops.object.select_all(action="DESELECT")
    for thing in things:
        thing.select_set(True)
    bpy.context.view_layer.objects.active = things[0]


def together(name, things, sharp=38.0):
    only(*things)
    if len(things) > 1:
        bpy.ops.object.join()
    thing = bpy.context.view_layer.objects.active
    thing.name = name
    thing.data.set_sharp_from_angle(angle=math.radians(sharp))
    return thing


def unwrap(thing, margin=0.004, angle=58):
    only(thing)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.uv.smart_project(angle_limit=math.radians(angle), island_margin=margin)
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(margin=margin, rotate=True)
    bpy.ops.object.mode_set(mode="OBJECT")


def baked(thing, size, reach, samples=64):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    cards = bpy.context.preferences.addons["cycles"].preferences
    cards.compute_device_type = "OPTIX"
    cards.get_devices()
    for device in cards.devices:
        device.use = device.type == "OPTIX"
    scene.cycles.device = "GPU"
    scene.world = scene.world or bpy.data.worlds.new("World")
    scene.world.light_settings.distance = reach
    names = [m.name for m in thing.data.materials]
    marks = thing.data.color_attributes.new("mark", "FLOAT_COLOR", "CORNER")
    slots = np.empty(len(thing.data.polygons), np.int32)
    thing.data.polygons.foreach_get("material_index", slots)
    lengths = np.empty(len(slots), np.int32)
    thing.data.polygons.foreach_get("loop_total", lengths)
    each = np.repeat(slots, lengths).astype(np.float32)
    marks.data.foreach_set("color", np.stack([each, each * 0, each * 0, each * 0 + 1], 1).ravel())
    picture = bpy.data.images.new("bake", size, size, alpha=True, float_buffer=True)
    picture.colorspace_settings.name = "Non-Color"
    for material in thing.data.materials:
        material.use_nodes = True
        nodes, links = material.node_tree.nodes, material.node_tree.links
        nodes.clear()
        out, glow = nodes.new("ShaderNodeOutputMaterial"), nodes.new("ShaderNodeEmission")
        mark, node = nodes.new("ShaderNodeVertexColor"), nodes.new("ShaderNodeTexImage")
        mark.layer_name, node.image = "mark", picture
        links.new(mark.outputs["Color"], glow.inputs["Color"])
        links.new(glow.outputs["Emission"], out.inputs["Surface"])
        nodes.active = node
    only(thing)
    maps = {}
    for kind, pad in (("POSITION", 6), ("NORMAL", 6), ("AO", 6), ("EMIT", 6)):
        scene.cycles.samples = samples if kind == "AO" else 1
        scene.render.bake.use_clear, scene.render.bake.margin = True, pad
        bpy.ops.object.bake(type=kind, **({"normal_space": "OBJECT"} if kind == "NORMAL" else {}))
        dots = np.empty(size * size * 4, np.float32)
        picture.pixels.foreach_get(dots)
        maps[kind] = dots.reshape(size, size, 4)
    bpy.data.images.remove(picture)
    thing.data.color_attributes.remove(thing.data.color_attributes["mark"])
    return maps, names


def painted(thing, folder, name, size, reach, paint):
    maps, names = baked(thing, size, reach)
    there = maps["AO"][..., 3].ravel() > 0
    flat = {k: v.reshape(-1, 4)[there, :3].astype(float) for k, v in maps.items()}
    part = np.clip(np.round(flat["EMIT"][:, 0]).astype(int), 0, len(names) - 1)
    ways = flat["NORMAL"] * 2 - 1
    coat = Coat(flat["POSITION"], ways / np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-6), flat["AO"][:, 0], np.array(names)[part])
    coat.painted(paint)
    light = np.clip(coat.colour, 0, 1)
    shown = np.where(light <= 0.0031308, light * 12.92, 1.055 * np.maximum(light, 1e-6) ** (1 / 2.4) - 0.055)
    page = np.ones((size * size, 4), np.float32)
    page[:, :3] = shown.mean(0)
    page[there, :3] = shown
    save(page, size, folder, name)
    return picture_on(thing, folder, name)


def save(page, size, folder, name):
    high, wide = (size, size) if size else page.shape[:2]
    Path(folder).mkdir(parents=True, exist_ok=True)
    picture = bpy.data.images.new(name, wide, high, alpha=False)
    picture.pixels.foreach_set(page.ravel())
    picture.filepath_raw, picture.file_format = str(Path(folder) / f"{name}_colour.png"), "PNG"
    picture.save()
    bpy.data.images.remove(picture)


def picture_on(thing, folder, name, rough=0.72):
    material = kit.plain(name, (1, 1, 1), rough)
    node = material.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(str(Path(folder) / f"{name}_colour.png"))
    material.node_tree.links.new(node.outputs["Color"], material.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    for polygon in thing.data.polygons:
        polygon.material_index = 0
    thing.data.materials.clear()
    thing.data.materials.append(material)
    return thing


def triangles(*things):
    return sum(len(p.vertices) - 2 for thing in things for p in thing.data.polygons)


def box_of(thing):
    spots = np.empty(len(thing.data.vertices) * 3, np.float32)
    thing.data.vertices.foreach_get("co", spots)
    spots = spots.reshape(-1, 3)
    return spots.min(0), spots.max(0)
