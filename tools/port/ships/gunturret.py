import math
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
import turret
import turret_plates as plates
from imperial import assembled
from kit import Shape, block, lathe, loft, moved
from shuttle import both, flat, raised, rod
from tieinter import tidy
from turret import dressed, grille, on_wall, pipe, tower, way_of

SEEDS = {"front": 11, "back": 12, "left": 13, "right": 13}
HEAD = (-7.0, 7.0), (12.5, 22.8)
SHEETS = {"front": ((0, 2), turret.WALL), "back": ((0, 2), turret.WALL), "flank": ((1, 2), turret.WALL), "burnt": ((0, 2), turret.WALL), "burnt_flank": ((1, 2), turret.WALL), "head": ((0, 2), HEAD), "head_flank": ((1, 2), HEAD)}
PAINTED = ("front", "back", "flank", "burnt", "head", "skin", "gun")
LOW, HIGH = 12.2, 22.74
WIDE, NARROW = 6.84, 5.25
SLOT, SILL, REAR = (0.62, 4.32), 13.5, 3.4
PIVOT, DRUM, GUN = (0.0, 18.0), 4.72, 2.6
MUZZLE = -16.9

CLOSE = {
    "main": ((0.62, -0.86, 0.42), (0, -3, 11), 39), "head": ((0.5, -0.8, 0.5), (0, -4, 18), 22), "drum": ((0.1, -0.7, 0.9), (0, -3, 19), 16), "gun": ((1, -0.55, 0.35), (2.6, -13, 18), 21),
    "side": ((1, -0.05, 0.1), (0, -5, 11.5), 38), "stern": ((-0.5, 0.86, 0.3), (0, 0, 11), 32), "foot": ((0.35, -0.9, 0.1), (0, 0, 7), 24), "wreck": ((0.55, -0.7, 0.75), (40, 0, 5), 27), "torn": ((-0.8, 0.4, 0.2), (40, 0, 5), 27),
}


def face(z):
    return WIDE - (WIDE - NARROW) * (z - LOW) / (HIGH - LOW)


def on_flank(y, z, h):
    return Vector((face(z) + h, y, z + h * 0.15))


def on_stern(x, z, h):
    return Vector((x, face(z) + h, z + h * 0.15))


def on_roof(x, y, h):
    return Vector((x, y, HIGH + h))


def drum_arc(radius=DRUM, steps=22):
    y0, z0 = PIVOT
    start = -math.asin((z0 - SILL) / radius)
    stop = math.pi - math.acos(min((REAR - y0) / radius, 1))
    return turret.arc(PIVOT, radius, start, stop, 12 if kit.SIMPLE else kit.fine(steps, 15))


def slot():
    a, b = SLOT
    curve = drum_arc()
    outline = [(-face(SILL), SILL), (-NARROW, HIGH), (REAR, HIGH)]
    shape = Shape()
    for x, way in ((a, 1), (b, -1)):
        shape.join(flat([(x, y, z) for y, z in outline + curve[::-1]], "wall", (way, 0, 0)))
    y, z = curve[0]
    shape.join(flat([(a, -face(SILL), SILL), (b, -face(SILL), SILL), (b, y, z), (a, y, z)], "wall", (0, 0, 1)))
    y, z = curve[-1]
    shape.join(flat([(a, REAR, HIGH), (b, REAR, HIGH), (b, y, z), (a, y, z)], "wall", (0, -1, 0)))
    count = len(curve)
    turns = [i * DRUM * 0.13 for i in range(count)]
    faces = [(i, i + 1, count + i + 1, count + i) for i in range(count - 1)]
    spots = [tuple(((x + 9) / 18, (turns[k] % 18) / 18) for x, k in ((a, i), (a, i + 1), (b, i + 1), (b, i))) for i in range(count - 1)]
    drum = Shape().add([(x, y, z) for x in (a, b) for y, z in curve], faces, "skin", True, spots)
    first = way_of([drum.corners[v] for v in faces[0]])
    if first.y > 0:
        drum.faces = [(f[::-1], m, s, uv[::-1]) for f, m, s, uv in drum.faces]
    return shape.join(drum).join(rails())


def rail(x0, x1, side, curve, over):
    shape, near = Shape(), x1 if side > 0 else x0
    for p, q, r, s in zip(curve, curve[1:], over[1:], over):
        out = (0, p[0] + q[0] - 2 * PIVOT[0], p[1] + q[1] - 2 * PIVOT[1])
        shape.join(flat([(x0, *s), (x0, *r), (x1, *r), (x1, *s)], "skin", out))
        shape.join(flat([(near, *p), (near, *q), (near, *r), (near, *s)], "skin", (side, 0, 0)))
    return shape


def rails():
    a, b = SLOT
    shape = Shape()
    curve, over = drum_arc(DRUM - 0.05), drum_arc(DRUM + 0.14)
    for x0, x1, side in ((a, a + 0.20, 1), (a + 0.62, a + 0.76, 1), (b - 0.76, b - 0.62, -1), (b - 0.20, b, -1)):
        if kit.LEAN:
            shape.join(rail(x0, x1, side, curve, over))
            continue
        rings = [[(x0, *p), (x0, *q), (x1, *q), (x1, *p)] for p, q in zip(curve, over)]
        shape.join(loft(rings, "skin", smooth=False))
    for y, z in turret.arc(PIVOT, 1.0, -0.98, math.pi - 0.95, 34):
        out = Vector((0, y - PIVOT[0], z - PIVOT[1]))
        along = Vector((0, -out.z, out.y)) * 0.11
        for x0, x1 in ((a + 0.20, a + 0.62), (b - 0.62, b - 0.20)):
            low, top = Vector((0, *PIVOT)) + out * (DRUM - 0.04), Vector((0, *PIVOT)) + out * (DRUM + 0.12)
            rings = [[Vector((x, 0, 0)) + end + side for x, side in ((x0, -along), (x1, -along), (x1, along), (x0, along))] for end in (low, top)]
            if kit.LEAN:
                shape.join(flat(rings[1], "steel", out))
                continue
            shape.join(loft(rings, "steel", caps=(False, True), smooth=False))
    return shape


def shell():
    shape = Shape()
    a, b = SLOT
    c = 0.22
    low, top = face(LOW), face(HIGH)
    shape.join(flat([(low, -low + c, LOW), (low, low - c, LOW), (top, top - c, HIGH), (top, -top + c, HIGH)], "wall", (1, 0, 0)))
    for y in (-1, 1):
        shape.join(flat([(low, y * (low - c), LOW), (low - c, y * low, LOW), (top - c, y * top, HIGH), (top, y * (top - c), HIGH)], "wall", (1, y, 0)))
    shape.join(flat([(0, low, LOW), (low - c, low, LOW), (top - c, top, HIGH), (0, top, HIGH)], "wall", (0, 1, 0)))
    sill = face(SILL)
    corner = lambda z: face(z) - c
    shape.join(flat([(0, -low, LOW), (low - c, -low, LOW), (corner(SILL), -sill, SILL), (b, -sill, SILL), (a, -sill, SILL), (0, -sill, SILL)], "wall", (0, -1, 0)))
    shape.join(flat([(0, -sill, SILL), (a, -sill, SILL), (a, -top, HIGH), (0, -top, HIGH)], "wall", (0, -1, 0)))
    shape.join(flat([(b, -sill, SILL), (corner(SILL), -sill, SILL), (top - c, -top, HIGH), (b, -top, HIGH)], "wall", (0, -1, 0)))
    shape.join(flat([(b, -top, HIGH), (top - c, -top, HIGH), (top, -top + c, HIGH), (top, top - c, HIGH), (top - c, top, HIGH), (b, top, HIGH), (b, REAR, HIGH)], "wall", (0, 0, 1)))
    shape.join(flat([(0, -top, HIGH), (a, -top, HIGH), (a, REAR, HIGH), (0, REAR, HIGH)], "wall", (0, 0, 1)))
    shape.join(flat([(0, REAR, HIGH), (a, REAR, HIGH), (b, REAR, HIGH), (b, top, HIGH), (0, top, HIGH)], "wall", (0, 0, 1)))
    return shape.join(flat([(0, -low, LOW), (low - c, -low, LOW), (low, -low + c, LOW), (low, low - c, LOW), (low - c, low, LOW), (0, low, LOW)], "wall", (0, 0, -1)))


def fittings():
    half = Shape()
    half.join(raised(on_roof, [(4.42, -4.9), (4.78, -4.9), (4.78, 3.1), (4.42, 3.1)], -0.05, 0.16, "skin", 0.05))
    half.join(raised(on_roof, [(0.9, 3.65), (4.0, 3.65), (4.0, 4.35), (0.9, 4.35)], -0.05, 0.28, "skin", 0.10))
    half.join(raised(on_flank, [(-4.7, 21.6), (4.4, 21.6), (4.4, 21.95), (-4.7, 21.95)], -0.05, 0.22, "skin", 0.06))
    half.join(grille(on_flank, 0.9, 16.2, 3.1, 18.5, 5, deep=0.34))
    half.join(pipe(on_flank, [(-4.6, 17.2), (0.95, 17.2)], 0.13))
    for y, z, wide, high in ((2.6, 19.9, 0.45, 0.22), (-2.6, 14.6, 0.5, 0.22), (-3.9, 19.6, 0.22, 0.45)):
        half.join(raised(on_flank, [(y - wide, z - high), (y + wide, z - high), (y + wide, z + high), (y - wide, z + high)], -0.05, 0.2, "skin", 0.05))
    shape = both(half)
    shape.join(raised(on_roof, [(-0.34, -5.0), (0.34, -5.0), (0.34, 3.2), (-0.34, 3.2)], -0.05, 0.14, "skin", 0.05))
    for x0, z0, x1, z1, h in ((-1.3, 15.4, 0.5, 16.9, 0.32), (-0.9, 20.4, 0.7, 21.3, 0.16), (2.4, 21.2, 4.0, 21.8, 0.14), (-4.6, 13.4, -2.0, 19.3, 0.10), (2.6, 13.4, 5.3, 17.6, 0.10)):
        shape.join(raised(on_stern, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], -0.05, h, "skin", 0.06))
    return shape


def head():
    return both(shell().join(slot())).join(fittings())


def mount():
    half = Shape()
    x, (_, z) = GUN, PIVOT
    half.join(block((x - 0.95, -5.95, z - 1.3), (x + 0.95, -4.6, z + 1.3), "gun", 0.0))
    half.join(kit.Shape().join(lathe([(-7.35, 0.80), (-7.30, 0.98), (-6.75, 1.02), (-6.65, 1.2), *kit.fine([(-6.1, 1.25)], []), (-5.9, 1.25)], kit.fine(16, 14), "gun", sheet=(-24, -5)), moved(x, 0, z)))
    for a, b in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
        spot = (x + a * 1.18, z + b * 1.42)
        half.join(rod((x + a * 0.5, -6.3, z + b * 0.6), (spot[0], -6.3, spot[1]), 0.24, "gun", kit.fine(8, 4)))
        half.join(kit.Shape().join(lathe(kit.fine([(-7.0, 0.0), (-7.0, 0.24), (-6.9, 0.30), (-5.5, 0.30), (-5.4, 0.22), (-5.4, 0.0)], [(-7.0, 0.0), (-7.0, 0.29), (-5.4, 0.29), (-5.4, 0.0)]), kit.fine(10, 8), "gun", sheet=(-24, -5)), moved(spot[0], 0, spot[1])))
    half.join(block((x - 0.28, -7.0, z + 1.0), (x + 0.28, -5.6, z + 1.55), "gun"))
    return both(half)


LEAN_GUN = [(-22.0, 0.0), (-22.0, 0.20), (-23.46, 0.22), (-23.46, 0.40), (-22.3, 0.42), (-22.2, 0.31), (-19.55, 0.32), (-19.5, 0.51), (-18.85, 0.52), (-18.8, 0.46), (-15.25, 0.50), (-15.2, 0.69), (-14.45, 0.70), (-14.4, 0.62),
            (-12.15, 0.64), (-12.1, 0.81), (-11.0, 0.82), (-10.95, 0.69), (-9.95, 0.70), (-9.9, 0.90), (-7.2, 0.92)]


def barrels():
    profile = LEAN_GUN if kit.LEAN else [(-22.0, 0.0), (-22.0, 0.20), (-23.46, 0.22), (-23.46, 0.36), (-23.3, 0.42), (-22.4, 0.42), (-22.2, 0.30), (-19.6, 0.32), (-19.5, 0.50), (-18.9, 0.52), (-18.8, 0.46), (-15.3, 0.50),
               (-15.2, 0.68), (-14.5, 0.70), (-14.4, 0.62), (-12.2, 0.64), (-12.1, 0.80), (-11.8, 0.80), (-11.7, 0.66), (-11.4, 0.66), (-11.3, 0.82), (-11.0, 0.82), (-10.9, 0.68), (-10.0, 0.70), (-9.9, 0.90), (-7.2, 0.92)]
    share = (MUZZLE + 7.2) / (-23.46 + 7.2)
    profile = [((y + 7.2) * share - 7.2, r) for y, r in profile]
    half = Shape().join(lathe(profile, 14, "gun", sheet=(-24, -5)), moved(GUN, 0, PIVOT[1]))
    for t in (45, 135, 225, 315):
        dx, dz = math.cos(math.radians(t)) * 0.86, math.sin(math.radians(t)) * 0.86
        half.join(rod((GUN + dx, -8.7, PIVOT[1] + dz), (GUN + dx, -7.3, PIVOT[1] + dz), 0.17, "gun", kit.fine(6, 4)))
    return both(half)


def wall_name(side):
    return side if side in ("front", "back") else "flank"


def base():
    shape = tower(SEEDS, wall_name)
    front, back = on_wall("front"), on_wall("back")
    shape.join(raised(front, [(-6.9, 1.6), (-4.9, 1.6), (-4.9, 3.6), (-6.9, 3.6)], -0.05, 0.36, "skin", 0.08))
    for z in (2.1, 3.1):
        shape.join(rod(front(-7.15, z - 0.22, 0.22), front(-7.15, z + 0.22, 0.22), 0.16, "steel", kit.fine(8, 6)))
    shape.join(pipe(back, [(3.2, 10.4), (3.2, 7.9), (5.2, 7.9), (5.2, 3.4)], 0.17, "skin", 8, 0.14))
    for x, z in ((3.2, 10.4), (5.2, 3.4)):
        shape.join(raised(back, [(x - 0.55, z - 0.4), (x + 0.55, z - 0.4), (x + 0.55, z + 0.4), (x - 0.55, z + 0.4)], -0.05, 0.34, "skin", 0.08))
    for side in ("left", "right"):
        place = on_wall(side)
        shape.join(raised(place, [(-1.4, 5.0), (1.2, 5.0), (1.2, 6.5), (-1.4, 6.5)], -0.05, 0.30, "skin", 0.08))
        for a in (-0.7, 0.5):
            shape.join(rod(place(a, 5.75, 0.2), place(a, 5.75, 0.62), 0.24, "steel", kit.fine(10, 8)))
    return shape


def torn_edge(side):
    chance = random.Random({"front": 5, "right": 9, "back": 21, "left": 33}[side])
    count = 14
    heights = [10.9 + chance.uniform(-0.6, 0.6)]
    for i in range(1, count):
        dip = 3.3 * math.sin(math.pi * i / count) * (0.6 + 0.4 * chance.random())
        heights.append(min(11.6, max(5.8, 11.2 - dip + chance.uniform(-1.3, 1.3))))
    return heights


def wreck():
    shape = Shape()
    order = ("front", "right", "back", "left")
    edges = {side: torn_edge(side) for side in order}
    for k, side in enumerate(order):
        x, y = turret.SIDES[side]
        heights = edges[side] + [edges[order[(k + 1) % 4]][0]]
        count = len(heights) - 1
        run = 1 if side in ("front", "right") else -1

        def spot(i, z, thick):
            reach = plates.half(z) - thick
            a = run * (2 * i / count - 1) * reach
            return Vector((a, y * reach, z) if y else (x * reach, a, z))
        for i in range(count):
            h0, h1 = heights[i], heights[i + 1]
            out = Vector((x, y, 0))
            shape.join(flat([spot(i, 0, 0), spot(i + 1, 0, 0), spot(i + 1, h1, 0), spot(i, h0, 0)], "wall", out))
            shape.join(flat([spot(i, 2.6, 0.55), spot(i + 1, 2.6, 0.55), spot(i + 1, h1 - 0.1, 0.55), spot(i, h0 - 0.1, 0.55)], "char", -out))
            shape.join(flat([spot(i, h0, 0), spot(i + 1, h1, 0), spot(i + 1, h1 - 0.1, 0.55), spot(i, h0 - 0.1, 0.55)], "gear", (0, 0, 1)))
    names = {side: "burnt" if side in ("front", "back") else "burnt_flank" for side in order}
    shape.join(turret.wall_plates(SEEDS, lambda side: names[side], high=5.6))
    chance = random.Random(8)
    grid = [[(i * 2.0 - 8.0, j * 2.0 - 8.0, 3.6 + 1.5 * math.exp(-((i - 4) ** 2 + (j - 4) ** 2) / 9) + chance.uniform(-0.5, 0.6)) for i in range(9)] for j in range(9)]
    for j in range(8):
        for i in range(8):
            shape.join(flat([grid[j][i], grid[j][i + 1], grid[j + 1][i + 1]], "char", (0, 0, 1)))
            shape.join(flat([grid[j][i], grid[j + 1][i + 1], grid[j + 1][i]], "char", (0, 0, 1)))
    for i in range(16):
        x, y, size = chance.uniform(-5.2, 5.2), chance.uniform(-5.2, 5.2), chance.uniform(0.5, 1.3)
        lump = block((-size, -size * 0.7, -size * 0.3), (size, size * 0.7, size * 0.3), "scrap")
        shape.join(lump, moved(x, y, 4.7) @ kit.turned(chance.uniform(0, 180), "Z") @ kit.turned(chance.uniform(-40, 40), "X"))
    for a, b in (((-4.8, -4.6, 3.6), (-5.6, -3.2, 11.0)), ((5.0, 3.6, 3.6), (4.0, 4.4, 11.6)), ((-2.6, 5.4, 3.6), (-1.2, 4.6, 10.0)), ((3.4, -5.3, 3.8), (4.6, -5.0, 9.6)), ((-1.0, -1.5, 4.0), (2.6, 1.6, 7.6))):
        shape.join(rod(a, b, 0.2, "gear", 6))
    return shape


def head_name(side):
    return {"back": "head", "front": "skin"}.get(side, "head_flank")


def shapes():
    made = {"base": dressed(base(), wall_name, SHEETS), "head": dressed(head(), head_name, SHEETS, shift=(2, 1, -16)), "mount": mount(), "barrels": barrels()}
    burnt = lambda side: "burnt" if side in ("front", "back") else "burnt_flank"
    made["wreck"] = dressed(wreck(), burnt, SHEETS)
    for shape in made.values():
        for i, (corners, material, smooth, uv) in enumerate(shape.faces):
            if material == "gun" and uv is None:
                uv = tuple(((shape.corners[v].x % 6) / 6, min(max((shape.corners[v].y + 24) / 19, 0), 1)) for v in corners)
            material = {"burnt_flank": "burnt", "head_flank": "head", "scrap": "gear"}.get(material, material)
            shape.faces[i] = (corners, material, smooth, uv)
        tidy(shape)
    return made


def materials(folder):
    return turret.sheet_materials(folder, PAINTED)


def assemble(folder, opened=0, made=None):
    things = assembled(made or shapes(), materials(folder))
    things["wreck"].location = (AWAY, 0, 0)
    return things


AWAY = 40.0
