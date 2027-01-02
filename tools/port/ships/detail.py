import importlib
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bmesh
import bpy
import numpy as np
from mathutils import Vector

LEVELS = {"low": (0.2, 0.016)}
OWN = {"tiebomber": (0.3, 0.03), "landspeeder": (0.36, 0.016), "dewback": (0.4, 0.016), "blockade_runner": (0.4, 0.016)}
SIMPLE = {"falcon": 0.3, "probedroid": 0.34, "atat": 0.42, "atst": 0.41, "shuttle": 0.42, "atpt": 0.5, "gunturret": 0.42, "misturret": 0.4, "generator": 0.4}
ALWAYS, PART = ("lens",), 0.33
KEEP = {
    "blockade_runner": [(("blockade_runner",), 4.6, 5.0, 1)],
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


def trimmed(things, most):
    meshes, found = [], []
    for thing in things:
        mesh = bmesh.new()
        mesh.from_mesh(thing.data)
        meshes.append(mesh)
        names, here = [m.name for m in thing.data.materials], []
        for corners in islands(mesh):
            faces = {f for v in corners for f in v.link_faces}
            count = sum(len(f.verts) - 2 for f in faces)
            here.append([size_of(corners) ** 3 / max(count, 1), count, mesh, corners, any(names[f.material_index] in ALWAYS for f in faces)])
        here.sort(key=lambda island: -island[0])
        floor = sum(island[1] for island in here) * PART
        for island in here:
            island[4] = island[4] or floor > 0
            floor -= island[1]
        found += here
    left, limit = most - sum(count for _, count, _, _, stays in found if stays), 0
    for worth, count, _, _, stays in sorted(found, key=lambda island: -island[0]):
        left -= 0 if stays else count
        if left < 0:
            limit = worth * 1.001
            break
    for thing, mesh in zip(things, meshes):
        gone = [v for worth, _, owner, corners, stays in found if owner is mesh and worth <= limit and not stays for v in corners]
        bmesh.ops.delete(mesh, geom=gone, context="VERTS")
        mesh.to_mesh(thing.data)
        mesh.free()
    bpy.context.view_layer.update()


def simple(ship):
    import game_export
    import kit
    import lean
    model = importlib.import_module(ship)
    whole = {name: shape.triangles() for name, shape in (lean.shapes(model) if ship in lean.SHIPS else model.shapes()).items()}
    alone = [name for name in lean.ALONE if name in whole]
    kit.SIMPLE = True
    things, cover = game_export.built(ship)
    kit.SIMPLE = False
    if ship in lean.SHIPS:
        lean.welded(things, getattr(model, "SHARP", 41.0))
    for names in ([name for name in whole if name not in alone], *([name] for name in alone)):
        trimmed([things[name] for name in names], sum(whole[name] for name in names) * SIMPLE[ship])
    return things, cover


def made(ship, level):
    import game_export
    import level_page
    import studio
    studio.clear()
    model = importlib.import_module(ship)
    if ship in SIMPLE:
        things, cover = simple(ship)
        game_export.save(f"{ship}_{level}", model, things, cover)
        return things
    things, _ = game_export.built(ship)
    turns = {name: thing.rotation_euler.copy() for name, thing in things.items()}
    game_export.level(model, things)
    lower(things.values(), level, ship)
    game_export.save(f"{ship}_{level}", model, things, shaded=ship in level_page.MODELS)
    for name, thing in things.items():
        thing.rotation_euler = turns[name]
    return things


def main():
    for ship in sys.argv[sys.argv.index("--") + 1:]:
        for level in LEVELS:
            made(ship, level)


if __name__ == "__main__":
    main()
