import math
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "people")]

import bpy
import numpy as np

import cast
import clothes
import figure
import poses
import sculpt
import skin
import slim
from poses import frame, whole
from sculpt import Piece, ball, band, block, crease, fuzz, rod, smax, smin, soft, unit

PEOPLE = HERE.parents[2] / "build/people"
LOW, HIGH, STEP = (-0.85, -2.45, -0.06), (0.85, 2.45, 1.80), 0.0125
BODY_COUNT, RIDER_COUNTS = 860, (370, 130)
SADDLE = 1.50
REIN_END = (1.24, 0.66)
HIDE, PALE, DARK = (0.455, 0.430, 0.370), (0.55, 0.505, 0.42), (0.285, 0.265, 0.235)
LEATHER, STRAP, ROLL, CLAW = (0.33, 0.195, 0.135), (0.155, 0.110, 0.085), (0.56, 0.47, 0.33), (0.20, 0.185, 0.16)
HEAD = ((0, 1.46, 0.86), (0, 1.72, 0.62), (0, 1.94, 0.42))
EYE, EYE_LEAN = (0.262, 1.74, 0.630), (0.84, -0.54)
LEGS = (
    ((-0.37, 0.62, 0.82), (-0.47, 0.30, 0.43), (-0.43, 0.68, 0.12), 0.80),
    ((0.37, 0.66, 0.82), (0.47, 0.46, 0.42), (0.42, 0.90, 0.12), 1.00),
    ((-0.36, -0.66, 0.78), (-0.45, -0.52, 0.47), (-0.43, -0.92, 0.14), -0.78),
    ((0.36, -0.60, 0.78), (0.46, -0.22, 0.46), (0.42, -0.14, 0.14), 0.02),
)


def placed(s):
    return np.stack([s.x, -s.y, s.z], -1)


def wide(p, by):
    return p * np.array([1 / by, 1, 1], np.float32)


def trunk(p):
    d = ball(p, (0, 0.05, 0.94), (0.50, 1.00, 0.52))
    d = smin(d, ball(p, (0, 0.70, 1.00), (0.50, 0.58, 0.62)), 0.20)
    d = smin(d, ball(p, (0, -0.66, 0.97), (0.47, 0.56, 0.55)), 0.20)
    d = smin(d, rod(wide(p, 1.02), (0, 0.85, 1.05), (0, 1.40, 0.88), 0.50, 0.42), 0.16)
    d = smin(d, rod(p, (0, -0.85, 0.98), (0, -1.38, 0.70), 0.43, 0.27), 0.16)
    d = smin(d, rod(p, (0, -1.38, 0.70), (0, -1.85, 0.38), 0.27, 0.145), 0.06)
    return smin(d, rod(p, (0, -1.85, 0.38), (0, -2.22, 0.15), 0.145, 0.06), 0.05)


def by_eye(p):
    f, z = p[..., 1] - EYE[1], p[..., 2] - EYE[2]
    return np.stack([np.abs(p[..., 0]), f * EYE_LEAN[0] + z * EYE_LEAN[1], z * EYE_LEAN[0] - f * EYE_LEAN[1]], -1)


def lid_rings(p):
    e = by_eye(p)
    return np.hypot(e[..., 1] / 1.55, e[..., 2] + 0.006), soft(e[..., 2] + 0.25 * e[..., 1], -0.012, 0.012) * (e[..., 0] > 0.12)


def eye_socket(p, d):
    e = by_eye(p)
    d = smax(d, -ball(e, (EYE[0] + 0.055, 0, -0.008), (0.062, 0.088, 0.046)), 0.045)
    d = smax(d, -ball(e, (EYE[0] + 0.060, 0.155, 0.030), (0.060, 0.070, 0.045)), 0.05)
    for a, b in (((-0.095, 0.010), (-0.030, 0.050)), ((-0.030, 0.050), (0.045, 0.046)), ((0.045, 0.046), (0.100, 0.000))):
        d = smin(d, rod(e, (EYE[0] + 0.016, *a), (EYE[0] + 0.016, *b), 0.031), 0.034)
    return smin(d, ball(e, (EYE[0] - 0.006, 0, 0), (0.030, 0.036, 0.030)), 0.006)


def face(p):
    q = wide(p, 0.84)
    d = smin(rod(q, HEAD[0], HEAD[1], 0.42, 0.355), rod(q, HEAD[1], HEAD[2], 0.355, 0.275), 0.06)
    side = np.abs(p[..., 0])
    m = np.stack([side, p[..., 1], p[..., 2]], -1)
    d = smin(d, rod(m, (0.235, 1.48, 0.86), (0.20, 1.76, 0.70), 0.060, 0.045), 0.07)
    return eye_socket(p, d)


def mouth(p):
    f, z = p[..., 1], p[..., 2]
    edge = 0.60 - 0.36 * np.clip((f - 1.40) / 0.74, 0, 1) - 0.035 * np.sin(np.clip((f - 1.40) / 0.74, 0, 1) * 6.283)
    return z - edge


def leg(p, k):
    hip, knee, ankle, toe = LEGS[k]
    side, hind = np.sign(hip[0]), k > 1
    lump = (0.21, 0.36, 0.44) if hind else (0.20, 0.30, 0.42)
    d = ball(p, hip, lump)
    d = smin(d, rod(p, hip, knee, 0.24, 0.165 if hind else 0.15), 0.12)
    d = smin(d, rod(p, knee, ankle, 0.155 if hind else 0.145, 0.105), 0.07)
    f = ankle[1] + 0.05
    d = smin(d, ball(p, (ankle[0], f + 0.03, 0.055), (0.15, 0.17, 0.075)), 0.07)
    for turn in (-0.55, 0.0, 0.55):
        a = (ankle[0] + math.sin(turn) * 0.09, f + math.cos(turn) * 0.09, 0.055)
        b = (ankle[0] + math.sin(turn) * 0.20, f + math.cos(turn) * 0.225, 0.030)
        d = smin(d, rod(p, a, b, 0.052, 0.022), 0.025)
    return d


def smooth_hide(p):
    d = smin(trunk(p), face(p), 0.10)
    for k in range(4):
        d = smin(d, leg(p, k), 0.10 if k > 1 else 0.09)
    return np.maximum(d, -p[..., 2])


def folds(p):
    x, f, z = p[..., 0], p[..., 1], p[..., 2]
    bend = f + 0.35 * (z - 1.0) + 0.05 * fuzz(p, 3.0, 5)
    neck = np.sin(bend * 42) * band(bend, 0.98, 1.36, 0.08) * 0.011
    flank = np.sin((f + 0.25 * np.abs(x) + 0.05 * fuzz(p, 2.2, 7)) * 30) * band(f, -0.35, 0.35, 0.12) * (1 - soft(z, 0.85, 1.25)) * 0.010
    limb = np.sin((z + 0.3 * f) * 62 + fuzz(p, 4, 9)) * (1 - soft(z, 0.30, 0.50)) * 0.005
    tail = np.sin((f + 0.4 * z) * 48) * (1 - soft(f, -1.5, -1.1)) * 0.005
    return neck + flank + limb + tail + 0.010 * crease(fuzz(p, 5.5, 3)) * (1 - soft(f, 1.35, 1.6) * 0.7)


def hide(s):
    p = placed(s)
    d = smooth_hide(p) - folds(p) + 0.006
    f = p[..., 1]
    return d + 0.024 * np.exp(-(mouth(p) / 0.013) ** 2) * soft(f, 1.34, 1.42)


def scales(p, size):
    q = np.stack([p[..., 0] + p[..., 2] * 0.5, p[..., 1], p[..., 2] - p[..., 0] * 0.5], -1) / size
    q[..., 1] += 0.5 * (np.floor(q[..., 2]) % 2)
    away = np.abs(q - np.floor(q) - 0.5)
    return np.clip(1.25 - 2.2 * np.sort(away, -1)[..., 1], 0, 1)


def over(k, colour, share):
    return k * (1 - share[:, None]) + np.asarray(colour) * share[:, None]


def hide_paint(s, n):
    p = placed(s)
    x, f, z = p[:, 0], p[:, 1], p[:, 2]
    k = np.tile(np.array(HIDE), (len(p), 1))
    k = over(k, PALE, soft(-n[:, 2], -0.15, 0.8) * 0.55)
    k = over(k, DARK, soft(fuzz(p, 2.4, 21, 3), 0.05, 0.55) * 0.55)
    k = over(k, (0.43, 0.40, 0.30), soft(fuzz(p, 1.5, 31, 3), 0.10, 0.5) * 0.4)
    k = over(k, DARK, soft(z, 1.25, 1.62) * 0.30)
    k *= (0.80 + 0.27 * scales(p, 0.040))[:, None]
    k *= (1 + 0.10 * fuzz(p, 22, 41))[:, None]
    lip = mouth(p)
    k = over(k, (0.10, 0.075, 0.06), np.exp(-(lip / 0.017) ** 2) * soft(f, 1.38, 1.46))
    k = over(k, PALE, (1 - soft(lip, -0.05, -0.01)) * soft(f, 1.42, 1.6) * 0.55)
    e = by_eye(p)
    ring, above = lid_rings(p)
    k *= (1 - 0.30 * (1 - soft(ring, 0.030, 0.085)) * (e[:, 0] > 0.12))[:, None]
    k *= (1 + 0.42 * np.sin(ring * 6.283 / 0.0125) * soft(ring, 0.022, 0.036) * (1 - soft(ring, 0.055, 0.090)) * above)[:, None]
    eye = np.hypot(e[:, 1] / 1.25, e[:, 2]) + (e[:, 0] < 0.12)
    open_eye = 1 - soft(e[:, 2] + 0.10 * e[:, 1], 0.008, 0.012)
    k = over(k, (0.05, 0.035, 0.03), 1 - soft(eye, 0.027, 0.033))
    k = over(k, (0.46, 0.17, 0.09), (1 - soft(eye, 0.021, 0.025)) * open_eye)
    k = over(k, (0.66, 0.50, 0.24), (1 - soft(eye, 0.016, 0.019)) * open_eye)
    k = over(k, (0.02, 0.02, 0.02), 1 - soft(eye, 0.008, 0.012))
    k = over(k, (0.80, 0.80, 0.78), (1 - soft(np.hypot(e[:, 1] - 0.007, e[:, 2] - 0.004), 0.003, 0.006)) * (e[:, 0] > 0.12))
    hole = np.hypot(np.hypot(np.abs(x) - 0.13, f - 2.09), z - 0.56)
    k = over(k, (0.09, 0.07, 0.06), 1 - soft(hole, 0.018, 0.034))
    for hip, knee, ankle, _ in LEGS:
        reach = np.hypot(x - ankle[0], f - ankle[1] - 0.05)
        k = over(k, CLAW, soft(reach, 0.175, 0.195) * (z < 0.09) * (reach < 0.3))
    for at, lean, size in ((0.02, 0.0, 0.040), (1.10, 0.38, 0.030)):
        strap = np.abs(f + lean * (z - 1.0) - at)
        k = over(k, STRAP, 1 - soft(strap, size - 0.004, size + 0.004))
        k *= (1 - 0.5 * np.exp(-((strap - size - 0.008) / 0.010) ** 2))[:, None]
    dust = (1 - soft(z, 0.02, 0.32)) * 0.5
    return over(k, (0.60, 0.52, 0.38), dust * (0.6 + 0.4 * fuzz(p, 6, 51)))


def saddle(s):
    p = placed(s)
    shell = smooth_hide(p) - 0.045
    x, f, z = np.abs(p[..., 0]), p[..., 1], p[..., 2]
    flap = np.maximum(np.abs(f - 0.03) - 0.34 + 0.10 * (1.3 - z), 1.17 - z)
    return smax(shell, flap, 0.03)


def saddle_paint(s, n):
    p = placed(s)
    x, f, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
    k = np.array(LEATHER) * (1 + 0.16 * fuzz(p, 9, 61, 3))[:, None]
    edge = np.maximum(np.abs(f - 0.03) - 0.34 + 0.10 * (1.3 - z), 1.17 - z)
    k *= (1 - 0.45 * band(edge, -0.040, -0.026, 0.005))[:, None]
    return k * (1 - 0.35 * np.exp(-((z - 1.36) / 0.012) ** 2))[:, None]


def roll(s):
    p = placed(s)
    ends = rod(p, (-0.36, -0.46, 1.545), (0.36, -0.46, 1.545), 0.098)
    return np.maximum(ends, np.abs(p[..., 0]) - 0.36)


def roll_paint(s, n):
    p = placed(s)
    x, f, z = p[:, 0], p[:, 1], p[:, 2]
    k = np.array(ROLL) * (1 + 0.14 * fuzz(p, 14, 71))[:, None]
    turn = np.hypot(f + 0.46, z - 1.545)
    k *= np.where(np.abs(n[:, 0]) > 0.7, 0.72 + 0.28 * np.sin(turn * 190), 1)[:, None]
    return over(k, STRAP, 1 - soft(np.abs(np.abs(x) - 0.20), 0.020, 0.026))


def beast(size=512):
    pieces = [Piece("hide", LOW, HIGH, hide, hide_paint), Piece("saddle", (-0.62, -0.50, 1.05), (0.62, 0.50, 1.75), saddle, saddle_paint),
              Piece("roll", (-0.40, 0.33, 1.42), (0.40, 0.60, 1.68), roll, roll_paint)]
    grid = sculpt.built(pieces, LOW, HIGH, STEP)
    points, quads = sculpt.outermost(*grid.mesh(1))
    near = by_eye(points * (1, -1, 1))
    lids = (np.hypot(near[:, 1] / 1.4, near[:, 2]) < 0.085) & (near[:, 0] > 0.12)
    care = np.clip(lids * 1.0 + soft(-points[:, 1], 1.25, 1.5) * 0.5 + (points[:, 2] < 0.15) * 0.8 + ((points[:, 2] > 1.44) & (points[:, 1] > 0.34) & (points[:, 1] < 0.58)) * 0.7, 0, 1)
    corners, faces, sheet = sculpt.lowered(points, quads, BODY_COUNT, care, 70)
    return corners, faces, sheet, sculpt.baked(grid, pieces, corners, faces, sheet, size * 2, size * 2, None, 0.9, 1.0).reshape(size, 2, size, 2, 3).mean((1, 3))


def pad(s):
    d = ball(s.p, (-0.185, 0.045, 1.435), (0.155, 0.150, 0.100))
    return np.maximum(d, 1.39 - s.z - 0.10 * (s.ax > 0.2))


def pack(s):
    d = block(s.p, (0, 0.235, 1.30), (0.155, 0.070, 0.185), 0.02)
    return np.minimum(d, block(s.p, (0, 0.23, 1.50), (0.115, 0.050, 0.085), 0.03))


def black(s, n):
    return np.array((0.085, 0.085, 0.09)) * (1 + 0.15 * fuzz(s.p, 20, 81))[:, None]


def pack_paint(s, n):
    k = black(s, n) * 1.25
    k = over(k, (0.27, 0.27, 0.26), band(s.z, 1.505, 1.525) * 1.0 + band(s.z, 1.30, 1.31))
    k *= (1 - 0.6 * np.exp(-((s.ax - 0.055) / 0.007) ** 2) * (s.z > 1.16))[:, None]
    return over(k, (0.30, 0.25, 0.17), (s.z < 1.16) * 0.8)


def dirty(piece):
    def paint(s, n):
        k = piece.paint(s, n)
        grime = soft(fuzz(s.p, 7, 91, 3), 0.0, 0.5) * 0.45 + 0.35 * (1 - soft(s.z, 0.1, 0.7))
        return k * (1 - np.clip(grime, 0, 0.7)[:, None] * np.array([0.14, 0.28, 0.50]))
    return Piece(piece.name, piece.low, piece.high, piece.form, paint, piece.bone, piece.lean)


def seated(body):
    pose = np.array(body.rest)
    for end, side in (("R", -1), ("L", 1)):
        joints = [body.at(n + end) for n in ("thigh.", "shin.", "foot.", "toe.")]
        rest = [body.rest[i][:3, 3] for i in joints]
        ways = [unit(np.array(w, float)) for w in ((side * 0.80, -0.62, -0.52), (side * 0.10, 0.30, -1.0), (side * 0.16, -1.0, -0.22), (side * 0.16, -1.0, -0.12))]
        at = rest[0] + (side * 0.02, 0, 0)
        for k, i in enumerate(joints):
            along = (rest[k + 1] - rest[k]) if k < 3 else np.array([0, -1.0, 0])
            hint = (0, -1, 0) if k < 2 else (0, 0, 1)
            pose[i] = whole(frame(ways[k], hint) @ frame(along, hint).T, at, rest[k]) @ body.rest[i]
            if k < 3:
                at = at + ways[k] * np.linalg.norm(along)
    lance = poses.gun_frame((-0.20, -0.27, 1.13), (0.07, -0.94, -0.27))
    return poses.hold(body, pose, lance, 0.25), lance


def rider():
    body = figure.Body(PEOPLE / "body.npz")
    spec = cast.troopers()["trooper"]()
    spec["counts"] = RIDER_COUNTS
    spec["body"] = [dirty(p) for p in spec["body"]] + [Piece("pad", (-0.36, -0.13, 1.33), (-0.02, 0.21, 1.56), pad, black, "spine.003"), Piece("pack", (-0.19, 0.11, 1.03), (0.19, 0.33, 1.66), pack, pack_paint, "spine.003")]
    made = cast.person(body, cast.body_grids(PEOPLE / "shapes.npz", body), spec)
    pose, lance = seated(body)
    corners = poses.skinned(made["corners"], made["weights"], pose @ np.linalg.inv(body.rest))
    seat = body.rest[body.at("thigh.L")][2, 3] - 0.115
    move = np.array([0, 0.03, SADDLE - seat])
    return corners + move, made["faces"], made["sheet"], made["picture"], lance, move


def tube(points, wide, sides=3):
    points, corners, faces = np.array(points, float), [], []
    for i, p in enumerate(points):
        way = unit(points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)])
        one = unit(np.cross(way, (0.3, 0.2, 1)))
        two = np.cross(way, one)
        r = wide[i] if np.ndim(wide) else wide
        corners += [p + r * (math.cos(a) * one + math.sin(a) * two) for a in (math.tau * k / sides for k in range(sides))]
    for i in range(len(points) - 1):
        for k in range(sides):
            a, b = i * sides + k, i * sides + (k + 1) % sides
            faces.append((a, b, b + sides, a + sides))
    return corners, faces + [tuple(range(sides))[::-1], tuple(range(len(corners) - sides, len(corners)))]


def thing(name, corners, faces, sheet):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([(-x, -y, z) for x, y, z in corners], [], [tuple(map(int, f)) for f in faces])
    mesh.uv_layers.new(name="uv")
    if sheet is not None:
        mesh.uv_layers["uv"].data.foreach_set("uv", np.asarray(sheet, np.float32).ravel())
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    made = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(made)
    return made


def pictured(name, parts, folder):
    corners, faces, sheet, picture = parts
    made = thing(name, corners, faces, sheet)
    page = np.ones((*picture.shape[:2], 4), np.float32)
    page[..., :3] = np.clip(picture, 0, 1)
    skin.save(page, None, folder, name)
    return skin.picture_on(made, folder, name)


def outside(spot, side):
    reach = np.arange(0.05, 0.9, 0.005)
    line = np.stack([side * reach, np.full_like(reach, -spot[1]), np.full_like(reach, spot[2])], -1)
    inside = reach[smooth_hide(line) < 0.02]
    return np.array([side * max(abs(spot[0]), inside.max() if len(inside) else 0), spot[1], spot[2]])


def tack(lance, move):
    import kit
    at, way = lance[:3, 3] + move, -lance[:3, 1]
    pole, far = [at - way * 0.75, at + way * 1.20, at + way * 1.25, at + way * 1.36], [0.013, 0.013, 0.030, 0.020]
    hand = at + way * poses.FOREGRIP
    corners, faces = tube(pole, far, 4)
    for side in (-1, 1):
        rein = [hand] + [outside(hand + (np.array([side * 0.20, -REIN_END[0], REIN_END[1]]) - hand) * k - (0, 0, 0.22 * k * (1 - k)), side) for k in (0.3, 0.55, 0.8, 1)]
        more, sides = tube(rein, 0.011)
        faces += [tuple(i + len(corners) for i in f) for f in sides]
        corners += more
    made = thing("tack", corners, faces, None)
    made.data.materials.append(kit.plain("tack", (0.018, 0.015, 0.013), 0.6))
    return made


def assemble(folder, size=512):
    *man, lance, move = rider()
    made = {"dewback": pictured("dewback", beast(size), folder), "rider": pictured("rider", man, folder), "tack": tack(lance, move)}
    slim.slim(list(made.values()))
    return made
