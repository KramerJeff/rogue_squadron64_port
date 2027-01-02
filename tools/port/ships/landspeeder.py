import math
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import bmesh
import bpy
from mathutils import Vector

import kit
import skin
import slim
from kit import Shape, bar, block, lathe, loft, moved, turned

NOSE, TAIL, WIDE = 5.0, -5.0, 2.0
ROUND = 2.3
RINGS = ((0.0, 0.52, 0.0), (0.16, 0.17, 0.05), (0.38, 0.02, 0.16), (0.72, 0.0, 0.20), (0.96, 0.03, 0.60), (1.12, 0.08, 1.0), (1.28, 0.33, 0.90), (1.42, 1.02, 0.2))
WING = 1.0
BOX, FRAME = ((0.17, 1.27), (0.17, 1.17)), 0.085
SIDE_ENGINE, TOP_ENGINE = (3.28, -2.62, 0.93), (0.0, -4.08, 2.50)
SIDES, FLAT = 10, 5
PANE = (16, 4)
GLASS = (-0.55, 1.36, (1.47, 1.86, 0.99))


def smooth(t, a, b):
    t = min(1, max(0, (t - a) / (b - a)))
    return t * t * (3 - 2 * t)


def outline(inset, wing):
    points = []
    for i in range(5):
        t = math.pi / 2 * i / 5
        points.append((math.sin(t) ** 0.86 * (WIDE - inset), NOSE - ROUND + math.cos(t) ** 0.86 * (ROUND - inset * 0.9)))
    for y in (1.2, -1.7, -2.15, -2.6, -4.05, TAIL):
        reach = (WIDE - inset) - 0.5 * smooth(-y, 3.7, 5.0) + WING * wing * smooth(-y, 1.6, 2.7) * (1 - smooth(-y, 4.0, 5.0))
        points.append((reach, y))
    return points


def hull():
    rings = []
    for z, inset, wing in RINGS:
        half = outline(inset, wing)
        ring = half + [(0.0, TAIL)] + [(-x, y) for x, y in half[:0:-1]]
        rings.append([(x, y - 0.17 * z * smooth(-y, 3.9, 5.0), z + (0.10 * smooth(y, 3.2, 5.0) if z < 0.3 else -0.10 * smooth(y, 1.5, 5.0) if z > 1 else 0)) for x, y in ring])
    return loft(rings, "paint")


def oval(y, long, wide, low, high, material, sides=16, power=0.8):
    ring = []
    for i in range(sides):
        t = math.tau * i / sides
        c, s = math.cos(t), math.sin(t)
        ring.append((math.copysign(abs(s) ** power, s) * wide, y + math.copysign(abs(c) ** power, c) * long))
    return loft([[(x * 0.93, yy, low) for x, yy in ring], [(x, yy, high) for x, yy in ring]], material)


def scoop(side, y0, y1, z0, z1, deep):
    c = 0.14
    ring = [(y0, z0 + c), (y0 + c, z0), (y1 - c, z0), (y1, z0 + c), (y1, z1 - c), (y1 - c, z1), (y0 + c, z1), (y0, z1 - c)]
    return loft([[(side * deep, y, z) for y, z in ring], [(side * 3.4, y, z) for y, z in ring]], "scoop", smooth=False)


def spun(profile, sides, material, smooth=True):
    return lathe(profile[::-1], sides, material, smooth=smooth)


def engine(place, bare=False):
    shape = spun([(-0.34, 0.0), (-0.30, 0.30)], SIDES, "dark")
    shape.join(spun([(-0.30, 0.30), (0.0, 0.36)], SIDES, "intake", smooth=True))
    shape.join(spun([(0.0, 0.36), (0.0, 0.415), (-0.34, 0.47)], SIDES, "lip"))
    if bare:
        shape.join(spun([(-0.34, 0.47), (-0.50, 0.475), (-0.50, 0.36)], SIDES, "cowl"))
        shape.join(spun([(-0.50, 0.37), (-1.95, 0.35)], 10, "pipes"))
        for i in range(5):
            a = math.tau * (i + 0.5) / 5
            shape.join(bar((math.cos(a) * 0.43, -0.50, math.sin(a) * 0.43), (math.cos(a) * 0.40, -1.98, math.sin(a) * 0.40), 0.085, "metal"))
        shape.join(spun([(-1.95, 0.35), (-1.95, 0.425), (-2.14, 0.395)], SIDES, "cowl"))
    else:
        shape.join(spun([(-0.34, 0.47), (-0.95, 0.53), (-1.60, 0.50), (-2.14, 0.42)], SIDES, "cowl"))
    shape.join(spun([(-2.14, 0.42 if not bare else 0.395), (-2.16, 0.36), (-2.38, 0.34), (-2.38, 0.275), (-2.26, 0.21), (-2.68, 0.13), (-2.68, 0.0)], SIDES, "burnt"))
    return Shape().join(shape, moved(*place))


def tail(z):
    return TAIL - 0.17 * z


FIN = ((0.06, -5.10, -4.80, 0.10), (0.60, -5.24, -4.80, 0.12), (1.16, -5.38, -4.50, 0.14), (1.50, -5.50, -4.02, 0.15), (1.86, -5.66, -4.22, 0.12), (2.25, -5.90, -4.50, 0.11))


def strut():
    rings = []
    for z, back, front, thick in FIN:
        rings.append([(0, back, z), (thick, back + 0.16, z), (thick, front - 0.16, z), (0, front, z), (-thick, front - 0.16, z), (-thick, back + 0.16, z)])
    return loft(rings, "paint")


def frame(side):
    (x0, x1), (z0, z1) = BOX
    rings = []
    for out, back in ((0.055, 0.03), (0.035, -0.05), (-FRAME * 0.6, -0.05), (-FRAME * 0.6, 0.10)):
        ring = [(x0 - min(out, 0.03), z0 - out), (x1 + out, z0 - out), (x1 + out, z1 + out), (x0 - min(out, 0.03), z1 + out)]
        rings.append([(side * x, tail(z) + back, z) for x, z in ring][::side])
    corners = [c for ring in rings for c in ring]
    faces = [(4 * r + i, 4 * r + (i + 1) % 4, 4 * r + 4 + (i + 1) % 4, 4 * r + 4 + i) for r in range(3) for i in range(4)]
    return Shape().add(corners, faces, "frame", False)


def works(x):
    shape = block((x - 0.34, -4.98, 0.56), (x + 0.10, -4.66, 0.80), "works")
    shape.join(block((x - 0.28, -4.94, 0.80), (x + 0.20, -4.70, 0.94), "works", top=0.8))
    drum = lathe([(0.0, 0.0), (0.0, 0.15), (0.36, 0.15)][::-1], 8, "works")
    return shape.join(Shape().join(drum, moved(x + 0.24, -5.04, 0.72)))


def seat(x):
    shape = block((x - 0.52, -2.25, 0.60), (x + 0.52, -0.95, 0.86), "seat", cut=0.06)
    back = [[(x + sx * 0.50 * k, y, z) for sx, y in ((-1, y0), (1, y0), (1, y1), (-1, y1))] for k, y0, y1, z in
            ((1.0, -2.45, -2.13, 0.60), (1.0, -2.66, -2.34, 1.45), (0.82, -2.70, -2.44, 1.84))]
    return shape.join(loft(back, "seat", smooth=False))


def wheel():
    shape, centre, tilt = Shape(), Vector((0.66, -0.02, 1.33)), turned(68, "X")
    ring = []
    for i in range(8):
        a = math.tau * i / 8
        ring.append([(math.cos(a) * r, math.sin(a) * r, z) for r, z in ((0.27, 0.03), (0.33, 0.0), (0.27, -0.03))])
    corners = [c for r in ring for c in r]
    faces = [(3 * i + k, 3 * ((i + 1) % 8) + k, 3 * ((i + 1) % 8) + (k + 1) % 3, 3 * i + (k + 1) % 3) for i in range(8) for k in range(3)]
    shape.add(corners, faces, "black")
    shape.join(block((-0.28, -0.04, -0.02), (0.28, 0.04, 0.02), "black")).join(block((-0.09, -0.09, -0.35), (0.09, 0.09, 0.03), "black"))
    return Shape().join(shape, moved(*centre) @ tilt)


def inside():
    shape = seat(-0.64).join(seat(0.64)).join(wheel())
    shape.join(block((-0.12, -2.1, 0.60), (0.12, 0.3, 1.02), "metal"))
    shape.join(block((-1.18, 0.10, 0.80), (1.18, 0.72, 1.30), "dash", cut=0.08))
    return shape


def fittings():
    shape = block((-1.25, 1.52, 1.34), (-0.35, 1.98, 1.455), "patch")
    shape.join(block((0.50, 2.56, 1.50), (1.06, 2.66, 1.56), "red")).join(block((0.74, 2.58, 1.28), (0.82, 2.64, 1.52), "red"))
    for side in (-1, 1):
        shape.join(frame(side)).join(works(side * 0.72))
    return shape


def windshield():
    middle, base, reach = GLASS
    mesh, grid = bmesh.new(), []
    wide, high = PANE
    for r in range(high + 1):
        t = math.pi / 2 * r / high
        grid.append([mesh.verts.new((math.cos(t) * math.sin(a) * reach[0], middle + math.cos(t) * math.cos(a) * reach[1], base + math.sin(t) * reach[2]))
                     for a in (math.tau * i / wide for i in range(wide))] if r < high else [mesh.verts.new((0, middle, base + reach[2]))])
    for r in range(high - 1):
        for i in range(wide):
            mesh.faces.new((grid[r][i], grid[r][(i + 1) % wide], grid[r + 1][(i + 1) % wide], grid[r + 1][i]))
    for i in range(wide):
        mesh.faces.new((grid[high - 1][i], grid[high - 1][(i + 1) % wide], grid[high][0]))
    bmesh.ops.bisect_plane(mesh, geom=mesh.verts[:] + mesh.edges[:] + mesh.faces[:], plane_co=(0, -1.25, base), plane_no=(0, -1, 0.62), clear_outer=True)
    for face in mesh.faces:
        face.smooth = True
    mesh.normal_update()
    data = bpy.data.meshes.new("glass")
    mesh.to_mesh(data)
    data.uv_layers.new(name="uv")
    data.materials.append(kit.plain("glass", (0.62, 0.68, 0.70), 0.12, clear=0.16, coat=1.0))
    thing = bpy.data.objects.new("glass", data)
    bpy.context.collection.objects.link(thing)
    return thing


NAMES = ("paint", "scoop", "tub", "vent", "dark", "intake", "lip", "cowl", "pipes", "metal", "burnt", "seat", "black", "dash", "patch", "red", "frame", "works")


def body():
    thing = skin.solid("hull", hull(), NAMES)
    skin.cut(thing, oval(-0.98, 2.16, 1.43, 0.58, 1.9, "tub"), NAMES)
    for side in (-1, 1):
        skin.cut(thing, scoop(side, -2.17, -0.56, 0.42, 0.88, 1.50), NAMES)
        skin.cut(thing, scoop(side, -2.72, -2.34, 0.46, 0.84, 1.70), NAMES)
        skin.cut(thing, block((min(side * BOX[0][0], side * BOX[0][1]), -5.6, BOX[1][0]), (max(side * BOX[0][0], side * BOX[0][1]), -4.66, BOX[1][1]), "vent"), NAMES)
    rest = Shape().join(engine(SIDE_ENGINE)).join(engine((-SIDE_ENGINE[0], *SIDE_ENGINE[1:]), True)).join(engine(TOP_ENGINE)).join(strut()).join(inside()).join(fittings())
    return skin.together("landspeeder", [thing, skin.solid("rest", rest, NAMES)])


def assemble(folder, size=1024):
    import landspeeder_paint
    thing, = slim.slim([body()], FLAT)
    skin.unwrap(thing)
    skin.painted(thing, folder, "landspeeder", size, 0.9, landspeeder_paint.paint)
    return {"landspeeder": thing, "glass": windshield()}
