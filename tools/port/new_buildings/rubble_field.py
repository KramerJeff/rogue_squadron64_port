import sys
import time
from pathlib import Path

import bpy
import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import rubble_blender as wreck
from mos_eisley_blender import cloud, mesh, soft

kit = wreck.kit
SIDE = 16.0
SIZE = 1024


def grid(x0, x1, z0, z1, nx, nz, build):
    x, z = np.meshgrid(np.linspace(x0, x1, nx), np.linspace(z0, z1, nz))
    P, tone = build(x.ravel(), z.ravel())
    at = np.arange(nx * nz).reshape(nz, nx)
    F = np.stack([at[:-1, :-1], at[:-1, 1:], at[1:, 1:], at[1:, :-1]], -1).reshape(-1, 4)
    data = bpy.data.meshes.new("sheet")
    data.vertices.add(len(P))
    data.vertices.foreach_set("co", P.ravel())
    data.loops.add(F.size)
    data.loops.foreach_set("vertex_index", F.ravel())
    data.polygons.add(len(F))
    data.polygons.foreach_set("loop_start", np.arange(len(F)) * 4)
    data.polygons.foreach_set("use_smooth", np.ones(len(F), bool))
    data.update(calc_edges=True)
    thing = bpy.data.objects.new("sheet", data)
    bpy.context.collection.objects.link(thing)
    data.attributes.new("tone", "FLOAT_COLOR", "POINT").data.foreach_set("color", np.c_[np.clip(tone, 0.02, 1), np.ones(len(P))].ravel())
    return thing


def concrete(P, up, soot):
    big, fine = cloud(P, 1.1, 5, 3) - 0.5, cloud(P, 5.5, 9, 4) - 0.5
    spall = soft(cloud(P, 0.75, 41, 5, 0.55), 0.57, 0.6)
    crack = (1 - soft(np.abs(cloud(P, 0.9, 26, 5, 0.6) - 0.5), 0.002, 0.008)) * (1 - spall)
    black = soft(up + 1.5 * (cloud(P, (2.2, 2.2, 0.35), 14, 4) - 0.5), 0.2, 1.05) * soot
    tone = np.array(wreck.BROKEN) * ((1 + 0.35 * big + 0.4 * fine) * (1 - 0.35 * crack) * (1 + 0.22 * spall) * (1 - 0.62 * np.clip(black, 0, 1)))[:, None]
    return tone, 0.05 * big + 0.05 * fine - 0.09 * spall * (1 + fine * 3) - 0.03 * crack


def steel(P, up, soot, seams):
    big, fine = cloud(P, 1.1, 5, 3) - 0.5, cloud(P, 6, 9, 3) - 0.5
    rust = soft(cloud(P, 1.3, 31, 5), 0.5, 0.6)[:, None]
    black = soft(up + 1.4 * (cloud(P, (2.0, 2.0, 0.4), 15, 4) - 0.5), 0.3, 1.1) * soot
    seam = 1 - soft(np.abs((P[:, 0] / seams) % 1 - 0.5), 0.008, 0.02)
    tone = np.array(wreck.STEEL) * (1 + 0.3 * big + 0.25 * fine)[:, None]
    tone = tone * (1 - rust) + tone * rust * (0.95, 0.82, 0.72)
    return tone * ((1 - 0.4 * seam) * (1 - 0.6 * np.clip(black, 0, 1)))[:, None], 0.16 * big + 0.02 * fine - 0.05 * seam


def standing(y, low, high, build):
    def made(x, z):
        P = np.stack([x, np.full_like(x, y), z], -1)
        tone, out = build(P, z / high)
        P[:, 1] -= out
        return P, tone
    return grid(0, SIDE, low, high, 1400, 380, made)


def lying(x0, x1, y0, y1, build, rough=0.0):
    def made(x, y):
        P = np.stack([x, y, np.zeros_like(x)], -1)
        tone, out = build(P, np.zeros_like(x))
        if rough:
            out = out + rough * (cloud(P, 1.6, 51, 5, 0.6) - 0.5)
            tone = tone * (0.55 + 0.9 * soft(cloud(P, 1.6, 51, 5, 0.6), 0.25, 0.7))[:, None]
        P[:, 2] += out
        return P, tone
    return grid(x0, x1, y0, y1, int((x1 - x0) * 88), int((y1 - y0) * 88), made)


def debris():
    dice = np.random.default_rng(21)

    def height(x, y):
        P = np.stack([x, y, np.zeros_like(x)], -1)
        return 0.55 * (cloud(P, 0.42, 5, 3) - 0.5), P

    def ground(x, y):
        h, P = height(x, y)
        P[:, 2] = h + 0.16 * (cloud(P, 3.1, 4, 4, 0.6) - 0.5)
        return P, np.array(wreck.DUST) * (0.75 + 0.5 * (cloud(P, 2.0, 12, 4) - 0.5) + 0.5 * (cloud(P, 9.0, 13, 3) - 0.5))[:, None]
    things = [grid(-0.4, SIDE + 0.4, -0.4, SIDE + 0.4, 900, 900, ground)]
    count = 9500
    x, y = dice.uniform(-0.3, SIDE + 0.3, (2, count))
    z, _ = height(x, y)
    half = (0.44 * dice.uniform(0.25, 1, count) ** 2.1)[:, None] * dice.uniform(0.5, 1.5, (count, 3)) * (1, 1, 0.55) + 0.012
    tones = np.array((wreck.BROKEN, wreck.DUST, wreck.DUST, wreck.BROKEN, wreck.SOOT))[dice.integers(5, size=count)] * dice.uniform(0.65, 1, (count, 1))
    corner = np.array([(a, b, c) for c in (-1, 1) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], float)
    V = []
    for i in range(count):
        turn = wreck.turned(*(dice.uniform(-0.5, 0.5, 3) * (1, 1, 6)))
        V.append(corner * (1 + dice.uniform(-0.4, 0.2, (8, 3))) * half[i] @ turn.T + (x[i], y[i], z[i] + half[i, 2] * 0.4 + 0.05))
    V = np.concatenate(V)
    F = np.concatenate([np.array(((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7))) + 8 * i for i in range(count)])
    data = bpy.data.meshes.new("stones")
    data.from_pydata(V.tolist(), [], F.tolist())
    stones = bpy.data.objects.new("stones", data)
    bpy.context.collection.objects.link(stones)
    grime = 1 + 0.5 * (cloud(V, 2.5, 9, 3) - 0.5)
    data.attributes.new("tone", "FLOAT_COLOR", "POINT").data.foreach_set("color", np.c_[np.repeat(tones, 8, 0) * grime[:, None], np.ones(len(V))].ravel())
    return things + [stones]


def sheet(corners, area):
    thing = mesh("sheet", corners, [(0, 1, 2, 3)])
    return thing, [(area[0], 1 - area[3]), (area[2], 1 - area[3]), (area[2], 1 - area[1]), (area[0], 1 - area[1])]


def flat(x0, x1, y0, y1, area):
    return sheet([(x0, 0, -y0), (x1, 0, -y0), (x1, 0, -y1), (x0, 0, -y1)], area)


def upright(y, low, high, area):
    return sheet([(0, low, -y), (SIDE, low, -y), (SIDE, high, -y), (0, high, -y)], area)


def field():
    return debris(), [flat(0, SIDE, 0, SIDE, (0, 0, 1, 1))], wreck.sided(kit.shaded("rubble", None, 0.4, 0.4, grain=0.35)), 1.2


def walls():
    low, high = (0.24 - 0.25) * SIDE / 0.94, 0.24 * SIDE / 0.94
    things = [standing(0, low, high, lambda P, up: concrete(P, up, 1.0)), standing(10, low, high, lambda P, up: steel(P, up, 1.1, 1.45)),
              lying(0, 8, 20, 24, lambda P, up: concrete(P, up + 0.35, 0.5)), lying(8, 16, 20, 24, lambda P, up: steel(P, up + 0.35, 0.5, 2.1)),
              lying(0, 16, 30, 34, lambda P, up: concrete(P, up + 0.3, 0.4), 0.3)]
    sheets = [upright(0, low, high, (0, 0, 1, 0.25)), upright(10, low, high, (0, 0.25, 1, 0.5)), flat(0, 8, 20, 24, (0, 0.5, 0.5, 0.75)),
              flat(8, 16, 20, 24, (0.5, 0.5, 1, 0.75)), flat(0, 16, 30, 34, (0, 0.75, 1, 1))]
    return things, sheets, kit.shaded("walls", None, 0.55, 0.45, grain=0.3), 0.5


def make(name, build):
    start = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    kit.renderer()
    things, sheets, look, reach = build()
    worn = kit.merged([kit.painted(thing, look) for thing in things])
    for thing, uv in sheets:
        layer = thing.data.uv_layers.new(name="UVMap")
        for loop in thing.data.loops:
            layer.data[loop.index].uv = uv[loop.vertex_index]
    whole = kit.merged([thing for thing, _ in sheets])
    picture = bpy.data.images.new("bake", SIZE * 2, SIZE * 2)
    picture.colorspace_settings.name = "Non-Color"
    paint, tree = kit.nodes("paint")
    slot = tree.nodes.new("ShaderNodeTexImage")
    slot.image = picture
    tree.nodes.active = slot
    kit.painted(whole, paint)
    bpy.ops.object.select_all(action="DESELECT")
    for thing in (worn, whole):
        thing.select_set(True)
    bpy.context.view_layer.objects.active = whole
    bpy.ops.object.bake(type="EMIT", use_selected_to_active=True, cage_extrusion=reach, max_ray_distance=reach * 2.5, margin=0)
    picture.scale(SIZE, SIZE)
    picture.filepath_raw, picture.file_format = str(kit.OUT / f"{name}.jpg"), "JPEG"
    picture.save(quality=95)
    print("##", name, round(time.time() - start), "s", flush=True)


if __name__ == "__main__":
    for name, build in (("rubble_field", field), ("rubble_walls", walls)):
        if "--" not in sys.argv or name in sys.argv:
            make(name, build)
