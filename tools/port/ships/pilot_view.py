import importlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy

import studio
import today

HEADS = {"xwing": ((0, -2.1, 1.35), 3.4), "awing": ((0, -1.05, 1.75), 3.4), "ywing": ((0, 14.95, 0.85), 3.4), "snowspeeder": ((0, 0.75, 1.75), 5.2),
         "vwing": ((0, 6.85, 0.6), 3.0), "t16": ((0, 5.5, 4.9), 6.4), "koelsch": ((0, -4.0, 2.05), 2.7)}
WAYS = {"front": (-0.45, 1, 0.55), "back": (0.75, -0.8, 0.9)}


def main():
    assets, root, out = sys.argv[sys.argv.index("--") + 1:][:3]
    for ship in sys.argv[sys.argv.index("--") + 4:]:
        for side in ("today", "new"):
            studio.clear()
            if side == "today":
                for thing in today.load(assets, ship)[0]:
                    if thing.name.split("_", 2)[2] == "wnd_a":
                        bpy.data.objects.remove(thing)
            else:
                importlib.import_module(ship).assemble(str(Path(root) / ship))
                for thing in bpy.context.scene.objects:
                    clear = [i for i, m in enumerate(thing.data.materials) if m.name == "glass"]
                    mesh = thing.data
                    hidden = [p.index for p in mesh.polygons if p.material_index in clear]
                    if hidden:
                        import bmesh
                        b = bmesh.new()
                        b.from_mesh(mesh)
                        b.faces.ensure_lookup_table()
                        bmesh.ops.delete(b, geom=[b.faces[i] for i in hidden], context="FACES")
                        b.to_mesh(mesh)
                        b.free()
            studio.set_up(560, 480, 24)
            target, span = HEADS[ship]
            for name, way in WAYS.items():
                studio.shoot(way, str(Path(out) / f"pilot_{ship}_{side}_{name}.png"), 1.0, target, span)


if __name__ == "__main__":
    main()
