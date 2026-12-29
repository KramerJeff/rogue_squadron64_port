import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy

import hob_reader
import studio


def picture_material(name, path, alpha):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = nodes["Principled BSDF"]
    shader.inputs["Roughness"].default_value = 0.8
    corner = nodes.new("ShaderNodeVertexColor")
    corner.layer_name = "shade"
    if path:
        image = nodes.new("ShaderNodeTexImage")
        image.image = bpy.data.images.load(str(path))
        tint = nodes.new("ShaderNodeMix")
        tint.data_type, tint.blend_type = "RGBA", "MULTIPLY"
        tint.inputs["Factor"].default_value = 1
        links.new(image.outputs["Color"], tint.inputs["A"])
        links.new(corner.outputs["Color"], tint.inputs["B"])
        links.new(tint.outputs["Result"], shader.inputs["Base Color"])
        links.new(image.outputs["Alpha"], shader.inputs["Alpha"])
    else:
        links.new(corner.outputs["Color"], shader.inputs["Base Color"])
    return material


def load(assets, ship):
    found = next((Path(assets) / "blob/files/data").glob(f"*/{ship}_HOB"))
    folder = found.parent
    pictures = Path(assets) / "png/data" / folder.name / f"{ship}_HMT"
    by_number = {int(p.name[:2]): p for p in pictures.glob("*.png")}
    skin = (folder / f"{ship}_HMT").read_bytes()
    table = hob_reader.read_materials(hob_reader.unlocked(skin) if ship == "koelsch" else skin)
    _, parts, points = hob_reader.read_objects((folder / f"{ship}_HOB").read_bytes())[0]
    made, materials = [], {}
    for part in parts:
        if not part.corners:
            continue
        mesh = bpy.data.meshes.new(f"today_{part.node}_{part.name}")
        mesh.from_pydata([studio.to_blender(c) for c in part.corners], [], [f.corners for f in part.faces])
        uv = mesh.uv_layers.new(name="uv")
        shade = mesh.color_attributes.new("shade", "FLOAT_COLOR", "CORNER")
        for polygon, face in zip(mesh.polygons, part.faces):
            number = face.material
            if number not in materials:
                has, picture = table[number] if number < len(table) else (False, 0)
                materials[number] = picture_material(f"m{number}", by_number.get(picture) if has else None, False)
            if mesh.materials.find(materials[number].name) < 0:
                mesh.materials.append(materials[number])
            polygon.material_index = mesh.materials.find(materials[number].name)
            for i, loop in enumerate(polygon.loop_indices):
                if face.uv:
                    uv.data[loop].uv = (face.uv[i][0], 1 - face.uv[i][1])
                colour = face.colours[i % len(face.colours)] if face.colours else (255, 255, 255, 255)
                shade.data[loop].color = [v / 255 for v in colour]
        thing = bpy.data.objects.new(mesh.name, mesh)
        bpy.context.collection.objects.link(thing)
        made.append(thing)
    return made, points


def main():
    assets, out, ships, views, size = sys.argv[sys.argv.index("--") + 1:][:5]
    wide, high = (int(v) for v in size.split("x"))
    for ship in ships.split(","):
        studio.clear()
        load(assets, ship)
        studio.set_up(wide, high, 8)
        for view in views.split(","):
            studio.shoot(view, str(Path(out) / f"{ship}_today_{view}.png"))


if __name__ == "__main__":
    main()
