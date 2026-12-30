import math

import bpy
from mathutils import Vector

VIEWS = {
    "front": (0, 1, 0), "back": (0, -1, 0), "right": (1, 0, 0), "left": (-1, 0, 0), "top": (0, 0, 1), "bottom": (0, 0, -1),
    "hero": (-0.62, 0.86, 0.42), "rear": (0.66, -0.88, 0.5), "chase": (0, -1, 0.32), "belly": (0.7, 0.8, -0.6),
}


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def to_blender(corner):
    x, y, z = corner
    return x, z, -y


def light(name, turn, energy, angle, colour=(1, 1, 1)):
    data = bpy.data.lights.new(name, "SUN")
    data.energy, data.angle, data.color = energy, math.radians(angle), colour
    thing = bpy.data.objects.new(name, data)
    thing.rotation_euler = [math.radians(v) for v in turn]
    bpy.context.collection.objects.link(thing)


def set_up(width, height, samples, backdrop=(0.17, 0.20, 0.25)):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    cards = bpy.context.preferences.addons["cycles"].preferences
    cards.compute_device_type = "OPTIX"
    cards.get_devices()
    for device in cards.devices:
        device.use = device.type == "OPTIX"
    scene.cycles.device = "GPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.render.use_persistent_data = True
    scene.render.resolution_x, scene.render.resolution_y = width, height
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("Studio")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (*backdrop, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    light("key", (42, 0, -145), 3.1, 4, (1, 0.96, 0.9))
    light("fill", (60, 0, 60), 0.6, 40, (0.75, 0.85, 1))
    light("under", (170, 0, 0), 0.35, 60, (0.8, 0.85, 1))


def bounds():
    corners = [o.matrix_world @ Vector(c) for o in bpy.context.scene.objects
               if o.type == "MESH" and not o.hide_render for c in o.bound_box]
    low = Vector([min(c[i] for c in corners) for i in range(3)])
    high = Vector([max(c[i] for c in corners) for i in range(3)])
    return low, high


def shoot(view, path, margin=1.08, target=None, span=None, lens=70):
    scene = bpy.context.scene
    low, high = bounds()
    centre = Vector(target) if target else (low + high) / 2
    way = Vector(VIEWS[view] if isinstance(view, str) else view).normalized()
    data = bpy.data.cameras.new("shot")
    camera = bpy.data.objects.new("shot", data)
    scene.collection.objects.link(camera)
    camera.rotation_euler = way.to_track_quat("Z", "Y").to_euler()
    if abs(way.z) > 0.99:
        camera.rotation_euler = (0 if way.z > 0 else math.pi, 0, 0)
    scene.camera = camera
    bpy.context.view_layer.update()
    turned = camera.rotation_euler.to_matrix().transposed()
    shape = scene.render.resolution_x / scene.render.resolution_y
    reach = [turned @ (Vector((x, y, z)) - centre) for x in (low.x, high.x) for y in (low.y, high.y) for z in (low.z, high.z)]
    wide = span or 2 * max(max(abs(r.x) for r in reach), max(abs(r.y) for r in reach) * shape)
    if isinstance(view, str) and view in ("front", "back", "right", "left", "top", "bottom"):
        data.type, data.ortho_scale = "ORTHO", wide * margin
        camera.location = centre + way * 200
    else:
        data.lens = lens
        camera.location = centre + way * (wide * margin / (36 / lens) + (0 if span else max(r.z for r in reach) * 0.6))
        if span is None:
            bpy.context.view_layer.update()
            seen = [v for o in scene.objects if o.type == "MESH" for c in o.data.vertices for v in o.matrix_world @ c.co]
            camera.location, _ = camera.camera_fit_coords(bpy.context.evaluated_depsgraph_get(), seen)
            camera.location += way * (camera.location - centre).length * (margin - 1)
    data.clip_end = 5000
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera)
