import math
import sys
from collections import namedtuple
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from imperial import around, assembled, drum, flipped, frame, on_face, sided, stand, wrapped
from kit import Shape, bar, block, disc, loft, moved, scaled, turned
from tieinter import pipe, tidy

Leg = namedtuple("Leg", "name side nodes hip top knee ankle foot up front")
LEGS = [
    Leg("fr", 1, (11, 12, 13, 16), (0, 3.96, 45.27), (0, 17.32, 46.05), (0, 18.87, 26.39), (0, 14.89, 13.95), (-0.18, 14.96, 13.90), (0, 0.453, 0.891), (0, 0.891, -0.453)),
    Leg("rl", -1, (17, 18, 19, 22), (-8.43, -3.97, 45.09), (-8.43, -17.36, 45.27), (-6.65, -18.39, 25.64), (-5.52, -21.23, 12.95), (-5.48, -21.36, 12.98), (-0.073, 0.326, 0.943), (0, 0.945, -0.327)),
    Leg("fl", -1, (23, 24, 25, 28), (-16.86, 3.96, 45.27), (-16.86, 17.32, 46.05), (-16.86, 16.03, 26.37), (-16.86, 15.04, 13.35), (-16.82, 15.10, 13.38), (0, 0, 1), (0, 1, 0)),
    Leg("rr", 1, (29, 30, 31, 34), (8.43, -3.97, 45.09), (8.43, -17.36, 45.27), (8.43, -13.37, 25.95), (8.43, -18.08, 13.77), (8.25, -18.20, 13.81), (0, 0.464, 0.886), (0, 0.886, -0.464)),
]
NODES = {"body": 3, "head": 9, "neck": 10}
for each in LEGS:
    NODES.update({f"{part}_{each.name}": node for part, node in zip(("link", "upper", "lower", "foot"), each.nodes)})
NECK = moved(0.65, 32.8, 0) @ turned(-4.5, "Z")
CENTRE = (-6.9, 13.0)
SECTIONS = {"centre": ((-6.9, 11.95, 9.05), (13.0, 11.95, 9.05), (50.9, 73.3), (50.9, 73.3)), "front": ((13.0, 11.45, 8.55), (26.0, 7.6, 6.5), (51.1, 72.4), (51.2, 66.5)), "rear": ((-6.9, 11.45, 8.55), (-27.5, 7.7, 6.1), (51.1, 72.4), (51.8, 66.9))}
BODY = ((-28.0, 27.0), (43.0, 74.0))
SHEETS = {
    "side": ((1, 2), (-28.0, 27.0), (46.0, 74.0)), "roof": ((0, 1), (-9.6, 9.6), (-28.0, 27.0)), "bow": ((0, 2), (-8.0, 8.0), (50.0, 67.5)), "stern": ((0, 2), (-8.0, 8.0), (44.0, 67.5)),
    "cheek": ((1, 2), (-0.5, 20.0), (47.5, 61.5)), "brow": ((0, 1), (-9.0, 9.0), (-0.5, 20.0)), "thigh": ((1, 2), (-5.4, 5.4), (-25.2, 5.4)), "shin": ((1, 2), (-5.4, 5.4), (-16.0, 5.4)),
}
SKIN = ((-14.0, 14.0), (-14.0, 14.0))
PAINTED = ("side", "roof", "bow", "stern", "cheek", "brow", "thigh", "shin", "foot", "skin", "neck")

CLOSE = {
    "film": ((-1, 0.12, -0.16), (0, 8, 40), 100), "film2": ((-0.42, 1, -0.28), (0, 12, 46), 96),
    "face": ((-0.45, 1, 0.12), (0, 48, 60), 26), "headside": ((-1, 0.12, 0.05), (0, 40, 60), 34), "headtop": ((-0.35, 0.55, 1), (0, 42, 62), 30), "chin": ((0.35, 0.8, -0.55), (0, 42, 58), 28),
    "hull": ((-1, 0.05, 0.08), (0, 0, 66), 62), "hulltop": ((0.5, -0.45, 0.8), (0, 0, 74), 66), "tail": ((0.4, -1, 0.05), (0, -27, 60), 40), "belly": ((-0.7, 0.45, -0.5), (0, 0, 54), 52),
    "leg": ((-0.9, 0.55, 0.05), (-8.4, 20, 26), 60), "foot": ((0.75, 0.65, 0.35), (8.2, 12, 7), 32), "rearleg": ((0.95, -0.4, 0.0), (8.3, -14, 24), 62),
}


def skinned(shape, shift=(0, 0)):
    return wrapped(shape, sheet=SKIN, shift=shift)


def section(name):
    (y0, low0, top0), (y1, low1, top1), (z00, z01), (z10, z11) = SECTIONS[name]
    return y0, y1, lambda t: (low0 + (low1 - low0) * t, top0 + (top1 - top0) * t, z00 + (z10 - z00) * t, z01 + (z11 - z01) * t)


def half(name, y, z):
    y0, y1, at = section(name)
    low, top, z0, z1 = at((y - y0) / (y1 - y0))
    return low + (top - low) * (z - z0) / (z1 - z0)


def on_hull(name, y, z, side, lift=0.0):
    x = half(name, y, z)
    out = Vector((1, -(half(name, y + 0.1, z) - x) / 0.1, -(half(name, y, z + 0.1) - x) / 0.1))
    place = on_face((x + lift, y, z), out)
    return place if side > 0 else scaled(x=-1) @ place


def on_roof(name, y, x=0.0):
    y0, y1, at = section(name)
    t = (y - y0) / (y1 - y0)
    slope = (at(1)[3] - at(0)[3]) / (y1 - y0)
    return on_face((x, y, at(t)[3]), (0, -slope, 1), (0, 1, 0))


def ring(name, y, grow=0.0):
    y0, y1, at = section(name)
    low, top, z0, z1 = at((y - y0) / (y1 - y0))
    low, top, z1 = low + grow, top + grow, z1 + grow
    return [(-low + 1.6, y, z0 - 1.2), (low - 1.6, y, z0 - 1.2), (low, y, z0), (top, y, z1 - 0.35), (top - 0.45, y, z1), (-top + 0.45, y, z1), (-top, y, z1 - 0.35), (-low, y, z0)]


HULL = [("bow", lambda n, p: n.y > 0.8 and p[0].y > 25), ("stern", lambda n, p: n.y < -0.8 and p[0].y < -27), ("skin", lambda n, p: abs(n.y) > 0.8), ("roof", lambda n, p: n.z > 0.62), ("under", lambda n, p: n.z < -0.5), ("side", lambda n, p: True)]


def hull():
    shape = Shape()
    for name, start, stop, grow in (("front", 12.9, 26.0, 0.0), ("rear", -6.8, -27.5, 0.0), ("centre", -6.9, 13.0, 0.0), ("centre", 12.3, 13.35, 0.16), ("centre", -7.25, -6.2, 0.16)):
        shape.join(loft([ring(name, start, grow), ring(name, stop, grow)], "hull", smooth=False))
    return skinned(sided(shape, HULL), (0, -60))


def handle(long=1.25):
    shape = block((-0.13, 0.14, -long / 2), (0.13, 0.28, long / 2), "skin")
    for z in (-long / 2, long / 2 - 0.22):
        shape.join(block((-0.17, -0.05, z), (0.17, 0.28, z + 0.22), "skin"))
    return shape


HANDLES = {
    "centre": [(y, 70.9) for y in (11.05, 10.2, 4.5, -1.0, -2.85, -5.2)] + [(y, 65.6) for y in (10.5, 7.1, 6.1, 0.7)],
    "front": [(y, 64.6) for y in (24.4, 22.4, 21.5, 15.9)] + [(y, 53.4) for y in (23.8, 22.9, 19.0)],
    "rear": [(y, 65.2) for y in (-9.8, -17.9, -18.7, -22.8)] + [(y, 53.8) for y in (-10.6, -14.6, -15.3, -16.0, -17.9)],
}


def fittings():
    side = Shape()
    for name, spots in HANDLES.items():
        for y, z in spots:
            side.join(handle(), on_hull(name, y, z, 1))
    for i in range(11):
        side.join(block((-0.95, -0.05, -0.18), (0.95, 0.42, 0.14), "skin"), on_hull("centre", -4.95, 52.5 + i * 0.80, 1) @ turned(-14, "X"))
    side.join(block((-1.15, -0.1, -4.5), (-0.98, 0.3, 4.5), "skin"), on_hull("centre", -4.95, 56.5, 1)).join(block((0.98, -0.1, -4.5), (1.15, 0.3, 4.5), "skin"), on_hull("centre", -4.95, 56.5, 1))
    side.join(block((-1.75, -0.1, -1.95), (1.75, 0.16, 1.95), "skin", 0.08), on_hull("front", 18.7, 61.6, 1))
    side.join(block((-1.8, -0.1, -1.8), (1.8, 0.14, 1.8), "skin", 0.08), on_hull("rear", -13.7, 63.2, 1))
    side.join(drum([(0.1, 0.34), (0.34, 0.30), (0.36, 0.0)], 8, "dark"), on_hull("rear", -13.5, 62.6, 1)).join(block((-1.2, 0.1, 0.55), (-0.2, 0.3, 0.85), "skin"), on_hull("rear", -13.7, 63.2, 1))
    side.join(block((-1.3, -0.2, -0.95), (1.3, 0.38, 0.2), "skin", 0.1), on_hull("front", 14.7, 52.9, 1)).join(block((-1.0, 0.3, -0.7), (0.2, 0.55, -0.1), "skin"), on_hull("front", 14.7, 52.9, 1))
    side.join(block((-2.4, -0.25, -0.75), (2.4, 0.04, 0.75), "pit"), on_hull("rear", -21.6, 54.0, 1))
    for a, b in ((-2.55, -2.3), (2.3, 2.55)):
        side.join(block((a, -0.2, -0.85), (b, 0.3, 0.85), "skin"), on_hull("rear", -21.6, 54.0, 1))
    for low, high in ((0.72, 0.9), (-0.9, -0.72)):
        side.join(block((-2.55, -0.2, low), (2.55, 0.28, high), "skin"), on_hull("rear", -21.6, 54.0, 1))
    side.join(pipe([(-1.9, 0.12, -0.1), (0.3, 0.12, -0.1), (0.3, 0.12, 0.25), (2.1, 0.12, 0.25)], 0.55, 8), on_hull("rear", -21.6, 54.0, 1))
    for z in (53.5, 56.0, 58.8, 61.6, 64.4, 67.2, 70.0):
        side.join(block((-0.3, -0.1, -0.35), (0.3, 0.34, 0.35), "skin"), on_hull("centre", 12.85, z, 1)).join(block((-0.3, -0.1, -0.35), (0.3, 0.34, 0.35), "skin"), on_hull("centre", -6.75, z, 1))
    side.join(skirt())
    shape = Shape().join(side).join(side, scaled(x=-1))
    for y, x, wide, long, tall in ((19.0, 0, 2.7, 2.9, 0.18), (16.0, 3.6, 1.0, 0.8, 0.22), (22.8, -2.9, 1.3, 0.9, 0.2), (23.0, 2.6, 0.7, 1.2, 0.25)):
        shape.join(block((-wide, -0.1, -long), (wide, tall, long), "skin", 0.06), on_roof("front", y, x))
    for y, x, wide, long, tall in ((-13.0, 0, 3.3, 3.0, 0.18), (-20.2, -2.2, 1.7, 1.9, 0.22), (-20.4, 2.4, 1.6, 0.8, 0.2), (-23.5, 1.8, 0.9, 0.9, 0.3), (-24.6, -1.8, 1.8, 0.5, 0.25)):
        shape.join(block((-wide, -0.1, -long), (wide, tall, long), "skin", 0.06), on_roof("rear", y, x))
    for y, x, wide, long, tall in ((6.5, -4.4, 3.0, 4.2, 0.12), (7.6, 4.4, 2.6, 3.0, 0.12), (-2.6, 0, 4.2, 2.2, 0.12), (2.0, 5.0, 1.2, 0.7, 0.25)):
        shape.join(block((-wide, -0.1, -long), (wide, tall, long), "skin", 0.06), on_roof("centre", y, x))
    return shape


def skirt():
    def x_at(z):
        return 11.75 - (50.6 - z) * 0.16
    outline = [(-6.6, 50.9), (12.6, 50.9), (9.4, 45.7), (-3.4, 45.7)]
    rings = [[(x_at(z) - deep, y, z) for y, z in outline] for deep in (1.0, 0.0)]
    shape = loft(rings, "hull", smooth=False)
    sided(shape, [("side", lambda n, p: n.x > 0.8), ("skin", lambda n, p: True)])
    lay = lambda y0, z0, y1, z1, out, material: shape.join(block((min(y0, y1), -0.3, z0), (max(y0, y1), out, z1), material), on_face((x_at(48.8), 0, 48.8), (1, 0, 0.16)) @ scaled(x=-1) @ moved(0, 0, -48.8))
    for i in range(3):
        y = 0.9 + i * 1.65
        lay(y, 46.7, y + 1.0, 50.2, 0.03, "pit")
        lay(y - 0.18, 46.6, y, 50.3, 0.16, "skin")
        lay(y + 1.0, 46.6, y + 1.18, 50.3, 0.16, "skin")
    for i in range(3):
        z = 46.9 + i * 1.15
        lay(-5.0 + (50.4 - z) * 0.6, z, 0.1, z + 0.5, 0.26, "skin")
        lay(5.9, z, 11.0 - (50.4 - z) * 0.6, z + 0.5, 0.26, "skin")
    return shape


def under():
    shape = block((-6.6, -14.5, 45.4), (6.6, 14.5, 50.6), "skin", 0).join(block((-5.2, -20.0, 47.4), (5.2, 19.0, 50.8), "skin"))
    motor = drum([(7.0, 0.0), (7.0, 2.9), (13.8, 2.9), (14.0, 3.35), (14.9, 3.35), (15.1, 2.9), (17.4, 2.9), (17.6, 3.25), (19.2, 3.25), (19.7, 3.0), (20.0, 2.45), (20.0, 2.0), (19.6, 1.8), (19.6, 0.9), (20.1, 0.7), (20.1, 0.0)], 24)
    shape.join(motor, moved(0, 0, 46.2))
    for i in range(6):
        a = math.tau * i / 6
        shape.join(block((-0.22, 19.0, 1.0), (0.22, 20.0, 1.9), "skin"), moved(0, 0, 46.2) @ turned(math.degrees(a)))
    rows = [(-13.5, 0.0), (-13.5, 3.2)]
    for i in range(8):
        rows += [(-15.0 - i * 1.15, 3.05), (-15.45 - i * 1.15, 3.35), (-15.7 - i * 1.15, 3.35)]
    rows += [(-25.4, 3.0), (-25.4, 2.4), (-25.0, 0.0)]
    shape.join(drum(rows[::-1], 20), moved(0, 0, 47.0))
    for y in (3.96, -3.97):
        shape.join(drum([(-6.9, 0.0), (-6.9, 2.5), (6.9, 2.5), (6.9, 0.0)], 18), moved(0, y, 45.2) @ turned(-90, "Z"))
    for y in (-10.5, 10.5):
        for x in (-4.0, 0, 4.0):
            shape.join(block((x - 1.2, y - 1.4, 44.6), (x + 1.2, y + 1.4, 45.6), "skin"))
    return shape


def ends():
    shape = Shape()
    collar = drum([(25.2, 4.6), (26.7, 4.6), (27.0, 4.35), (27.0, 3.7), (26.2, 3.5), (26.2, 0.0)], 28)
    shape.join(collar, moved(0, 0, 55.6))
    for x, z, wide, tall, deep in ((-6.0, 56.5, 0.7, 2.0, 0.4), (6.0, 56.5, 0.7, 2.0, 0.4)):
        shape.join(block((x - wide, 25.8, z - tall), (x + wide, 26 + deep, z + tall), "skin"))
    opening = [(-5.5, 59.2), (5.5, 59.2), (4.8, 64.3), (-4.8, 64.3)]
    shape.join(loft([[(x, y, z) for x, z in opening] for y in (25.9, 26.04)], "recess", smooth=False))
    for (x0, z0), (x1, z1) in zip(opening, opening[1:] + opening[:1]):
        shape.join(bar((x0, 26.15, z0), (x1, 26.15, z1), 0.5, "skin"))
    for x in (-2.5, 2.5):
        shape.join(block((x - 1.8, 25.9, 65.2), (x + 1.8, 26.05, 65.85), "recess"))
    outline = [(-3.7, 63.8), (-3.7, 49.0)] + [(-math.cos(math.pi * i / 12) * 3.7, 49.0 - math.sin(math.pi * i / 12) * 3.7) for i in range(1, 12)] + [(3.7, 49.0), (3.7, 63.8)]
    plate = loft([[(x, -27.4, z) for x, z in outline], [(x, -28.7, z) for x, z in outline], [(x * 0.92, -29.0, 54.5 + (z - 54.5) * 0.965) for x, z in outline]], "hull", smooth=False)
    shape.join(sided(plate, [("stern", lambda n, p: n.y < -0.5), ("skin", lambda n, p: True)]))
    shape.join(drum([(28.9, 2.6), (29.25, 2.45), (29.25, 1.7), (28.95, 1.5), (28.95, 0.9), (29.35, 0.75), (29.35, 0.0)], 20), moved(0, 0, 49.0) @ turned(180, "Z"))
    for x, z, wide, tall, deep in ((-2.2, 61.8, 0.9, 0.7, 0.4), (0.2, 61.8, 0.9, 0.9, 0.3), (2.3, 61.6, 0.7, 1.2, 0.45), (-1.8, 58.0, 1.4, 1.9, 0.35), (1.7, 58.2, 1.2, 1.4, 0.5), (0, 54.6, 2.6, 0.5, 0.4), (-5.7, 60.0, 1.1, 2.4, 0.6), (5.7, 60.0, 1.1, 2.4, 0.6), (-5.6, 54.6, 1.2, 1.3, 0.5), (5.6, 54.6, 1.2, 1.3, 0.5)):
        back = -29.0 if abs(x) < 4 else -27.4
        shape.join(block((x - wide, back - deep, z - tall), (x + wide, back + 0.3, z + tall), "skin"))
    return shape


def body():
    return Shape().join(hull()).join(skinned(fittings())).join(skinned(under(), (0, -48))).join(skinned(ends(), (0, -55)))


STATIONS = [(0.0, 6.3, 49.4, 8.6, 51.5, 5.9, 60.0), (8.2, 6.3, 49.3, 8.6, 51.6, 5.6, 59.8), (13.0, 6.1, 49.4, 8.2, 51.9, 5.0, 58.9), (16.4, 5.6, 49.5, 7.2, 52.3, 4.4, 57.0), (18.9, 4.9, 49.9, 6.1, 52.6, 3.8, 54.9), (19.6, 4.6, 50.3, 5.6, 52.6, 3.6, 54.3)]


def cheek(y, z):
    for a, b in zip(STATIONS, STATIONS[1:]):
        if a[0] <= y <= b[0]:
            t = (y - a[0]) / (b[0] - a[0])
            _, _, _, wide, low, top, high = (p + (q - p) * t for p, q in zip(a, b))
            return wide + (top - wide) * (z - low) / (high - low)
    return 0


def on_cheek(y, z, side, lift=0.0):
    x = cheek(y, z)
    out = Vector((1, -(cheek(y + 0.1, z) - x) / 0.1, -(cheek(y, z + 0.1) - x) / 0.1))
    place = on_face((x + lift, y, z), out)
    return place if side > 0 else scaled(x=-1) @ place


def shell():
    rings = [[(-b, y, bz), (b, y, bz), (c, y, cz), (t, y, tz), (-t, y, tz), (-c, y, cz)] for y, b, bz, c, cz, t, tz in STATIONS]
    shape = loft(rings, "hull", smooth=False)
    rules = [("skin", lambda n, p: n.z < -0.4 or n.y > 0.75), ("brow", lambda n, p: n.z > 0.5 or abs(n.y) > 0.75), ("cheek", lambda n, p: True)]
    top = [(0.7, 5.0, 59.8, 60.6), (8.6, 4.7, 59.5, 60.3), (12.4, 4.2, 58.8, 59.6), (14.0, 3.9, 58.1, 58.3)]
    cap = loft([[(-w, y, z0), (-w * 0.9, y, z1), (w * 0.9, y, z1), (w, y, z0)] for y, w, z0, z1 in top], "hull", smooth=False)
    return skinned(sided(shape.join(cap), rules), (0, -54))


def side_gun():
    shape = block((-1.0, -0.5, -0.75), (1.0, 1.7, 0.75), "skin", 0.12)
    shape.join(block((-0.95, 1.6, -0.62), (1.05, 2.05, 0.62), "skin", 0.1)).join(drum([(-0.4, 1.15), (0.3, 1.05), (0.35, 0.8)], 14), moved(1.6, 0, 0.1))
    aim = turned(-90, "Z")
    for z, long in ((0.34, 6.6), (-0.34, 8.2)):
        barrel = drum([(0.0, 0.42), (1.3, 0.42), (1.4, 0.30), (2.3, 0.30), (2.35, 0.2), (long - 0.9, 0.17), (long - 0.85, 0.27), (long, 0.25), (long, 0.0)], 9)
        shape.join(barrel, moved(0.8, 1.1, z) @ aim)
        shape.join(block((1.7, 0.75, z - 0.2), (2.6, 1.6, z + 0.2), "skin"))
    return shape


def head():
    shape = shell()
    extra = Shape()
    for side in (1, -1):
        extra.join(drum([(-0.3, 3.05), (0.18, 3.0), (0.34, 2.7), (0.36, 0.0)], 26), on_cheek(11.8, 54.1, side))
        extra.join(side_gun(), scaled(x=side) @ moved(cheek(12.2, 54.2) - 0.45, 12.2, 54.2) @ turned(-90, "Z") @ scaled(x=-1))
        extra.join(block((-0.8, -0.1, -0.75), (0.8, 0.06, 0.75), "pit"), on_cheek(2.3, 56.6, side))
        for a, b, c, d in ((-1.0, -0.95, 1.0, -0.75), (-1.0, 0.75, 1.0, 0.95), (-1.0, -0.95, -0.8, 0.95), (0.8, -0.95, 1.0, 0.95)):
            extra.join(block((a, -0.1, b), (c, 0.22, d), "skin"), on_cheek(2.3, 56.6, side))
        extra.join(block((-0.95, -0.1, -0.8), (0.95, 0.2, 0.8), "skin", 0.1), on_cheek(1.5, 53.2, side))
        for i in range(4):
            extra.join(block((-0.95 + i * 0.5, -0.2, -0.7), (-0.70 + i * 0.5, 0.25, 0.7), "skin"), on_cheek(1.4, 51.75, side) @ moved(0, 0, -0.35))
        extra.join(block((-1.1, -0.1, -0.42), (1.1, 0.24, 0.42), "skin", 0.08), on_cheek(6.6, 58.2, side))
    visor = on_face((0, 17.4, 56.16), Vector((0, 2.1, 2.5)).normalized())
    extra.join(block((-3.35, -0.1, -0.42), (3.35, 0.05, 0.42), "pit"), visor).join(block((-2.6, 0.0, -0.16), (2.6, 0.08, 0.10), "ember"), visor)
    for low, high in ((0.40, 0.85), (-0.72, -0.40)):
        extra.join(block((-3.6, -0.1, low), (3.6, 0.42, high), "skin"), visor)
    for x in (-3.6, 3.35):
        extra.join(block((x, -0.1, -0.72), (x + 0.25, 0.42, 0.85), "skin"), visor)
    extra.join(block((-2.1, 19.3, 51.0), (2.1, 19.85, 53.7), "skin", 0.12)).join(block((-1.3, 19.7, 50.9), (1.3, 19.95, 51.6), "pit"))
    for x in (-3.6, 3.6):
        extra.join(block((x - 0.95, 19.2, 50.7), (x + 0.95, 19.95, 52.5), "skin", 0.15)).join(block((x - 0.6, 19.2, 52.9), (x + 0.6, 19.75, 53.6), "skin", 0.08))
    extra.join(block((-3.2, 8.2, 47.9), (3.2, 14.4, 49.8), "skin", 0)).join(block((-2.2, 9.2, 47.4), (2.2, 13.0, 48.2), "skin"))
    extra.join(loft([[(-1.5, 14.0, 48.6), (1.5, 14.0, 48.6), (1.5, 14.0, 50.6), (-1.5, 14.0, 50.6)], [(-1.0, 18.4, 49.7), (1.0, 18.4, 49.7), (1.0, 18.4, 51.4), (-1.0, 18.4, 51.4)]], "skin", smooth=False))
    for x in (-2.69, 2.69):
        gun = drum([(13.0, 0.9), (17.2, 0.9), (17.3, 1.05), (18.0, 1.05), (18.1, 0.72), (19.4, 0.70), (19.5, 0.42), (22.6, 0.36), (22.7, 0.52), (23.4, 0.50), (23.45, 0.58), (24.0, 0.55), (24.0, 0.26), (23.5, 0.22)], 12)
        extra.join(gun, moved(x, 0, 50.0)).join(disc(23.55, 0.24, 8, "pit"), moved(x, 0, 50.0))
        extra.join(block((x - 1.05, 12.6, 49.0), (x + 1.05, 16.0, 50.6), "skin", 0))
    for x in (-1.8, 1.9):
        extra.join(block((x - 1.2, 2.2, 60.1), (x + 1.2, 6.2, 60.75), "skin", 0.08))
    extra.join(block((-0.5, 9.6, 59.0), (0.6, 11.0, 60.0), "skin", 0.08))
    extra.join(drum([(-1.2, 0.0), (-1.2, 3.5), (-0.6, 4.0), (0.4, 4.0)], 24), moved(0, 0, 55.5))
    shape.join(skinned(extra, (0, -54)))
    shape = kit.sheet_uv(shape, SHEETS)
    return Shape().join(shape, NECK)


def neck():
    rows = [(-7.6, 3.3), (-6.6, 3.5)]
    if not kit.SIMPLE:
        for i in range(12):
            y = -6.4 + i * 0.52
            rows += [(y, 3.12), (y + 0.16, 3.4), (y + 0.36, 3.4)]
    rows += [(0.2, 3.1), (0.9, 2.4)]
    tube = drum(rows, 22, "neck")
    shape = Shape().join(tube, moved(0, 0, 55.5))
    collar = drum([(-0.45, 3.45), (-0.4, 3.78), (0.4, 3.78), (0.45, 3.45)], 22)
    shape.join(collar, moved(0, -5.6, 55.5) @ turned(12, "X")).join(collar, moved(0, -1.0, 55.5) @ turned(-10, "X"))
    for side in (1, -1):
        shape.join(bar((3.75 * side, -5.4, 54.6), (3.75 * side, -1.2, 56.6), 0.62, "skin"))
        shape.join(drum([(3.4, 0.7), (4.15, 0.6), (4.2, 0.0)], 10), moved(0, -5.4, 54.6) @ turned(-90 * side, "Z")).join(drum([(3.4, 0.7), (4.15, 0.6), (4.2, 0.0)], 10), moved(0, -1.2, 56.6) @ turned(-90 * side, "Z"))
    spots = [(f, m, s, None if m == "neck" else uv) for f, m, s, uv in shape.faces]
    shape.faces = spots
    wrapped(shape, "neck", ((-8.0, 1.2), (51.0, 60.0)))
    return Shape().join(skinned(shape, (0, -55)), NECK)


def wheel(radius, inner, outer, sides=22):
    out = outer
    profile = [(inner + 0.25, 0.0), (inner + 0.25, radius * 0.77), (inner, radius * 0.80), (inner, radius * 0.95), (inner + 0.25, radius), (out - 0.55, radius), (out - 0.3, radius * 0.95), (out - 0.3, radius * 0.80), (out - 0.62, radius * 0.77), (out - 0.62, 0.0)]
    return Shape().join(drum(profile, sides), turned(-90, "Z"))


def bolt(x, y, z, radius=0.32, tall=0.25):
    return Shape().join(drum([(0, radius), (tall, radius * 0.85), (tall, 0.0)], 8), moved(x, y, z) @ turned(-90, "Z"))


def link(long):
    shape = Shape()
    way = 1 if long > 0 else -1
    long = abs(long)
    outline = [(-3.4, -1.2), (-2.4, -3.0), (0.8, -3.4), (long - 1.0, -2.6), (long + 2.2, -1.2), (long + 2.6, 1.6), (long + 1.0, 3.6), (1.0, 5.2), (-2.6, 4.4), (-3.6, 1.8)]
    shape.join(loft([[(x, y, z) for y, z in outline] for x in (-2.9, -1.75)], "skin", smooth=False))
    for y, z, radius in ((0.0, 0.0, 2.9), (long * 0.5, 0.6, 1.3)):
        shape.join(Shape().join(drum([(-2.0, radius), (-1.45, radius), (-1.3, radius * 0.93), (-1.3, radius * 0.72), (-1.55, radius * 0.68), (-1.55, radius * 0.4), (-1.25, radius * 0.35), (-1.25, 0.0)], 20), turned(-90, "Z")), moved(0, y, z))
    shape.join(Shape().join(drum([(-3.4, 0.0), (-3.4, 2.7), (-0.9, 2.7), (-0.9, 0.0)], 18), turned(-90, "Z")), moved(0, long, 0))
    for y, z in ((3.6, 2.6), (6.0, 2.4), (8.4, 2.2)):
        shape.join(block((-1.9, y - 0.8, z - 0.5), (-1.55, y + 0.8, z + 0.5), "skin"))
    return Shape().join(shape, scaled(y=way)) if way < 0 else shape


def slab(rows, inner, outer, material):
    rings = []
    for x, grow in ((inner, 1.0), (outer - 0.18, 1.0), (outer, 0.95)):
        rings.append([(x, y * grow, z) for y, z in rows])
    shape = loft(rings, "hull", smooth=False)
    return sided(shape, [(material, lambda n, p: abs(n.x) > 0.75), ("skin", lambda n, p: True)])


def upper(long):
    foot = -long
    shape = slab([(-3.4, 1.2), (-3.75, -4.0), (-3.65, foot * 0.62), (3.65, foot * 0.62), (3.75, -4.0), (3.4, 1.2)], -1.35, 1.35, "thigh")
    shape.join(slab([(-3.3, foot * 0.55), (-3.1, foot + 1.0), (3.1, foot + 1.0), (3.3, foot * 0.55)], -1.15, 1.08, "thigh"))
    rest = Shape()
    rest.join(wheel(4.45, -1.75, 2.35)).join(block((2.0 - 0.7, -1.3, -3.8), (2.35, 1.3, 3.8), "skin"), turned(-28, "X")).join(bolt(2.35, 0, 0, 0.6))
    rest.join(wheel(3.45, -1.6, 0.9, 18), moved(0, 0, foot))
    for y in (-2.2, 0.0, 2.2):
        rest.join(block((1.2, y - 0.55, foot * 0.60), (1.55, y + 0.55, -5.6), "skin"))
    rest.join(block((1.2, -3.1, foot * 0.62), (1.7, 3.1, foot * 0.62 + 0.9), "skin", 0)).join(bolt(1.55, 2.6, -5.9)).join(bolt(1.55, -2.6, -5.9))
    for z in (foot * 0.70, foot * 0.78):
        rest.join(block((1.0, -1.6, z - 0.22), (1.25, 1.6, z + 0.22), "skin"))
    rest.join(block((-1.65, -2.4, foot * 0.8), (-1.3, 2.4, -4.8), "skin", 0))
    return shape.join(skinned(rest, (2, 10)))


def lower(long):
    foot = -long
    shape = slab([(-2.9, 0.5), (-3.35, -3.2), (-3.4, foot + 3.0), (3.4, foot + 3.0), (3.35, -3.2), (2.9, 0.5)], -1.2, 1.2, "shin")
    shape.join(slab([(-3.6, foot + 3.6), (-3.9, foot + 2.2), (-3.2, foot - 0.8), (-1.6, foot - 2.0), (1.6, foot - 2.0), (3.2, foot - 0.8), (3.9, foot + 2.2), (3.6, foot + 3.6)], -1.7, 1.75, "shin"))
    rest = Shape()
    rest.join(wheel(3.75, -1.9, 2.3)).join(block((1.6, -1.2, -2.6), (2.35, 1.2, 2.6), "skin")).join(bolt(2.35, 0, 0, 0.5)).join(bolt(2.35, 0.7, 2.0, 0.22)).join(bolt(2.35, -0.7, -2.0, 0.22))
    rest.join(bolt(1.2, 0, -5.8, 0.4)).join(block((1.0, -0.7, -8.6), (1.35, 0.7, -5.2), "skin", 0))
    for y in (-2.4, 2.4):
        rest.join(bolt(1.75, y, foot + 2.4, 0.42)).join(bolt(1.75, y, foot + 1.0, 0.42))
    for y in (-1.1, 1.1):
        rest.join(bolt(1.75, y, foot - 0.9, 0.32))
    return shape.join(skinned(rest, (1, 6)))


SOLE = -12.6
FOOT = [(7.0, 0.0), (7.35, 0.25), (7.35, 3.3), (7.15, 3.7), (6.95, 3.75), (6.95, 4.25), (6.6, 4.5), (4.5, 4.7), (4.45, 5.0), (4.3, 7.3), (4.05, 7.7), (2.2, 8.0), (1.9, 8.6), (1.9, 10.2), (0.0, 10.4)]


def toe():
    rings = [[(-1.75, y, low), (1.75, y, low), (1.6, y, high), (-1.6, y, high)] for y, low, high in ((6.6, 0.0, 2.2), (8.6, 0.0, 1.75), (10.4, 0.0, 0.55))]
    return loft(rings, "skin", smooth=False)


def foot():
    shape = around([(r, z + SOLE) for r, z in FOOT], 30, "foot")
    rest = disc(0, 7.0, 30, "skin")
    shape.join(rest, moved(0, 0, SOLE) @ turned(-90, "X"))
    for i in range(4):
        shape.join(skinned(toe(), (i, 2)), moved(0, 0, SOLE) @ turned(90 * i, "Z"))
    rest = Shape().join(kit.ball((0, 0, 0), (1.7, 1.7, 1.7), "skin", 12, 6))
    for way in (1, -1):
        for x in (-1.6, 0.45):
            path = [(5.15 * way, -6.0), (5.35 * way, -4.4), (4.95 * way, -2.6), (4.1 * way, -1.0), (2.9 * way, 0.4)]
            ringed = []
            for k, (y, z) in enumerate(path):
                a, b = path[max(k - 1, 0)], path[min(k + 1, len(path) - 1)]
                d = Vector((b[0] - a[0], b[1] - a[1])).normalized()
                n = Vector((-d.y, d.x)) * (0.95 if k else 1.1)
                ringed.append([(x, y - n.x, z - n.y), (x + 1.15, y - n.x, z - n.y), (x + 1.15, y + n.x, z + n.y), (x, y + n.x, z + n.y)])
            rest.join(loft(ringed, "skin", smooth=False))
        rest.join(Shape().join(drum([(-1.9, 0.0), (-1.9, 1.15), (1.9, 1.15), (1.9, 0.0)], 10), turned(-90, "Z")), moved(0, 5.15 * way, -5.9))
        rest.join(block((-0.9, 3.9 * way - 0.6, -7.2), (0.9, 3.9 * way + 0.6, -5.3), "skin"))
    return shape.join(skinned(rest, (1, 1)))


def legs():
    out = {}
    for leg in LEGS:
        top, knee, ankle, sole = (Vector(v) for v in (leg.top, leg.knee, leg.ankle, leg.foot))
        reach = leg.top[1] - leg.hip[1]
        out[f"link_{leg.name}"] = Shape().join(link(reach), moved(*leg.hip) @ scaled(x=leg.side))
        out[f"upper_{leg.name}"] = Shape().join(kit.sheet_uv(upper((top - knee).length), SHEETS), frame(top, top - knee, side=leg.side))
        out[f"lower_{leg.name}"] = Shape().join(kit.sheet_uv(lower((knee - ankle).length), SHEETS), frame(knee, knee - ankle, side=leg.side))
        out[f"foot_{leg.name}"] = Shape().join(foot(), frame(sole, leg.up, leg.front, leg.side))
        for part in ("link", "upper", "lower", "foot"):
            skinned(out[f"{part}_{leg.name}"], (-leg.hip[0], -leg.top[2] / 2))
    return out


def shapes():
    parts = {"body": body(), "head": head(), "neck": neck(), **legs()}
    return {name: tidy(kit.sheet_uv(shape, SHEETS)) for name, shape in parts.items()}


def materials(folder):
    made = {name: kit.painted(name, folder, 40) for name in PAINTED}
    made.update(under=kit.plain("under", (0.13, 0.13, 0.125), 0.8), pit=kit.plain("pit", (0.014, 0.014, 0.015), 0.8), dark=kit.plain("dark", (0.10, 0.10, 0.10), 0.6), recess=kit.plain("recess", (0.055, 0.056, 0.058), 0.8), ember=kit.plain("ember", (0.42, 0.025, 0.015), 0.6))
    return made


def assemble(folder, opened=0):
    return stand(assembled(shapes(), materials(folder)), NODES, "atat")
