import math
import sys
import time
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / "tools/port/new_buildings/mos_eisley_models"
PI = math.pi
N, E, S, W = PI, PI / 2, 0, -PI / 2
SAND, PALE, WARM = (0.90, 0.79, 0.655), (0.95, 0.865, 0.755), (0.85, 0.735, 0.60)
METAL, DARK, POLE, RED = (0.36, 0.30, 0.24), (0.07, 0.055, 0.045), (0.46, 0.36, 0.26), (0.55, 0.11, 0.07)
BAY = [(-7.63, -6.7), (2.34, -6.7), (4.9, -3.96), (4.9, 5.96), (-7.63, 5.96)]
PIT = (-1.28, -0.46)
SWAY = 0.055


def table(seed):
    return np.random.default_rng(seed).random((32, 32, 32)).astype(np.float32)


TABLES = [table(i) for i in range(8)]


def lattice(P, seed):
    base = np.floor(P).astype(int)
    f = P - base
    f = f * f * (3 - 2 * f)
    grid, out = TABLES[seed % 8], 0
    for i in range(8):
        step = np.array([i & 1, i >> 1 & 1, i >> 2])
        q = (base + step + seed * 7) % 32
        out = out + grid[q[:, 0], q[:, 1], q[:, 2]] * np.prod(np.where(step, f, 1 - f), 1)
    return out


def cloud(P, scale, seed, octaves=4, gain=0.5):
    P, out, total = P * np.asarray(scale, float), 0, 0
    for i in range(octaves):
        out = out + gain ** i * lattice(P * 2 ** i + 13.7 * i, seed + i)
        total += gain ** i
    return out / total


def soft(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def swayed(P):
    P = np.atleast_2d(np.asarray(P, float))
    return P + np.stack([cloud(P, 0.6, 40 + i, 2) - 0.5 for i in range(3)], 1) * 3 * SWAY * np.clip(P[:, 2:] / 0.5, 0.25, 1)


def blender(P):
    return [(x, -z, y) for x, y, z in P]


def mesh(name, V, F):
    data = bpy.data.meshes.new(name)
    data.from_pydata(blender(V), [], F)
    b = bmesh.new()
    b.from_mesh(data)
    bmesh.ops.recalc_face_normals(b, faces=b.faces)
    b.to_mesh(data)
    b.free()
    thing = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(thing)
    return thing


def stack(loops):
    n, V, F = len(loops[0]), [p for loop in loops for p in loop], []
    for i in range(len(loops) - 1):
        F += [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for j in range(n)]
    return mesh("part", V, F + [tuple(range(n)), tuple((len(loops) - 1) * n + j for j in range(n))])


def place(P, at, a):
    c, s = math.cos(a), math.sin(a)
    return [(at[0] + x * c + z * s, at[1] + y, at[2] - x * s + z * c) for x, y, z in P]


def rect(x0, x1, z0, z1):
    return [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]


def ring(poly, d, r, k):
    p = np.array(poly, float)
    turn = np.sign(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, np.roll(p, -1, 0))))
    q = []
    for a, b, c in zip(np.roll(p, 1, 0), p, np.roll(p, -1, 0)):
        u, v = (b - a) / np.linalg.norm(b - a), (c - b) / np.linalg.norm(c - b)
        m, n = np.array([-u[1], u[0]]) * turn, np.array([-v[1], v[0]]) * turn
        q.append(b + d * (m + n) / (1 + m @ n))
    out = []
    for a, b, c in zip(np.roll(q, 1, 0), q, np.roll(q, -1, 0)):
        s, e = b + (a - b) / np.linalg.norm(a - b) * r, b + (c - b) / np.linalg.norm(c - b) * r
        out += [tuple((1 - t) ** 2 * s + 2 * t * (1 - t) * b + t * t * e) for t in np.linspace(0, 1, k)]
    return out


def apply(thing, modifier):
    bpy.context.view_layer.objects.active = thing
    bpy.ops.object.modifier_apply(modifier=modifier.name)


def solve(thing, others, how):
    for other in others:
        m = thing.modifiers.new("solve", "BOOLEAN")
        m.operation, m.object, m.solver = how, other, "EXACT"
        apply(thing, m)
        bpy.data.objects.remove(other)


class Building:
    def __init__(s, fine):
        s.fine, s.solids, s.cuts, s.panes, s.doors, s.extras, s.plates, s.seams, s.late, s.rough = fine, [], [], [], [], [], [], [], [], 1.0

    def sides(s, n):
        return n * 4 if s.fine else n

    def block(s, poly, h, bat, r=0.25, deep=0.2, wide=0.24, y0=0.0):
        k = 6 if s.fine else 2
        up = lambda y, d, q=r: [(x, y, z) for x, z in ring(poly, d, q, k)]
        body = stack([up(y0 - (0.3 if y0 == 0 else 0.1), 0), up(y0 + h - 0.12, bat), up(y0 + h, bat + 0.09)])
        if deep > 0.05:
            solve(body, [stack([up(y0 + h - deep, bat + wide, r * 0.6), up(y0 + h + 0.4, bat + wide - 0.03, r * 0.6)])], "DIFFERENCE")
        s.solids.append(body)

    def drum(s, prof, c=(0, 0), n=20):
        n = s.sides(n)
        s.solids.append(stack([[(c[0] + r * math.cos(t), y, c[1] + r * math.sin(t)) for t in np.arange(n) * 2 * PI / n] for y, r in prof]))

    def dome(s, y, r, h, c=(0, 0), n=20, k=6, seam=False, down=0.35):
        a = np.linspace(0, PI / 2, k * 3 if s.fine else k)
        s.drum([(y - down, r)] + [(y + h * math.sin(t), max(r * math.cos(t), 0.02)) for t in a], c, n)
        if seam:
            s.seams.append((c, r, y, h))

    def fin(s, at, a, w, h, d, lean=0.0):
        side = [(-0.3 if at[1] == 0 else 0, d + 0.05), (h * 0.93, 0.09 - lean), (h, -0.02 - lean), (h, -0.4 - lean), (-0.3 if at[1] == 0 else 0, -0.4)]
        q = [w * k for k in (0.52, 0.47, 0.41, 0.41, 0.5)]
        P = [(e * x, y, z) for e in (-1, 1) for (y, z), x in zip(side, q)]
        n = len(side)
        s.solids.append(mesh("fin", place(P, at, a), [tuple(range(n)), tuple(range(n, 2 * n))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]))

    def box(s, at, a, c, h, taper=0.94):
        P = [(c[0] + x * h[0] * t, c[1] + y * h[1], c[2] + z * h[2] * t) for y, t in ((-1, 1), (1, taper)) for x, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        s.solids.append(stack([place(P[:4], at, a), place(P[4:], at, a)]))

    def porch(s, at, a, w, h, d, wide, high, deep=None, x=0.0, door=None):
        deep, k = d * 0.8 if deep is None else deep, 5 if s.fine else 2
        up = lambda y, q: place([(u, y, v) for u, v in ring(rect(-w / 2, w / 2, -0.6, d), q, 0.12, k)], at, a)
        s.solids.append(stack([up(-0.3, 0), up(h - 0.1, 0.02), up(h, 0.1)]))
        r = wide / 2
        t = np.linspace(PI, 0, 25 if s.fine else 9)
        arch = [(-r, -0.02)] + [(r * math.cos(q), high - r + r * math.sin(q)) for q in t] + [(r, -0.02)]
        back = d - deep
        hidden = 0.16 if s.fine and door is None else 0
        s.cuts.append(stack([place([(x + u, y, z) for u, y in arch], at, a) for z in (back - hidden, d + 0.5)]))
        if door is None:
            s.doors.append((at, a, x, wide + 0.06, high + 0.06, back - 0.04))
        else:
            s.doors.append((at, a, x, *door, back + 0.05))

    def opening(s, at, a, w=0.3, h=0.38):
        s.panes.append((at, a, w, h))

    def plate(s, at, a, c, h, colour, tone=1.0):
        if s.fine:
            s.plates.append((at, a, c, h, tuple(q * tone for q in colour)))

    def turned(s, prof, colour, c=(0, 0), n=6):
        s.extras.append((prof, colour, c, s.sides(n)))

    def mast(s, at, h):
        s.turned([(at[1] - 0.05, 0.09), (at[1] + h * 0.3, 0.09), (at[1] + h * 0.32, 0.05), (at[1] + h * 0.55, 0.05), (at[1] + h * 0.57, 0.024), (at[1] + h, 0.01)], METAL, (at[0], at[2]), 5)

    def louvre(s, at, a, k):
        s.box(at, a, (0, k * 0.7, 0), (k, k * 0.7, k * 0.8))
        s.plate(at, a, (0, k * 0.72, k * 0.8), (k * 0.72, k * 0.42, 0.03), DARK)


def me1(p):
    p.drum([(-0.3, 1.88), (1.14, 1.77), (1.27, 1.68)], n=18)
    p.dome(1.24, 1.56, 1.54, n=18, seam=True)
    for a in (N, PI / 3):
        p.porch((1.1 * math.sin(a), 0, 1.1 * math.cos(a)), a, 1.6, 1.86, 1.25, 0.95, 1.5, 0.44)
    a = -PI * 0.22
    p.box((1.2 * math.sin(a), 1.62, 1.2 * math.cos(a)), a, (0, 0.2, 0), (0.3, 0.3, 0.32))
    p.opening((1.52 * math.sin(a), 1.65, 1.52 * math.cos(a)), a, 0.4, 0.36)
    for a in (0.1, -PI * 0.5, PI * 0.62):
        p.fin((1.78 * math.sin(a), 0, 1.78 * math.cos(a)), a, 0.55, 1.15, 0.6, 0.02)


def me3(p):
    p.block(rect(-2.8, 2.8, -1.77, 1.6), 2.3, 0.16, 0.3, 0.0)
    p.block(rect(-2.36, 2.36, -1.36, 1.2), 2.15, 0.14, 0.2, 0.18, 0.2, 2.25)
    for a, at, xs in ((S, 1.2, (-1.7, -0.75, 1.5)), (N, 1.36, (-1.6, 0.8, 1.7))):
        for x in xs:
            p.fin((math.cos(a) * x, 2.22, math.cos(a) * at), a, 0.34, 1.85, 0.4, 0.08)
    p.dome(4.2, 0.78, 0.62, (1.0, -0.1), 14, 5)
    p.box((-1.35, 4.32, 0.2), 0, (0, 0, 0), (0.4, 0.22, 0.3))
    p.box((-0.4, 4.29, -0.3), 0, (0, 0, 0), (0.28, 0.18, 0.24))
    p.porch((2.62, 0, -0.08), E, 1.9, 2.0, 0.62, 1.0, 1.55, 0.42)
    for a, x, z in ((S, 0, 1.12), (N, 0, -1.28), (E, 2.28, -0.08), (W, -2.28, -0.08)):
        p.opening((x, 3.3, z), a)
    for a, z in ((S, 1.52), (N, -1.69)):
        p.opening((math.cos(a) * 2.0, 0.85, z), a)
    p.mast((-2.0, 4.2, -0.7), 1.5)


def me4(p):
    p.block(rect(-3, 3, -3, 3), 2.3, 0.2, 0.3, 0.2, 0.3)
    p.drum([(1.8, 2.52), (2.38, 2.47), (2.44, 2.38)], n=24)
    p.dome(2.42, 2.36, 2.16, n=24, k=7, seam=True)
    p.dome(2.2, 0.5, 0.5, (1.97, 1.97), 12, 4)
    for a in (S, E, W):
        for x in (-2.1, 0, 2.1):
            p.fin((2.98 * math.sin(a) + x * math.cos(a), 0, 2.98 * math.cos(a) - x * math.sin(a)), a, 0.72, 1.95, 0.62, 0.1)
        for x in (-1.05, 1.05):
            p.opening((2.89 * math.sin(a) + x * math.cos(a), 1.1, 2.89 * math.cos(a) - x * math.sin(a)), a)
    p.porch((0, 0, -2.7), N, 4.3, 2.0, 1.08, 1.15, 1.65, 0.5)
    for x in (-1.35, 1.35):
        p.opening((x, 0.95, -3.78), N)
    p.mast((-2.3, 2.1, 2.3), 1.7)


def me5(p):
    p.rough = 0.3
    square = lambda a: [(-a, -a), (a, -a), (a, a), (-a, a)]
    levels = ((1.8, 0, 1.72, 3.95), (1.62, 4.25, 1.53, 8.55), (1.43, 8.85, 1.35, 11.1))
    up = lambda y, a: [(x, y, z) for x, z in square(a)]
    core = [up(-0.3, 1.8)]
    for i, (a, y0, b, y1) in enumerate(levels):
        core += ([up(y0, a)] if i else []) + [up(y1, b), up(y1 + 0.01, b * 0.86), up(y1 + 0.29, b * 0.86)]
    p.solids.append(stack(core + [up(11.4, 0.98), up(13.0, 0.9)]))
    shades = np.random.default_rng(5)
    tone = lambda: shades.uniform(0.86, 1.1)
    for a, y0, b, y1 in levels:
        mid, half, d = (y0 + y1) / 2, (y1 - y0) * 0.37, (a + b) / 2
        for k in range(4):
            turn = k * PI / 2
            here = (0, 0, 0)
            p.box(here, turn, (0, mid, d - 0.02), (d * 0.52, half, 0.15), 0.97)
            for x in (-1, 1):
                p.box(here, turn, (x * (d - 0.2), y0 + (y1 - y0) * 0.24, d - 0.03), (0.24, (y1 - y0) * 0.24, 0.14), 0.97)
                p.box(here, turn, (x * (d - 0.2), y0 + (y1 - y0) * 0.74, d - 0.06), (0.22, (y1 - y0) * 0.2, 0.12), 0.97)
                for y in np.linspace(0.05, 0.89, 8):
                    p.plate(here, turn, (x * (d - 0.2), y0 + (y1 - y0) * (y + 0.03), d + 0.09 - 0.02 * y), (0.185, (y1 - y0) * 0.047, 0.05), WARM, tone())
            front = d + 0.13
            p.plate(here, turn, (0, mid, front), (d * 0.36, half * 0.55, 0.05), WARM, 1.1)
            p.plate(here, turn, (0, mid, front + 0.03), (d * 0.25, half * 0.38, 0.05), WARM, 0.92)
            p.plate(here, turn, (0, mid, front + 0.06), (0.17, 0.2, 0.05), DARK)
            for e in (-1, 1):
                for q in (0.64, 0.76, 0.88):
                    p.plate(here, turn, (0, mid + e * half * q, front - 0.02), (d * 0.42, half * 0.03, 0.05), DARK, 2.2)
            p.plate(here, turn, (0, y1 + 0.15, b * 0.86 - 0.02), (b * 0.84, 0.13, 0.04), DARK)
    for k in range(4):
        for x in np.linspace(-0.56, 0.56, 5):
            p.plate((0, 0, 0), k * PI / 2, (x, 12.2, 0.93), (0.06, 0.62, 0.05), DARK)
    for x in (-1, 1):
        for z in (-1, 1):
            p.box((x * 1.03, 12.44, z * 1.03), 0, (0, 0, 0), (0.34, 1.05, 0.34), 0.9)
    p.drum([(12.9, 0.62), (13.25, 0.56)], n=12)
    if p.fine:
        p.late.append(stack([[(q * math.cos(t), y, q * math.sin(t)) for t in np.arange(32) * PI / 16] for y, q in ((13.12, 0.42), (13.6, 0.42))]))
        p.extras.append(([(13.0, 0.41), (13.14, 0.41)], DARK, (0, 0), 24))


def me6(p):
    p.drum([(-0.3, 1.38), (2.3, 1.13), (2.36, 1.19), (2.46, 1.19), (2.52, 1.11), (3.12, 1.05), (3.18, 1.15), (3.3, 1.15), (3.36, 1.05), (3.55, 1.03)], n=16)
    p.dome(3.52, 1.03, 0.76, n=16, k=5, seam=True, down=0.2)
    p.porch((0, 0, -0.85), N, 1.4, 1.75, 0.82, 0.84, 1.4, 0.3)
    for a in (S, E, W, N):
        p.opening((1.08 * math.sin(a), 2.68, 1.08 * math.cos(a)), a, 0.26, 0.32)
    for k in range(6):
        a = k * PI / 3 + PI / 6
        for y in (0.3, 0.9, 1.5, 2.05):
            p.plate((0, 0, 0), a, (0, y, 1.36 - 0.1 * y), (0.08, 0.32, 0.1), WARM, 0.96)


def me7(p):
    p.drum([(-0.3, 4.4), (1.46, 4.12), (1.58, 3.98)], n=26)
    p.drum([(1.4, 3.42), (2.2, 3.42)], n=24)
    p.drum([(2.14, 3.5), (2.2, 3.64), (2.32, 3.62), (2.38, 3.42)], n=26)
    p.dome(2.32, 3.4, 1.5, n=26, seam=True, down=0.1)
    for k in range(12):
        a = k * PI / 6
        p.box((3.42 * math.sin(a), 1.88, 3.42 * math.cos(a)), a, (0, 0, 0.04), (0.17, 0.36, 0.14), 1.0)
        a += PI / 12
        p.plate((3.31 * math.sin(a), 1.88, 3.31 * math.cos(a)), a, (0, 0, 0.04), (0.6, 0.23, 0.06), (0.52, 0.46, 0.35), 0.75)
        p.plate((3.31 * math.sin(a), 1.88, 3.31 * math.cos(a)), a, (0, 0, 0.08), (0.2, 0.14, 0.06), DARK)
    for k in range(6):
        a = k * PI / 3 + PI / 6
        for e in (-0.055, 0.055):
            p.opening((4.16 * math.sin(a + e), 0.95, 4.16 * math.cos(a + e)), a, 0.26, 0.38)
        if k not in (2, 3):
            for e in (-0.3, 0.3):
                p.fin((4.2 * math.sin(a + e), 0, 4.2 * math.cos(a + e)), a + e, 0.8, 1.45, 0.55, 0.16)
    p.porch((0, 0, -3.9), N, 2.5, 2.05, 0.92, 1.25, 1.7, 0.42)
    p.louvre((1.3, 3.5, 0.9), 0.4, 0.34)


def me8(p):
    p.block(rect(-4.4, 4.4, -7, 7.4), 2.0, 0.1, 0.2, 0.2, 0.24)
    for z in (-4.9, 0.2, 5.3):
        for x in (-2.3, 2.3):
            p.dome(1.76, 0.95, 0.85, (x, z), 14, 5, down=0.2)
    p.box((0, 1.88, 2.6), 0, (0, 0, 0), (0.5, 0.2, 0.36))
    p.box((0.2, 1.84, -2.3), 0, (0, 0, 0), (0.36, 0.16, 0.5))
    p.mast((0, 1.78, -5.6), 1.6)
    for z0, a in ((7.3, S), (-6.9, N)):
        for x in (-2.2, 2.2):
            p.porch((x, 0, z0), a, 1.9, 1.84, 0.52, 1.05, 1.55, 0.38)
            for q in (-0.75, 0.75):
                p.fin((x + q, 0, z0 + 0.52 * math.cos(a)), a, 0.26, 0.75, 0.6)
        p.fin((0, 0, z0), a, 1.5, 1.6, 0.7, 0.02)
    for a, x0 in ((E, 4.4), (W, -4.4)):
        for z in (-6.0, -2.4, 1.2, 4.8):
            p.fin((x0, 0, z - 0.4), a, 0.8, 1.75, 0.55, 0.05)
        for z in (-4.8, -1.2, 2.4, 6.0):
            p.opening((x0 * 0.988, 0.85, z - 0.2), a, 0.32, 0.4)


def mec(p):
    p.block(rect(-2.95, 5.8, -0.1, 8.45), 2.55, 0.12, 0.25, 0.2, 0.26)
    p.drum([(2.0, 2.9), (2.56, 2.86), (2.68, 2.74)], (1.4, 4.2), 24)
    p.dome(2.6, 2.72, 1.5, (1.4, 4.2), 24, 6, seam=True)
    p.block(rect(0.03, 4.35, -6.5, 0.3), 2.3, 0.12, 0.25, 0.18, 0.24)
    p.dome(2.1, 1.7, 1.15, (2.2, -3.2), 18, 5, seam=True)
    p.block(rect(-4.36, -0.24, -3.2, 0.1), 2.7, 0.05, 0.12, 0.16, 0.22)
    p.dome(2.54, 1.25, 0.72, (-2.4, -1.6), 16, 5, down=0.2)
    p.porch((-2.3, 0, -3.1), N, 4.12, 2.72, 0.8, 1.3, 2.3, 0.62, 0.85, (0.62, 1.7))
    p.box((-2.3, 0, -3.9), N, (-1.05, 0.68, -0.06), (0.5, 0.88, 0.12))
    p.doors.append(((-2.3, 0, -3.9), N, -1.05, 0.72, 1.36, 0.085))
    for z in (1.6, 4.2, 6.8):
        p.fin((5.8, 0, z), E, 0.8, 2.1, 0.6, 0.08)
        p.fin((-2.95, 0, z), W, 0.8, 2.1, 0.6, 0.08)
    for x in (-1.6, 1.4, 4.4):
        p.fin((x, 0, 8.45), S, 0.8, 2.1, 0.6, 0.08)
    for x in (0, 2.9):
        p.opening((x, 1.2, 8.38), S)
    for z in (2.9, 5.5):
        p.opening((5.73, 1.2, z), E)
        p.opening((-2.88, 1.2, z), W)
    p.opening((4.28, 1.2, -3.2), E)
    p.opening((2.2, 1.2, -6.43), N)
    p.louvre((3.3, 3.1, 3.2), 0.7, 0.4)
    p.mast((-2.0, 2.4, 7.4), 2.0)


def med(p):
    p.block(BAY, 4.46, 0.42, 0.3, 0.0)
    p.drum([(4.3, 5.62), (4.64, 5.56), (4.82, 5.36), (4.92, 5.16), (4.92, 4.98), (4.8, 4.8), (4.3, 4.8)], PIT, 32)
    n = p.sides(32)
    p.cuts.append(stack([[(PIT[0] + 4.78 * math.cos(t), y, PIT[1] + 4.78 * math.sin(t)) for t in np.arange(n) * 2 * PI / n] for y in (0.3, 5.4)]))
    lean = lambda y: 0.42 * y / 4.4
    for a, at, xs in ((S, 5.96, (-6.4, -1.3)), (N, 6.7, (-6.2, -3.8, -1.4, 1.0)), (W, 7.63, (-4.6, -1.6, 1.4, 4.4)), (E, 4.9, (-2.6, 0, 2.0))):
        for x in xs:
            q = at - lean(3.05)
            p.opening((x, 3.05, math.cos(a) * q) if a in (S, N) else (math.sin(a) * q, 3.05, x), a, 0.42, 0.5)
    for a, at, xs in ((N, 6.7, (-5.0, -0.2)), (W, 7.63, (-3.1, 2.9))):
        for x in xs:
            here = (x, 0, -at) if a == N else (-at, 0, x)
            p.box(here, a, (0, 0.95, -0.1), (0.85, 1.15, 0.5), 0.98)
            p.box(here, a, (0, 2.16, -0.1), (1.0, 0.1, 0.62), 0.98)
            p.opening((here[0] + 0.4 * math.sin(a), 1.0, here[2] + 0.4 * math.cos(a)), a, 0.34, 0.4)
    p.porch((-3.7, 0, 5.75), S, 2.8, 2.75, 0.75, 1.7, 2.3, 0.5)
    p.block([(4.2, 2.57), (6.07, 2.57), (6.07, 8.75), (0.07, 8.75), (0.07, 5.3), (4.2, 5.3)], 2.0, 0.05, 0.08, 0.0)
    p.box((3.07, 2.07, 7.2), 0, (0, 0, 0), (3.12, 0.1, 1.66), 0.99)
    p.box((5.1, 2.07, 4.05), 0, (0, 0, 0), (1.08, 0.1, 1.62), 0.99)
    p.porch((3.07, 0, 8.6), S, 1.5, 1.75, 0.5, 0.85, 1.42, 0.3)
    for x in (1.1, 5.1):
        p.opening((x, 1.0, 8.73), S, 0.36, 0.42)
    for z in (3.5, 6.0, 7.7):
        p.opening((6.05, 1.0, z), E, 0.36, 0.42)
    p.dome(2.13, 0.75, 0.62, (4.9, 7.4), 12, 4, down=0.1)
    p.box((1.5, 2.22, 7.3), 0, (0, 0, 0), (0.45, 0.14, 0.45))
    p.mast((4.0, 4.45, -3.0), 2.0)
    for z in (4.9, -5.7):
        p.box((-6.6, 4.5, z), 0, (0, 0, 0), (0.45, 0.18, 0.45))
    if p.fine:
        for k in range(6):
            a = k * PI / 3 + PI / 5
            here = (PIT[0] + 4.78 * math.sin(a), 0, PIT[1] + 4.78 * math.cos(a))
            back = a + PI
            hole = stack([place([(x, y, z) for x, y in ((-1.3, 0.34), (1.3, 0.34), (1.3, 2.1), (-1.3, 2.1))], here, back) for z in (-0.42, 0.6)])
            shifted(hole)
            p.late.append(hole)
            p.plate(here, back, (0, 1.2, -0.36), (1.36, 1.0, 0.06), DARK)
            for t in np.linspace(-0.26, 0.26, 9):
                spot = (PIT[0] + 4.78 * math.sin(a + t), 0, PIT[1] + 4.78 * math.cos(a + t))
                p.plate(spot, back + t, (0, 2.22, 0), (0.17, 0.09, 0.09), WARM, 1.1)
                if abs(t) < 0.22:
                    p.plate(spot, back + t, (0, 3.5, 0), (0.17, 0.09, 0.09), POLE, 0.8)
            for t in (-0.15, 0.15):
                spot = (PIT[0] + 4.78 * math.sin(a + t), 0, PIT[1] + 4.78 * math.cos(a + t))
                p.plate(spot, back + t, (0, 3.5, 0.02), (0.1, 0.4, 0.1), METAL)
            a += PI / 6
            here = (PIT[0] + 4.78 * math.sin(a), 0, PIT[1] + 4.78 * math.cos(a))
            for x in (-0.25, 0.25):
                p.plate(here, a + PI, (x, 1.5, 0), (0.12, 0.6, 0.08), DARK, 1.6)
            p.plate(here, a + PI, (0, 3.0, 0), (0.45, 0.04, 0.08), DARK, 1.6)


def vap(p):
    sand = tuple(0.93 * c for c in SAND)
    shades = np.random.default_rng(9)
    for y0, y1, r in ((0, 0.42, 0.33), (0.5, 0.9, 0.27), (0.94, 1.5, 0.31), (1.58, 1.95, 0.24), (2.04, 2.4, 0.17)):
        if p.fine:
            p.turned([(y0, r * 0.93), (y1, r * 0.93), (y1 + 0.02, r * 0.7)], tuple(0.55 * c for c in sand), n=10)
            y = y0
            while y < y1 - 0.03:
                step, shade = shades.choice((0.05, 0.08, 0.11)), shades.uniform(0.8, 1.12)
                top = min(y + step - 0.02, y1)
                p.turned([(y, r), (top, r)], tuple(shade * c for c in sand), n=10)
                y += step
            for k in range(8):
                p.plate((0, 0, 0), k * PI / 4, (0, (y0 + y1) / 2, r - 0.01), (0.045, (y1 - y0) * 0.2, 0.035), DARK)
        else:
            p.turned([(y0, r), (y1, r), (y1 + 0.02, r * 0.7)], sand, n=10)
        p.turned([(y1 + 0.02, r * 0.62), (y1 + 0.12, r * 0.62)], METAL)
    p.turned([(-0.11, 0.42), (0.03, 0.4), (0.05, 0.3)], sand, n=10)
    p.turned([(2.42, 0.17), (2.46, 0.05), (3.8, 0.02)], METAL)
    p.extras.append(((0, 1.22, 0.3), METAL, (0.13, 0.2, 0.06), None))
    for x in (-0.5, 0.5):
        p.turned([(-0.05, 0.045), (1.96, 0.045)], POLE, (x, 0))
        p.turned([(1.96, 0.054), (2.05, 0.054), (2.06, 0.01)], RED, (x, 0))
        if p.fine:
            for y in (0.4, 1.0, 1.6):
                p.turned([(y, 0.058), (y + 0.06, 0.058)], METAL, (x, 0))


BUILDINGS = dict(b_me1_hi=(me1, SAND, 1024, 0.022), b_me3_hi=(me3, SAND, 1024, 0.028), b_me4_hi=(me4, SAND, 1024, 0.03), b_me5_hi=(me5, WARM, 1024, 0.03),
                 b_me6_hi=(me6, WARM, 1024, 0.02), b_me7_hi=(me7, SAND, 1024, 0.036), b_me8_hi=(me8, SAND, 1024, 0.042), b_mec_hi=(mec, PALE, 1024, 0.042),
                 b_med_hi=(med, WARM, 2048, 0.055), b_vap_hi=(vap, SAND, 512, 0))

REACH = dict(b_vap_hi=0.075, b_med_hi=0.17, b_me5_hi=0.21, b_me6_hi=0.21)


def nodes(name):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    tree = material.node_tree
    tree.nodes.clear()
    return material, tree


def shaded(name, colour, far=0.55, near=0.6, picture=None, grain=0.0):
    material, tree = nodes(name)
    new, link = tree.nodes.new, tree.links.new

    def sums(op, a, b):
        n = new("ShaderNodeMath")
        n.operation = op
        for slot, value in zip(n.inputs, (a, b)):
            if isinstance(value, (int, float)):
                slot.default_value = value
            else:
                link(value, slot)
        return n.outputs[0]

    def shade(reach, low):
        n = new("ShaderNodeAmbientOcclusion")
        n.samples = 2
        n.inputs["Distance"].default_value = reach
        return sums("ADD", sums("MULTIPLY", n.outputs["AO"], 1 - low), low)

    k = sums("MULTIPLY", shade(1.7, far), shade(0.2, near))
    if grain:
        spot = new("ShaderNodeNewGeometry")
        for scale, much in ((8, grain), (28, grain * 0.8)):
            n = new("ShaderNodeTexNoise")
            n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = scale, 6
            link(spot.outputs["Position"], n.inputs["Vector"])
            k = sums("MULTIPLY", k, sums("ADD", sums("MULTIPLY", sums("SUBTRACT", n.outputs[0], 0.5), much), 1))
        edge = sums("MULTIPLY", sums("SUBTRACT", spot.outputs["Pointiness"], 0.5), 2.2)
        k = sums("MULTIPLY", k, sums("ADD", 1, sums("MINIMUM", sums("MAXIMUM", edge, -0.2), 0.16)))
    scale = new("ShaderNodeVectorMath")
    scale.operation = "SCALE"
    if picture:
        n = new("ShaderNodeTexImage")
        n.image = picture
        link(n.outputs[0], scale.inputs[0])
    elif colour is None:
        n = new("ShaderNodeAttribute")
        n.attribute_name = "tone"
        link(n.outputs["Color"], scale.inputs[0])
    else:
        scale.inputs[0].default_value = colour
    link(k, scale.inputs["Scale"])
    light, out = new("ShaderNodeEmission"), new("ShaderNodeOutputMaterial")
    link(scale.outputs[0], light.inputs[0])
    link(light.outputs[0], out.inputs[0])
    return material


def relief(P, wall):
    foot = 1 - soft(P[:, 2], 0.0, 1.5)
    broken = soft(cloud(P, 1.15, 3, 5, 0.5) + 0.075 * foot - 0.03 * (1 - wall), 0.615, 0.635)
    repair = soft(cloud(P, 0.7, 12, 4), 0.61, 0.64) * (1 - broken)
    lifts = P[:, 2] / 0.62 + 0.9 * (cloud(P, 0.5, 17, 2) - 0.5)
    course = soft(np.abs(lifts % 1 - 0.5), 0.45, 0.485) * wall * soft(cloud(P, 1.1, 21, 2), 0.42, 0.62)
    crack = (1 - soft(np.abs(cloud(P, 0.8, 26, 5, 0.6) - 0.5), 0.002, 0.007)) * soft(cloud(P, 0.6, 31, 2), 0.58, 0.68)
    pits = soft(cloud(P, 3.4, 35, 2), 0.7, 0.8)
    height = (-0.035 * broken + 0.014 * repair - 0.016 * course - 0.014 * crack - 0.02 * pits
              + 0.06 * (cloud(P, 1.7, 36, 3) - 0.5) + 0.06 * (cloud(P, 5, 37, 3) - 0.5))
    return height, broken, repair, course, crack, pits


def weathered(thing, colour, seams, size, rough):
    data = thing.data
    n = len(data.vertices)
    P, Q = np.empty(n * 3), np.empty(n * 3)
    data.vertices.foreach_get("co", P)
    data.vertices.foreach_get("normal", Q)
    P, Q = P.reshape(-1, 3), Q.reshape(-1, 3)
    wall = 1 - soft(np.abs(Q[:, 2]), 0.45, 0.8)
    height, broken, repair, course, crack, pits = relief(P, wall)
    step = 0.05
    above, beside = (relief(P + np.array(way) * step, wall)[0] for way in ((0, 0, 1), (1, 0.6, 0)))
    lit = np.clip(-((above - height) * (0.4 + 0.6 * wall) + 0.4 * (beside - height)) / step, -0.6, 0.6)
    tone = np.ones((n, 3))

    def by(much, k):
        tone[:] *= 1 + np.asarray(much)[:, None] * (np.array(k) - 1)

    big = np.clip((cloud(P, 0.42, 5, 3) - 0.5) / 0.14, -1.6, 1.6)
    mid = np.clip((cloud(P, 1.6, 9, 3) - 0.5) / 0.14, -1.6, 1.6)
    tone *= (1 + 0.075 * big + 0.05 * mid)[:, None]
    by(broken, (0.90, 0.855, 0.79))
    by(repair, (1.06, 1.06, 1.06))
    by(course, (0.91, 0.895, 0.87))
    by(crack, (0.74, 0.70, 0.66))
    by(pits, (0.93, 0.92, 0.90))
    runs = soft(cloud(P, (3.2, 3.2, 0.28), 45, 3), 0.55, 0.68) * wall
    by(runs, (0.90, 0.875, 0.835))
    foot = 1 - soft(P[:, 2] + 0.9 * (cloud(P, 1.3, 50, 3) - 0.5), 0.12, 0.62)
    by(foot * wall, (0.85, 0.79, 0.71))
    by(soft(Q[:, 2], 0.6, 0.9), (1.06, 1.06, 1.05))
    tone *= (1 + 0.36 * lit)[:, None]
    for c, r, y, h in seams:
        near = np.hypot(P[:, 0] - c[0], P[:, 1] + c[1]) < r * 1.02
        level = np.abs(P[:, 2] + 0.05 * (cloud(P, 1.2, 55, 2) - 0.5) - (y + h * 0.66))
        by(near * (P[:, 2] > y + 0.05) * (1 - soft(level, size * 0.35, size * 0.95)), (0.66, 0.63, 0.59))
        by(near * (P[:, 2] > y + 0.05), (1.05, 1.05, 1.05))
    P = swayed(P) + Q * height[:, None] * rough
    data.vertices.foreach_set("co", P.ravel())
    data.update()
    kept = data.attributes.new("tone", "FLOAT_COLOR", "POINT")
    kept.data.foreach_set("color", np.c_[tone * np.array(colour), np.ones(n)].ravel())


def quad(P):
    thing = mesh("quad", P, [(0, 1, 2, 3)])
    layer = thing.data.uv_layers.new()
    for i, loop in enumerate(thing.data.loops):
        layer.data[i].uv = ((0, 0), (1, 0), (1, 1), (0, 1))[loop.vertex_index]
    return thing


def painted(thing, material):
    thing.data.materials.clear()
    thing.data.polygons.foreach_set("material_index", [0] * len(thing.data.polygons))
    thing.data.materials.append(material)
    return thing


def tinted(thing, tint, material):
    n = len(thing.data.vertices)
    kept = thing.data.attributes.new("tone", "FLOAT_COLOR", "POINT")
    kept.data.foreach_set("color", np.tile((*tint, 1.0), n))
    return painted(thing, material)


def merged(things):
    bpy.ops.object.select_all(action="DESELECT")
    for thing in things:
        thing.select_set(True)
    bpy.context.view_layer.objects.active = things[0]
    if not things[0].data.uv_layers:
        things[0].data.uv_layers.new()
    if len(things) > 1:
        bpy.ops.object.join()
    return things[0]


def lathed(prof, c, n):
    return stack([[(c[0] + r * math.cos(t), y, c[1] + r * math.sin(t)) for t in np.arange(n) * 2 * PI / n] for y, r in prof])


def cube(at, a, c, h):
    P = [(c[0] + x * h[0], c[1] + y * h[1], c[2] + z * h[2]) for y in (-1, 1) for x, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    return stack([place(P[:4], at, a), place(P[4:], at, a)])


def moved(at):
    x, y, z = swayed([(at[0], -at[2], at[1])])[0]
    return x, z, -y


def shifted(thing):
    data = thing.data
    P = np.empty(len(data.vertices) * 3)
    data.vertices.foreach_get("co", P)
    data.vertices.foreach_set("co", swayed(P.reshape(-1, 3)).ravel())
    data.update()


def joined(solids, cuts):
    body = solids[0]
    solve(body, solids[1:], "UNION")
    solve(body, cuts, "DIFFERENCE")
    return body


def loose(p):
    out = []
    for prof, colour, c, n in p.extras:
        out.append((cube(prof, 0, (0, 0, 0), c) if n is None else lathed(prof, c, n), colour))
    return out


def detailed(build, colour, voxel, door):
    p = Building(True)
    build(p)
    things = []
    if p.solids:
        body = joined(p.solids, p.cuts)
        m = body.modifiers.new("solid", "REMESH")
        m.mode, m.voxel_size = "VOXEL", voxel
        apply(body, m)
        m = body.modifiers.new("worn", "SMOOTH")
        m.factor, m.iterations = 0.5, 5
        apply(body, m)
        weathered(body, colour, p.seams, voxel, p.rough)
        holes = [stack([place([(x, y, z) for x, y in ((-w / 2, 0), (w / 2, 0), (w / 2, h), (-w / 2, h))], moved(at), a) for z in (-0.2, 0.4)]) for at, a, w, h in p.panes]
        solve(body, ([merged(holes)] if holes else []) + p.late, "DIFFERENCE")
        body.data.shade_smooth()
        things.append(painted(body, shaded("plaster", None, grain=0.24)))
    dark = shaded("dark", DARK)
    for at, a, w, h in p.panes:
        q = w / 2 + 0.02
        things.append(painted(quad(place([(-q, -0.02, -0.09), (q, -0.02, -0.09), (q, h + 0.02, -0.09), (-q, h + 0.02, -0.09)], moved(at), a)), dark))
    wood = shaded("wood", None, 0.8, 0.85, door)
    for at, a, x, w, h, z in p.doors:
        things.append(painted(quad(place([(x - w / 2, -0.02, z), (x + w / 2, -0.02, z), (x + w / 2, h, z), (x - w / 2, h, z)], moved(at), a)), wood))
    panel, part = shaded("plate", None, grain=0.2), shaded("extra", None, 0.7, 0.75, grain=0.15)
    for at, a, c, h, tint in p.plates:
        thing = cube(at, a, c, h)
        shifted(thing)
        things.append(tinted(thing, tint, panel))
    for thing, tint in loose(p):
        things.append(tinted(thing, tint, part))
    return merged(things)


def simple(build):
    p = Building(False)
    build(p)
    things = [thing for thing, _ in loose(p)]
    if p.solids:
        body = joined(p.solids, p.cuts)
        b = bmesh.new()
        b.from_mesh(body.data)
        bmesh.ops.bisect_plane(b, geom=b.verts[:] + b.edges[:] + b.faces[:], plane_co=(0, 0, 0), plane_no=(0, 0, 1), clear_inner=True)
        bmesh.ops.remove_doubles(b, verts=b.verts, dist=0.015)
        bmesh.ops.dissolve_limit(b, angle_limit=0.03, verts=b.verts, edges=b.edges)
        bmesh.ops.triangulate(b, faces=b.faces, quad_method="BEAUTY", ngon_method="BEAUTY")
        b.to_mesh(body.data)
        b.free()
        shifted(body)
        things.insert(0, body)
    whole = merged(things)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.uv.smart_project(angle_limit=math.radians(55), island_margin=0.004, area_weight=0.3)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(50))
    m = whole.modifiers.new("weigh", "WEIGHTED_NORMAL")
    m.keep_sharp = True
    apply(whole, m)
    return whole


def renderer():
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_adaptive_sampling, scene.cycles.device = 40, False, "GPU"
    chosen = bpy.context.preferences.addons["cycles"].preferences
    chosen.compute_device_type = "OPTIX"
    chosen.get_devices()
    for device in chosen.devices:
        device.use = device.type == "OPTIX"
    scene.view_settings.view_transform = "Raw"


def save(name, whole, picture, size):
    data = whole.data
    data.calc_loop_triangles()
    game = lambda a: np.stack([a[..., 0], a[..., 2], -a[..., 1]], -1)
    places = np.array([v.co for v in data.vertices])
    uv = np.array([one.uv for one in data.uv_layers.active.data])
    ways = np.array([one.vector for one in data.corner_normals])
    loops, corners = (np.array([getattr(t, what) for t in data.loop_triangles]) for what in ("loops", "vertices"))
    spots = uv[loops]
    spots[..., 1] = 1 - spots[..., 1]
    np.savez_compressed(OUT / f"{name}.npz", p=game(places[corners]).astype("f4"), n=game(ways[loops]).astype("f4"), uv=spots.astype("f4"))
    if picture.size[0] != size:
        picture.scale(size, size)
    picture.filepath_raw, picture.file_format = str(OUT / f"{name}.jpg"), "JPEG"
    picture.save(quality=95)
    return len(loops)


def make(name):
    start = time.time()
    build, colour, size, voxel = BUILDINGS[name]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    renderer()
    door = bpy.data.images.load(str(OUT / "door.png"))
    door.colorspace_settings.name = "Non-Color"
    whole = simple(build)
    worn = detailed(build, colour, voxel, door)
    ground = painted(mesh("ground", [(-40, 0, -40), (40, 0, -40), (40, 0, 40), (-40, 0, 40)], [(0, 1, 2, 3)]), shaded("sand", SAND))
    ready = time.time()
    picture = bpy.data.images.new("bake", min(2048, size * 2), min(2048, size * 2))
    picture.colorspace_settings.name = "Non-Color"
    paint, tree = nodes("paint")
    slot = tree.nodes.new("ShaderNodeTexImage")
    slot.image = picture
    tree.nodes.active = slot
    painted(whole, paint)
    bpy.ops.object.select_all(action="DESELECT")
    for thing in (worn, whole):
        thing.select_set(True)
    ground.select_set(False)
    bpy.context.view_layer.objects.active = whole
    out = REACH.get(name, 0.12)
    bpy.ops.object.bake(type="EMIT", use_selected_to_active=True, use_cage=True, cage_extrusion=out, max_ray_distance=out + 0.4, margin=10, margin_type="EXTEND")
    print("##", name, save(name, whole, picture, size), "triangles,", round(ready - start), "s to build,", round(time.time() - ready), "s to bake", flush=True)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for name in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else BUILDINGS):
        make(name)
