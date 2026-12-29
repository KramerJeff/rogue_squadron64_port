import importlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

import compare_export
import compare_page
import game_pack
import studio

RAYS = 24
REACH = 0.12


def tree_of(things):
    places, faces = [], []
    for thing in things:
        start = len(places)
        places.extend(thing.matrix_world @ v.co for v in thing.data.vertices)
        faces.extend([start + i for i in t.vertices] for t in thing.data.loop_triangles)
    return BVHTree.FromPolygons(places, faces)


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


def main():
    out = game_pack.PARTS
    out.mkdir(parents=True, exist_ok=True)
    for ship in sys.argv[sys.argv.index("--") + 1:] or compare_page.SHIPS:
        model = importlib.import_module(ship)
        studio.clear()
        things = model.assemble(compare_page.ROOT / "build/ships/paint" / ship)
        for thing in things.values():
            thing.rotation_euler = (0, 0, 0)
        bpy.context.view_layer.update()
        parts, arrays = {}, {}
        for name, thing in things.items():
            info, rows = compare_export.gathered([thing], compare_page.ROOT)
            arrays[name], arrays[name + "_open"] = rows, openness(rows, things.values())
            parts[name] = dict(materials=info["materials"], groups=info["groups"])
        np.savez(out / f"{ship}.npz", **arrays)
        (out / f"{ship}.json").write_text(json.dumps(parts))
        print("saved", ship, {name: len(arrays[name]) // 3 for name in parts})


if __name__ == "__main__":
    main()
