import math
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

import kit
from kit import Shape, ball, lathe, loft, moved, scaled, turned

HERE = Path(__file__).resolve().parent / "pilot"
FIGURE = np.load(HERE / "figure.npz")
WORN = ("databox", "gloves", "harness", "hemlet", "suit", "vest")
HEAD = Vector((0, -0.02, 2.20))
SHELL = Vector((0.345, 0.395, 0.375))
SIDES = (0, 13, 26, 36, 42, 48, 56, 68, 82, 98, 114, 130, 147, 164, 180)
COLOURS = dict(visor=((0.72, 0.20, 0.012), 0.12), skin=((0.52, 0.28, 0.185), 0.6), lip=((0.36, 0.15, 0.11), 0.6), hair=((0.045, 0.025, 0.015), 0.8),
               shell=((0.17, 0.115, 0.085), 0.45), mark=((0.075, 0.050, 0.038), 0.6), trim=((0.26, 0.19, 0.15), 0.55), hose=((0.075, 0.08, 0.085), 0.55), glove=((0.035, 0.035, 0.037), 0.65))
DARK = (0.028, 0.022, 0.020)


def paints(look):
    made = {f"pilot_{name}": kit.plain(f"pilot_{name}", colour, rough) for name, (colour, rough) in COLOURS.items()}
    if look in ("naboo", "racer"):
        made["pilot_visor"] = kit.plain("pilot_visor", DARK, 0.12)
    cloth = kit.plain("pilot_cloth", (1, 1, 1), 0.7)
    nodes = cloth.node_tree.nodes
    picture = nodes.new("ShaderNodeTexImage")
    picture.image = bpy.data.images.load(str(HERE / f"{look}.jpg"))
    cloth.node_tree.links.new(picture.outputs["Color"], nodes["Principled BSDF"].inputs["Base Color"])
    made["pilot_cloth"] = cloth
    return made


def figure(pieces=WORN):
    shape = Shape()
    for piece in pieces:
        sheet = [tuple(map(tuple, face)) for face in FIGURE[piece + "_sheet"].tolist()]
        shape.add(FIGURE[piece + "_corners"].tolist(), FIGURE[piece + "_faces"].tolist(), "pilot_cloth" if piece != "visor" else "pilot_visor", True, sheet if piece != "visor" else None)
    return shape


def between(table, x):
    for (a, low), (b, high) in zip(table, table[1:]):
        if x <= b:
            return low + (high - low) * (x - a) / (b - a)
    return table[-1][1]


def on_head(side, down, grow=1.0):
    s, d = math.radians(side), math.radians(down)
    return HEAD + Vector((math.sin(d) * math.sin(s) * SHELL.x, math.sin(d) * math.cos(s) * SHELL.y, math.cos(d) * SHELL.z)) * grow


def patch(rows, material, smooth=True):
    shape = Shape()
    wide = len(rows[0])
    corners = [c for row in rows for c in row]
    faces = [(r * wide + i, r * wide + i + 1, (r + 1) * wide + i + 1, (r + 1) * wide + i) for r in range(len(rows) - 1) for i in range(wide - 1)]
    out = sum(((Vector(corners[b]) - Vector(corners[a])).cross(Vector(corners[c]) - Vector(corners[a])).dot(Vector(corners[a]) - HEAD) for a, b, c, _ in faces), 0.0)
    return shape.add(corners, faces if out > 0 else [f[::-1] for f in faces], material, smooth)


def shell(opening, steps=9):
    sides = [-s for s in SIDES[:0:-1]] + list(SIDES)
    rows = [[on_head(s, max(2.0, between(opening, abs(s)) * r / steps), 1.0 + 0.045 * max(0, r / steps - 0.8) * 5) for s in sides] for r in range(steps + 1)]
    lip = [[on_head(s, between(opening, abs(s)), g) for s in sides] for g in (1.045, 0.93)]
    shape = patch(rows, "pilot_shell")
    edge = patch(lip, "pilot_trim", False)
    return shape.join(edge).join(Shape().add([lip[1][i] for i in range(len(sides) - 1)], [tuple(range(len(sides) - 1))], "pilot_glove", False))


def ribbon(line, wide, material, grow=1.03, thick=0.0):
    points = [on_head(s, d, grow) for s, d in line]
    left, right = [], []
    for i, p in enumerate(points):
        along = points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]
        across = along.cross(p - HEAD).normalized() * wide / 2
        left.append(p - across)
        right.append(p + across)
    if not thick:
        return patch([left, right], material)
    out = [(p - HEAD).normalized() * thick for p in points]
    rings = [[a - o, b - o, b + o * 0.2, a + o * 0.2] for a, b, o in zip(left, right, out)]
    shape = loft(rings, material, smooth=False)
    shape.faces = [f for f in shape.faces if not all(v % 4 < 2 for v in f[0])]
    return shape


def tube(points, sizes, material, sides=8):
    points = [Vector(p) for p in points]
    rings = []
    for i, p in enumerate(points):
        way = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        side = way.cross(Vector((0, 0, 1)) if abs(way.z) < 0.9 else Vector((0, 1, 0))).normalized()
        up = side.cross(way)
        rings.append([p + (side * math.cos(t) + up * math.sin(t)) * sizes[i] for t in (math.tau * k / sides for k in range(sides))])
    return loft(rings, material)


def ears(radius=0.115, material="pilot_trim"):
    shape = Shape()
    for way in (1, -1):
        cup = lathe([(0.0, radius), (0.055, radius), (0.075, radius * 0.8), (0.075, 0.001)], 12, material).join(lathe([(0.07, radius * 0.45), (0.095, radius * 0.45), (0.095, 0.001)], 8, "pilot_hose"))
        shape.join(cup, moved(*(HEAD + Vector((0.31 * way, -0.01, -0.085)))) @ turned(-90 * way, "Z"))
    return shape


def face(beard=False):
    shape = ball(HEAD + Vector((0, 0.045, -0.09)), (0.25, 0.30, 0.31), "pilot_skin", 14, 10)
    shape.join(ball(HEAD + Vector((0, 0.335, -0.155)), (0.036, 0.055, 0.06), "pilot_skin", 8, 5))
    shape.join(ball(HEAD + Vector((0, 0.315, -0.262)), (0.075, 0.03, 0.018), "pilot_lip", 8, 4))
    if beard:
        shape.join(ball(HEAD + Vector((0, 0.10, -0.24)), (0.225, 0.245, 0.17), "pilot_hair", 12, 6, top=85))
    return shape


def leather_cap():
    opening = ((0, 74), (36, 76), (42, 90), (48, 112), (56, 128), (98, 132), (130, 126), (180, 124))
    shape = shell(opening).join(ears(0.14))
    for side in (0, 62, -62, 118, -118, 180):
        shape.join(ribbon([(side, d) for d in (8, 22, 36, 50, 64)], 0.022, "pilot_mark", 1.02))
    shape.join(ribbon([(s, 68) for s in range(-180, 181, 20)], 0.05, "pilot_mark", 1.03))
    sides = (-56, -42, -28, -14, 0, 14, 28, 42, 56)
    rise = [math.cos(math.radians(s * 90 / 56)) for s in sides]
    for lift, material in ((0.0, "pilot_trim"), (-0.022, "pilot_mark")):
        rows = [[on_head(s, 70, 1.05) + Vector((0, 0, lift)) for s in sides], [on_head(s, 73, 1.08) + Vector((0, 0.15 * r, -0.015 * r + lift)) for s, r in zip(sides, rise)]]
        brim = patch(rows, material, False)
        shape.join(brim if lift == 0 else flipped(brim))
    shape.join(patch([[on_head(s, d, g) for s in (-50, -36, -20, -7, 0, 7, 20, 36, 50)] for d, g in ((79, 1.01), (88, 1.05), (98, 1.04), (104, 0.96))], "pilot_visor"))
    for way in (1, -1):
        shape.join(tube([on_head(66 * way, 122, 0.99), HEAD + Vector((0.13 * way, 0.20, -0.36)), HEAD + Vector((0, 0.24, -0.41))], [0.022] * 3, "pilot_mark", 6))
    return shape


def flipped(shape):
    shape.faces = [(face[::-1], material, smooth, uv) for face, material, smooth, uv in shape.faces]
    return shape


def seated(figure, place, size=1.0, turn=0.0):
    return Shape().join(figure, moved(*place) @ turned(turn, "Z") @ scaled(size, size, size))


def front(shape, back):
    shape.faces = [f for f in shape.faces if max(shape.corners[v].y for v in f[0]) > back]
    return shape


def flier():
    return figure(WORN + ("visor",)).join(front(face(), 0.08), moved(0, 0.13, -0.05) @ scaled(0.9, 1, 1))


def naboo():
    return figure(("gloves", "harness", "suit", "vest")).join(face(True), moved(0, 0.20, -0.05)).join(leather_cap(), moved(0, 0.20, -0.05))
