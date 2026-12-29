import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

import studio

OUT = Path(__file__).resolve().parent / "pilot/figure.npz"
PIECES = {"databox": 1150, "gloves": 640, "harness": 520, "hemlet": 1500, "suit": 1500, "vest": 460, "visor": 130}
SIZE = 2.35
SEAT = (0, 0.05, 0.62)
ANKLES = 0.28
FINGERS = ("Index", "Middle", "Ring", "Pinky")


def aims():
    out = {"Spine": (0, -0.05, 1), "Head": (0, 0.0, 1)}
    for name, side in (("Left", 1), ("Right", -1)):
        out[name + "Arm"] = (0.30 * side, -0.38, -0.87)
        out[name + "ForeArm"] = (-0.36 * side, -0.92, 0.10)
        out[name + "Hand"] = (-0.10 * side, -0.99, -0.10)
        out[name + "UpLeg"] = (0.10 * side, -0.99, 0.10)
        out[name + "Leg"] = (0.0, -0.30, -0.95)
        for finger in FINGERS:
            for joint, fall in ((1, 45), (2, 100), (3, 140)):
                out[f"{name}Hand{finger}{joint}"] = (-0.05 * side, -math.cos(math.radians(fall)), -math.sin(math.radians(fall)))
    return out


def short(name):
    return name.split(":")[-1].rsplit("_", 1)[0]


def turns(rig):
    heads = {short(b.name): rig.matrix_world @ b.head for b in rig.pose.bones}
    tails = {short(b.name): rig.matrix_world @ b.tail for b in rig.pose.bones}
    wanted, made = aims(), {}

    def solve(bone):
        name = short(bone.name)
        base = solve(bone.parent) if bone.parent else Matrix()
        if name not in made:
            made[name] = base
            if name in wanted:
                middle = next((heads[short(c.name)] for c in bone.children if short(c.name) in (name.replace("UpLeg", "Leg"), name.replace("Arm", "ForeArm"), name.replace("ForeArm", "Hand"), name + "Middle1")), tails[name])
                now = base.to_3x3() @ (middle - heads[name])
                turn = now.rotation_difference(Vector(wanted[name])).to_matrix().to_4x4()
                at = base @ heads[name]
                made[name] = Matrix.Translation(at) @ turn @ Matrix.Translation(-at) @ base
        return made[name]

    for bone in rig.pose.bones:
        solve(bone)
    return made


def seated(thing, moves, rig):
    seen = thing.evaluated_get(bpy.context.evaluated_depsgraph_get())
    mesh = bpy.data.meshes.new_from_object(seen)
    mesh.transform(thing.matrix_world)
    names = [short(g.name) for g in thing.vertex_groups]
    for vertex, source in zip(mesh.vertices, thing.data.vertices):
        held = [(names[g.group], g.weight) for g in source.groups if g.weight > 0 and names[g.group] in moves] or [("Head", 1.0)]
        total = sum(w for _, w in held)
        vertex.co = sum((moves[n] @ vertex.co * (w / total) for n, w in held), Vector())
    return mesh


def in_ship(mesh, hips):
    turn = Matrix.Translation(SEAT) @ Matrix.Rotation(math.pi, 4, "Z") @ Matrix.Diagonal((SIZE, SIZE, SIZE, 1)) @ Matrix.Translation(-hips)
    mesh.transform(turn)


def trimmed(mesh, count):
    work = bmesh.new()
    work.from_mesh(mesh)
    bmesh.ops.remove_doubles(work, verts=work.verts, dist=0.0006)
    bmesh.ops.delete(work, geom=[f for f in work.faces if max(v.co.z for v in f.verts) < ANKLES], context="FACES")
    bmesh.ops.triangulate(work, faces=work.faces)
    work.to_mesh(mesh)
    work.free()
    thing = bpy.data.objects.new("trim", mesh)
    bpy.context.collection.objects.link(thing)
    fewer = thing.modifiers.new("fewer", "DECIMATE")
    fewer.ratio = min(1.0, count / len(mesh.polygons))
    bpy.context.view_layer.update()
    small = bpy.data.meshes.new_from_object(thing.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    small.calc_loop_triangles()
    return small


def main():
    source = sys.argv[sys.argv.index("--") + 1]
    studio.clear()
    bpy.ops.import_scene.gltf(filepath=str(Path(source).resolve()))
    bpy.context.view_layer.update()
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    moves = turns(rig)
    hips = rig.matrix_world @ next(b for b in rig.pose.bones if short(b.name) == "Hips").head
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.data.materials]
    labels = sorted((o.name for o in bpy.context.scene.objects if "_Baked.001_" in o.name), key=lambda n: int(n.rsplit("_", 1)[1]))
    skinned = sorted((o for o in meshes if o.vertex_groups), key=lambda o: int(o.name.rsplit("_", 1)[1]))
    named = {label.split("_")[0]: thing for label, thing in zip(labels, skinned)}
    named["visor"] = next(o for o in meshes if not o.vertex_groups)
    out = {}
    for name, count in PIECES.items():
        mesh = seated(named[name], moves, rig)
        in_ship(mesh, hips)
        mesh = trimmed(mesh, count)
        loops = np.array([t.loops[:] for t in mesh.loop_triangles])
        sheet = np.array([d.uv[:] for d in mesh.uv_layers[0].data], np.float32)
        out[name + "_corners"] = np.array([v.co[:] for v in mesh.vertices], np.float32)
        out[name + "_faces"] = np.array([t.vertices[:] for t in mesh.loop_triangles], np.uint16)
        out[name + "_sheet"] = sheet[loops]
        print(name, len(loops), out[name + "_corners"].min(0).round(2), out[name + "_corners"].max(0).round(2))
    OUT.parent.mkdir(exist_ok=True)
    np.savez_compressed(OUT, **out)


if __name__ == "__main__":
    main()
