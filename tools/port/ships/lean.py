import contextlib
import functools
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

import kit
from kit import Shape, moved, turned
from shuttle import both

WAYS, LIFT, FAR = 80, 0.002, 200.0
FOOT = 8.79
SPOTS = ((1 / 3, 1 / 3, 1 / 3), (0.9, 0.05, 0.05), (0.05, 0.9, 0.05), (0.05, 0.05, 0.9), (0.48, 0.48, 0.04), (0.04, 0.48, 0.48), (0.48, 0.04, 0.48))
SHIPS = ("gunturret", "misturret", "shuttle", "atpt", "generator")
VIEWS, GRID, STEP = 60, 90, 0.03
ALONE = ("wreck",)
TILTS, TURN = (0, 15, 30, 45), 45
GUNS, STILL = ("mount", "barrels", "launchers"), ("base",)


@contextlib.contextmanager
def leaner():
    kit.LEAN = True
    try:
        yield
    finally:
        kit.LEAN = False


def ways():
    out = []
    for i in range(WAYS):
        z = 1 - (2 * i + 1) / WAYS
        flat = math.sqrt(1 - z * z)
        out.append(Vector((flat * math.cos(i * 2.399963), flat * math.sin(i * 2.399963), z)))
    return out


def underground(spot, way, ground):
    if not ground or way.z >= 0:
        return False
    there = spot + way * (max(spot.z, 0) / -way.z)
    return max(abs(there.x), abs(there.y)) < ground


def spots_on(corners, step):
    many = min(int(max((a - b).length for a, b in zip(corners, corners[1:] + corners[:1])) / step), 10)
    inner = [((i + 1 / 3) / many, (j + 1 / 3) / many) for i in range(many) for j in range(many - i)] if many > 2 else []
    return SPOTS + tuple((1 - u - v, u, v) for u, v in inner)


def shows(corners, tree, looks, step, ground):
    a, *rest = corners
    for b, c in zip(rest, rest[1:]):
        out = (b - a).cross(c - a)
        if out.length < 1e-9:
            continue
        out.normalize()
        for u, v, w in spots_on([a, b, c], step):
            spot = a * u + b * v + c * w + out * LIFT
            for look in looks:
                if look.dot(out) > 0.02 and not underground(spot, look, ground) and tree.ray_cast(spot, look, FAR)[3] is None:
                    return True
    return False


def struck(tree, looks, corners, ground):
    middle = sum((Vector(f(c[k] for c in corners) for k in range(3)) for f in (min, max)), Vector()) / 2
    reach = max((c - middle).length for c in corners)
    found = set()
    for look in looks[::max(len(looks) // VIEWS, 1)]:
        side = look.cross(Vector((0.31, 0.17, 0.93))).normalized()
        up = side.cross(look)
        for i in range(GRID):
            for j in range(GRID):
                start = middle + look * reach * 1.1 + (side * (2 * i / (GRID - 1) - 1) + up * (2 * j / (GRID - 1) - 1)) * reach
                spot, out, face, _ = tree.ray_cast(start, -look, reach * 2.3)
                if face is not None and out.dot(look) > 0.02 and not underground(spot, look, ground) and tree.ray_cast(spot + out * LIFT, look, FAR)[3] is None:
                    found.add(face)
    return found


def seen(shapes, poses, ground=FOOT):
    looks = ways()
    whole = [c for shape in shapes.values() for c in shape.corners]
    step = max(max(c[k] for c in whole) - min(c[k] for c in whole) for k in range(3)) * STEP
    kept = {name: set() for name in shapes}
    for pose in poses:
        placed = {name: [pose[name] @ c for c in shape.corners] if name in pose else shape.corners for name, shape in shapes.items()}
        places, faces, owners = [], [], []
        for name, shape in shapes.items():
            start = len(places)
            places += placed[name]
            for i, face in enumerate(shape.faces):
                found = triangles([placed[name][v] for v in face[0]])
                faces += [[start + face[0][k] for k in three] for three in found]
                owners += [(name, i)] * len(found)
        tree = BVHTree.FromPolygons(places, faces)
        for name, i in {owners[face] for face in struck(tree, looks, places, ground)}:
            kept[name].add(i)
        for name, shape in shapes.items():
            for i, face in enumerate(shape.faces):
                if i in kept[name]:
                    continue
                corners = [placed[name][v] for v in face[0]]
                if any(shows([corners[k] for k in three], tree, looks, step, ground) for three in triangles(corners)):
                    kept[name].add(i)
    out = {}
    for name, shape in shapes.items():
        out[name] = Shape()
        out[name].corners = shape.corners
        out[name].faces = [face for i, face in enumerate(shape.faces) if i in kept[name]]
    return out


def triangles(corners):
    if len(corners) < 5:
        return [(0, i, i + 1) for i in range(1, len(corners) - 1)]
    from mathutils.geometry import tessellate_polygon
    way = sum(((b - corners[0]).cross(c - corners[0]) for b, c in zip(corners[1:], corners[2:])), Vector())
    found = []
    for a, b, c in tessellate_polygon([corners]):
        flipped = (corners[b] - corners[a]).cross(corners[c] - corners[a]).dot(way) < 0
        found.append((a, c, b) if flipped else (a, b, c))
    return found


def area(corners):
    return sum(((b - corners[0]).cross(c - corners[0]) for b, c in zip(corners[1:], corners[2:])), Vector()).length / 2


def poses_of(model, shapes):
    y, z = model.PIVOT
    moving = [name for name in shapes if name not in STILL]
    out = []
    for angle in TILTS:
        tilt = moved(0, y, z) @ turned(-angle, "X") @ moved(0, -y, -z)
        out.append({name: tilt for name in moving if name in GUNS})
    whole = turned(TURN, "Z")
    return out + [{name: whole for name in moving}]


def whole(model):
    with leaner():
        return model.shapes()


def shading(model):
    made = whole(model)
    if hasattr(model, "rails"):
        made["head"].join(both(model.rails()))
    return made


def shapes(model):
    return dict(pruned(model, kit.SIMPLE))


@functools.cache
def pruned(model, simple):
    made = whole(model)
    if not hasattr(model, "PIVOT"):
        return {name: seen({name: shape}, [{}], getattr(model, "GROUND", 0))[name] for name, shape in made.items()}
    alone = {name: made.pop(name) for name in ALONE if name in made}
    out = seen(made, poses_of(model, made))
    for name, shape in alone.items():
        out.update(seen({name: shape}, [{}]))
    return out


def welded(things, sharp=41.0):
    for thing in things.values():
        mesh = bmesh.new()
        mesh.from_mesh(thing.data)
        bmesh.ops.remove_doubles(mesh, verts=mesh.verts, dist=1e-4)
        mesh.to_mesh(thing.data)
        mesh.free()
        thing.data.set_sharp_from_angle(angle=math.radians(sharp))


def built(model, folder):
    return model.assemble(folder, made=shapes(model)), model.assemble(folder, made=shading(model))
