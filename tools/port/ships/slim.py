import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

WAYS = [Vector((math.cos(i * 2.399963) * math.sqrt(1 - h * h), math.sin(i * 2.399963) * math.sqrt(1 - h * h), h)) for i, h in ((i, 1 - (2 * i + 1) / 240) for i in range(240))]
SPOTS = [(a / 5, b / 5, (5 - a - b) / 5) for a in range(6) for b in range(6 - a)]


def hidden(things):
    corners, faces, owners = [], [], []
    for k, thing in enumerate(things):
        start, mesh = len(corners), thing.data
        mesh.calc_loop_triangles()
        corners += [v.co.copy() for v in mesh.vertices]
        faces += [[start + i for i in f.vertices] for f in mesh.loop_triangles]
        owners += [(k, f.polygon_index) for f in mesh.loop_triangles]
    size = max(max(c[i] for c in corners) - min(c[i] for c in corners) for i in range(3))
    tree = BVHTree.FromPolygons(corners, faces)
    seen = set()
    for face, owner in zip(faces, owners):
        if owner in seen:
            continue
        a, b, c = (corners[i] for i in face)
        way = (b - a).cross(c - a).normalized()
        middle = (a + b + c) / 3
        rays = [w for w in WAYS if w.dot(way) > 0.01]
        for s, t, u in SPOTS:
            spot = middle + ((a * s + b * t + c * u) - middle) * 0.98 + way * size * 1e-5
            if any(tree.ray_cast(spot, w)[0] is None for w in rays):
                seen.add(owner)
                break
    return [[f.index for f in thing.data.polygons if (k, f.index) not in seen] for k, thing in enumerate(things)]


def without(thing, faces):
    mesh = bmesh.new()
    mesh.from_mesh(thing.data)
    mesh.faces.ensure_lookup_table()
    bmesh.ops.delete(mesh, geom=[mesh.faces[i] for i in faces], context="FACES")
    mesh.to_mesh(thing.data)
    mesh.free()


def flattened(thing, degrees):
    mesh = bmesh.new()
    mesh.from_mesh(thing.data)
    bmesh.ops.dissolve_limit(mesh, angle_limit=math.radians(degrees), verts=mesh.verts, edges=mesh.edges, delimit={"MATERIAL", "SHARP"})
    bmesh.ops.triangulate(mesh, faces=mesh.faces)
    bmesh.ops.dissolve_degenerate(mesh, dist=1e-5, edges=mesh.edges)
    mesh.to_mesh(thing.data)
    mesh.free()


def slim(things, degrees=0):
    for thing, faces in zip(things, hidden(things)):
        without(thing, faces)
        if degrees:
            flattened(thing, degrees)
    return things
