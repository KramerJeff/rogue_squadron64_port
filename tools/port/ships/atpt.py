import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from imperial import assembled, stand, wrapped
from kit import Shape, block, disc, lathe, loft, moved, pane, scaled, turned
from shuttle import both, facing, flat, inset, lerp, raised, rod, solid
from tieinter import tidy

NODES = {"body": 2, "mount": 3, "guns": 4}
for side, first in (("l", 5), ("r", 11)):
    NODES.update({f"arm_{side}": first, f"thigh_{side}": first + 1, f"shin_{side}": first + 2, f"toe_{side}": first + 4, f"foot_{side}": first + 5})

SHEETS = {"side": ((1, 2), (-8.8, 7.8), (10.8, 20.4)), "face": ((0, 2), (-2.8, 2.8), (10.8, 19.2)), "roof": ((0, 1), (-3.0, 3.0), (-8.8, 5.8)), "back": ((0, 2), (-3.0, 3.0), (12.8, 20.3))}
SKIN = ((-9.0, 9.0), (-9.0, 9.0))
PAINTED = (*SHEETS, "skin", "limb")
SPOTS = {"body": (0, -15.5), "mount": (0, -13.6), "guns": (0, -13.6), "arm": (3, -14), "thigh": (4, -12), "shin": (5, -5), "toe": (1, 0), "foot": (-1, 1)}

CLOSE = {
    "face": ((-0.45, 1, 0.12), (0, 5, 15.5), 13), "port": ((-1, 0.2, 0.08), (0, -1, 15.5), 19), "starboard": ((1, 0.25, 0.1), (0, -1, 15.5), 19), "roof": ((-0.35, 0.3, 1), (0, -1, 19), 18),
    "stern": ((0.3, -1, 0.1), (0, -8, 16), 11), "under": ((-0.5, 0.7, -0.75), (0, 0, 13), 19), "leg": ((1, 0.3, 0.05), (4.4, -5, 8.5), 19), "foot": ((0.8, 0.8, 0.45), (4.4, -3, 1.5), 11), "gun": ((-0.5, 1, 0.25), (0, 7.4, 13.6), 6),
}

CAB = [(-0.58, 12.55), (-0.59, 19.58), (2.73, 20.11), (5.46, 18.75), (7.45, 12.13), (2.98, 12.58)]
BOX = [(-8.52, 13.0), (-8.51, 20.15), (-2.27, 20.15), (-2.25, 12.21)]
HULL = 2.88
HEX = [(-1.41, 13.38), (-0.92, 15.34), (1.05, 15.83), (2.41, 14.34), (1.92, 12.38), (-0.05, 11.88)]
HIP, KNEE, ANKLE = (0.535, 13.945), (-8.402, 8.73), (-4.625, 3.07)


def cab_half(z):
    return 2.60 - (z - 12.5) * 0.1235


def on_cab(y, z, h):
    return Vector((cab_half(z) + h, y, z))


def on_box(y, z, h):
    return Vector((HULL + h, y, z))


def on_face(x, z, h):
    t = (18.75 - z) / 6.62
    return Vector((x, 5.46 + 1.99 * t, z)) + Vector((0, 0.958, 0.288)) * h


def on_back(x, z, h):
    return Vector((x, -8.515 - h, z))


def on_roof(x, y, h):
    return Vector((x, y, (20.15 if y < -2 else lerp(19.58, 20.11, (y + 0.59) / 3.32) if y < 2.73 else lerp(20.11, 18.75, (y - 2.73) / 2.73)) + h))


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def belt(rings, names, ends):
    shape = solid(rings, "skin")
    count, last = len(rings[0]), (len(rings) - 1) * len(rings[0])
    shape.faces = [(f, names[i % count] if i < last else ends, s, uv) for i, (f, _, s, uv) in enumerate(shape.faces)]
    return shape


def shell():
    small = inset(CAB, 0.13)
    skin = lambda points, k, h: [Vector(((cab_half(z) + h) * k, y, z)) for y, z in points]
    shape = belt([skin(small, 1, 0.0), skin(CAB, 1, -0.12), skin(CAB, -1, -0.12), skin(small, -1, 0.0)], ("skin", "roof", "roof", "face", "skin", "skin"), "side")
    tight = inset(BOX, 0.12)
    shape.join(belt([[(HULL * k - d, y, z) for y, z in points] for points, k, d in ((tight, 1, 0), (BOX, 1, 0.12), (BOX, -1, -0.12), (tight, -1, 0))], ("back", "roof", "skin", "skin"), "side"))
    neck = belt([[(-w * 1.0, y, low), (w * 1.0, y, low), (v, y, high), (-v, y, high)] for y, w, v, low, high in ((-2.27, 2.76, 2.76, 12.3, 20.05), (-0.56, 2.52, 1.62, 12.6, 19.5))], ("skin", "side", "roof", "side"), "skin")
    shape.join(neck)
    chin = [[(-2.50, 2.98, 12.62), (2.50, 2.98, 12.62), (2.50, 7.40, 12.2), (-2.50, 7.40, 12.2)], [(-2.50, 3.02, 12.45), (2.50, 3.02, 12.45), (2.50, 7.40, 12.04), (-2.50, 7.40, 12.04)], [(-2.15, 4.05, 11.17), (2.15, 4.05, 11.17), (2.21, 6.9, 11.05), (-2.21, 6.9, 11.05)]]
    return shape.join(solid(chin, "skin"))


def front():
    glass = [on_face(x, z, 0.06) for x, z in ((-1.42, 18.45), (1.42, 18.45), (1.86, 14.72), (-1.86, 14.72))]
    shape = pane(glass, (0.17, 0.20, 0.22, 0.20), "skin", "window", 0.09, (0, 0, 14))
    shape.join(raised(on_face, [(-1.16, 17.72), (1.16, 17.72), (1.13, 17.80), (-1.13, 17.80)], 0.0, 0.035, "gear", 0.01))
    cowl = Shape()
    cowl.join(lathe([(5.8, 1.98), (6.86, 1.98), (7.02, 1.88), (7.02, 1.66), (6.88, 1.56), (6.7, 1.56)], kit.fine(32, 26), "skin", start=0))
    shape.join(cowl, moved(0.03, 0, 13.61))
    arch = [(math.sin(t) * 2.28, 13.61 + math.cos(t) * 1.62) for t in (math.radians(a) for a in range(-78, 79, 13))]
    inner = [(math.sin(t) * 2.05, 13.61 + math.cos(t) * 1.42) for t in (math.radians(a) for a in range(-78, 79, 13))]
    for a, b, c, d in zip(arch, arch[1:], inner[1:], inner):
        shape.join(loft([[on_face(x, z, h) for x, z in (a, b, c, d)] for h in (-0.05, 0.13)], "skin", smooth=False))
    half = raised(on_face, [(1.96, 13.4), (2.38, 13.2), (2.42, 12.62), (1.62, 12.62)], -0.02, 0.08, "skin", 0.05)
    chin = lambda x, z, h: Vector((x, lerp(6.9, 7.40, (z - 11.05) / 0.99), z)) + Vector((0, 0.89, -0.45)) * h
    half.join(raised(chin, rect(1.32, 11.36, 1.98, 11.74), -0.02, 0.10, "skin", 0.04))
    half.join(raised(chin, rect(1.40, 11.43, 1.62, 11.67), 0.09, 0.105, "dark", 0.01)).join(raised(chin, rect(1.68, 11.43, 1.90, 11.67), 0.09, 0.105, "dark", 0.01))
    shape.join(both(half))
    shape.join(raised(chin, rect(-1.10, 11.20, 1.10, 11.85), -0.02, 0.012, "dark", 0.01))
    for i in range(4):
        shape.join(raised(chin, rect(-1.0, 11.27 + i * 0.145, 1.0, 11.34 + i * 0.145), 0.01, 0.06, "gear", 0.01))
    return shape


def cab_side():
    shape = raised(on_cab, [(-0.25, 14.45), (3.18, 14.45), (3.92, 15.75), (3.62, 18.55), (2.55, 19.35), (-0.25, 18.95)], -0.02, 0.09, "side", 0.05)
    shape.join(raised(on_cab, rect(-0.02, 18.22, 2.02, 18.78), 0.08, 0.14, "side", 0.03)).join(raised(on_cab, rect(0.10, 18.34, 1.90, 18.66), 0.13, 0.145, "window", 0.01))
    shape.join(raised(on_cab, rect(0.55, 16.35, 1.05, 17.45), 0.08, 0.13, "side", 0.03)).join(raised(on_cab, rect(0.68, 16.5, 0.92, 17.3), 0.12, 0.23, "gear", 0.05))
    for i, y in enumerate((2.62, 2.96)):
        shape.join(raised(on_cab, [(y, 14.75), (y + 0.20, 14.75), (y + 0.34, 15.35), (y + 0.14, 15.35)], 0.08, 0.10, "dark", 0.01))
    for y, z in ((3.45, 17.75), (2.98, 15.75), (-0.05, 14.65), (-0.05, 17.9)):
        shape.join(Shape().join(lathe([(0.0, 0.08), (0.03, 0.08), (0.035, 0.0)], kit.fine(8, 6), "gear"), moved(cab_half(z) + 0.085, y, z) @ turned(-90, "Z")))
    shape.join(raised(on_cab, [(4.28, 15.55), (6.02, 15.15), (5.12, 18.25), (4.02, 18.75)], -0.02, 0.07, "side", 0.05))
    shape.join(raised(on_cab, [(4.45, 13.05), (6.75, 12.65), (6.12, 14.75), (4.32, 15.2)], -0.02, 0.06, "side", 0.05))
    for y in (3.05, 3.55):
        shape.join(raised(on_cab, rect(y, 12.9, y + 0.28, 13.9), -0.02, 0.07, "gear", 0.03))
    return shape


def box_side():
    shape = raised(on_box, rect(-2.72, 15.70, -5.05, 19.95), -0.02, 0.06, "side", 0.04).join(raised(on_box, rect(-5.18, 17.05, -8.18, 19.95), -0.02, 0.06, "side", 0.04))
    shape.join(raised(on_box, rect(-3.10, 17.35, -4.80, 19.75), 0.05, 0.13, "side", 0.03)).join(raised(on_box, rect(-3.24, 17.48, -4.66, 19.62), 0.12, 0.132, "dark", 0.01))
    for i in range(5):
        z = 17.60 + i * 0.41
        shape.join(solid([[(HULL + a, -4.64, z + b), (HULL + a, -3.26, z + b), (HULL + c, -3.26, z + d), (HULL + c, -4.64, z + d)] for a, b, c, d in ((0.10, 0.02, 0.10, 0.24), (0.24, 0.0, 0.16, 0.24))], "skin"))
    for y in (-6.05, -6.62):
        shape.join(raised(on_box, rect(y, 17.1, y - 0.16, 19.9), 0.05, 0.15, "side", 0.04))
    shape.join(raised(on_box, rect(-7.15, 18.65, -8.05, 19.80), 0.05, 0.11, "side", 0.03))
    for i in range(4):
        shape.join(raised(on_box, rect(-2.80, 16.0 + i * 0.22, -2.98, 16.12 + i * 0.22), 0.05, 0.10, "dark", 0.01))
    for points in ([(-8.35, 16.95), (-3.30, 15.72), (-3.05, 15.05), (-8.35, 16.30)], [(-3.55, 15.62), (-3.05, 15.05), (-5.55, 12.80), (-6.25, 12.88)], [(-8.35, 15.35), (-5.15, 14.55), (-4.95, 14.12), (-8.35, 14.90)]):
        shape.join(raised(on_box, points, -0.02, 0.13, "skin", 0.05))
    for x0, z0, x1, z1 in ((-7.95, 13.20, -6.45, 14.05), (-3.35, 12.75, -4.15, 13.85)):
        shape.join(raised(on_box, rect(x0, z0, x1, z1), -0.02, 0.07, "side", 0.03)).join(raised(on_box, rect(x0 + 0.1 * (1 if x1 > x0 else -1), z0 + 0.1, x1 - 0.1 * (1 if x1 > x0 else -1), z1 - 0.1), 0.06, 0.075, "dark", 0.01))
    return shape


def vent():
    shape = lathe([(0.0, 0.80), (0.06, 0.80), (0.10, 0.74), (0.10, 0.62), (0.04, 0.60)], kit.fine(28, 22), "back").join(lathe([(0.04, 0.60), (0.04, 0.26)], kit.fine(28, 22), "dark")).join(lathe([(0.03, 0.27), (0.12, 0.25), (0.14, 0.18), (0.14, 0.0)], kit.fine(18, 14), "skin"))
    for i in range(10):
        shape.join(block((-0.045, 0.02, 0.24), (0.045, 0.09, 0.64), "skin"), turned(36 * i, "Y"))
    return shape


def stern():
    half = raised(on_back, [(2.88 - 0.02, 13.02), (2.88 - 0.02, 20.1), (2.42, 19.72), (2.42, 13.35)], -0.05, 0.10, "back", 0.05)
    half.join(raised(on_back, [(0.07, 16.62), (2.28, 16.62), (2.28, 19.62), (0.82, 19.62), (0.07, 18.85)], -0.02, 0.07, "back", 0.05))
    half.join(raised(on_back, rect(1.92, 17.35, 2.08, 18.45), 0.06, 0.16, "gear", 0.03)).join(raised(on_back, rect(0.22, 17.52, 1.62, 17.72), 0.06, 0.12, "back", 0.03))
    half.join(raised(on_back, rect(0.42, 14.72, 2.28, 16.48), -0.02, 0.05, "back", 0.05))
    half.join(raised(on_back, rect(0.52, 13.25, 2.20, 14.60), -0.02, 0.05, "back", 0.05))
    shape = both(half)
    for x in (1.36, -1.36):
        shape.join(vent(), moved(x, -8.545, 15.60) @ turned(180, "Z"))
    shape.join(raised(on_back, rect(-2.86, 19.74, 2.86, 20.08), -0.05, 0.10, "back", 0.05)).join(raised(on_back, rect(-2.80, 12.98, 2.80, 13.28), -0.05, 0.14, "skin", 0.05))
    shape.join(raised(on_back, [(-0.60, 19.62), (0.60, 19.62), (0.0, 18.98)], -0.02, 0.10, "back", 0.04)).join(raised(on_back, rect(-0.24, 14.65, 0.24, 16.5), -0.02, 0.10, "back", 0.04))
    return shape.join(Shape().join(lathe([(0.0, 0.42), (0.08, 0.42), (0.11, 0.36), (0.11, 0.0)], kit.fine(20, 16), "back"), moved(0, -8.53, 14.12) @ turned(180, "Z")))


def roof():
    ring = lathe([(0.0, 2.52), (0.07, 2.48), (0.07, 2.12), (0.0, 2.08)], kit.fine(40, 32), "roof")
    shape = Shape().join(ring, moved(0, -5.15, 20.15) @ turned(90, "X"))
    shape.join(raised(on_roof, [(-2.62, -7.72), (2.62, -7.72), (2.62, -7.80), (-2.62, -7.80)], -0.02, 0.05, "roof", 0.02))
    for i in range(13):
        x = -2.28 + i * 0.38
        shape.join(raised(on_roof, rect(x - 0.11, -8.42, x + 0.11, -7.88), -0.02, 0.07, "roof", 0.03))
    shape.join(raised(on_roof, rect(-1.40, 0.25, -0.18, 2.35), -0.02, 0.07, "roof", 0.05)).join(raised(on_roof, rect(-1.22, 0.45, -0.36, 1.75), 0.06, 0.11, "roof", 0.04)).join(raised(on_roof, rect(-0.98, 1.92, -0.60, 2.14), 0.06, 0.13, "gear", 0.03))
    for i in range(4):
        shape.join(raised(on_roof, rect(0.12, 1.02 + i * 0.32, 1.12, 1.18 + i * 0.32), -0.02, 0.06, "roof", 0.03))
    shape.join(raised(on_roof, rect(-1.50, 3.02, -0.52, 5.10), -0.02, 0.07, "roof", 0.05)).join(raised(on_roof, rect(-1.36, 4.62, -0.66, 4.96), 0.06, 0.08, "dark", 0.01))
    return shape


def under():
    shape = Shape()
    low = lambda x, y, h: Vector((x, y, lerp(13.0, 12.21, (y + 8.52) / 6.27) - h))
    for x0, y0, x1, y1, h in ((-2.4, -8.1, 2.4, -7.2, 0.08), (-2.0, -6.8, -0.4, -4.4, 0.10), (0.4, -6.8, 2.0, -4.4, 0.10), (-2.2, -4.0, 2.2, -2.7, 0.08)):
        shape.join(raised(low, rect(x0, y0, x1, y1), -0.02, h, "skin", 0.05))
    axle = lathe([(-2.70, 0.0), (-2.70, 0.95), (2.70, 0.95), (2.70, 0.0)], 20, "gear")
    return shape.join(axle, moved(0, *HIP) @ turned(-90, "Z"))


def body():
    shape = shell().join(front()).join(stern()).join(roof()).join(under())
    return shape.join(both(cab_side().join(box_side())))


def mount():
    shape = lathe([(5.95, 1.30), (7.08, 1.30), (7.10, 1.22), (7.20, 1.22), (7.22, 1.32), (7.42, 1.32), (7.56, 1.20), (7.64, 0.98), (7.64, 0.92)], kit.fine(32, 26), "skin").join(lathe([(7.64, 0.92), (7.58, 0.88), (7.58, 0.0)], kit.fine(32, 26), "skin"))
    steps = kit.fine(10, 7)
    turns = [math.pi * i / steps for i in range(steps + 1)]
    pill = lambda r, y: [(0.52 + math.sin(t) * r, y, math.cos(t) * r) for t in turns] + [(-0.52 - math.sin(t) * r, y, -math.cos(t) * r) for t in turns]
    shape.join(loft([pill(0.36, 7.55), pill(0.36, 7.63), pill(0.31, 7.66), pill(0.27, 7.63)], "skin", caps=(False, False), smooth=False)).join(flat(pill(0.28, 7.60), "dark", (0, 1, 0)))
    for i in range(8):
        shape.join(Shape().join(lathe([(7.5, 0.07), (7.64, 0.07), (7.66, 0.0)], kit.fine(8, 6), "gear"), turned(22.5 + 45 * i, "Y") @ moved(0, 0, 1.02)))
    for side in (1, -1):
        shape.join(block((1.18 * side - 0.10, 6.1, -0.34), (1.18 * side + 0.10, 7.0, 0.34), "gear"))
    return Shape().join(shape, moved(0.035, 0, 13.61))


def guns():
    shape = Shape()
    for x in (0.55, -0.48):
        barrel = lathe([(6.72, 0.0), (6.72, 0.17), (7.95, 0.17), (8.0, 0.13), (8.35, 0.13), (8.38, 0.105), (9.72, 0.095), (9.75, 0.15), (10.18, 0.15), (10.24, 0.12)], 14, "steel").join(lathe([(10.24, 0.12), (10.22, 0.07), (10.0, 0.06), (10.0, 0.0)], kit.fine(12, 10), "dark"))
        for y in (9.86, 9.98, 10.10):
            barrel.join(lathe([*kit.fine([(y - 0.025, 0.15)], []), (y - 0.02, 0.17), (y + 0.02, 0.17), *kit.fine([(y + 0.025, 0.15)], [])], 14, "gear"))
        shape.join(barrel, moved(x, 0, 13.59))
    return shape


def plate(outline, inner, outer, material="skin", bevel=0.07):
    if kit.LEAN and bevel <= 0.04:
        return solid([[(x, y, z) for y, z in outline] for x in (inner, outer)], material)
    small = inset(outline, bevel)
    return solid([[(x, y, z) for y, z in points] for x, points in ((inner, small), (inner + bevel, outline), (outer - bevel, outline), (outer, small))], material)


def boss(spot, inner, outer, r, cap=True):
    sides = kit.fine(28, 22)
    shape = lathe([(inner, 0.0), *kit.fine([(inner, r - 0.04), (inner + 0.04, r)], [(inner, r)]), (outer - 0.06, r), (outer, r - 0.06), (outer, r * 0.76), (outer - 0.05, r * 0.72)], sides, "skin")
    shape.join(lathe([(outer - 0.05, r * 0.72), *kit.fine([(outer - 0.05, r * 0.60)], []), (outer + (0.02 if cap else -0.02), r * 0.56), (outer + (0.03 if cap else -0.02), 0.0)], sides, "gear"))
    if cap:
        shape.join(block((-r * 0.50, outer + 0.02, -0.07 * r), (r * 0.50, outer + 0.05, 0.07 * r), "dark"), turned(28, "Y"))
    return Shape().join(shape, moved(0, *spot) @ turned(-90, "Z"))


def well(outline, x, deep=0.10, fill="dark", wide=0.10):
    shape = pane([(x + 0.045, y, z) for y, z in outline], wide, "skin", fill, deep, (x - 5, *[sum(p[k] for p in outline) / len(outline) for k in (0, 1)]))
    return shape


def along(start, stop):
    a, b = Vector(start), Vector(stop)
    way = (b - a).normalized()
    up = Vector((way.y, -way.x))
    up = up if up.y > 0 else -up
    return lambda u, v: tuple(a + way * u + up * v)


def on_both_sides(shape, piece, middle):
    return shape.join(piece).join(piece, moved(2 * middle, 0, 0) @ scaled(x=-1))


def arm():
    shape = plate(HEX, 2.57, 2.98).join(plate(inset(HEX, 0.16), 2.95, 3.20, "gear", 0.02)).join(plate(HEX, 3.18, 3.52)).join(plate(inset(HEX, 0.16), 3.50, 3.72, "gear", 0.02)).join(plate(HEX, 3.70, 4.06))
    shape.join(boss(HIP, 4.0, 4.20, 1.2))
    for i, (y, z) in enumerate(inset(HEX, 0.38)):
        shape.join(Shape().join(lathe([(4.04, 0.11), (4.10, 0.10), (4.12, 0.0)], 6, "gear"), moved(0, y, z) @ turned(-90, "Z")))
    shape.join(plate([(-0.78, 14.95), (-8.04, 16.82), (-8.63, 14.44), (-3.03, 12.98), (-1.18, 13.36)], 2.96, 3.80))
    at = along((0.50, 13.90), (-6.76, 15.77))
    shape.join(plate([at(2.15, 0.78), at(2.85, 0.78), at(2.85, -1.84), at(2.15, -1.55)], 2.90, 3.90, "skin", 0.05))
    slot = [at(3.55, 0.18), at(7.75, 0.18), at(7.75, -1.26), at(3.55, -1.26)]
    shape.join(well(slot, 3.80, 0.10, "gear", 0.16))
    for i in range(12):
        shape.join(plate([at(3.90 + i * 0.30, -0.10), at(4.04 + i * 0.30, -0.10), at(4.04 + i * 0.30, -0.98), at(3.90 + i * 0.30, -0.98)], 3.76, 3.85, "dark", 0.01))
    for u in (3.7, 4.6, 5.5, 6.4, 7.3):
        for v in (0.44, -1.52):
            shape.join(plate([at(u, v + 0.07), at(u + 0.34, v + 0.07), at(u + 0.34, v - 0.07), at(u, v - 0.07)], 3.78, 3.86, "gear", 0.02))
    shape.join(rod((3.38, *at(1.8, 0.92)), (3.38, *at(7.9, 0.86)), 0.11, "steel", kit.fine(10, 8))).join(rod((3.38, *at(3.0, -1.92)), (3.38, *at(7.6, -1.92)), 0.09, "steel", kit.fine(10, 8)))
    shape.join(boss((-8.30, 15.62), 2.90, 3.98, 0.58, False))
    return shape


def thigh():
    line = [(-7.06, 16.27), (-8.35, 17.12), (-9.64, 16.27), (-9.64, 8.9), (-7.6, 8.9), (-7.6, 11.87)]
    shape = plate(line, 3.92, 4.84)
    base, top = [(-7.80, 11.47), (-7.80, 15.84), (-9.33, 15.84), (-9.33, 11.47)], [(-8.12, 14.20), (-8.12, 14.80), (-9.00, 14.80), (-9.00, 14.20)]
    shape.join(solid([[(x, y, z) for y, z in points] for x, points in ((4.80, base), (4.90, base), (5.62, top), (5.71, inset(top, 0.08)))], "skin"))
    shape.join(boss((-8.36, 16.02), 3.88, 5.02, 0.62))
    panel = well([(-7.92, 10.15), (-7.92, 11.32), (-9.32, 11.32), (-9.32, 10.15)], 4.84, 0.10, "gear")
    for i in range(4):
        panel.join(plate(rect(-8.06, 10.32 + i * 0.22, -9.18, 10.44 + i * 0.22), 4.80, 4.88, "dark", 0.01))
    shape.join(plate([(-7.32, 7.36), (-7.32, 9.89), (-9.63, 9.89), (-9.63, 7.36)], 3.80, 4.94, "skin", 0.12))
    on_both_sides(shape, panel.join(boss(KNEE, 4.38, 5.02, 0.9)), 4.38)
    for x in (4.14, 4.38, 4.62):
        shape.join(rod((x, -9.70, 10.1), (x, -9.70, 16.1), 0.085 if x != 4.38 else 0.12, "steel", kit.fine(8, 7)))
    for z in (11.2, 13.4, 15.6):
        shape.join(block((3.98, -9.80, z - 0.16), (4.78, -9.6, z + 0.16), "gear"))
    for x in (4.2, 4.56):
        shape.join(rod((x, -7.52, 10.0), (x, -7.52, 11.9), 0.08, "steel", kit.fine(8, 6))).join(rod((x, -7.52, 11.9), (x, -7.06, 15.7), 0.08, "steel", kit.fine(8, 6)))
    shape.join(block((3.98, -7.62, 11.7), (4.78, -7.36, 12.0), "gear"))
    return shape


def shin():
    line = [(-7.65, 9.10), (-8.97, 7.94), (-6.33, 4.68), (-5.64, 2.09), (-3.98, 1.79), (-3.23, 3.57)]
    shape = plate(line, 3.93, 4.84)
    at = along(KNEE, ANKLE)
    panel = Shape().join(well([at(1.55, 0.52), at(3.95, 0.52), at(3.95, -0.52), at(1.55, -0.52)], 4.84, 0.10, "gear", 0.12))
    for i in range(6):
        for k in (-0.31, 0.03):
            panel.join(plate([at(1.76 + i * 0.34, k), at(1.98 + i * 0.34, k), at(1.98 + i * 0.34, k + 0.26), at(1.76 + i * 0.34, k + 0.26)], 4.80, 4.88, "dark", 0.01))
    shape.join(plate([at(4.22, 0.78), at(4.50, 0.80), at(4.50, -0.62), at(4.22, -0.72)], 3.90, 4.90, "skin", 0.04))
    on_both_sides(shape, panel.join(boss(ANKLE, 4.385, 4.92, 0.6)), 4.385)
    shape.join(plate([(-3.55, 3.62), (-3.42, 3.95), (-4.32, 4.72), (-4.62, 4.25)], 3.99, 4.92, "gear", 0.04))
    for x in (4.18, 4.40, 4.62):
        a, b = at(1.1, 0.88), at(5.3, 0.95)
        shape.join(rod((x, *a), (x, *b), 0.08, "steel", kit.fine(8, 6)))
    for u in (1.5, 3.1, 4.7):
        a = at(u, 0.88)
        shape.join(Shape().join(block((-0.40, -0.12, -0.14), (0.40, 0.12, 0.14), "gear"), moved(4.40, *a) @ turned(38, "X")))
    return shape


def toe():
    rows = []
    for y, wide, high, low in ((-3.80, 0.70, 0.30, 0.0), (-3.23, 0.72, 2.05, 0.0), (-2.7, 0.70, 1.94, 0.0), (1.05, 0.66, 0.84, 0.0), (1.28, 0.64, 0.74, 0.0), (1.46, 0.60, 0.36, 0.0)):
        rows.append([(4.395 - wide, y, low), (4.395 + wide, y, low), (4.395 + wide, y, low + min(0.24, high * 0.5)), (4.395 + wide * 0.86, y, high - min(0.12, high * 0.2)), (4.395 + wide * 0.72, y, high), (4.395 - wide * 0.72, y, high), (4.395 - wide * 0.86, y, high - min(0.12, high * 0.2)), (4.395 - wide, y, low + min(0.24, high * 0.5))])
    shape = solid(rows, "skin")
    top = lambda x, y, h: Vector((4.395 + x, y, lerp(1.94, 0.84, (y + 2.7) / 3.75) + h))
    shape.join(raised(top, [(-0.36, -2.35), (0.36, -2.35), (0.30, 0.55), (-0.30, 0.55)], -0.03, 0.08, "skin", 0.05))
    shape.join(raised(top, rect(-0.42, 0.74, 0.42, 0.90), -0.03, 0.05, "gear", 0.03))
    for side in (1, -1):
        shape.join(rod((4.395 + 0.60 * side, -3.0, 1.35), (4.395 + 0.60 * side, -0.4, 0.78), 0.10, "steel", 8))
    for i in range(6):
        y = -3.2 + i * 0.78
        shape.join(block((3.67, y, 0.0), (5.12, y + 0.34, 0.12), "gear"))
    return shape


def side_toe():
    rows = []
    for t in (0.0, 0.12, 0.86, 0.95, 1.0):
        x, low = lerp(4.80, 7.08, t), lerp(-0.03, -0.13, t)
        high = lerp(1.40, 0.47, t) - (0.22 if t == 1.0 else 0.0)
        front, rear, cut = lerp(-4.02, -4.02, t), lerp(-5.47, -5.47, t), 0.13
        rows.append([(x, rear, low), (x, front, low), (x, front, low + (high - low) * 0.35), (x, front - cut * 0.9, high - 0.05), (x, front - cut * 1.8, high), (x, rear + cut * 1.4, high), (x, rear + cut * 0.7, high - 0.05), (x, rear, low + (high - low) * 0.35)])
    shape = solid(rows, "skin")
    top = lambda x, y, h: Vector((x, y, lerp(1.40, 0.47, (x - 4.80) / 2.28) + h))
    shape.join(raised(top, [(5.05, -5.05), (6.55, -5.00), (6.55, -4.52), (5.05, -4.48)], -0.03, 0.06, "skin", 0.05))
    return shape.join(raised(top, rect(6.66, -5.18, 6.80, -4.34), -0.03, 0.04, "gear", 0.02))


def foot():
    shape = side_toe()
    shape = Shape().join(shape).join(side_toe(), moved(8.67, 0, 0) @ scaled(x=-1))
    shape.join(plate([(-5.48, 0.0), (-5.24, 1.7), (-3.98, 3.16), (-3.70, 3.0), (-1.95, 0.0)], 4.00, 4.79, "skin", 0.06))
    for x in (3.92, 4.68):
        shape.join(plate([(-5.0, 1.7), (-4.98, 2.95), (-4.72, 3.14), (-4.30, 3.10), (-3.8, 2.2), (-3.8, 1.2), (-5.0, 1.2)], x, x + 0.19, "skin", 0.03))
    shape.join(boss((-4.625, 2.60), 3.86, 4.93, 0.34, False))
    return shape.join(block((3.92, -5.46, 0.02), (4.87, -5.0, 0.9), "gear", 0.06))


def shapes():
    parts = {"body": body(), "mount": mount(), "guns": guns()}
    for side in ("l", "r"):
        mirror = scaled(x=1 if side == "r" else -1)
        for name, made in (("arm", arm()), ("thigh", thigh()), ("shin", shin()), ("toe", toe()), ("foot", foot())):
            parts[f"{name}_{side}"] = Shape().join(made, mirror)
    out = {}
    for name, shape in parts.items():
        down, high = SPOTS[name.split("_")[0]]
        if name[:-2] in ("arm", "thigh", "shin"):
            shape.faces = [(face, "limb" if material == "skin" else material, smooth, uv) for face, material, smooth, uv in shape.faces]
        kit.sheet_uv(shape, SHEETS)
        for i, (face, material, smooth, uv) in enumerate(shape.faces):
            if material in ("skin", "limb") and uv is None:
                spots = [shape.corners[v] for v in face]
                way = sum(((b - spots[0]).cross(c - spots[0]) for b, c in zip(spots[1:], spots[2:])), Vector())
                axis = max(range(3), key=lambda k: abs(way[k]))
                u, v = ((1, 2), (0, 2), (0, 1))[axis]
                shift = (0, down, high)
                shape.faces[i] = (face, material, smooth, tuple((min(max((c[u] + shift[u] + 9) / 18, 0), 1), min(max((c[v] + shift[v] + 9) / 18, 0), 1)) for c in spots))
        out[name] = tidy(shape)
    return out


def materials(folder):
    made = {name: kit.painted(name, folder, 60) for name in PAINTED}
    made.update(dark=kit.plain("dark", (0.016, 0.016, 0.018), 0.7), gear=kit.plain("gear", (0.085, 0.087, 0.09), 0.6, 0.1), steel=kit.plain("steel", (0.20, 0.205, 0.21), 0.5, 0.2), window=kit.plain("window", (0.010, 0.010, 0.012), 0.08, coat=1))
    return made


def assemble(folder, opened=0, made=None):
    return stand(assembled(made or shapes(), materials(folder)), NODES, "atpt")
