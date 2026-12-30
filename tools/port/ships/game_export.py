import importlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

import compare_export
import compare_page
import game_pack
import studio

RAYS = 24
REACH = 0.12
SPLITS = 8
COVER = 0.25
ALIKE = 0.95


def tree_of(things):
    places, faces = [], []
    for thing in things:
        start = len(places)
        places.extend(thing.matrix_world @ v.co for v in thing.data.vertices)
        faces.extend([start + i for i in t.vertices] for t in thing.data.loop_triangles)
    return BVHTree.FromPolygons(places, faces)


def large_faces(rows):
    corners = rows["place"].reshape(-1, 3, 3)
    reach = float(np.ptp(rows["place"], axis=0).max()) * REACH
    return np.linalg.norm(corners - np.roll(corners, 1, 1), axis=2).max(1) > reach


def even(rows, seen, shown=1.0):
    corners, large = rows["place"].reshape(-1, 3, 3).astype(float), large_faces(rows)
    out = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    size = np.linalg.norm(out, axis=1)
    out /= np.maximum(size, 1e-9)[:, None]
    group, edges = list(range(len(corners))), {}

    def first(face):
        while group[face] != face:
            face = group[face]
        return face

    for face in np.flatnonzero(large):
        spots = [tuple(spot) for spot in np.rint(corners[face] * 1000).astype(int)]
        for edge in zip(spots, spots[1:] + spots[:1]):
            for other in edges.setdefault(tuple(sorted(edge)), []):
                if out[face] @ out[other] > ALIKE:
                    group[first(face)] = first(other)
            edges[tuple(sorted(edge))].append(face)
    group = np.array([first(face) for face in range(len(corners))])
    faces, weight = seen.reshape(-1, 3).copy(), size * large * shown
    mean = np.bincount(group, faces.mean(1) * weight) / np.maximum(np.bincount(group, weight), 1e-9)
    faces[large] = mean[group[large]][:, None]
    return faces.reshape(-1)


def spread(rows):
    spots = np.array([(i + s, j + s) for s in (1 / 3, 2 / 3) for i in range(SPLITS) for j in range(SPLITS) if i + j + 2 * s < SPLITS]) / SPLITS
    weights = np.column_stack([1 - spots.sum(1), spots])
    out = np.repeat(rows[::3], len(weights))
    out["place"] = np.einsum("sc,fcx->fsx", weights, rows["place"].reshape(-1, 3, 3)).reshape(-1, 3)
    return out


def clear(rows, things):
    tree, reach = tree_of(things), float(np.ptp(rows["place"], axis=0).max()) * REACH * COVER
    ways = [Vector(way).normalized() for way in rows["way"][:, :3].astype(float)]
    return np.array([tree.ray_cast(Vector(spot) + way * 0.02, way, reach)[3] is None for spot, way in zip(rows["place"].astype(float), ways)])


def shades(rows, things):
    seen, large = openness(rows, things), large_faces(rows)
    shown = np.ones(len(large))
    if large.any():
        spots = spread(rows[np.repeat(large, 3)])
        many, bare = (made(spots, things).reshape(large.sum(), -1) for made in (openness, clear))
        count = bare.sum(1)
        mean = np.where(count > 0, (many * bare).sum(1) / np.maximum(count, 1), many.mean(1))
        seen.reshape(-1, 3)[large] = mean[:, None]
        shown[large] = np.maximum(count / many.shape[1], 1e-3)
    return even(rows, seen, shown)


def openness(rows, things):
    tree = tree_of(things)
    points = np.concatenate([rows["place"], rows["way"][:, :3] / 127.0], 1).astype(np.float32)
    unique, order = np.unique(points, axis=0, return_inverse=True)
    reach = float(np.ptp(rows["place"], axis=0).max()) * REACH
    ways = [Vector(d) for d in game_pack.directions(RAYS)]
    seen = np.ones(len(unique), np.float32)
    for number, row in enumerate(unique):
        out = Vector(row[3:])
        if out.length < 0.5:
            continue
        out.normalize()
        start = Vector(row[:3]) + out * 0.02
        turn = Vector((0, 0, 1)).rotation_difference(out)
        near = 0.0
        for way in ways:
            distance = tree.ray_cast(start, turn @ way, reach)[3]
            near += 0 if distance is None else 1 - distance / reach
        seen[number] = 1 - near / RAYS
    return seen[order.reshape(-1)]


def posed(rows, pose):
    out, turn = rows.copy(), np.array(pose)
    out["place"] = rows["place"] @ turn[:3, :3].T + turn[:3, 3]
    ways = rows["way"][:, :3] @ turn[:3, :3].T
    out["way"][:, :3] = np.rint(ways / np.maximum(np.linalg.norm(ways, axis=1), 1e-6)[:, None] * 127)
    return out


def gathered_parts(things, walks):
    parts, arrays = {}, {}
    for name, thing in things.items():
        pose = thing.matrix_world.copy()
        if walks:
            thing.matrix_world = Matrix()
        info, rows = compare_export.gathered([thing], compare_page.ROOT)
        thing.matrix_world = pose
        parts[name] = dict(materials=info["materials"], groups=info["groups"])
        if walks:
            parts[name]["pose"] = [list(row) for row in pose[:3]]
        arrays[name] = rows
        if walks:
            here = posed(rows, pose)
            arrays[name + "_open"] = shades(here, things.values())
        else:
            arrays[name + "_open"] = openness(rows, things.values())
    return parts, arrays


def level(model, things):
    if not hasattr(model, "NODES"):
        for thing in things.values():
            thing.rotation_euler = (0, 0, 0)
    bpy.context.view_layer.update()


def save(name, model, things):
    game_pack.PARTS.mkdir(parents=True, exist_ok=True)
    parts, arrays = gathered_parts(things, hasattr(model, "NODES"))
    np.savez(game_pack.PARTS / f"{name}.npz", **arrays)
    (game_pack.PARTS / f"{name}.json").write_text(json.dumps(parts))
    print("saved", name, {part: len(arrays[part]) // 3 for part in parts}, flush=True)


def main():
    for ship in sys.argv[sys.argv.index("--") + 1:] or compare_page.SHIPS:
        model = importlib.import_module(ship)
        studio.clear()
        things = model.assemble(compare_page.ROOT / "build/ships/paint" / ship)
        level(model, things)
        save(ship, model, things)


if __name__ == "__main__":
    main()
