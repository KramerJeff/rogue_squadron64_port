import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import kit
from imperial import assembled, between, drum, on_face, stand, wrapped
from kit import Shape, ball, bar, block, disc, loft, moved, scaled, turned
from tieinter import pipe, tidy

NODES = {"hip": 3, "neck": 4, "head": 5, "visor_l": 6, "visor_r": 7, "chin": 8, "blaster": 9, "launcher": 10, "bar": 23}
for side, first in (("r", 11), ("l", 17)):
    NODES.update({f"{part}_{side}": first + i for i, part in enumerate(("pod", "thigh", "shin", "ankle", "heel", "foot"))})
KNEES = {"r": (0.32, -19.57, -7.75), "l": (0.17, -19.60, -8.04)}
ANKLES = {"r": (-0.12, 0.36, -28.23), "l": (-0.06, 0.39, -27.95)}
HOCKS = {"r": (0.0, 6.41, -13.93), "l": (0.26, 7.38, -13.90)}
A, B, C, D = (13.0, -15.6, -1.1), (12.3, -15.6, 23.8), (8.0, 11.0, 18.4), (5.5, 18.0, 0.7)
E, F, G, H, I = (5.7, 21.3, -7.6), (7.7, 14.2, -9.8), (9.2, 9.4, -4.9), (10.9, 2.3, -6.5), (11.9, -2.6, -1.1)
BULGE = (10.75, 4.3, 5.0)
SHEETS = {"flank": ((1, 2), (-17.0, 22.0), (-10.5, 24.5)), "face": ((0, 2), (-8.6, 8.6), (0.0, 19.0)), "top": ((0, 1), (-13.0, 13.0), (-16.5, 12.0)), "back": ((0, 2), (-13.4, 13.4), (-1.5, 24.4))}
SKIN = ((-20.0, 20.0), (-20.0, 20.0))
PAINTED = ("flank", "face", "top", "back", "skin", "ribs")
AROUND = turned(180, "Z")

CLOSE = {
    "film": ((0.3, 1, -0.22), (0, 4, 48), 74), "film2": ((0.95, 0.75, -0.08), (0, 0, 40), 96),
    "face": ((-0.35, 1, 0.1), (0, 26, 62), 42), "port": ((-1, 0.15, 0.05), (0, -2, 58), 60), "starboard": ((1, 0.2, 0.05), (0, -2, 58), 60), "roof": ((-0.4, 0.5, 1), (0, 10, 78), 46),
    "stern": ((0.3, -1, 0.1), (0, 0, 60), 52), "hips": ((-0.5, 1, 0.0), (0, 14, 46), 50), "under": ((-0.4, 0.7, -0.7), (0, 14, 48), 52), "leg": ((1, 0.15, 0.05), (14, -10, 24), 56), "foot": ((0.7, 0.8, 0.45), (14, -34, 5), 34),
}


def skinned(shape, shift=(0, 0)):
    return wrapped(shape, sheet=SKIN, shift=shift)


def lying(profile, sides, material="skin"):
    return Shape().join(drum(profile, sides, material), turned(-90, "Z"))


def slab(outline, inner, outer, material="skin", bevel=0.25):
    middle = sum((Vector(p) for p in outline), Vector((0, 0))) / len(outline)
    small = [middle + (Vector(p) - middle) * (1 - bevel / max((Vector(p) - middle).length, 0.5)) for p in outline]
    return loft([[(inner, y, z) for y, z in outline], [(outer - bevel, y, z) for y, z in outline], [(outer, y, z) for y, z in small]], material, smooth=False)


def flip(point):
    return -point[0], point[1], point[2]


def shell():
    shape = Shape()
    rim = [A, B, C, D, E, F, G, H, I]
    centre = (10.6, 4.3, 5.0)
    side = Shape().add([centre] + rim, [(0, 1 + (i + 1) % 9, 1 + i) for i in range(9)], "flank", False)
    jaw = [D, E, F, G, H, I]
    inner = [(x - 1.1, y, z) for x, y, z in jaw]
    side.add(jaw + inner, [(i, i + 1, 7 + i, 6 + i) for i in range(5)], "skin", False)
    side.add(inner, [(0, 1, 2, 3), (0, 3, 4, 5)], "gap", False)
    shape.join(side).join(side, scaled(x=-1))
    shape.add([B, C, flip(C), flip(B)], [(0, 1, 2, 3)], "top", False)
    shape.add([C, D, flip(D), flip(C)], [(0, 1, 2, 3)], "face", False)
    shape.add([A, B, flip(B), flip(A)], [(0, 1, 2, 3)], "back", False)
    shape.add([(A[0], A[1], A[2]), (I[0], I[1], I[2]), (I[0] - 0.4, I[1], I[2]), flip((I[0] - 0.4, I[1], I[2])), flip(I), flip(A)], [(0, 5, 4, 3, 2, 1)], "gap", False)
    return shape.add([(I[0] - 0.4, I[1], I[2]), flip((I[0] - 0.4, I[1], I[2])), flip((D[0] - 0.4, D[1], D[2])), (D[0] - 0.4, D[1], D[2])], [(0, 1, 2, 3)], "gap", False)


SIDE_OUT = (1.0, 0.16, 0.05)


def on_side(y, z, lift=0.0):
    corners = [A, B, C, D, E, F, G, H, I]
    centre = Vector((10.6, 4.3, 5.0))
    for p, q in zip(corners, corners[1:] + corners[:1]):
        a, b = Vector((p[1], p[2])) - centre.yz, Vector((q[1], q[2])) - centre.yz
        area = a.x * b.y - a.y * b.x
        t = Vector((y, z)) - centre.yz
        u, v = (t.x * b.y - t.y * b.x) / area, (a.x * t.y - a.y * t.x) / area
        if u >= -1e-6 and v >= -1e-6 and u + v <= 1.02:
            out = (Vector(p) - centre).cross(Vector(q) - centre)
            out = out if out.x > 0 else -out
            x = centre.x + u * (p[0] - centre.x) + v * (q[0] - centre.x)
            return on_face((x + lift, y, z), out)
    raise ValueError((y, z))


FACE_OUT = Vector((0, 17.7, 7.0)).normalized()


def on_front(x, z):
    t = (18.4 - z) / 17.7
    return on_face((x, 11.0 + 7.0 * t, z), FACE_OUT)


ROOF_OUT = Vector((0, 5.4, 26.6)).normalized()


def on_top(x, y):
    return on_face((x, y, 23.8 - (y + 15.6) * 5.4 / 26.6), ROOF_OUT, (0, 1, 0))


def cheek():
    shape = drum([(-1.6, 6.9), (0.2, 6.75), (1.0, 6.35), (1.9, 5.5), (2.55, 4.3), (2.75, 3.4)], 30)
    plate = [(math.cos(math.radians(22.5 + 45 * i)) * 3.75, math.sin(math.radians(22.5 + 45 * i)) * 3.75) for i in range(8)]
    shape.join(loft([[(x, 2.3, z) for x, z in plate], [(x, 3.15, z) for x, z in plate], [(x * 0.92, 3.35, z * 0.92) for x, z in plate]], "skin", smooth=False))
    for i in range(8):
        a = math.radians(45 * i)
        shape.join(drum([(3.2, 0.3), (3.6, 0.26), (3.6, 0.0)], 6), moved(math.cos(a) * 2.95, 0, math.sin(a) * 2.95))
    for i in range(16):
        a = math.radians(22.5 * i)
        shape.join(drum([(0.0, 0.2), (0.7, 0.16), (0.7, 0.0)], 5), moved(math.cos(a) * 6.45, 0.25, math.sin(a) * 6.45))
    return shape.join(drum([(3.3, 1.7), (3.8, 1.6), (3.85, 1.0), (4.5, 0.95), (4.5, 0.0)], 14))


def skirt():
    shape = slab([(-16.6, -4.4), (-16.6, -0.9), (-15.4, 2.4), (0.2, 1.4), (1.0, -1.0), (-4.2, -3.2), (-12.4, -3.8), (-13.6, -5.0)], 11.2, 13.35)
    for y, z, wide, tall in ((-3.0, -0.7, 1.4, 0.8), (-6.4, -1.1, 0.35, 1.3), (-10.4, -1.2, 0.35, 1.4)):
        shape.join(block((13.2, y - wide, z - tall), (13.6, y + wide, z + tall), "skin"))
    for y in (-15.2, -12.8, -8.6, -5.0, -2.0):
        shape.join(lying([(13.2, 0.26), (13.55, 0.22), (13.55, 0.0)], 6), moved(0, y, 0.9 + y * 0.05))
    return shape


def side():
    shape = Shape().join(cheek(), on_side(4.4, 5.0, -0.15) @ moved(0, -0.4, 0)).join(skirt())
    seam = [(-4.6, 21.4), (-5.4, 16.6), (-1.4, 11.8)]
    places = [on_side(y, z).translation + Vector((0.12, 0, 0)) for y, z in seam]
    shape.join(pipe(places, 0.55, 6, "dark"))
    for i in range(4):
        shape.join(block((-0.5, -0.1, -0.42), (0.5, 0.18, 0.42), "skin"), on_side(-13.8, 21.2 - i * 1.25))
    shape.join(block((-1.2, -0.1, -0.5), (1.2, 0.2, 0.5), "skin", 0.08), on_side(12.6, -5.2) @ turned(-16, "Y"))
    shape.join(block((-0.45, -0.1, -3.0), (0.45, 0.22, 3.0), "skin"), on_side(16.2, -1.0) @ turned(20, "Y"))
    return shape


def front():
    shape = Shape()
    plate = [(-5.6, -4.8), (5.6, -4.8), (6.5, 5.0), (5.0, 6.0), (1.4, 6.0), (0.9, 5.2), (-0.9, 5.2), (-1.4, 6.0), (-5.0, 6.0), (-6.5, 5.0)]
    shape.join(loft([[(x, -0.1, z) for x, z in plate], [(x, 0.45, z) for x, z in plate], [(x * 0.97, 0.6, 0.4 + (z - 0.4) * 0.97) for x, z in plate]], "face", smooth=False), on_front(0, 6.6))
    for way in (1, -1):
        window = [(1.55 * way, -2.0), (6.15 * way, -1.6), (6.5 * way, 2.0), (1.65 * way, 2.0)]
        rows = [[(x, d, z) for x, z in window] for d in (0.02, 0.06)]
        shape.join(loft(rows, "pit", smooth=False), on_front(0, 15.0))
        for a, b in zip(window, window[1:] + window[:1]):
            shape.join(bar((a[0], 0.15, a[1]), (b[0], 0.15, b[1]), 0.2, "skin"), on_front(0, 15.0))
    shape.join(block((-1.05, -0.1, -1.9), (1.05, 0.65, 2.0), "skin", 0.15), on_front(0, 15.0)).join(block((-0.55, 0.5, -0.9), (0.55, 1.0, 0.7), "skin", 0.1), on_front(0, 15.0))
    for x in (-4.8, 4.8):
        shape.join(block((x - 0.5, -0.1, -0.35), (x + 0.5, 0.8, 0.35), "skin"), on_front(0, 1.6))
    shape.join(bar((-7.9, 11.1, 18.3), (7.9, 11.1, 18.3), 0.7, "skin"))
    return shape


def roof():
    shape = Shape()
    shape.join(drum([(-0.1, 5.0), (0.5, 4.8), (0.6, 4.2), (0.35, 4.0), (0.35, 3.4), (0.75, 3.2), (0.95, 0.0)], 26), on_top(0, -1.5))
    for i in range(3):
        shape.join(block((-0.35, 0.6, -3.2), (0.35, 1.05, 3.2), "skin"), on_top(0, -1.5) @ turned(60 * i, "Y"))
    plate = [(-10.6, -1.2), (10.6, -1.2), (9.0, 9.3), (-9.0, 9.3)]
    for i in range(7):
        shape.join(block((-10.8 + i * 0.05, -0.1, -0.35), (10.8 - i * 0.05, 0.75, 0.35), "skin"), on_top(0, -14.6 + i * 1.05))
    for x in (-1, 1):
        shape.join(block((x * 9.4 - 0.9, -0.1, -2.4), (x * 9.4 + 0.9, 0.5, 2.4), "skin", 0.1), on_top(0, -3.0))
        shape.join(block((x * 6.4 - 1.5, -0.1, -0.9), (x * 6.4 + 1.5, 0.45, 0.9), "skin", 0.1), on_top(0, 7.2))
    rail = [(-9.6, 1.9, -7.0), (-7.7, 1.9, 8.8), (7.7, 1.9, 8.8), (9.6, 1.9, -7.0)]
    shape.join(pipe(rail, 0.42, 6), on_top(0, 0))
    for x, z in ((-9.6, -7.0), (-8.6, 1.0), (-7.7, 8.8), (7.7, 8.8), (8.6, 1.0), (9.6, -7.0)):
        shape.join(pipe([(x, -0.1, z), (x, 1.9, z)], 0.38, 6), on_top(0, 0))
    return shape


def stern():
    shape = Shape()
    place = on_face((0, -15.6, 0), (0, -1, 0))
    for x in (-1, 1):
        door = [(0.45 * x, 13.2), (9.4 * x, 13.2), (9.6 * x, 20.6), (8.6 * x, 21.8), (0.45 * x, 21.8)]
        shape.join(loft([[(a, d, b) for a, b in door] for d in (-0.1, 0.55)], "back", smooth=False), place @ scaled(x=1))
        shape.join(block((x * 7.9 - 0.5, 0.4, 16.2), (x * 7.9 + 0.5, 0.95, 17.8), "skin", 0.08), place)
        fan = moved(x * 5.9, 0, 8.6)
        shape.join(drum([(-0.1, 3.3), (0.75, 3.2), (0.85, 2.85), (0.3, 2.7), (0.3, 0.0)], 22), place @ fan)
        for i in range(8):
            shape.join(block((-0.2, 0.2, 0.5), (0.2, 0.65, 2.8), "skin"), place @ fan @ turned(45 * i, "Y"))
        shape.join(drum([(0.2, 0.75), (0.85, 0.65), (0.85, 0.0)], 10), place @ fan)
        for i in range(5):
            shape.join(block((x * 5.9 - 2.4 + i, -0.1, 1.2), (x * 5.9 - 1.8 + i, 0.8, 4.4), "skin"), place)
        shape.join(block((x * 11.0 - 0.55, -0.1, 0.0), (x * 11.0 + 0.55, 0.8, 21.6), "skin"), place)
    shape.join(block((-1.2, -0.1, 0.4), (1.2, 0.8, 11.8), "skin", 0.1), place).join(block((-0.7, 0.6, 6.2), (0.7, 1.4, 9.0), "skin", 0.1), place)
    shape.join(block((-10.6, -0.1, 22.0), (10.6, 0.7, 23.2), "skin"), place).join(block((-10.6, -0.1, -0.9), (10.6, 0.7, 0.3), "skin"), place)
    for x in (-3.4, -1.6, 1.6, 3.4):
        shape.join(pipe([(x, 0.4, 0.4), (x, 1.2, -1.4), (x * 0.8, -1.6, -3.0), (x * 0.7, -5.0, -3.2)], 0.45, 6, "dark"), place)
    return shape


def head():
    shape = shell()
    flank = side()
    shape.join(flank).join(flank, scaled(x=-1))
    return shape.join(front()).join(roof()).join(stern()).join(block((-4.6, -3.0, -3.0), (4.6, 5.0, -0.6), "dark"))


def visor(way):
    shape = loft([[(1.1 * way, -1.9, z), (6.5 * way, -1.9, z), (6.7 * way, 1.5, z), (1.3 * way, 1.5, z)] for z in (-0.18, 0.28)], "skin", smooth=False)
    for x in (2.2, 5.4):
        shape.join(block((x * way - 0.35, -2.2, -0.35), (x * way + 0.35, -0.8, 0.5), "skin"))
    return Shape().join(shape, moved(0, -1.9, 0) @ turned(-34, "X") @ moved(0, 1.9, 0))


def neck():
    rows = [(-7.0, 4.6)]
    for i in range(0 if kit.SIMPLE else 6):
        y = -6.6 + i * 2.2
        rows += [(y, 4.7), (y + 0.35, 5.7), (y + 1.35, 5.7), (y + 1.7, 4.7)]
    rows += [(0.0, 5.4), (7.0, 4.6)] if kit.SIMPLE else [(7.0, 4.6)]
    return drum(rows, 24, "ribs")


def chin():
    shape = block((-2.4, -4.3, -2.2), (2.4, 0.8, 4.4), "skin").join(block((-4.3, -4.2, 3.6), (4.3, -1.2, 5.4), "skin"))
    shape.join(lying([(-2.9, 0.0), (-2.9, 1.8), (-2.5, 1.9), (-2.4, 3.1), (-0.7, 3.2), (-0.6, 2.7), (0.6, 2.7), (0.7, 3.2), (2.4, 3.1), (2.5, 1.9), (2.9, 1.8), (2.9, 0.0)], 20), moved(0, -0.2, 0.0))
    for x in (-3.5, 3.5):
        shape.join(block((x - 0.55, -2.6, -1.6), (x + 0.55, 0.6, 4.6), "skin", 0)).join(lying([(-0.9, 0.0), (-0.9, 1.2), (0.9, 1.2), (0.9, 0.0)], 12), moved(x, -0.2, 0.2))
        shape.join(lying([(-0.75, 0.0), (-0.75, 0.9), (0.75, 0.9), (0.75, 0.0)], 10), moved(x, 0.2, 3.9))
    for x in (-1.2, 1.2):
        gun = drum([(-3.6, 0.0), (-3.6, 0.95), (1.0, 0.95), (1.1, 1.1), (2.2, 1.1), (2.3, 0.72), (5.4, 0.70), (5.5, 0.52), (9.2, 0.50), (9.25, 0.68), (10.7, 0.66), (10.8, 0.6), (10.8, 0.32), (10.2, 0.3)], 12)
        shape.join(gun, moved(x, 0, 5.1)).join(disc(10.25, 0.31, 8, "pit"), moved(x, 0, 5.1))
        shape.join(drum([(-1.0, 0.55), (2.6, 0.55), (2.7, 0.36), (4.6, 0.34), (4.6, 0.0)], 8), moved(x * 0.67, 0, 2.7))
        shape.join(pipe([(x * 1.8, -1.0, 4.2), (x * 2.2, 1.6, 2.4), (x * 1.6, 1.9, 0.2), (x * 1.1, 0.4, -2.0)], 0.4, 6, "dark"))
    return shape.join(block((-1.4, -1.6, -3.1), (1.4, 1.6, -1.8), "skin"))


def blaster():
    shape = pipe([(4.6, -2.2, -0.2), (1.2, -1.2, -0.2)], 1.1, 10)
    shape.join(ball((0.9, -1.0, -0.2), (1.1, 1.1, 1.1), "skin", 12, 6))
    for z in (-1.4, 0.8):
        shape.join(drum([(-2.6, 0.0), (-2.6, 0.75), (0.8, 0.75), (0.9, 0.5), (4.0, 0.42), (4.05, 0.6), (5.2, 0.55), (5.2, 0.25), (4.8, 0.2)], 10), moved(-0.1, 0, z))
    shape.join(block((-0.8, -2.4, -2.0), (0.6, 0.6, 1.4), "skin", 0)).join(bar((-0.4, -1.0, -0.3), (-2.4, -1.4, -0.2), 0.8, "skin"))
    plate = [(-4.2, -3.6), (1.6, -3.6), (2.2, -2.6), (2.2, 3.4), (1.4, 4.2), (-4.4, 4.2)]
    return shape.join(Shape().join(slab(plate, 1.7, 2.35, bevel=0.2), scaled(x=-1) @ turned(10, "Z")))


def launcher():
    shape = drum([(-9.9, 0.0), (-9.9, 1.35), (-9.2, 1.5), (-8.8, 1.5), (-8.6, 1.15), (-5.4, 1.15), (-5.3, 1.45), (-3.5, 1.45), (-3.4, 1.35), (-3.4, 0.0)], 16)
    for i in range(6):
        a = math.tau * i / 6
        shape.join(disc(-3.36, 0.3, 8, "pit"), moved(math.cos(a) * 0.85, 0, math.sin(a) * 0.85))
    shape.join(disc(-3.36, 0.3, 8, "pit"))
    whole = Shape().join(shape, moved(15.0, 0, 5.1)).join(pipe([(12.0, -7.4, 5.2), (15.0, -7.4, 5.1)], 1.5, 10))
    return whole.join(block((13.8, -8.6, 3.4), (16.2, -5.8, 4.4), "skin"))


def hip():
    shape = block((-6.6, -14.6, -2.3), (6.6, 7.2, 2.2), "skin").join(block((-4.8, -12.0, 1.9), (4.8, 5.0, 4.4), "skin", 0.5))
    shape.join(kit.upright(drum([(2.0, 5.8), (4.6, 5.8), (5.2, 5.3), (5.2, 4.4)], 22))).join(block((-3.4, 6.8, -1.6), (3.4, 8.6, 1.4), "skin", 0))
    plate = [(-9.1, 0.0), (-7.0, -4.4), (7.0, -4.4), (9.1, 0.0), (7.0, 4.8), (-7.0, 4.8)]
    small = [(x * 0.42, z * 0.55) for x, z in plate]
    place = moved(0, 0, 1.4)
    shape.join(loft([[(x, -15.4, z) for x, z in plate], [(x, -16.8, z) for x, z in plate], [(x * 0.94, -17.3, z * 0.9) for x, z in plate]], "skin", smooth=False), place)
    shape.join(loft([[(x, -17.2, z) for x, z in small], [(x, -18.0, z) for x, z in small], [(x * 0.86, -18.2, z * 0.86) for x, z in small]], "skin", smooth=False), place)
    shape.join(block((-1.1, -18.25, -1.0), (1.1, -17.9, 1.0), "pit"), place)
    for x in (-4.6, 4.6):
        shape.join(block((x - 1.0, -17.7, -0.5), (x + 1.0, -17.2, 0.5), "skin"), place)
    shape.join(block((-5.2, -10.0, -4.0), (5.2, 4.0, -2.2), "skin")).join(block((-3.0, -8.0, -4.8), (3.0, 1.0, -3.8), "skin"))
    for i in range(5):
        shape.join(block((-5.8, -12.4 + i * 0.9, -2.9), (5.8, -11.9 + i * 0.9, -2.2), "skin"))
    for way in (1, -1):
        shape.join(pipe([(5.0 * way, 6.6, 1.2), (6.0 * way, 8.6, 1.8), (7.6 * way, 7.0, 0.8), (7.4 * way, 1.0, 0.2)], 0.5, 6, "dark"))
        shape.join(block((6.4 * way - 0.6, -9.0, -1.3), (6.4 * way + 0.6, 4.0, 1.3), "skin"))
    return shape


def cross():
    shape = lying([(-10.4, 0.0), (-10.4, 2.5), (-8.8, 2.7), (-8.6, 2.1), (-6.4, 2.1), (-6.2, 2.6), (-4.8, 2.6), (-4.6, 2.2), (4.6, 2.2), (4.8, 2.6), (6.2, 2.6), (6.4, 2.1), (8.6, 2.1), (8.8, 2.7), (10.4, 2.5), (10.4, 0.0)], 18)
    whole = Shape().join(shape, moved(0, -2.7, 1.0))
    for x in (-5.5, 0, 5.5):
        whole.join(block((x - 1.0, -0.8, -1.0), (x + 1.0, 0.8, 2.8), "skin", 0))
    return whole


def pod():
    shape = slab([(-3.0, 1.8), (-2.8, -2.6), (3.6, -5.6), (8.6, -5.6), (9.8, -3.4), (9.6, 0.6), (7.6, 1.6), (0.0, 3.4)], -0.6, 2.6)
    shape.join(lying([(-0.4, 0.0), (-0.4, 2.7), (3.2, 2.7), (3.4, 2.2), (3.4, 0.0)], 16))
    shape.join(lying([(2.2, 3.6), (3.6, 3.5), (3.8, 2.6), (6.4, 2.6), (6.4, 0.0)], 20), moved(0, 6.7, -2.4))
    arc = []
    for i in range(9):
        a = math.radians(-62 + 124 * i / 8)
        arc.append((math.cos(a), math.sin(a)))
    rings = [[(x, 6.4 + c * r, -2.4 + s * r * 1.12) for c, s in arc] + [(x, 6.4 + c * (r - 0.55), -2.4 + s * (r - 0.55) * 1.12) for c, s in arc[::-1]] for x, r in ((3.4, 5.0), (3.7, 5.25), (10.3, 5.25), (10.6, 5.0))]
    shape.join(loft(rings, "skin", smooth=True))
    for z in (-5.0, 0.2):
        shape.join(bar((3.8, 7.0, z), (3.8, 10.4, z), 0.9, "skin"))
    shape.join(pipe([(4.4, 8.6, -7.0), (4.4, 7.2, -8.4), (4.4, 5.6, -7.0)], 0.5, 6))
    for y in (1.0, 3.0):
        shape.join(lying([(2.4, 0.5), (2.95, 0.45), (2.95, 0.0)], 8), moved(0, y, -1.6))
    return shape


def thigh(knee):
    knee = Vector(knee)
    long = Vector((0, knee.y, knee.z)).length
    limb = Shape()
    limb.join(slab([(0.0, 3.7), (-4.0, 3.3), (4.0 - long, 2.2), (-long, 2.0), (-long, -2.0), (4.0 - long, -2.2), (-5.0, -3.3), (0.0, -3.6), (2.6, -2.4), (3.4, 0.0), (2.6, 2.6)], -1.7, 1.9))
    limb.join(slab([(-3.0, 2.2), (3.4 - long, 1.2), (3.4 - long, -1.4), (-5.0, -2.2)], 1.6, 2.5, bevel=0.2))
    limb.join(lying([(1.4, 3.5), (2.5, 3.4), (2.7, 2.9), (3.3, 2.8), (3.4, 2.0), (3.0, 1.8), (3.0, 1.1), (4.1, 1.0), (4.1, 0.0)], 22)).join(block((2.8, -0.6, -1.9), (3.7, 0.6, 2.0), "skin", 0))
    limb.join(lying([(2.2, 1.6), (2.9, 1.5), (3.0, 1.0), (2.7, 0.9), (2.7, 0.5), (3.2, 0.4), (3.2, 0.0)], 14), moved(0, -5.9, -0.1))
    for i in range(6):
        for z in (-0.35, 0.35):
            limb.join(block((2.4, -8.6 - i * 0.85, z - 0.16), (2.7, -8.2 - i * 0.85, z + 0.16), "dark"))
    limb.join(block((2.3, -14.0, -1.0), (2.75, -13.2, 1.0), "skin")).join(pipe([(2.5, -4.0, 2.4), (2.5, -14.6, 1.7)], 0.5, 6)).join(pipe([(2.4, -7.6, -1.7), (2.4, -14.6, -1.5)], 0.4, 6))
    for y in (-6.5, -9.5, -12.5):
        limb.join(block((1.9, y - 0.25, 1.2), (2.95, y + 0.25, 2.7), "skin"))
    limb.join(block((-1.2, -11.6, 2.4), (1.2, -5.0, 3.9), "skin", 0.4)).join(block((-0.8, -15.0, 1.9), (0.8, -12.4, 2.9), "skin", 0.3))
    shape = Shape().join(limb, between((0, 0, 0), (0, -knee.y, -knee.z)) @ scaled(x=1.4))
    wheel = lying([(-1.9, 0.0), (-1.9, 3.1), (-1.6, 3.6), (1.9, 3.6), (2.2, 3.3), (2.2, 2.5), (1.95, 2.35), (1.95, 1.3), (2.35, 1.2), (2.35, 0.0)], 22)
    for i in range(6):
        a = math.radians(60 * i + 20)
        wheel.join(lying([(1.9, 0.33), (2.3, 0.28), (2.3, 0.0)], 6), moved(0, math.cos(a) * 1.85, math.sin(a) * 1.85))
    return shape.join(wheel, moved(knee.x + 0.4, knee.y, knee.z) @ scaled(x=1.3))


def shin(ankle):
    ankle = Vector(ankle)
    long = ankle.length
    limb = Shape()

    def at(outline, inner, outer, bevel=0.2):
        limb.join(slab([(y * 1.32, -z) for y, z in outline], inner, outer, bevel=bevel))

    limb.join(lying([(-1.5, 0.0), (-1.5, 2.5), (1.5, 2.5), (1.5, 0.0)], 16))
    at([(-2.2, 0.0), (2.0, 0.0), (2.4, 3.6), (2.2, 13.4), (1.5, 14.6), (-1.7, 14.6), (-2.3, 13.0)], -1.55, 1.55)
    at([(-1.4, 13.0), (1.4, 13.0), (1.5, long - 2.0), (0.9, long + 1.2), (-0.9, long + 1.2), (-1.4, long - 2.0)], -1.2, 1.2)
    at([(-1.2, 3.6), (1.2, 3.6), (1.2, 12.4), (-1.2, 12.4)], 1.4, 2.0)
    at([(-0.7, 15.6), (0.9, 15.6), (0.9, 23.4), (-0.7, 23.4)], 1.0, 1.7)
    for z in (4.4, 12.4, 20.6):
        wide = 3.25 if z < 13 else 2.15
        limb.join(block((-1.75, -wide, -z - 0.45), (1.75, wide, -z + 0.45), "skin"))
    for y, z in ((-2.5, 3.4), (-2.6, 6.2)):
        limb.join(lying([(-0.9, 0.0), (-0.9, 0.85), (0.9, 0.85), (0.9, 0.0)], 10), moved(0, y, -z))
    limb.join(drum([(-1.4, 0.0), (-1.4, 0.55), (0.0, 0.55), (0.0, 0.0)], 8), moved(0, -2.6, -6.2)).join(lying([(1.2, 0.75), (1.9, 0.7), (1.9, 0.0)], 10), moved(0, 0.2, -15.2))
    limb.join(pipe([(0.4, -3.3, -7.0), (0.6, -4.1, -10.0), (0.6, -4.3, -14.0), (0.5, -3.8, -18.4), (0.2, -2.4, -20.4), (0.2, -1.2, -21.2)], 0.45, 6, "dark"))
    limb.join(lying([(-1.75, 0.0), (-1.75, 1.7), (1.75, 1.7), (1.75, 0.0)], 14), moved(0, 0, -long))
    limb.join(lying([(1.7, 0.8), (2.15, 0.7), (2.15, 0.0)], 8), moved(0, 0, -long))
    return Shape().join(limb, between((0, 0, 0), ankle, (0, 1, 0)) @ turned(90, "X") @ scaled(x=1.55))


def ankle(hock):
    hock = Vector(hock)
    shape = Shape()
    for x in (-1.75, 0.95):
        shape.join(slab([(-5.4, 7.6), (-4.6, 8.7), (-3.2, 8.2), (1.6, 0.6), (1.4, -1.2), (-0.2, -1.7), (-1.6, -0.6)], x, x + 0.8, bevel=0.12))
    shape.join(lying([(-2.0, 0.0), (-2.0, 1.1), (2.0, 1.1), (2.0, 0.0)], 12), moved(0, -4.1, 7.4)).join(lying([(-2.2, 0.0), (-2.2, 1.0), (2.2, 1.0), (2.2, 0.0)], 12))
    way = Vector((0, hock.y, hock.z))
    limb = slab([(-0.4, 1.6), (4.0, 1.8), (way.length, 1.3), (way.length, -1.3), (4.0, -1.6), (-0.4, -1.5)], -1.05, 1.05)
    limb.join(slab([(2.4, 0.9), (way.length - 2.4, 0.7), (way.length - 2.4, -0.7), (2.4, -0.9)], 0.9, 1.45, bevel=0.12))
    limb.join(pipe([(-0.6, 1.4, 1.9), (-0.6, way.length - 2.6, 1.7)], 0.5, 6))
    for y in (3.0, 9.6):
        limb.join(block((-1.4, y - 0.35, -1.9), (1.4, y + 0.35, 2.1), "skin"))
    shape.join(limb, between((0, 0, 0), way) @ scaled(x=1.35, z=1.3))
    return shape.join(lying([(-1.7, 0.0), (-1.7, 1.45), (1.7, 1.45), (1.7, 0.0)], 14), moved(0, hock.y, hock.z))


def heel():
    shape = Shape()
    for x in (-2.1, 1.3):
        shape.join(slab([(-4.4, -5.2), (-4.6, -1.0), (-3.6, 1.9), (-1.6, 2.6), (-0.4, 1.4), (-0.4, -5.2)], x, x + 0.85, bevel=0.15))
    shape.join(block((-1.5, -4.2, -5.2), (1.5, -1.2, -0.6), "skin"))
    return shape.join(lying([(-2.4, 0.0), (-2.4, 0.95), (2.4, 0.95), (2.4, 0.0)], 12), moved(0, -2.4, 0.9))


def foot():
    shape = Shape()
    around = 28
    rows = []
    for t, high in ((1.0, -2.4), (1.0, -1.7), (0.985, -0.6), (0.93, 0.8), (0.82, 2.0), (0.64, 3.0), (0.42, 3.6), (0.2, 3.85)):
        rows.append([(math.cos(math.tau * i / around) * 6.9 * t, 2.2 + math.sin(math.tau * i / around) * (6.6 if math.sin(math.tau * i / around) < 0 else 7.6) * t, high) for i in range(around)])
    shape.join(loft(rows, "skin", smooth=True))
    cowl = [[(-w, y, low), (w, y, low), (w * 0.92, y, high - 0.7), (w * 0.6, y, high), (-w * 0.6, y, high), (-w * 0.92, y, high - 0.7)] for y, w, low, high in ((3.4, 3.4, 1.0, 4.5), (6.6, 4.4, -0.6, 4.3), (9.6, 4.7, -1.6, 3.0), (11.6, 4.2, -1.9, 1.5))]
    shape.join(loft(cowl, "skin", smooth=False))
    for x in (-1.9, 1.9):
        shape.join(loft([[(x - w, y, low), (x + w, y, low), (x + w, y, high), (x - w, y, high)] for y, w, low, high in ((10.6, 0.75, -2.3, 0.2), (13.0, 0.7, -2.4, -0.4), (14.6, 0.35, -2.4, -1.6))], "skin", smooth=False))
    shape.join(lying([(-2.9, 0.0), (-2.9, 0.75), (2.9, 0.75), (2.9, 0.0)], 10), moved(0, 11.9, -0.9))
    for way in (1, -1):
        shape.join(block((5.7 * way - 0.6, 0.2, -1.4), (5.7 * way + 0.6, 1.2, 1.2), "skin")).join(block((5.7 * way - 0.6, 2.4, -1.4), (5.7 * way + 0.6, 3.4, 1.2), "skin"))
        shape.join(bar((2.6 * way, -1.0, 3.5), (3.3 * way, 7.4, 3.4), 0.6, "skin"))
    return shape.join(kit.upright(drum([(2.0, 2.6), (4.0, 2.5), (4.4, 2.1), (4.4, 0.0)], 16)))


def shapes():
    parts = {"hip": hip(), "neck": neck(), "head": head(), "visor_l": visor(-1), "visor_r": visor(1), "chin": chin(), "blaster": blaster(), "launcher": launcher(), "bar": cross()}
    for name in ("r", "l"):
        mirror = scaled(x=1 if name == "r" else -1)
        for part, made in (("pod", pod()), ("thigh", thigh(KNEES[name])), ("shin", shin(ANKLES[name])), ("ankle", ankle(HOCKS[name])), ("heel", heel()), ("foot", foot())):
            parts[f"{part}_{name}"] = Shape().join(made, mirror)
    out = {}
    for i, (name, shape) in enumerate(parts.items()):
        wrapped(shape, "ribs", ((-7.0, 7.0), (-7.0, 7.0)))
        skinned(shape, (i % 5 - 2, 14 if name.startswith("shin") else i % 3 - 1))
        out[name] = tidy(Shape().join(kit.sheet_uv(shape, SHEETS), AROUND))
    return out


def materials(folder):
    made = {name: kit.painted(name, folder, 40) for name in PAINTED}
    made.update(gap=kit.plain("gap", (0.05, 0.05, 0.05), 0.8), pit=kit.plain("pit", (0.012, 0.012, 0.013), 0.7), dark=kit.plain("dark", (0.075, 0.075, 0.075), 0.6))
    return made


def assemble(folder, opened=0):
    return stand(assembled(shapes(), materials(folder)), NODES, "atst")
