import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy
from mathutils import Matrix

import hob_reader
import pose
import studio

WALKS = {"atat": "atat_walk", "atst_hi": "atst_walk", "atpt_i_hi": "atpt_walk"}
AXES = Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1)))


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


def standing(folder, ship, parts, phase):
    parents = [parent for _, parent in sorted({(p.node, p.parent) for p in parts})]
    whole = pose.posed(pose.read_animation((folder / WALKS[ship]).read_bytes()), parents, phase)
    return [AXES @ Matrix(m) @ AXES.inverted() for m in whole]


def load(assets, ship, phase=0.0):
    found = next((Path(assets) / "blob/files/data").glob(f"*/{ship}_HOB"))
    folder = found.parent
    pictures = Path(assets) / "png/data" / folder.name / f"{ship}_HMT"
    by_number = {int(p.name[:2]): p for p in pictures.glob("*.png")}
    skin = (folder / f"{ship}_HMT").read_bytes()
    table = hob_reader.read_materials(hob_reader.unlocked(skin) if ship == "koelsch" else skin)
    _, parts, points = hob_reader.read_objects((folder / f"{ship}_HOB").read_bytes())[0]
    whole = standing(folder, ship, parts, phase) if ship in WALKS else None
    return built(parts, table, by_number, whole), points


def load_level(assets, level, name):
    folder = Path(assets) / f"blob/files/data/level/lv_{level}"
    pictures = Path(assets) / f"png/data/level/lv_{level}/opkg_HMT"
    by_number = {int(p.name[:2]): p for p in pictures.glob("*.png")}
    table = hob_reader.read_materials((folder / "opkg_HMT").read_bytes())
    for found, parts, _ in hob_reader.read_objects((folder / "opkg_HOB").read_bytes()):
        if found == name:
            return built(parts, table, by_number)
    raise SystemExit(f"level {level} has no {name}")


def solid_throughout(parts):
    return not any(colour[3] for part in parts for face in part.faces for colour in face.colours or ())


def built(parts, table, by_number, whole=None):
    solid = solid_throughout(parts)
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
                shade.data[loop].color = [v / 255 for v in colour[:3]] + [1 if solid else colour[3] / 255]
        thing = bpy.data.objects.new(mesh.name, mesh)
        bpy.context.collection.objects.link(thing)
        if whole:
            thing.matrix_world = whole[part.node]
        made.append(thing)
    return made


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
