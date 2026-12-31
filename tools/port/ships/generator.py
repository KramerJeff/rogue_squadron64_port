import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
import turret
from imperial import assembled
from kit import Shape, block, lathe, moved, scaled, turned
from shuttle import both, flat, raised, rod
from tieinter import tidy

GROWN, GROUND = 4.0, 60.0
WIDE, LEG, STEPS = 2.88, 0.72, 16
HALF, PIPE = 1.44, 1.16
PLACES = (-7.56, -2.52, 2.52, 7.56)
END = 9.69
LENGTH = 2 * LEG + math.pi * WIDE
SHEETS = {"rim": ((0, 2), ((-3.0, 3.0), (0.0, 3.7)))}
PAINTED = ("shell", "rim", "skin", "pale", "works", "pipe")
PROFILE = (
    (-1.08, 1.20, "pale"), (-1.48, 1.20, "pale"), (-1.48, 1.0, "pale"), (-1.40, 1.0, "rim"), (-1.40, 0.42, "pale"), (-1.20, 0.42, "pale"), (-1.20, 0.07, "pale"), (-1.13, 0.0, "shell"),
    (-0.94, 0.0, "works"), (-0.92, 0.15, "works"), (-0.54, 0.15, "works"), (-0.50, 0.02, "shell"),
)

CLOSE = {
    "main": ((0.75, -0.6, 0.42), (0, 0, 1.2), 24), "low": ((0.9, -0.5, 0.12), (0, 0, 1.4), 24), "front": ((0.25, -1, 0.25), (0, -8.5, 1.5), 9), "side": ((1, 0.05, 0.25), (0, 0, 1.4), 22),
    "gap": ((0.8, -0.75, 0.55), (0.8, 0, 1.2), 9), "roof": ((0.15, -0.3, 1), (0, 0, 1), 24),
}


def turns():
    steps = kit.round_with(STEPS)
    return [math.pi * (i / steps - 0.5) for i in range(steps + 1)]


def arch(cut):
    r = WIDE - cut
    return [(-r, 0.0)] + [(math.sin(t) * r, LEG + math.cos(t) * r) for t in turns()] + [(r, 0.0)]


def lengths():
    return [0.0] + [LEG + (t + math.pi / 2) * WIDE for t in turns()] + [LENGTH]


def swept(profile, middle, number):
    shape, along = Shape(), lengths()
    for (y0, a, material), (y1, b, _) in zip(profile, profile[1:]):
        first, last = arch(a), arch(b)
        corners = [(x, middle + y, z) for y, points in ((y0, first), (y1, last)) for x, z in points]
        count = len(first)
        faces = [(i, i + 1, count + i + 1, count + i) for i in range(count - 1)]
        uv = None
        if material == "shell":
            low, high = ((3 * number + 1.5 + y) / 12 for y in (y0, y1))
            uv = [((along[i] / LENGTH, low), (along[i + 1] / LENGTH, low), (along[i + 1] / LENGTH, high), (along[i] / LENGTH, high)) for i in range(count - 1)]
        shape.add(corners, faces, material, True, uv)
    return shape


def drum(middle, number):
    back = [(-y, cut, name) for (y, cut, _), (_, _, name) in zip(PROFILE[::-1], PROFILE[-2::-1] + PROFILE[:1])]
    shape = swept([*PROFILE, *back], middle, number)
    end = Shape()
    end.join(flat([(x, -1.08, z) for x, z in arch(1.18)], "works", (0, -1, 0)))
    end.join(swept([(-1.32, 1.60, "skin"), (-1.06, 1.60, "skin")], 0, 0)).join(flat([(x, -1.32, z) for x, z in arch(1.60)], "skin", (0, -1, 0)))
    for angle in (-90, -45, 0, 45, 90):
        end.join(block((-0.13, -1.24, WIDE - 1.60), (0.13, -1.06, WIDE - 1.16), "gear"), moved(0, 0, LEG) @ turned(angle, "Y"))
    end.join(lathe([(-1.54, PIPE), (-1.54, PIPE + 0.16), (-1.10, PIPE + 0.16)], 12, "pale", start=-90, span=180))
    shape.join(end, moved(0, middle, 0)).join(end, moved(0, middle, 0) @ scaled(y=-1))
    for angle in range(-75, 76, 25):
        for y in (-0.75, 0.75):
            shape.join(block((-0.20, y - 0.24, WIDE - 0.3), (0.20, y + 0.24, WIDE - 0.05), "skin"), moved(0, middle, LEG) @ turned(angle, "Y"))
    return shape


def collar(middle, half, more, material):
    return lathe([(middle - half - 0.03, PIPE), (middle - half, PIPE + more), (middle + half, PIPE + more), (middle + half + 0.03, PIPE)], 12, material, start=-90, span=180)


def pipe():
    shape = Shape()
    for start, stop in ((-6.4, -3.6), (-1.4, 1.4), (3.6, 6.4)):
        middle = (start + stop) / 2
        shape.join(lathe([(start, PIPE), (stop, PIPE)], 12, "pipe", start=-90, span=180)).join(collar(middle, 0.22, 0.15, "pale"))
        for k in (-0.62, 0.62):
            shape.join(collar(middle + k, 0.13, 0.08, "pipe"))
    return shape.join(elbow()).join(elbow(), scaled(y=-1))


def elbow():
    middle, steps = END - 0.75, kit.round_with(12)
    rings = [((8.6, 0.0), 0.0, 0.0, "pipe")]
    bends = ((0, 0, "pipe"), (30, 0, "pipe"), (60, 0, "pipe"), (90, 0, "pipe")) if kit.SIMPLE else ((0, 0, "pipe"), (14, 0, "pale"), (15, 0.12, "pale"), (27, 0.12, "pale"), (28, 0, "pipe"), (46, 0, "pale"), (47, 0.12, "pale"), (59, 0.12, "pale"), (60, 0, "pipe"), (90, 0, "pipe"))
    for angle, more, material in bends:
        t = math.radians(angle)
        rings.append(((middle + math.sin(t) * 0.62, (math.cos(t) - 1) * 0.62), t, more, material))
    shape = Shape()
    for low, high in zip(rings, rings[1:]):
        corners = []
        for (y, z), t, more, _ in (low, high):
            out = Vector((0, math.sin(t), math.cos(t)))
            for i in range(steps + 1):
                a = math.pi * (i / steps - 0.5)
                corners.append(Vector((math.sin(a) * (PIPE + more), y, z)) + out * math.cos(a) * (PIPE + more))
        shape.add(corners, [(i, i + 1, steps + 2 + i, steps + 1 + i) for i in range(steps)], low[3], True)
    return shape


def works(middle):
    half = Shape()
    half.join(block((1.42, middle - 0.86, 0.0), (2.52, middle + 0.86, 0.78), "skin", 0.07))
    top = lambda x, y, h: Vector((x, middle + y, 0.78 + h))
    half.join(raised(top, [(1.56, -0.70), (2.38, -0.70), (2.38, 0.70), (1.56, 0.70)], -0.02, 0.03, "dark", 0.01))
    for k in range(5):
        half.join(block((1.60, middle - 0.62 + k * 0.28, 0.78), (2.34, middle - 0.50 + k * 0.28, 0.87), "slat"))
    side = lambda y, z, h: Vector((2.52 + h, middle + y, z))
    for y in (-0.42, 0.42):
        half.join(raised(side, [(y - 0.28, 0.16), (y + 0.28, 0.16), (y + 0.28, 0.60), (y - 0.28, 0.60)], -0.02, 0.05, "works", 0.02))
    for z in (0.30, 0.56):
        half.join(rod((1.36, middle - 1.1, z + 0.4), (1.36, middle + 1.1, z + 0.4), 0.08, "steel", kit.fine(8, 6)))
    return both(half)


def shapes():
    shape = Shape()
    for number, middle in enumerate(PLACES):
        shape.join(drum(middle, number))
    shape.join(pipe())
    for middle in (-5.04, 0.0, 5.04):
        shape.join(works(middle))
    return {"generator": tidy(turret.dressed(shape, None, SHEETS, ("skin", "pale", "works", "pipe"), (0, 0, 0)))}


def materials(folder):
    return turret.sheet_materials(folder, PAINTED, 60)


def assemble(folder, opened=0, made=None):
    return assembled(made or shapes(), materials(folder))
