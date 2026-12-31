import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
import turret
from imperial import assembled
from kit import Shape, lathe, loft, moved, turned
from shuttle import both, facing, flat, raised, rod
from tieinter import tidy
from turret import dressed, on_wall, ring, tower

SEEDS = {"front": 41, "back": 41, "left": 45, "right": 45}
HOW = {"small": 9.0}
SHEETS = {"front": ((0, 2), turret.WALL), "flank": ((1, 2), turret.WALL)}
PAINTED = ("front", "flank", "skin", "pale", "works")
LOW, HIGH, WIDE, NARROW = 12.2, 22.96, 6.93, 5.30
PIVOT = (0.0, 18.41)
FRONT, REAR = -13.96, 8.96
MOUTH = [(6.72, 15.82), (5.96, 20.80), (9.62, 20.33), (10.07, 17.34)]
STERN = [(6.72, 15.82), (5.96, 20.80), (11.62, 20.63), (12.08, 17.64)]
TUBE = 2.6

CLOSE = {
    "main": ((0.62, -0.86, 0.42), (0, -1, 11), 40), "head": ((0.3, -0.9, 0.35), (0, -5, 18), 27), "outside": ((1, -0.35, 0.15), (10, -2, 18), 26), "mouth": ((0.45, -1, 0.15), (8, -13, 18), 11),
    "stern": ((0.55, 0.86, 0.35), (0, 0, 12), 40), "under": ((0.5, -0.6, -0.45), (3, -2, 17), 30), "roof": ((0.1, -0.35, 1), (0, -2, 20), 33),
}


def reach(z):
    return WIDE - (WIDE - NARROW) * (z - LOW) / (HIGH - LOW)


def on_head(side):
    x, y = turret.SIDES[side]
    return lambda a, z, h: Vector((a, y * (reach(z) + h), z + h * 0.15)) if y else Vector((x * (reach(z) + h), a, z + h * 0.15))


def on_roof(x, y, h):
    return Vector((x, y, HIGH + h))


def slats(place, low, high, wide):
    shape = Shape()
    tall = (high - low) / 3
    for i in range(3):
        a, b = low + i * tall + 0.09, low + (i + 1) * tall - 0.09
        notch = b - 0.42
        shape.join(raised(place, [(-wide, a), (wide, a), (wide, b), (1.15, b), (0.85, notch), (-0.85, notch), (-1.15, b), (-wide, b)], -0.05, 0.26, "pale", 0.08))
    return shape


def framed(place, low, high, wide, band):
    shape = Shape()
    c = 0.5
    outer = [(-wide - 0.3, low - 0.3 + c), (-wide - 0.3 + c, low - 0.3), (wide + 0.3 - c, low - 0.3), (wide + 0.3, low - 0.3 + c), (wide + 0.3, high + 0.3 - c), (wide + 0.3 - c, high + 0.3), (-wide - 0.3 + c, high + 0.3), (-wide - 0.3, high + 0.3 - c)]
    shape.join(raised(place, outer, -0.05, 0.05, "gear", 0.02)).join(slats(place, low, high, wide))
    a, b = band
    across = wide + 0.3
    shape.join(raised(place, [(-across, a), (across, a), (across, b), (-across, b)], -0.05, 0.06, "dark", 0.02))
    middle = (a + b) / 2
    for x in (-across * 0.62, 0.0, across * 0.62):
        shape.join(raised(place, [(x - 0.42, a + 0.15), (x + 0.42, a + 0.15), (x + 0.42, b - 0.15), (x - 0.42, b - 0.15)], 0.0, 0.16, "gear", 0.05))
        for k in (-0.62, -0.2, 0.2, 0.62):
            z = middle + k * (b - a) * 0.42
            shape.join(raised(place, [(x - 0.55, z - 0.09), (x + 0.55, z - 0.09), (x + 0.55, z + 0.09), (x - 0.55, z + 0.09)], 0.1, 0.3, "steel", 0.04))
    return shape


def head():
    shape = loft([ring(WIDE, LOW, 0.3), ring(NARROW, HIGH, 0.3)], "skin", smooth=False)
    for side in ("front", "back"):
        place = on_head(side)
        shape.join(framed(place, 15.9, 22.4, 4.35, (12.95, 15.05)))
    shape.join(framed(on_roof, -4.35, 2.0, 4.1, (2.85, 4.55)))
    half = Shape()
    place = on_head("right")
    half.join(raised(place, [(-5.6, 13.0), (5.6, 13.0), (5.4, 15.0), (-5.4, 15.0)], -0.05, 0.14, "skin", 0.06))
    half.join(raised(place, [(-1.6, 13.4), (1.6, 13.4), (1.6, 14.6), (-1.6, 14.6)], 0.1, 0.16, "dark", 0.02))
    for y in (-0.9, 0.0, 0.9):
        half.join(raised(place, [(y - 0.22, 13.5), (y + 0.22, 13.5), (y + 0.22, 14.5), (y - 0.22, 14.5)], 0.12, 0.3, "steel", 0.04))
    half.join(raised(place, [(-4.6, 15.6), (-2.6, 15.6), (-2.6, 21.8), (-4.6, 21.8)], -0.05, 0.12, "skin", 0.05))
    half.join(raised(place, [(2.6, 15.6), (4.6, 15.6), (4.6, 21.8), (2.6, 21.8)], -0.05, 0.12, "skin", 0.05))
    return shape.join(both(half))


def edge(k, t, y):
    s = (y - FRONT) / (REAR - FRONT)
    a, b = (Vector((*MOUTH[i], 0)).lerp(Vector((*STERN[i], 0)), s) for i in (k, (k + 1) % 4))
    spot = a.lerp(b, t)
    return Vector((spot.x, y, spot.y))


def on_box(k):
    def place(y, t, h):
        a, b = edge(k, 0, y), edge(k, 1, y)
        run = b - a
        return edge(k, t, y) + Vector((-run.z, 0, run.x)).normalized() * h
    return place


INNER, TOPSIDE, OUTER, UNDER = 0, 1, 2, 3


def section(y, cut=0.24, shrink=0.0):
    corners = [edge(k, 0, y) for k in range(4)]
    middle = sum(corners, Vector()) / 4
    out = []
    for k, corner in enumerate(corners):
        for other in (corners[k - 1], corners[(k + 1) % 4]):
            spot = corner + (other - corner).normalized() * cut
            out.append(spot + (middle - spot).normalized() * shrink)
    return out


def strip(k, y0, y1, t0, t1, low, high, material, cut=0.06):
    return raised(on_box(k), [(y0, t0), (y1, t0), (y1, t1), (y0, t1)], low, high, material, 0.0 if cut is None else 0.012)


def mouth():
    outer, lip = section(FRONT), section(FRONT, 0.24, 0.62)
    deep = [Vector((c.x, FRONT + TUBE, c.z)) for c in lip]
    shape, middle = Shape(), sum(outer, Vector()) / len(outer)
    for i in range(len(outer)):
        j = (i + 1) % len(outer)
        shape.join(flat([outer[i], outer[j], lip[j], lip[i]], "skin", (0, -1, 0)))
        shape.join(flat([lip[i], lip[j], deep[j], deep[i]], "gear", Vector((middle.x - (lip[i].x + lip[j].x) / 2, 0, middle.z - (lip[i].z + lip[j].z) / 2))))
    return shape.join(flat(deep, "dark", (0, -1, 0)))


def launcher():
    shape = loft([section(FRONT), section(-4.0), section(REAR)], "skin", caps=(False, True), smooth=False)
    shape.join(mouth())
    for y0, y1, t0, t1 in ((-13.3, -10.3, 0.10, 0.90), (-9.5, -3.4, 0.10, 0.90), (-2.9, 2.0, 0.10, 0.90), (2.9, 8.5, 0.10, 0.90)):
        shape.join(strip(TOPSIDE, y0, y1, t0, t1, -0.05, 0.13, "pale"))
    shape.join(strip(TOPSIDE, 3.5, 7.9, 0.24, 0.76, 0.1, 0.19, "pale"))
    shape.join(strip(TOPSIDE, -12.4, -11.4, 0.55, 0.75, 0.1, 0.2, "dark"))
    shape.join(strip(OUTER, -10.8, 2.0, 0.08, 0.92, -0.05, 0.04, "dark"))
    shape.join(strip(OUTER, 3.4, 8.3, 0.16, 0.92, -0.05, 0.04, "dark"))
    for t in (0.22, 0.42, 0.62):
        shape.join(rod(on_box(OUTER)(-10.5, t, 0.16), on_box(OUTER)(-5.2, t, 0.16), 0.15, "steel", kit.fine(8, 6)))
    shape.join(strip(OUTER, -10.0, -5.6, 0.72, 0.90, 0.0, 0.2, "skin"))
    shape.join(strip(OUTER, -4.8, 1.7, 0.70, 0.92, 0.0, 0.2, "pale"))
    for y0 in (-4.6, -2.4, -0.2):
        shape.join(strip(OUTER, y0, y0 + 1.7, 0.16, 0.58, 0.0, 0.16, "works"))
    for y0 in (3.8, 6.1):
        shape.join(strip(OUTER, y0, y0 + 1.9, 0.26, 0.82, 0.0, 0.14, "works"))
    for y in (-11.5, 2.7, 8.6):
        shape.join(strip(OUTER, y - 0.18, y + 0.18, 0.02, 0.98, -0.05, 0.14, "skin"))
    shape.join(strip(UNDER, -12.6, -8.2, 0.14, 0.86, -0.05, 0.10, "skin")).join(strip(UNDER, -12.1, -8.7, 0.24, 0.76, 0.06, 0.13, "dark"))
    shape.join(strip(UNDER, -7.4, -1.8, 0.10, 0.90, -0.05, 0.12, "skin")).join(strip(UNDER, -1.2, 4.2, 0.10, 0.90, -0.05, 0.12, "skin")).join(strip(UNDER, 4.8, 8.4, 0.10, 0.90, -0.05, 0.12, "works"))
    shape.join(strip(INNER, -13.2, -6.6, 0.14, 0.86, -0.05, 0.10, "works")).join(strip(INNER, 3.0, 8.4, 0.14, 0.86, -0.05, 0.10, "skin"))
    corners = [edge(k, 0, REAR) for k in range(4)]
    middle = sum(corners, Vector()) / 4
    points = [middle + (c - middle) * 0.80 for c in corners]
    shape.join(raised(lambda x, z, h: Vector((x, REAR + h, z)), [(p.x, p.z) for p in points], -0.05, 0.13, "pale", 0.06))
    hub = Shape().join(lathe([(4.9, 1.9), (6.6, 1.9), (6.7, 1.6)], kit.fine(18, 12), "steel"), moved(0, PIVOT[0], PIVOT[1]) @ turned(-90, "Z"))
    return shape.join(hub)


def wall_name(side):
    return "front" if side in ("front", "back") else "flank"


def base():
    shape = tower(SEEDS, wall_name, HOW)
    for side in ("left", "right"):
        shape.join(turret.grille(on_wall(side), -1.5, 7.6, 1.5, 9.6, 4, deep=0.26))
    return shape


def shapes():
    made = {"base": base(), "head": head(), "launchers": both(launcher())}
    for name, shift in (("base", (0, 0, 0)), ("head", (1, -1, -17)), ("launchers", (-1, 2, -18))):
        made[name] = tidy(dressed(made[name], wall_name, SHEETS, ("skin", "pale", "works"), shift))
    return made


def materials(folder):
    return turret.sheet_materials(folder, PAINTED)


def assemble(folder, opened=0, made=None):
    return assembled(made or shapes(), materials(folder))
