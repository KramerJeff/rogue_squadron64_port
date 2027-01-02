import json
import math
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import bpy
import numpy as np

import cast
import figure as f
import looks
import poses
from figure import facing, spread
from sculpt import unit

OUT = HERE.parents[2] / "build/people"
SIZE = 2.93 / 1.83
RUN_SECONDS = 14 / 15
STRIDE = 0.58


def stance_speed(body, clip, seconds, planted=(1, 2, 3, 4)):
    foot = np.isin(body.main, [body.at("foot.L"), body.at("toe.L")])
    moves = clip @ np.linalg.inv(body.rest)
    places = np.array([poses.skinned(body.corners[foot], body.weights[foot], m) for m in moves])
    step, back = seconds / len(clip), []
    for i in planted:
        low = np.argsort(places[i, :, 2])[:25]
        back.append(np.median(places[i + 1, low, 1] - places[i, low, 1]) / step)
    return float(np.mean(back))


def with_gun(body, made):
    parts = looks.gun(body)
    corner, sheet, face, way, at = [], [], [], [], len(made["corners"])
    for p in parts:
        for tri, uv in zip(p.faces, p.sheet):
            q = p.corners[tri]
            n = unit(np.cross(q[1] - q[0], q[2] - q[0]))
            face.append([at, at + 1, at + 2])
            at += 3
            corner += q.tolist()
            way += [n.tolist()] * 3
            tone = {"barrel": 0.5, "receiver": 0.5, "magazine": 0.5}.get(p.name, 0.0)
            sheet += [[(cast.BODY + 20 + 40 * tone) / cast.SHEET[0], (cast.HEAD + 20) / cast.SHEET[1]]] * 3
    picture = made["picture"].copy()
    picture[cast.HEAD:cast.HEAD + 40, cast.BODY:cast.BODY + 30] = 0.055
    picture[cast.HEAD:cast.HEAD + 40, cast.BODY + 30:cast.BODY + 80] = 0.11
    count = len(corner)
    weights = np.zeros((at, len(body.bones) + 1), np.float32)
    weights[:at - count, :-1] = made["weights"]
    weights[at - count:, -1] = 1
    return dict(corners=np.concatenate([made["corners"], corner]), faces=np.concatenate([made["faces"], face]), sheet=np.concatenate([made["sheet"], np.reshape(sheet, (-1, 3, 2))]), weights=weights, ways=np.concatenate([made["ways"], way]), picture=picture)


def with_cape(body, made, colour):
    looks.CAPE = colour
    parts = looks.cape(body, 0)
    wide, high = 240, 256
    picture, capes = made["picture"].copy(), []
    at = len(made["corners"])
    corners, faces, sheets, weights = [made["corners"]], [made["faces"]], [made["sheet"]], [made["weights"]]
    for k, p in enumerate(parts):
        x, y = cast.BODY + 8 + k * (wide + 8), cast.HEAD + 8
        spots = spread(p.grid, wide, high)
        picture[y - 4:y + high + 4, x - 4:x + wide + 4] = np.pad(np.clip(p.paint(spots, facing(spots)), 0, 1), ((4, 4), (4, 4), (0, 0)), mode="edge")
        corners.append(p.corners)
        faces.append(p.faces + at)
        sheets.append((p.sheet * (wide, high) + (x, y)) / cast.SHEET)
        weights.append(p.weights)
        capes.append((at, p))
        at += len(p.corners)
    count = at - len(made["ways"])
    return dict(corners=np.concatenate(corners), faces=np.concatenate(faces), sheet=np.concatenate(sheets), weights=np.concatenate(weights), ways=np.concatenate([made["ways"], np.tile((0, 1, 0), (count, 1))]), picture=picture), capes


def sheet_split(faces, sheet):
    made, index = {}, np.zeros(faces.shape, int)
    for f_, (tri, uv) in enumerate(zip(faces, sheet)):
        for k in range(3):
            index[f_, k] = made.setdefault((int(tri[k]), round(float(uv[k][0]), 5), round(float(uv[k][1]), 5)), len(made))
    keys = list(made)
    return index, np.array([k[0] for k in keys]), np.array([k[1:] for k in keys])


def grid_ways(grid, back):
    n = unit(np.cross(np.gradient(grid, axis=1), np.gradient(grid, axis=0)))
    return n if back == (n[..., 1].mean() > 0) else -n


def smaller(picture, by):
    high, wide = picture.shape[:2]
    return picture.reshape(high // by, by, wide // by, by, 3).mean((1, 3))


def moved(body, made, capes, pose, gun, phase):
    moves = pose @ np.linalg.inv(body.rest)
    if gun is not None:
        moves = np.concatenate([moves, gun[None]])
    places = poses.skinned(made["corners"], made["weights"], moves)
    ways = unit(np.einsum("vb,bij,vj->vi", made["weights"], moves[:, :3, :3], made["ways"]))
    for k, (at, p) in enumerate(capes):
        cloth = looks.blown(places[at:at + len(p.corners)].reshape(*p.cloth, 3), phase, 1.35)
        places[at:at + len(p.corners)] = cloth.reshape(-1, 3)
        ways[at:at + len(p.corners)] = grid_ways(cloth, k == 0).reshape(-1, 3)
    return places, ways


def finished(body, name, kind, spec, whole):
    made, capes = cast.person(body, cast.body_grids(OUT / "shapes.npz", body), spec), []
    if kind == "trooper":
        made = with_gun(body, made)
    if "cape" in spec:
        made, capes = with_cape(body, made, spec["cape"])
    body.clips["run"] = whole
    clips = {"run": poses.trooper_run(body) if kind == "trooper" else [(poses.relaxed(body, p), None, 0) for p in whole]}
    if kind == "trooper":
        clips["shoot"] = poses.trooper_shot(body)
    index, corner, sheet = sheet_split(made["faces"], made["sheet"])
    out, flash = {}, None
    for clip, frames in clips.items():
        every = [moved(body, made, capes, pose, gun, 2 * math.pi * i / len(frames)) for i, (pose, gun, _) in enumerate(frames)]
        solid = np.ones(len(made["corners"]), bool)
        for at, p in capes:
            solid[at:at + len(p.corners)] = False
        lows = np.array([p[solid, 2].min() for p, _ in every])
        drop = lows.min() + 0.65 * (lows - lows.min())
        out[clip] = dict(places=np.array([p[corner] - (0, 0, d) for (p, _), d in zip(every, drop)]) * spec["tall"], ways=np.array([w[corner] for _, w in every]))
        if clip == "shoot":
            flash = [[lit, *((np.append(gun[:3, :3] @ (0, -0.30, 0.045) + gun[:3, 3], 1)[:3] - (0, 0, d))[[0, 2, 1]] * (1, 1, -1) * SIZE)] for (_, gun, lit), d in zip(frames, drop)]
    speed = stance_speed(body, whole, RUN_SECONDS)
    np.savez_compressed(OUT / f"{kind}.{name}.npz", index=index, sheet=sheet, picture=(smaller(made["picture"], cast.SHRINK) * 255 + 0.5).astype(np.uint8), facts=json.dumps(dict(kind=kind, name=name, label=spec["label"], triangles=len(index), stride=speed * RUN_SECONDS * spec["tall"] * SIZE, flash=flash)),
                        **{f"{c}.{k}": (np.clip(v * SIZE * 8192, -32767, 32767).astype(np.int16) if k == "places" else (v * 127).astype(np.int8)) for c, d in out.items() for k, v in d.items()})
    print("##", kind, name, len(index), "triangles", len(sheet), "points", flush=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    body = f.Body(OUT / "body.npz")
    whole = poses.upright(body, poses.shorter(body, body.clips["run"], (STRIDE, 0.68, 0.8, 1.0)))
    wanted = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for kind, people in (("trooper", cast.troopers), ("civilian", cast.civilians), ("pilot", cast.pilots)):
        if wanted and not any(w.split(".")[0] == kind for w in wanted):
            continue
        for name, spec in people().items():
            if not wanted or kind in wanted or f"{kind}.{name}" in wanted:
                finished(body, name, kind, spec(), whole)


if __name__ == "__main__":
    main()
