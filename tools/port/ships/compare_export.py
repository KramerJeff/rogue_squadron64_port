import importlib
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy
import numpy as np

import compare_page
import studio
import today

FLAMES = ("eng", "glw")
ORIGINALS = {"atpt": "atpt_i_hi", "gunturret": "gun_turret", "misturret": "mis_turret", "generator": "r_pgn_hi"}


def described(material, root):
    nodes = material.node_tree.nodes
    shader = nodes["Principled BSDF"]
    value = lambda name: shader.inputs[name].default_value
    pictures = {}
    for node in nodes:
        if node.type == "TEX_IMAGE":
            path = Path(bpy.path.abspath(node.image.filepath)).resolve()
            kind = path.stem.rsplit("_", 1)[-1]
            pictures[kind if kind in ("height", "finish") else "colour"] = path.relative_to(root).as_posix()
    bump = next((n.inputs["Distance"].default_value for n in nodes if n.type == "BUMP"), 0)
    return dict(name=material.name, colour=[round(v, 5) for v in value("Base Color")[:3]], rough=value("Roughness"), metal=value("Metallic"),
                clear=value("Alpha"), glow=value("Emission Strength"), bump=bump, chrome=any(n.type == "VALTORGB" for n in nodes), pictures=pictures)


def gathered(things, root):
    names, materials, rows, numbers = {}, [], [], []
    for thing in things:
        mesh = thing.data
        mesh.calc_loop_triangles()
        size = len(mesh.loop_triangles)
        loops, slots = np.empty(size * 3, np.int32), np.empty(size, np.int32)
        mesh.loop_triangles.foreach_get("loops", loops)
        mesh.loop_triangles.foreach_get("material_index", slots)
        corners, places = np.empty(len(mesh.loops), np.int32), np.empty(len(mesh.vertices) * 3, np.float32)
        mesh.loops.foreach_get("vertex_index", corners)
        mesh.vertices.foreach_get("co", places)
        ways, sheets = np.empty(len(mesh.loops) * 3, np.float32), np.empty(len(mesh.loops) * 2, np.float32)
        mesh.corner_normals.foreach_get("vector", ways)
        mesh.uv_layers[0].uv.foreach_get("vector", sheets)
        shades = np.ones(len(mesh.loops) * 4, np.float32)
        if "shade" in mesh.color_attributes:
            mesh.color_attributes["shade"].data.foreach_get("color", shades)
        matrix = np.array(thing.matrix_world)
        rows.append(compare_page.vertices(places.reshape(-1, 3)[corners[loops]] @ matrix[:3, :3].T + matrix[:3, 3],
                                          ways.reshape(-1, 3)[loops] @ matrix[:3, :3].T, sheets.reshape(-1, 2)[loops], shades.reshape(-1, 4)[loops]))
        for material in mesh.materials:
            if material.name not in names:
                names[material.name] = len(materials)
                materials.append(described(material, root))
        numbers.append(np.array([names[m.name] for m in mesh.materials])[slots])
    numbers, rows = np.concatenate(numbers), np.concatenate(rows).reshape(-1, 3)
    glows = [i for i, m in enumerate(materials) if "glw" in m["pictures"].get("colour", "").rsplit("/", 1)[-1]]
    kept = ~np.isin(numbers, glows)
    print("glows left out:", [materials[i]["pictures"]["colour"] for i in glows])
    order, groups = compare_page.grouped(numbers[kept])
    rows = rows[kept][order].reshape(-1)
    return dict(materials=materials, groups=groups, triangles=len(order), low=rows["place"].min(0).tolist(), high=rows["place"].max(0).tolist()), rows


def save(ship, side, things, root):
    bpy.context.view_layer.update()
    info, rows = gathered(things, root)
    compare_page.OUT.mkdir(parents=True, exist_ok=True)
    (compare_page.OUT / f"{ship}_{side}_model.json").write_text(json.dumps(info))
    (compare_page.OUT / f"{ship}_{side}_model.bin").write_bytes(rows.tobytes())
    print("saved", ship, side, info["triangles"], [round(v, 1) for v in info["low"] + info["high"]])


def main():
    assets = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
    for ship in sys.argv[sys.argv.index("--") + 2:] or compare_page.SHIPS:
        model = importlib.import_module(ship)
        studio.clear()
        things = [t for t in today.load(assets, ORIGINALS.get(ship, ship))[0] if not t.name.split("_", 2)[2].startswith(FLAMES)]
        if ship == "xwing":
            for thing in things:
                thing.rotation_euler.y = math.radians({"1": model.OPEN, "2": -model.OPEN}.get(thing.name.split("_")[1], 0))
        save(ship, "today", things, assets)
        studio.clear()
        save(ship, "new", list(model.assemble(compare_page.ROOT / "build/ships/paint" / ship).values()), compare_page.ROOT)


if __name__ == "__main__":
    main()
