import math

from mathutils import Vector

import kit
import turret_plates as plates
from kit import Shape, block, loft, moved
from shuttle import facing, flat, raised, rod

SIDES = {"front": (0, -1), "back": (0, 1), "left": (-1, 0), "right": (1, 0)}
SKIN = ((-9.0, 9.0), (-9.0, 9.0))
WALL = (-8.8, 8.8), (0.0, 11.6)
LEAN = (plates.FOOT - plates.TOP) / plates.HIGH


def on_wall(side):
    x, y = SIDES[side]
    out = Vector((x, y, LEAN)).normalized()

    def place(a, z, h):
        reach = plates.half(z)
        return Vector((a, y * reach, z) if y else (x * reach, a, z)) + out * h
    return place


def ring(reach, z, cut):
    a = reach - cut
    return [(a, -reach, z), (reach, -a, z), (reach, a, z), (a, reach, z), (-a, reach, z), (-reach, a, z), (-reach, -a, z), (-a, -reach, z)]


def neck(low=11.6, high=12.25):
    shape = loft([ring(5.3, low, 1.6), ring(5.3, high, 1.6)], "gear", smooth=False)
    for side in SIDES:
        x, y = SIDES[side]
        for a in (-3.0, -1.8, -0.6, 0.6, 1.8, 3.0):
            if kit.LEAN:
                ends = [(a + s * 0.22, y * 5.67) if y else (x * 5.67, a + s * 0.22) for s in (-1, 1)]
                shape.join(flat([(*ends[0], low), (*ends[1], low), (*ends[1], high), (*ends[0], high)], "steel", (x, y, 0)))
                continue
            spot = (a, y * 5.45) if y else (x * 5.45, a)
            shape.join(block((spot[0] - 0.22, spot[1] - 0.22, low), (spot[0] + 0.22, spot[1] + 0.22, high), "steel"))
    return shape


def wall_plates(seeds, material, high=99.0, how=None):
    shape = Shape()
    for side in SIDES:
        place, sheet = on_wall(side), material(side)
        seed = seeds[side]
        for x0, z0, x1, z1 in plates.raised_cells(seed, **(how or {})):
            if z1 < high:
                shape.join(raised(place, [(x0 + 0.06, z0 + 0.06), (x1 - 0.06, z0 + 0.06), (x1 - 0.06, z1 - 0.06), (x0 + 0.06, z1 - 0.06)], -0.05, 0.13, sheet, 0.05))
        for a, z, tall in plates.tabs(seed, **(how or {})):
            wide, up = (0.13, 0.3) if tall else (0.3, 0.13)
            if z + up < high:
                shape.join(raised(place, [(a - wide, z - up), (a + wide, z - up), (a + wide, z + up), (a - wide, z + up)], -0.05, 0.16, "skin", 0.05))
    return shape


def tower(seeds, material, how=None):
    shape = loft([ring(plates.FOOT, 0.0, 0.3), ring(plates.TOP, plates.HIGH, 0.3), ring(plates.TOP - 0.22, plates.HIGH + 0.15, 0.3)], "wall", caps=(False, True), smooth=False)
    shape.join(neck())
    return shape.join(wall_plates(seeds, material, how=how))


def turn(shape, axis_place=(0, 0, 0)):
    return Shape().join(shape, moved(*axis_place))


def way_of(corners):
    return sum(((b - corners[0]).cross(c - corners[0]) for b, c in zip(corners[1:], corners[2:])), Vector())


def side_of(way):
    if abs(way.z) > max(abs(way.x), abs(way.y)):
        return None
    return ("right" if way.x > 0 else "left") if abs(way.x) > abs(way.y) else ("back" if way.y > 0 else "front")


def spread(corners, axes, area):
    (a0, a1), (b0, b1) = area
    return tuple((min(max((c[axes[0]] - a0) / (a1 - a0), 0), 1), min(max((c[axes[1]] - b0) / (b1 - b0), 0), 1)) for c in corners)


def dressed(shape, wall, sheets, loose=("skin",), shift=(0, 0, 0)):
    shift = Vector(shift)
    for i, (face, material, smooth, uv) in enumerate(shape.faces):
        if uv is not None:
            continue
        corners = [shape.corners[v] for v in face]
        way = way_of(corners)
        if material == "wall":
            side = side_of(way)
            material = wall(side) if side else "skin"
        if material in sheets:
            uv = spread(corners, *sheets[material])
        elif material in loose:
            axis = max(range(3), key=lambda k: abs(way[k]))
            uv = spread([c + shift for c in corners], ((1, 2), (0, 2), (0, 1))[axis], SKIN)
        shape.faces[i] = (face, material, smooth, uv)
    return shape


def grille(place, a0, b0, a1, b1, bars, material="slat", deep=0.16):
    shape = raised(place, [(a0, b0), (a1, b0), (a1, b1), (a0, b1)], -0.05, deep, "skin", 0.05)
    a0, a1, b0, b1 = a0 + 0.12, a1 - 0.12, b0 + 0.12, b1 - 0.12
    shape.join(raised(place, [(a0, b0), (a1, b0), (a1, b1), (a0, b1)], deep - 0.06, deep + 0.02, "dark", 0.01))
    for i in range(bars):
        low = b0 + (b1 - b0) * (i + 0.25) / bars
        shape.join(raised(place, [(a0, low), (a1, low), (a1, low + (b1 - b0) * 0.5 / bars), (a0, low + (b1 - b0) * 0.5 / bars)], deep, deep + 0.1, material, 0.02))
    return shape


def pipe(place, points, r, material="skin", sides=8, high=0.12):
    shape = Shape()
    for (a, b), (c, d) in zip(points, points[1:]):
        shape.join(rod(place(a, b, high), place(c, d, high), r, material, kit.fine(sides, 6)))
    return shape


def quad(points, material, way):
    return flat(points, material, way)


def arc(centre, radius, start, stop, steps):
    y, z = centre
    return [(y - math.cos(t) * radius, z + math.sin(t) * radius) for t in (start + (stop - start) * i / steps for i in range(steps + 1))]


def sheet_materials(folder, names, density=60):
    made = {name: kit.painted(name, folder, density) for name in names}
    made.update(dark=kit.plain("dark", (0.016, 0.016, 0.018), 0.7), gear=kit.plain("gear", (0.075, 0.077, 0.08), 0.6, 0.1), steel=kit.plain("steel", (0.20, 0.205, 0.21), 0.5, 0.2),
                slat=kit.plain("slat", (0.16, 0.165, 0.17), 0.55, 0.1), char=kit.plain("char", (0.022, 0.021, 0.020), 0.9))
    return made
