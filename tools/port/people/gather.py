import sys
from pathlib import Path

import bpy
import numpy as np

CLIPS = {"run": ("Jog_Fwd_Loop", 20), "sprint": ("Sprint_Loop", 20), "aim": ("Pistol_Idle_Loop", 1), "shoot": ("Pistol_Shoot", 8)}


def opened(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    bpy.context.view_layer.update()
    return next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")


def rested(rig):
    return np.array([rig.matrix_world @ b.matrix_local for b in rig.data.bones]), np.array([rig.matrix_world @ b.tail_local for b in rig.data.bones])


def skinned(thing, rig, bones, standing=False):
    mesh = thing.data
    mesh.calc_loop_triangles()
    groups = {g.index: bones.index(g.name) for g in thing.vertex_groups if g.name in bones}
    weights = np.zeros((len(mesh.vertices), len(bones)), np.float32)
    for v in mesh.vertices:
        for g in v.groups:
            if g.group in groups:
                weights[v.index, groups[g.group]] += g.weight
    weights[weights.sum(1) == 0, 0] = 1
    weights /= weights.sum(1, keepdims=True)
    seen = thing.evaluated_get(bpy.context.evaluated_depsgraph_get()).data if standing else mesh
    corners = np.array([thing.matrix_world @ v.co for v in seen.vertices], np.float32)
    faces = np.array([t.vertices[:] for t in mesh.loop_triangles], np.int32)
    loops = np.array([t.loops[:] for t in mesh.loop_triangles])
    sheet = np.array([d.uv[:] for d in mesh.uv_layers[0].data], np.float32)[loops] if mesh.uv_layers else np.zeros((len(faces), 3, 2), np.float32)
    return corners, faces, sheet, weights


def body(path, out):
    rig = opened(path)
    bones = [b.name for b in rig.data.bones]
    rest, tails = rested(rig)
    found = dict(bones=bones, rest=rest, tails=tails)
    for thing in bpy.context.scene.objects:
        if thing.type == "MESH" and thing.name.startswith("Mannequin"):
            found["corners"], found["faces"], _, found["weights"] = skinned(thing, rig, bones)
    for track in rig.animation_data.nla_tracks:
        track.mute = True
    for name, (clip, count) in CLIPS.items():
        action = bpy.data.actions[clip]
        rig.animation_data.action = action
        rig.animation_data.action_slot = action.slots[0]
        first, last = action.frame_range
        frames = []
        for i in range(count):
            at = first + (last - first) * i / count
            bpy.context.scene.frame_set(int(at), subframe=at % 1)
            frames.append([rig.matrix_world @ rig.pose.bones[b].matrix for b in bones])
        found[name] = np.array(frames)
    np.savez_compressed(out / "body.npz", **found)


def main():
    library, out = (Path(p).resolve() for p in sys.argv[sys.argv.index("--") + 1:])
    out.mkdir(parents=True, exist_ok=True)
    body(library, out)


if __name__ == "__main__":
    main()
