import numpy as np
import openvdb

import clothes as c
import heads as h
import real as r
from sculpt import Grid, Piece, baked, band, built, closed, fisted, lowered, outermost, owner, parted, smax, smooth_ways, soft

BODY, HEAD, SHEET = 1024, 512, (1536, 1024)
COUNTS, SHRINK = (350, 130), 2
LOW, HIGH, STEP = np.array([-0.95, -0.31, -0.02]), np.array([0.95, 0.34, 1.68]), 0.005
OLIVE, SAND, CREAM, RUST = (0.27, 0.26, 0.17), (0.60, 0.50, 0.35), (0.74, 0.69, 0.57), (0.42, 0.24, 0.15)
BROWN, DARK, TAN, BLUE = (0.30, 0.215, 0.14), (0.205, 0.195, 0.185), (0.56, 0.47, 0.32), (0.21, 0.27, 0.33)
LEATHER = (0.17, 0.115, 0.08)
ORANGE = (0.80, 0.315, 0.105)


def civilians():
    return {
        "traveller": lambda: dict(label="Traveller", tall=1.0, cape=TAN,
                          head=r.head("old_caucasian_male", age=0.75, hair="short01", close=0.014, line=0.082, colour=(0.56, 0.545, 0.52), brow_colour=(0.36, 0.34, 0.32), eyes="blue", stubble=0.35, features={"nose/nose-hump-incr": 0.4}),
                          body=[c.hands((0.66, 0.45, 0.35)), c.boots(LEATHER), c.trousers(DARK, 0.018), c.top(BROWN, 0.975, 0.020, 0.705, 0.014, seed=3), c.belt(LEATHER, 0.985), c.shawl(TAN)]),
        "townsman": lambda: dict(label="Townsman", tall=1.02, head=r.head("young_caucasian_male", hair="short02", close=0.012, colour=(0.20, 0.13, 0.08), stubble=0.5, eyes="brown", features={"head/head-square": 0.5, "nose/nose-scale-horiz-incr": 0.4}, hat=h.cap((0.30, 0.25, 0.185), (0.18, 0.14, 0.10))),
                         body=[c.hands((0.68, 0.46, 0.345)), c.boots((0.21, 0.145, 0.095), 0.36), c.trousers((0.17, 0.165, 0.17), 0.020, seed=5), (shirt := c.top(CREAM, 0.965, 0.018, 0.700, 0.016, seed=6)), c.vest((0.52, 0.40, 0.25), shirt), c.belt(LEATHER, 0.975, 0.020, 0.044), c.collar(CREAM, 1.535)]),
        "farmer": lambda: dict(label="Moisture farmer", tall=0.98, head=r.head("young_caucasian_male", hair="short02", close=0.022, part=0.28, colour=(0.46, 0.32, 0.17), eyes="lightblue", features={"head/head-oval": 0.6, "chin/chin-cleft-incr": 0.7}, tint=(1.0, 0.93, 0.88)),
                       body=[c.hands((0.74, 0.525, 0.40)), c.boots((0.50, 0.42, 0.31), 0.37, wraps=(0.66, 0.59, 0.46)), c.trousers((0.56, 0.50, 0.40), 0.012, seed=7), c.top(CREAM, 0.70, 0.020, 0.690, 0.020, seed=8, flare=0.055, marks=wrapped), c.belt((0.33, 0.235, 0.15), 1.005, 0.026, 0.044, pouches=((0.115, -0.115, 0.55),))]),
        "woman": lambda: dict(label="Townswoman", tall=0.94, head=r.head("young_asian_female", woman=1, race={"asian": 0.4, "caucasian": 0.6}, colour=(0.07, 0.05, 0.04), eyes="brown", tint=(0.84, 0.77, 0.72), ears=False, hat=h.scarf((0.60, 0.50, 0.36)), tall=0.226),
                      body=[c.hands((0.58, 0.38, 0.275)), c.boots((0.26, 0.18, 0.12), 0.24), c.top((0.47, 0.245, 0.165), 0.26, 0.010, 0.700, 0.018, 0.007, seed=10, flare=0.095, marks=hemmed), c.belt((0.36, 0.28, 0.17), 1.045, 0.034, 0.040)]),
        "mechanic": lambda: dict(label="Dock worker", tall=1.03, head=r.head("young_african_male", race={"african": 1.0}, hair="short04", close=0.007, colour=(0.045, 0.040, 0.038), stubble=0.3, features={"head/head-square": 0.5}, tint=(1.1, 1.08, 1.08)),
                         body=[c.hands((0.33, 0.21, 0.145)), c.boots((0.14, 0.125, 0.115), 0.33), c.trousers(BLUE, 0.022, seed=12), c.top(BLUE, 0.975, 0.022, 0.560, 0.015, seed=13, marks=seams), c.belt((0.36, 0.26, 0.16), 0.99, 0.028, 0.044, pouches=((0.12, -0.11, 0.6), (-0.12, -0.11, -0.6), (0.155, 0.03, 1.5))), c.collar(BLUE, 1.535)], arms=(0.33, 0.21, 0.145)),
        "trader": lambda: dict(label="Trader", tall=1.0, head=r.head("middleage_caucasian_male", race={"caucasian": 0.7, "african": 0.3}, age=0.35, hair="short01", close=0.018, colour=(0.12, 0.075, 0.05), beard=0.45, features={"head/head-round": 0.6, "nose/nose-hump-incr": 0.7}, tint=(0.82, 0.74, 0.68)),
                       body=[c.hands((0.55, 0.36, 0.26)), c.boots((0.13, 0.095, 0.075), 0.335), c.trousers((0.42, 0.36, 0.27), 0.016, seed=14), c.top((0.19, 0.265, 0.245), 0.52, 0.024, 0.700, 0.015, 0.007, seed=15, belly=1.12, flare=0.060, marks=coat), c.belt((0.34, 0.18, 0.11), 1.02, 0.036, 0.052), c.collar((0.16, 0.22, 0.205), 1.550)]),
    }


def pilots():
    suit = lambda seed, tone=1.0: c.flight_suit(np.multiply(ORANGE, tone), seed)
    return {
        "dark": lambda: dict(label="Dark hair", tall=1.0, body=suit(2), head=r.head("young_caucasian_male2", hair="short02", close=0.020, part=-0.24, colour=(0.12, 0.075, 0.045), stubble=0.2, eyes="brown")),
        "fair": lambda: dict(label="Fair hair", tall=0.97, body=suit(3, 1.04), head=r.head("young_caucasian_male", hair="short01", close=0.018, part=0.16, line=0.074, colour=(0.56, 0.42, 0.24), brow_colour=(0.36, 0.25, 0.14), eyes="blue", features={"head/head-oval": 0.7})),
        "crop": lambda: dict(label="Cropped hair", tall=1.02, body=suit(4, 0.95), head=r.head("young_african_male", race={"african": 1.0}, hair="short04", close=0.006, colour=(0.045, 0.040, 0.038), features={"head/head-oval": 0.6}, tint=(1.15, 1.12, 1.1))),
        "woman": lambda: dict(label="Tied-back hair", tall=0.94, body=suit(5, 1.0), head=r.head("young_caucasian_female2", woman=1, hair="ponytail01", colour=(0.30, 0.165, 0.09), eyes="green", tall=0.226, tint=(1.0, 0.95, 0.92))),
        "liner": lambda: dict(label="Flight cap", tall=1.0, body=suit(6, 1.02), head=r.head("middleage_caucasian_male", age=0.3, colour=(0.24, 0.16, 0.10), stubble=0.55, eyes="blue", features={"head/head-rectangular": 0.5}, ears=False, hat=h.liner((0.60, 0.60, 0.585)))),
    }


def troopers():
    return {"trooper": lambda: dict(label="Stormtrooper", tall=1.0, body=c.trooper_body(), head=dict(pieces=c.helmet(), grids={}), counts=(350, 150), depth=0.8, sharp=1.8, finer=2)}


def wrapped(k, s, n):
    at = s.x * 0.9 + (s.z - 1.20) * 0.55
    return k * (1 - 0.38 * (s.y < 0.02) * (s.z > 1.02) * np.exp(-((at - 0.02) / 0.004) ** 2))[:, None] * (1 - 0.15 * (s.y < 0.02) * (s.z > 1.02) * (at > 0.02))[:, None]


def hemmed(k, s, n):
    k = h.over(k, (0.62, 0.50, 0.30), band(s.z, 0.300, 0.325) + band(s.z, 0.335, 0.342))
    return h.over(k, (0.62, 0.50, 0.30), band(s.ax, 0.670, 0.690) * (s.ax > 0.4))


def seams(k, s, n):
    pocket = np.maximum(np.abs(s.ax - 0.080) / 0.040, np.abs(s.z - 1.335) / 0.045)
    k = k * (1 - 0.35 * np.exp(-(s.x / 0.0025) ** 2) * (s.y < 0))[:, None]
    return k * (1 - 0.30 * (s.y < 0) * band(pocket, 0.94, 1.03, 0.02))[:, None]


def coat(k, s, n):
    edge = s.x - 0.030 - 0.10 * np.clip(0.95 - s.z, 0, 0.5)
    k = h.over(k, np.array([0.45, 0.38, 0.27]), (s.y < 0) * band(edge, -0.008, 0.008) * (s.z < 1.50))
    return h.over(k, np.array([0.45, 0.38, 0.27]), band(s.ax, 0.670, 0.695) * (s.ax > 0.4))


def body_grids(path, body):
    if path.exists():
        found = np.load(path)
        return {k: Grid(LOW, HIGH, STEP, found[k]) for k in found.files}
    made = openvdb.FloatGrid.createLevelSetFromPolygons(body.corners.astype(np.float32), triangles=body.faces.astype(np.uint32), transform=openvdb.createLinearTransform(STEP), halfWidth=18.0)
    raw = Grid(LOW, HIGH, STEP)
    made.copyToArray(raw.values, ijk=tuple(int(i) for i in raw.low))
    out = {"raw": raw, "soft": raw.blurred(0.006), "smooth": raw.blurred(0.016)}
    np.savez(path, **{k: v.values for k, v in out.items()})
    return out


def nearest(body, points):
    out = np.zeros((len(points), len(body.bones)), np.float32)
    for a in range(0, len(points), 400):
        p = points[a:a + 400]
        d = np.sqrt(((p[:, None] - body.corners[None]) ** 2).sum(-1))
        near = np.argpartition(d, 8, axis=1)[:, :8]
        w = 1 / (np.take_along_axis(d, near, 1) + 0.006) ** 2
        out[a:a + 400] = (body.weights[near] * w[..., None]).sum(1) / w.sum(1)[:, None]
    return out


def held(body, points, pieces, who):
    w = nearest(body, points)
    one = lambda name: body.at(name)
    for side in "LR":
        fingers = [i for i, n in enumerate(body.bones) if n.endswith("." + side) and any(k in n for k in ("f_", "thumb", "palm"))]
        w[:, one("hand." + side)] += w[:, fingers].sum(1)
        w[:, fingers] = 0
    for i, piece in enumerate(pieces):
        pick = np.where(who == i)[0]
        if piece.bone == "skirt":
            pick = np.where((who == i) & (points[:, 2] < 0.96) & (np.abs(points[:, 0]) < 0.36))[0]
            p = points[pick]
            t, low = 0.88 * (1 - soft(p[:, 2], 0.60, 0.96)), 0.55 * (1 - soft(p[:, 2], 0.20, 0.52))
            left = soft(p[:, 0], -0.11, 0.11)
            w[pick] = 0
            w[pick, one("hips")] = 1 - t
            for side, share in (("L", left), ("R", 1 - left)):
                w[pick, one("thigh." + side)] = t * share * (1 - low)
                w[pick, one("shin." + side)] = t * share * low
        elif piece.bone == "head":
            z = points[pick, 2]
            t = soft(z, 1.555, 1.625)
            w[pick] = 0
            w[pick, one("head")] = t
            u = soft(z, 1.47, 1.54)
            w[pick, one("neck")] = (1 - t) * u
            w[pick, one("spine.003")] = (1 - t) * (1 - u)
        elif piece.bone:
            for side, mine in (("L", points[pick, 0] >= 0), ("R", points[pick, 0] < 0)):
                name = piece.bone if "DEF-" + piece.bone in body.bones else f"{piece.bone}.{side}"
                w[pick[mine]] = 0
                w[pick[mine], one(name)] = 1
    return w


def person(body, grids, spec):
    body_count, head_count = spec.get("counts", COUNTS)
    pieces = list(spec["body"])
    if "arms" in spec:
        pieces.insert(0, Piece("arms", (-0.72, -0.05, 1.33), (0.72, 0.19, 1.55), lambda s: smax(s.skin("soft"), 0.5 - s.ax, 0.01), h.cloth_paint(spec["arms"], 9, 0.05)))
    out, at = [], 0
    for which, parts, low, high, step, count, size, place in (("body", pieces, LOW, HIGH, STEP, body_count, BODY, (0, 0)), ("head", spec["head"]["pieces"], h.LOW, h.HIGH, 0.0024, head_count, HEAD, (BODY, 0))):
        grids = spec["head"]["grids"] if which == "head" else grids
        grid = built(parts, low, high, step, grids)
        skin = closed(grid, 0.006)
        if which == "body":
            skin = fisted(skin, 0.765, (0.80, 0.066, 1.428), (0.058, 0.046, 0.036))
        if which == "body" and not any(p.bone == "skirt" for p in parts):
            skin = parted(skin, 0.82)
        corners, faces, sheet = lowered(*outermost(*skin.mesh(1 if which == "body" else 2)), count)
        more = spec.get("finer", 1) if which == "head" else 1
        picture = baked(grid if which == "body" or "finer" in spec else skin, parts, corners, faces, sheet, size * more, size * more, grids, spec.get("depth", 1.0) * (1 if which == "body" else 0.75), spec.get("sharp", 0.8))
        picture = picture.reshape(size, more, size, more, 3).mean((1, 3))
        who = owner(parts, corners, grids)
        weights = held(body, corners, parts, who)
        out.append(dict(corners=corners, faces=faces + at, sheet=(sheet * size + place) / SHEET, weights=weights, ways=smooth_ways(grid, corners), picture=picture, place=place))
        at += len(corners)
    atlas = np.zeros((SHEET[1], SHEET[0], 3))
    for o in out:
        x, y = o["place"]
        high, wide = o["picture"].shape[:2]
        atlas[y:y + high, x:x + wide] = o["picture"]
    return dict({k: np.concatenate([o[k] for o in out]) for k in ("corners", "faces", "sheet", "weights", "ways")}, picture=atlas)
