import importlib
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bmesh
import bpy
import numpy as np
from mathutils import Vector

LEVELS = {"low": (0.2, 0.016)}
OWN = {"falcon": (0.2, 0.034), "tiebomber": (0.3, 0.03)}
KEEP = {
    "snowspeeder": [(("edge", "rib"), -1.3, 1.3, 1), (("cannon",), -7.0, 11.1, 0.5), (("edge",), 8.9, 10.7, 0.5)],
    "ywing": [(("vectral", "vane"), -23.1, -19.9, 1), (("nozzle", "nozzle_fin"), -12.5, -9.0, 1), (("ember", "metal"), -11.7, -11.0, 0.7), (("works_side",), -8.7, -7.2, 0.8)],
    "tiebomber": [(("lamp", "skin"), -5.0, -4.1, 1), (("window", "knurl"), -5.0, 9.0, 0.6)],
}
WINDOW_FROM = {"tiebomber": 8.6}
SHARP = 41.0
RODS, BAR, SMALL = 0.35, 16, 400


def length_of(things):
    corners = [t.matrix_world @ v.co for t in things for v in t.data.vertices]
    return max(max(c[i] for c in corners) - min(c[i] for c in corners) for i in range(3))


def islands(mesh):
    left = set(mesh.verts)
    while left:
        found, edge = [], [left.pop()]
        while edge:
            corner = edge.pop()
            found.append(corner)
            for line in corner.link_edges:
                other = line.other_vert(corner)
                if other in left:
                    left.remove(other)
                    edge.append(other)
        yield found


def size_of(corners):
    return (Vector([max(v.co[i] for v in corners) for i in range(3)]) - Vector([min(v.co[i] for v in corners) for i in range(3)])).length


def counted(mesh):
    return sum(len(f.verts) - 2 for f in mesh.faces)


def spans(corners):
    places = np.array([v.co for v in corners])
    middle = places - places.mean(0)
    _, axes = np.linalg.eigh(middle.T @ middle)
    return sorted(np.ptp(middle @ axes, axis=0))


def named(names, corners, faces, wanted):
    here = {names[f.material_index] for f in faces}
    low, high = min(v.co.y for v in corners), max(v.co.y for v in corners)
    return next((ratio for held, first, last, ratio in wanted if here & set(held) and first <= low and high <= last), None)


def split(mesh, smallest, length, droid, window, front, names, wanted):
    mesh.verts.index_update()
    kinds = {"rest": [], "rods": [], "bars": []}
    for corners in list(islands(mesh)):
        faces = {f for v in corners for f in v.link_faces}
        ratio = named(names, corners, faces, wanted)
        if ratio is not None:
            kinds.setdefault(ratio, []).append(corners)
            continue
        if len(faces) <= BAR and (any(f.material_index == window for f in faces) or min(v.co.y for v in corners) > front):
            kinds["bars"].append(corners)
            continue
        if size_of(corners) < smallest and not any(f.material_index in droid for f in faces):
            continue
        _, thick, long = spans(corners)
        thin = long > length * 0.04 and thick < long * 0.12
        kinds["bars" if thin and len(faces) <= BAR else "rods" if thin else "rest"].append(corners)
    return kinds


def fewer(thing, mesh, ratio):
    made = bpy.data.meshes.new("part")
    for material in thing.data.materials:
        made.materials.append(material)
    mesh.to_mesh(made)
    if ratio >= 1:
        return made
    part = bpy.data.objects.new("part", made)
    bpy.context.collection.objects.link(part)
    part.modifiers.new("fewer", "DECIMATE").ratio = ratio
    out = bpy.data.meshes.new_from_object(part.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(part)
    return out


def lower(things, level, ship=None):
    share, smallest = OWN.get(ship, LEVELS[level])
    length = length_of(things)
    for thing in things:
        mesh = bmesh.new()
        mesh.from_mesh(thing.data)
        if counted(mesh) < SMALL:
            mesh.free()
            continue
        whole_count = counted(mesh)
        bmesh.ops.triangulate(mesh, faces=mesh.faces)
        names = [m.name for m in thing.data.materials]
        kinds = split(mesh, smallest * length, length, {names.index(n) for n in ("droid", "dome") if n in names},
                      names.index("window") if "window" in names else -1, WINDOW_FROM.get(ship, math.inf), names, KEEP.get(ship, ()))
        parts = {}
        for kind, found in kinds.items():
            parts[kind] = mesh.copy()
            keep = {v.index for corners in found for v in corners}
            bmesh.ops.delete(parts[kind], geom=[v for v in parts[kind].verts if v.index not in keep], context="VERTS")
        bmesh.ops.remove_doubles(parts["rest"], verts=parts["rest"].verts, dist=1e-4)
        sizes = {kind: len(part.faces) for kind, part in parts.items()}
        rods = max(share, RODS)
        held = {kind: kind for kind in kinds if not isinstance(kind, str)}
        wanted = (whole_count - sum(sizes[kind] for kind in held)) * share
        left = max(wanted - sizes["bars"] - sizes["rods"] * rods, wanted * 0.4)
        ratios = {"bars": 1, "rods": rods, "rest": left / max(sizes["rest"], 1), **held}
        whole = bmesh.new()
        for kind, part in parts.items():
            whole.from_mesh(fewer(thing, part, ratios[kind]))
            part.free()
        whole.to_mesh(thing.data)
        whole.free()
        mesh.free()
        thing.data.set_sharp_from_angle(angle=math.radians(SHARP))
    bpy.context.view_layer.update()


def save(ship, level, things):
    import compare_export
    import compare_page
    import game_export
    import game_pack
    parts, arrays = {}, {}
    for name, thing in things.items():
        info, rows = compare_export.gathered([thing], compare_page.ROOT)
        arrays[name], arrays[name + "_open"] = rows, game_export.openness(rows, things.values())
        parts[name] = dict(materials=info["materials"], groups=info["groups"])
    np.savez(game_pack.PARTS / f"{ship}_{level}.npz", **arrays)
    (game_pack.PARTS / f"{ship}_{level}.json").write_text(json.dumps(parts))
    print("saved", ship, level, {name: len(arrays[name]) // 3 for name in parts}, flush=True)


def made(ship, level):
    import compare_page
    import studio
    studio.clear()
    things = importlib.import_module(ship).assemble(compare_page.ROOT / "build/ships/paint" / ship)
    turns = {name: thing.rotation_euler.copy() for name, thing in things.items()}
    for thing in things.values():
        thing.rotation_euler = (0, 0, 0)
    bpy.context.view_layer.update()
    lower(things.values(), level, ship)
    save(ship, level, things)
    for name, thing in things.items():
        thing.rotation_euler = turns[name]
    return things


def main():
    for ship in sys.argv[sys.argv.index("--") + 1:]:
        for level in LEVELS:
            made(ship, level)


if __name__ == "__main__":
    main()
