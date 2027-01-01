import math
import sys
import time
from pathlib import Path

import bpy
import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import mos_eisley_blender as kit
from mos_eisley_blender import cloud, mesh, soft, stack

kit.OUT = kit.ROOT / "tools/port/new_buildings/rubble_models"
PI = math.pi
BROKEN, DUST, SOOT, STEEL, RUST, BEAM = (0.37, 0.362, 0.35), (0.29, 0.283, 0.272), (0.16, 0.157, 0.153), (0.30, 0.30, 0.303), (0.27, 0.235, 0.21), (0.13, 0.12, 0.113)


def turned(x, y, z):
    (cx, sx), (cy, sy), (cz, sz) = ((math.cos(a), math.sin(a)) for a in (x, y, z))
    return (np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]) @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
            @ np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]))


class Wreck:
    def __init__(s, size, seed):
        s.size, s.dice, s.plain, s.fine = size, np.random.default_rng(seed), [], []
        s.seed = seed

    def edge(s, t, power):
        c, q = np.cos(t), np.sin(t)
        r = (np.abs(c) ** power + np.abs(q) ** power) ** (-1 / power)
        return c * r * s.size[0] / 2, q * r * s.size[2] / 2

    def height(s, u, x, z, high, hollow):
        P = np.stack([x, z, np.zeros_like(x)], -1).reshape(-1, 3)
        lumps = cloud(P, 0.42, s.seed, 3).reshape(x.shape)
        return high * (1 - soft(u, 0.45, 1.0)) * (1 - hollow * (1 - soft(u, 0.1, 0.6))) * (0.25 + 1.5 * lumps) + 0.1 * (1 - u) - 0.16 * soft(u, 0.9, 1.0)

    def mound(s, high, hollow=0.0, power=4.0, colour=DUST, sides=20, rings=(0.3, 0.55, 0.76, 0.91, 1.0), chunks=420, most=0.34):
        def surface(rings, sides, rough):
            V = [(0, float(s.height(np.zeros(1), np.zeros(1), np.zeros(1), high, hollow)[0]), 0)]
            t = np.arange(sides) * 2 * PI / sides
            for u in rings:
                x, z = s.edge(t, power)
                wobble = 1 + 0.05 * np.sin(5 * t + s.seed) * u
                x, z = x * u * wobble, z * u * wobble
                y = s.height(np.full_like(x, u), x, z, high, hollow)
                if rough:
                    P = np.stack([x, z, y], -1)
                    y = y + 0.16 * (cloud(P, 3.1, 4, 4, 0.6) - 0.5)
                V += list(zip(x, y, z))
            F = [(0, 1 + i, 1 + (i + 1) % sides) for i in range(sides)]
            for k in range(len(rings) - 1):
                a, b = 1 + k * sides, 1 + (k + 1) * sides
                F += [(a + i, b + i, b + (i + 1) % sides, a + (i + 1) % sides) for i in range(sides)]
            return V, F
        heap = mesh("mound", *surface(rings, sides, False))
        heap.data.attributes.new("heap", "FLOAT", "POINT").data.foreach_set("value", np.ones(len(heap.data.vertices), np.float32))
        s.plain.append(heap)
        s.fine.append((mesh("ground", *surface(np.linspace(0.01, 1, 110), 300, True)), colour, 0.5, 0))
        u, t = np.sqrt(s.dice.uniform(0, 0.97, chunks)), s.dice.uniform(0, 2 * PI, chunks)
        x, z = (q * u for q in s.edge(t, power))
        y = s.height(u, x, z, high, hollow)
        half = (most * s.dice.uniform(0.25, 1, chunks) ** 2.1)[:, None] * s.dice.uniform(0.5, 1.5, (chunks, 3)) * (1, 0.55, 1) + 0.012
        tones = np.array((BROKEN, DUST, DUST, BROKEN, SOOT))[s.dice.integers(5, size=chunks)] * s.dice.uniform(0.65, 1.0, (chunks, 1))
        V = [s.corners((x[i], y[i] + half[i, 1] * 0.4 + 0.05, z[i]), half[i], *s.dice.uniform(-0.5, 0.5, 3) * (1, 6, 1), 0.2) for i in range(chunks)]
        box = ((0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7))
        s.fine.append((mesh("gravel", np.concatenate(V), [tuple(8 * i + k for k in f) for i in range(chunks) for f in box]), np.repeat(tones, 8, 0), 0.25, 0))

    def corners(s, at, half, a, b, c, off):
        P = np.array([(x, y, z) for y in (-1, 1) for x, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))], float)
        return (P * (1 + s.dice.uniform(-off * 2, off, (8, 3)))) * half @ turned(a, b, c).T + at

    def stone(s, at, half, a, b, c, off=0.12):
        P = s.corners(at, half, a, b, c, off)
        return stack([P[:4], P[4:]])

    def scatter(s, count, most, high, hollow=0.0, power=4.0):
        for _ in range(count):
            u, t = s.dice.uniform(0.25, 0.93), s.dice.uniform(0, 2 * PI)
            x, z = (float(q[0]) * u for q in s.edge(np.array([t]), power))
            y = float(s.height(np.array([u]), np.array([x]), np.array([z]), high, hollow)[0])
            half = most * s.dice.uniform(0.45, 1) * s.dice.uniform(0.6, 1.3, 3) * (1, 0.6, 1)
            s.block((x, y + half[1] * 0.3, z), half, *s.dice.uniform(-0.5, 0.5, 3) * (1, 6, 1), (BROKEN, DUST)[s.dice.integers(2)], 0.2)

    def block(s, at, half, a=0.0, b=0.0, c=0.0, colour=BROKEN, off=0.1):
        keep = s.dice.bit_generator.state
        s.plain.append(s.stone(at, half, a, b, c, off))
        s.dice.bit_generator.state = keep
        s.fine.append((s.stone(at, half, a, b, c, off), colour, 0.5, 5))

    def wall(s, a, b, tops, thick=0.3, lean=0.0, colour=BROKEN):
        a, b = np.array(a, float), np.array(b, float)
        way = (b - a) / np.linalg.norm(b - a)
        out = np.array([way[1], -way[0]])
        rough = np.interp(np.linspace(0, len(tops) - 1, 2 * len(tops) - 1), range(len(tops)), tops)
        rough[1:-1] *= 1 + np.where(np.arange(len(rough) - 2) % 2, 0.16, -0.2) * s.dice.uniform(0.3, 1, len(rough) - 2)
        tops, n = rough, len(rough)
        at = np.linspace(0, 1, n)
        at[1:-1] += s.dice.uniform(-0.38, 0.38, n - 2) / n
        V, F = [], []
        for t, h in zip(at, tops):
            p = a + (b - a) * t
            for side, y in ((1, -0.2), (1, h), (-1, h * 0.94), (-1, -0.2)):
                q = p + out * (side * thick / 2 * (1 if y < 0 else 0.8) + lean * max(y, 0))
                V.append((q[0], y, q[1]))
        for i in range(n - 1):
            k = 4 * i
            F += [(k + j, k + j + 1, k + j + 5, k + j + 4) for j in range(3)]
        F += [(0, 1, 2, 3), tuple(4 * (n - 1) + j for j in (3, 2, 1, 0))]
        s.plain.append(mesh("wall", V, F))
        s.fine.append((mesh("wall", V, F), colour, 0.9, 6))

    def bar(s, points, r, colour=BEAM, n=3):
        points = np.array(points, float)
        def tube(n):
            loops = []
            for i, p in enumerate(points):
                way = points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]
                way /= np.linalg.norm(way)
                u = np.cross(way, (0.3, 0.1, 1.0))
                u /= np.linalg.norm(u)
                v = np.cross(way, u)
                loops.append([tuple(p + r * (u * math.cos(t) + v * math.sin(t))) for t in np.arange(n) * 2 * PI / n])
            return stack(loops)
        s.plain.append(tube(n))
        s.fine.append((tube(10), colour, 0.3, 0))

    def rods(s, at, count, high, r=0.035):
        for i in range(count):
            x, y, z = np.array(at) + s.dice.uniform(-0.22, 0.22, 3) * (1, 0, 1)
            dx, dz = s.dice.uniform(-0.3, 0.3, 2)
            h = min(high, s.size[1]) * (s.dice.uniform(0.7, 1) if i else 1)
            s.bar([(x, y, z), (x + dx * 0.3, y + (h - y) * 0.6, z + dz * 0.3), (x + dx, h, z + dz)], r, RUST)


def hall():
    p = Wreck((11.9, 4.0, 8.0), 3)
    p.mound(1.9, 0.0, 3.4, chunks=2600, most=0.46)
    p.wall((-5.3, -3.3), (-1.4, -3.4), (2.3, 3.2, 2.5, 2.7, 1.5, 0.7), 0.42)
    p.wall((-5.35, -3.3), (-5.35, 0.6), (2.3, 1.6, 1.9, 0.9, 0.4), 0.42)
    p.wall((5.3, 3.3), (2.2, 3.35), (2.9, 2.1, 2.3, 1.2, 0.5), 0.42)
    p.wall((5.35, 3.3), (5.35, 0.9), (2.9, 1.7, 1.2, 0.4), 0.42)
    p.block((-1.9, 1.75, 0.1), (1.9, 0.13, 1.5), 0.25, 0.3, 0.42, off=0.06)
    p.block((1.9, 1.5, -0.9), (1.7, 0.13, 1.3), -0.3, -0.5, -0.36, off=0.06)
    p.block((0.7, 1.35, 2.1), (1.3, 0.12, 0.9), 0.5, 0.9, 0.1, off=0.08)
    p.block((3.9, 0.7, -2.5), (0.9, 0.12, 0.8), -0.5, 0.2, -0.3)
    p.block((-3.9, 0.95, 2.3), (0.8, 0.3, 0.5), 0.2, 0.7, 0.2)
    p.bar([(-3.4, 0.9, -1.7), (-0.5, 2.6, -1.3), (1.1, 3.35, -1.1)], 0.13, n=4)
    p.bar([(3.6, 0.9, 1.9), (1.5, 2.3, 0.8)], 0.13, n=4)
    p.bar([(-4.6, 0.6, 1.5), (-2.3, 1.9, 2.4)], 0.11, n=4)
    p.rods((-4.4, 2.0, -3.35), 2, 4.0)
    p.rods((4.9, 1.9, 3.3), 2, 3.7)
    p.rods((1.9, 1.5, -0.9), 2, 3.0)
    p.bar([(-4.9, 2.2, -3.35), (-4.95, 3.3, -3.3), (-4.6, 4.0, -3.1)], 0.04, RUST)
    p.scatter(16, 0.5, 1.9, 0.0, 3.4)
    return p


def tower():
    p = Wreck((4.1, 2.809, 4.1), 8)
    p.mound(0.95, 0.2, 5.0, chunks=1700, most=0.2)
    p.wall((-1.82, -1.82), (1.82, -1.82), (1.7, 1.2, 1.35, 0.7, 0.9, 1.55), 0.2)
    p.wall((-1.82, -1.8), (-1.82, 1.82), (1.7, 1.35, 0.8, 0.45, 1.0), 0.2)
    p.wall((1.82, -1.8), (1.82, 0.5), (1.55, 1.1, 1.2, 0.35), 0.2)
    p.wall((-1.82, 1.82), (0.2, 1.82), (1.0, 1.3, 0.6, 0.3), 0.2)
    for x, z, h in ((-1.78, -1.78, 1.95), (1.78, -1.78, 1.75), (-1.78, 1.78, 1.3), (1.75, 1.75, 0.9)):
        p.block((x, h / 2 - 0.1, z), (0.19, h / 2 + 0.1, 0.19), off=0.05)
        p.rods((x, h - 0.15, z), 3, h + 0.9, 0.022)
    p.block((0.35, 0.95, -0.3), (1.0, 0.07, 0.8), 0.35, 0.4, 0.35, off=0.06)
    p.block((-0.6, 0.75, 0.8), (0.7, 0.07, 0.5), -0.3, 1.0, 0.4, off=0.08)
    p.block((1.1, 0.4, 1.2), (0.4, 0.12, 0.3), 0.3, 0.3, 0.2)
    p.bar([(-1.0, 0.6, -1.0), (0.3, 1.5, 0.3), (0.7, 1.75, 0.8)], 0.06, n=4)
    p.bar([(1.2, 0.5, -1.1), (-0.1, 1.45, -0.7)], 0.06, n=4)
    p.bar([(-1.8, 1.7, -1.8), (-1.72, 2.4, -1.76), (-1.5, 2.8, -1.6)], 0.03, RUST)
    p.scatter(12, 0.24, 0.95, 0.2, 5.0)
    return p


def house():
    p = Wreck((12.1, 2.84, 6.1), 5)
    p.mound(0.95, 0.15, 5.0, chunks=2600, most=0.34)
    p.wall((-5.6, -2.65), (-0.9, -2.65), (1.9, 1.75, 1.2, 1.35, 0.6, 0.75, 0.3), 0.34)
    p.wall((1.9, -2.65), (5.6, -2.65), (0.4, 1.0, 0.8, 1.5, 1.7), 0.34)
    p.wall((-5.65, -2.6), (-5.65, 2.65), (1.9, 1.3, 0.55, 0.7, 1.45), 0.34)
    p.wall((5.65, -2.6), (5.65, 1.0), (1.7, 1.4, 0.8, 0.3), 0.34)
    p.wall((-5.6, 2.65), (-2.3, 2.65), (1.45, 1.6, 0.9, 0.4), 0.34)
    p.wall((-0.2, 2.65), (4.0, 2.65), (0.5, 1.15, 1.25, 0.65, 0.25), 0.34)
    p.wall((-1.7, -2.5), (-1.7, 0.3), (1.0, 1.15, 0.7, 0.4), 0.26)
    p.block((-3.6, 0.95, 0.2), (1.25, 0.1, 1.0), 0.3, 0.2, 0.3, off=0.07)
    p.block((1.4, 0.95, 0.1), (1.3, 0.1, 1.0), -0.25, -0.4, 0.32, off=0.07)
    p.block((3.9, 0.75, 0.9), (0.9, 0.1, 0.8), 0.35, 0.8, -0.25, off=0.08)
    p.block((0.6, 0.45, -2.1), (0.5, 0.25, 0.35), 0.2, 0.5, 0.2)
    p.block((5.0, 0.3, 2.2), (0.45, 0.25, 0.35), 0.1, 0.9, 0.2)
    p.bar([(-4.8, 1.2, -1.9), (-2.7, 1.25, 0.2), (-1.3, 1.0, 1.7)], 0.09, n=4)
    p.bar([(0.2, 0.7, -1.6), (2.4, 1.6, -0.6), (3.2, 1.9, -0.2)], 0.09, n=4)
    p.bar([(4.9, 0.5, -1.4), (2.9, 1.3, 1.5)], 0.09, n=4)
    p.rods((-5.5, 1.5, -2.6), 3, 2.84)
    p.rods((5.5, 1.3, -2.6), 2, 2.6)
    p.rods((-3.9, 1.1, 2.65), 2, 2.4)
    p.scatter(12, 0.36, 0.95, 0.15, 5.0)
    return p


def tank():
    p = Wreck((6.95, 1.996, 6.95), 11)
    p.mound(0.42, 0.0, 2.0, SOOT, 16, (0.4, 0.75, 1.0), chunks=900, most=0.16)
    n = 36
    tops = np.interp(np.arange(n) / n, np.linspace(0, 1, 12), (1.3, 1.6, 1.0, 0.45, 0.6, 1.25, 1.0, 1.35, 1.6, 0.8, 0.5, 1.3))
    tops *= 1 + np.where(np.arange(n) % 2, 0.14, -0.22) * p.dice.uniform(0.1, 1, n)
    t = np.arange(n) * 2 * PI / n
    dent = 0.16 * np.sin(3 * t + 1) + 0.1 * np.sin(7 * t)
    V = []
    for k in range(n):
        for inside in (0, 0.07):
            for y, pull in ((-0.15, 0), (tops[k] * 0.55, 0.35 * dent[k]), (tops[k], dent[k] - 0.22 * (1.6 - tops[k]))):
                r = 3.34 - inside + pull
                V.append((r * math.cos(t[k]), y, r * math.sin(t[k])))
    F = []
    for k in range(n):
        a, b = 6 * k, 6 * ((k + 1) % n)
        F += [(a, b, b + 1, a + 1), (a + 1, b + 1, b + 2, a + 2), (a + 3, a + 4, b + 4, b + 3), (a + 4, a + 5, b + 5, b + 4), (a + 2, b + 2, b + 5, a + 5)]
    p.plain.append(mesh("shell", V, F))
    p.fine.append((mesh("shell", V, F), STEEL, 1.1, 6))
    for at, half, a, b, c in (((-0.8, 0.95, 0.5), (1.5, 0.035, 1.1), 0.4, 0.4, 0.42), ((1.2, 0.75, -0.8), (1.3, 0.035, 1.0), -0.35, -0.5, -0.3),
                              ((0.6, 0.5, 1.7), (0.9, 0.035, 0.6), 0.5, 1.2, 0.1)):
        p.block(at, half, a, b, c, STEEL, 0.14)
    p.bar([(-1.6, 0.3, -1.9), (0.3, 1.2, -0.7), (1.4, 1.5, 0.4)], 0.07, n=4)
    p.bar([(2.1, 0.3, 1.4), (0.1, 1.05, 0.9)], 0.06, n=4)
    for e in (-0.16, 0.16):
        p.bar([(3.3, 0, e), (3.25, 1.15, e), (3.05, 1.996, e * 1.2)], 0.03, STEEL)
    for y in (0.5, 0.9, 1.3, 1.65):
        p.bar([(3.28 - 0.1 * max(0, y - 1.1), y, -0.17), (3.28 - 0.1 * max(0, y - 1.1), y, 0.17)], 0.022, STEEL)
    return p


WRECKS = dict(bld_a_dst=hall, bld_b_dst=tower, bld_c_dst=house, fueltnk_dst=tank)


def burnt(thing, colour, soot, cuts, metal):
    if cuts:
        for number in range(cuts):
            m = thing.modifiers.new("cut", "SUBSURF")
            m.subdivision_type, m.levels, m.render_levels = "SIMPLE", 1, 1
            kit.apply(thing, m)
    data = thing.data
    n = len(data.vertices)
    P, Q = np.empty(n * 3), np.empty(n * 3)
    data.vertices.foreach_get("co", P)
    data.vertices.foreach_get("normal", Q)
    P, Q = P.reshape(-1, 3), Q.reshape(-1, 3)
    tone = np.ones((n, 3)) * np.array(colour)
    big, fine = cloud(P, 1.1, 5, 3) - 0.5, cloud(P, 5.5, 9, 4) - 0.5
    tone *= (1 + 0.35 * big + 0.45 * fine)[:, None]
    top = max(P[:, 2].max(), 0.5)
    licks = cloud(P, (2.2, 2.2, 0.35), 14, 4) - 0.5
    black = soft(P[:, 2] / top + 1.5 * licks, 0.25, 1.05) if cuts else np.full(n, 0.25)
    tone = tone * (1 - 0.62 * np.clip(black * soot, 0, 1))[:, None]
    if cuts and not metal:
        crack = 1 - soft(np.abs(cloud(P, 1.7, 26, 4, 0.6) - 0.5), 0.002, 0.007)
        tone *= (1 - 0.3 * crack)[:, None]
        edge = soft(Q[:, 2], 0.5, 0.9)[:, None]
        tone = tone * (1 + 0.25 * edge)
        data.vertices.foreach_set("co", (P + Q * (0.1 * big + 0.09 * fine - 0.02 * crack)[:, None]).ravel())
        data.update()
    if metal:
        rust = soft(cloud(P, 1.6, 31, 4), 0.52, 0.62)[:, None]
        tone = tone * (1 - rust) + tone * rust * (0.95, 0.85, 0.77)
        seam = 1 - soft(np.abs((np.arctan2(P[:, 1], P[:, 0]) * 8 / PI) % 1 - 0.5), 0.01, 0.03)
        tone *= (1 - 0.35 * seam)[:, None]
    kept = data.attributes.new("tone", "FLOAT_COLOR", "POINT")
    kept.data.foreach_set("color", np.c_[np.clip(tone, 0.02, 1), np.ones(n)].ravel())


def sided(material):
    tree = material.node_tree
    scale = next(n for n in tree.nodes if n.type == "VECT_MATH")
    old = scale.inputs["Scale"].links[0].from_socket
    way, split = tree.nodes.new("ShaderNodeNewGeometry"), tree.nodes.new("ShaderNodeVectorMath")
    split.operation = "DOT_PRODUCT"
    split.inputs[1].default_value = (0.16, 0.1, 0.42)
    tree.links.new(way.outputs["True Normal"], split.inputs[0])
    lift, both = (tree.nodes.new("ShaderNodeMath") for _ in range(2))
    lift.operation, both.operation = "ADD", "MULTIPLY"
    lift.inputs[1].default_value = 0.78
    tree.links.new(split.outputs["Value"], lift.inputs[0])
    tree.links.new(lift.outputs[0], both.inputs[0])
    tree.links.new(old, both.inputs[1])
    tree.links.new(both.outputs[0], scale.inputs["Scale"])
    return material


def unwrapped(whole):
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.uv.smart_project(angle_limit=math.radians(50), island_margin=0.003, area_weight=0.3)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(38))


def caged(whole):
    cage = whole.copy()
    cage.data = whole.data.copy()
    bpy.context.collection.objects.link(cage)
    n = len(cage.data.vertices)
    P, Q, heap = np.empty(n * 3), np.empty(n * 3), np.empty(n, np.float32)
    cage.data.vertices.foreach_get("co", P)
    cage.data.vertices.foreach_get("normal", Q)
    cage.data.attributes["heap"].data.foreach_get("value", heap)
    out = np.where(heap > 0.5, 0.42, 0.14)
    cage.data.vertices.foreach_set("co", P + Q * np.repeat(out, 3))
    cage.data.update()
    cage.hide_render = True
    return cage


def make(name, size=1024):
    start = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    kit.renderer()
    wreck = WRECKS[name]()
    look = sided(kit.shaded("rubble", None, 0.4, 0.4, grain=0.35))
    things = []
    for thing, colour, soot, cuts in wreck.fine:
        burnt(thing, colour, soot, cuts, colour is STEEL)
        things.append(kit.painted(thing, look))
    worn = kit.merged(things)
    whole = kit.merged(wreck.plain)
    unwrapped(whole)
    ready = time.time()
    picture = bpy.data.images.new("bake", size * 2, size * 2)
    picture.colorspace_settings.name = "Non-Color"
    paint, tree = kit.nodes("paint")
    slot = tree.nodes.new("ShaderNodeTexImage")
    slot.image = picture
    tree.nodes.active = slot
    kit.painted(whole, paint)
    cage = caged(whole)
    bpy.ops.object.select_all(action="DESELECT")
    for thing in (worn, whole):
        thing.select_set(True)
    bpy.context.view_layer.objects.active = whole
    bpy.ops.object.bake(type="EMIT", use_selected_to_active=True, use_cage=True, cage_object=cage.name, max_ray_distance=0.62, margin=10, margin_type="EXTEND")
    print("##", name, kit.save(name, whole, picture, size), "triangles,", round(ready - start), "s to build,", round(time.time() - ready), "s to bake", flush=True)


if __name__ == "__main__":
    kit.OUT.mkdir(parents=True, exist_ok=True)
    for name in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else WRECKS):
        make(name)
