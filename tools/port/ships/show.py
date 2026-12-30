import importlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy

import studio


def mark_insides():
    material = bpy.data.materials.new("insides")
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    side, mix = nodes.new("ShaderNodeNewGeometry"), nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs["A"].default_value, mix.inputs["B"].default_value = (0.4, 0.4, 0.4, 1), (1, 0, 1, 1)
    links.new(side.outputs["Backfacing"], mix.inputs["Factor"])
    plain = nodes.new("ShaderNodeEmission")
    links.new(mix.outputs["Result"], plain.inputs["Color"])
    links.new(plain.outputs["Emission"], nodes["Material Output"].inputs["Surface"])
    for thing in bpy.context.scene.objects:
        if thing.type == "MESH":
            for i in range(len(thing.data.materials)):
                if thing.data.materials[i].name != "glass":
                    thing.data.materials[i] = material


def main():
    ship, paint, out, views, size, samples = sys.argv[sys.argv.index("--") + 1:][:6]
    wide, high = (int(v) for v in size.split("x"))
    studio.clear()
    model = importlib.import_module(ship)
    model.assemble(paint, *([0] if out.endswith("closed") else []))
    if out.endswith("insides"):
        mark_insides()
    studio.set_up(wide, high, int(samples))
    if out.endswith("final"):
        bpy.ops.wm.save_as_mainfile(filepath=str(Path(out) / f"{ship}.blend"), check_existing=False)
    for view in views.split(","):
        path = str(Path(out) / f"{ship}_new_{view}.png")
        if view in model.CLOSE:
            way, target, span = model.CLOSE[view]
            studio.shoot(way, path, 1.0, target, span)
        else:
            studio.shoot(view, path)


if __name__ == "__main__":
    main()
