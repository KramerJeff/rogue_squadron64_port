from pathlib import Path

import bpy
import numpy as np
import openvdb
from mathutils import Vector
from mathutils.bvhtree import BVHTree

import heads
from heads import HIGH, LOW, PLACE, over, whiskers
from sculpt import Grid, Piece, crease, noise, smax, soft

HOME = Path(__file__).resolve().parents[3] / "build/people/makehuman"
STEP = 0.0024
KEPT = {}


def obj(path, group=None):
    places, sheet, faces, uvs, on = [], [], [], [], group is None
    for line in path.read_text().splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "v":
            places.append([float(x) for x in w[1:4]])
        elif w[0] == "vt":
            sheet.append([float(x) for x in w[1:3]])
        elif w[0] == "g" and group:
            on = w[1] == group
        elif w[0] == "f" and on:
            c = [x.split("/") for x in w[1:]]
            for k in range(1, len(c) - 1):
                t = (c[0], c[k], c[k + 1])
                faces.append([int(x[0]) - 1 for x in t])
                uvs.append([int(x[1]) - 1 for x in t])
    return np.array(places), np.array(sheet), np.array(faces), np.array(uvs)


def base():
    if "base" not in KEPT:
        KEPT["base"] = obj(HOME / "data/3dobjs/base.obj", "body")
    return KEPT["base"]


def push(places, name, much):
    path = HOME / "data/targets" / (name + ".target")
    if name not in KEPT:
        rows = [line.split() for line in path.read_text().splitlines() if line and line[0] not in "#\""]
        KEPT[name] = np.array([int(r[0]) for r in rows], int), np.array([[float(x) for x in r[1:4]] for r in rows]).reshape(-1, 3)
    at, by = KEPT[name]
    places[at] += by * much


def body_of(woman, race, age, features):
    places = base()[0].copy()
    sex = "female" if woman else "male"
    for years, share in (("young", 1 - age), ("old", age)):
        if share > 0:
            push(places, f"macrodetails/universal-{sex}-{years}-averagemuscle-averageweight", share)
            for kind, much in race.items():
                push(places, f"macrodetails/{kind}-{sex}-{years}", share * much)
    for name, much in features.items():
        names = [name] if (HOME / "data/targets" / (name + ".target")).exists() else [name.replace("/", "/l-", 1), name.replace("/", "/r-", 1)]
        for n in names:
            push(places, n, much)
    return places


def worn(path, places):
    rows, scale, on = [], [1, 1, 1], False
    for line in path.read_text().splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] in ("x_scale", "y_scale", "z_scale"):
            k = "xyz".index(w[0][0])
            scale[k] = abs(places[int(w[1])][k] - places[int(w[2])][k]) / float(w[3])
        elif w[0] == "verts":
            on = True
        elif on and w[0].lstrip("-").isdigit():
            v = [float(x) for x in w]
            rows.append([v[0], v[0], v[0], 1, 0, 0, 0, 0, 0] if len(v) == 1 else (v + [0.0] * 9)[:9])
        elif on and w[0] != "material":
            on = False
    r = np.array(rows)
    at = r[:, :3].astype(int)
    return (places[at] * r[:, 3:6, None]).sum(1) + r[:, 6:9] * scale


def picture(path):
    key = str(path)
    if key not in KEPT:
        image = bpy.data.images.load(key)
        wide, high = image.size
        px = np.empty(wide * high * 4, np.float32)
        image.pixels.foreach_get(px)
        KEPT[key] = px.reshape(high, wide, 4)
        bpy.data.images.remove(image)
    return KEPT[key]


def looked(image, uv, blur=1):
    high, wide = image.shape[:2]
    x, y = np.mod(uv[:, 0], 1) * wide - 0.5, np.mod(uv[:, 1], 1) * high - 0.5
    out = 0
    for dx in (-blur, 0, blur):
        for dy in (-blur, 0, blur):
            out = out + image[np.clip(y + dy, 0, high - 1).astype(int), np.clip(x + dx, 0, wide - 1).astype(int)]
    return out / 9


class Surface:
    def __init__(s, places, sheet, faces, uvs, image):
        s.places, s.faces, s.image = places, faces, image
        s.uv = sheet[uvs]
        s.tree = BVHTree.FromPolygons(places.tolist(), faces.tolist())

    def near(s, points, far=0.03):
        who, gap = np.full(len(points), -1), np.full(len(points), 9.0, np.float32)
        spot = np.zeros((len(points), 3))
        for i, p in enumerate(points.tolist()):
            hit = s.tree.find_nearest(Vector(p), far)
            if hit[0] is not None:
                who[i], gap[i], spot[i] = hit[2], hit[3], hit[0][:]
        ok = who >= 0
        t = s.places[s.faces[who[ok]]]
        a, b, c = t[:, 0], t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
        q = spot[ok] - a
        bb, cc, bc, qb, qc = (b * b).sum(1), (c * c).sum(1), (b * c).sum(1), (q * b).sum(1), (q * c).sum(1)
        det = np.maximum(bb * cc - bc * bc, 1e-14)
        v, w = (cc * qb - bc * qc) / det, (bb * qc - bc * qb) / det
        uv = np.zeros((len(points), 2))
        m = s.uv[who[ok]]
        uv[ok] = m[:, 0] * (1 - v - w)[:, None] + m[:, 1] * v[:, None] + m[:, 2] * w[:, None]
        return gap, uv


def solid(places, faces):
    g = openvdb.FloatGrid.createLevelSetFromPolygons(places.astype(np.float32), triangles=faces.astype(np.uint32), transform=openvdb.createLinearTransform(STEP), halfWidth=16.0)
    out = Grid(LOW, HIGH, STEP)
    values = np.zeros(out.size, np.float32)
    g.copyToArray(values, ijk=tuple(int(i) for i in out.low))
    out.values = values
    return out


def capped(places, faces):
    edges = {}
    for t in faces:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            edges[(a, b)] = edges.get((a, b), 0) + 1
    rim = [(a, b) for a, b in edges if (b, a) not in edges]
    if not rim:
        return places, faces
    after = dict(rim)
    extra, more, seen = [], [], set()
    for start in list(after):
        if start in seen:
            continue
        loop, v = [], start
        while v in after and v not in seen:
            seen.add(v)
            loop.append(v)
            v = after[v]
        if len(loop) > 2:
            middle = len(places) + len(extra)
            extra.append(places[loop].mean(0))
            more += [(loop[(i + 1) % len(loop)], loop[i], middle) for i in range(len(loop))]
    return np.concatenate([places, extra]), np.concatenate([faces, more])


def hair_solid(places, sheet, faces, uvs, image, skull):
    rng = np.random.default_rng(5)
    t = places[faces]
    area = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) / 2
    pick = rng.choice(len(faces), 420000, p=area / area.sum())
    w = rng.dirichlet((1, 1, 1), len(pick))
    spots = (t[pick] * w[..., None]).sum(1)
    clear = looked(image, (sheet[uvs[pick]] * w[..., None]).sum(1), 0)[:, 3]
    spots = spots[clear > 0.45]
    out = Grid(LOW, HIGH, STEP)
    count = np.zeros(out.size, np.float32)
    at = np.round(spots / STEP - out.low).astype(int)
    at = at[((at >= 0) & (at < out.size)).all(1)]
    np.add.at(count, tuple(at.T), 1)
    dense = Grid(LOW, HIGH, STEP, np.minimum(count, 2.0)).blurred(STEP * 1.0)
    out.values = np.clip((0.11 - dense.values) * 0.055, -0.006, 0.02)
    between = (skull.values < 0.012) & (skull.values > -0.02)
    near = Grid(LOW, HIGH, STEP, (out.values < 0).astype(np.float32)).blurred(STEP * 2).values
    out.values[between & (near > 0.10)] = np.minimum(out.values, -0.002)[between & (near > 0.10)]
    points, quads = out.mesh()
    return solid(points, np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]]))


def sphere(points):
    a = np.concatenate([2 * points, np.ones((len(points), 1))], 1)
    got = np.linalg.lstsq(a, (points ** 2).sum(1), rcond=None)[0]
    return got[:3], np.sqrt(got[3] + got[:3] @ got[:3])


def head(skin, woman=0, race=None, age=0.0, features=None, hair=None, colour=None, brows="eyebrow001", brow_colour=None, eyes="brown", beard=0.0, stubble=0.0, hat=None, tint=(1, 1, 1), thin=0.0, close=None, part=0.0, line=0.068, ears=True, tall=0.236):
    places = body_of(woman, race or {"caucasian": 1.0}, age, features or {})
    _, sheet, faces, uvs = base()
    kept = places[faces][:, :, 1]
    top = places[faces.reshape(-1)][:, 1].max()
    mine = (kept.min(1) > top - 3.25) & (np.abs(places[faces][:, :, 0]).max(1) < 1.05)
    faces, uvs = faces[mine], uvs[mine]
    face = places[np.unique(faces)]
    front = face[(face[:, 1] > top - 2.6) & (np.abs(face[:, 0]) < 0.25)]
    low = front[(front[:, 2] > front[:, 2].max() - 0.75)][:, 1]
    chin = front[(front[:, 2] > front[:, 2].max() - 0.62) & (front[:, 1] > top - 2.45)][:, 1].min()
    grow = tall / (top - chin)
    skullish = face[(face[:, 1] > top - 1.2)]
    centre = np.array([0, top, (skullish[:, 2].max() + skullish[:, 2].min()) / 2])
    move = lambda p: np.stack([(p[:, 0]) * grow, -(p[:, 2] - centre[2]) * grow + 0.002, (p[:, 1] - top) * grow + 1.836], 1)
    shape = move(places)
    used = np.unique(faces)
    back = np.full(len(shape), -1)
    back[used] = np.arange(len(used))
    closed = capped(shape[used], back[faces])
    skull = solid(*closed)
    surfaces = {"skin": Surface(shape, sheet, faces, uvs, picture(next((HOME / "pack/skins" / skin).glob("*diffuse*.png"))))}
    eye = next((HOME / "pack/eyes").glob("low-poly/*.obj"))
    _, es, ef, eu = obj(eye)
    ep = move(worn(eye.with_suffix(".mhclo"), places))
    surfaces["eyes"] = Surface(ep, es, ef, eu, picture(next((HOME / "pack/eyes/materials").glob(f"{eyes}*eye.png"))))
    where = skull.points(tuple(slice(0, n) for n in skull.size))
    for side in (1, -1):
        middle, size = sphere(ep[ep[:, 0] * side > 0])
        skull.values = np.minimum(skull.values, np.linalg.norm(where - middle, axis=-1) - size)
    neck = np.hypot(where[..., 0], where[..., 1] - 0.018) - 0.064 - 5.0 * np.clip(where[..., 2] - 1.598, 0, 1) - 0.6 * np.clip(where[..., 2] - 1.560, 0, 0.02)
    skull.values = smax(skull.values, neck, 0.012).astype(np.float32)
    if not ears:
        skull.values = smax(skull.values, np.abs(where[..., 0]) - 0.074, 0.010).astype(np.float32)
    _, bs, bf, bu = obj(HOME / f"pack/eyebrows/{brows}/{brows}.obj")
    surfaces["brows"] = Surface(move(worn(HOME / f"pack/eyebrows/{brows}/{brows}.mhclo", places)), bs, bf, bu, picture(next((HOME / f"pack/eyebrows/{brows}").glob("*.png"))))
    grids = {"skull": skull}
    marks = dict(chin=(chin - top) * grow + 1.836)
    tone = np.asarray(colour if colour is not None else (0.12, 0.08, 0.05), float)
    brow_tone = np.asarray(brow_colour if brow_colour is not None else tone * 0.8, float)

    def skin_paint(s, n):
        gap, uv = surfaces["skin"].near(s.p)
        c = looked(surfaces["skin"].image, uv)[:, :3] * np.asarray(tint)
        flesh = c.copy()
        eye_gap, eye_uv = surfaces["eyes"].near(s.p, 0.006)
        seen = eye_gap < gap - 0.0002
        if seen.any():
            look = looked(surfaces["eyes"].image, eye_uv[seen], 0)[:, :3]
            c[seen] = (0.62 * look + 0.38 * look.mean(1)[:, None]) * 0.76
        lid = np.exp(-((eye_gap - gap) / 0.0011) ** 2) * (eye_gap < 0.004)
        c = over(c, flesh.mean(1)[:, None] * np.array((0.34, 0.24, 0.20)), 0.8 * lid * (~seen))
        brow_gap, brow_uv = surfaces["brows"].near(s.p, 0.008)
        mask = np.where(brow_gap < 0.007, looked(surfaces["brows"].image, brow_uv, 1)[:, 3], 0)
        c = over(c, brow_tone, np.clip(mask * 1.25, 0, 0.92) * (~seen))
        if stubble or beard:
            z = (s.z - marks["chin"]) / 0.236
            a = np.arctan2(np.abs(s.x), -(s.y + 0.0))
            zone = (1 - soft(z, 0.235, 0.30)) * soft(z, -0.16, -0.02) * (1 - soft(a, 1.15, 1.45))
            zone = zone * (1 - np.exp(-(s.x / 0.024) ** 4 - ((z - 0.205) / 0.040) ** 4))
            c = over(c, c * 0.35 + tone * 0.35, max(stubble, 0.8 * (beard > 0)) * zone * (0.9 + 0.35 * noise(s.p * 420, 2)))
        return c

    pieces = [Piece("skin", LOW, HIGH, lambda s: s.skin("skull"), skin_paint, "head")]
    if hair:
        folder = HOME / "pack/hair" / hair
        hp, hs, hf, hu = obj(folder / f"{hair}.obj")
        art = picture(next(folder.glob("*diffuse.png")))
        hp = move(worn(folder / f"{hair}.mhclo", places))
        grids["hair"] = hair_solid(hp, hs, hf, hu, art, skull)
        solid_art = art.copy()
        weight = art[..., 3:4]
        mean = (art[..., :3] * weight).sum((0, 1)) / weight.sum()
        solid_art[..., :3] = art[..., :3] * weight + mean * (1 - weight)
        locks = Surface(hp, hs, hf, hu, solid_art)
        bright = mean.mean()

        def hair_paint(s, n):
            gap, uv = locks.near(s.p)
            grey = looked(solid_art, uv, 0)[:, :3].mean(1) / bright
            grey = np.where(gap < 0.03, grey, 1.0)
            p = s.p - PLACE
            turn = np.arctan2(p[:, 0], -p[:, 1] - 0.02)
            fine = noise(np.stack([turn * 34 + 0.7 * np.sin(p[:, 2] * 50), p[:, 2] * 14, p[:, 1] * 14], -1).astype(np.float32), 33)
            shine = 0.20 * np.exp(-((n[:, 2] - 0.72) / 0.18) ** 2)
            return np.maximum(tone, 0.045) * np.clip(0.70 + 0.32 * grey + shine * 1.5 + 0.34 * fine, 0.35, 1.9)[:, None]

        def hair_form(s):
            p = s.p - PLACE
            turn = np.arctan2(p[..., 0], -p[..., 1] - 0.02)
            strand = noise(np.stack([turn * 9 + 0.7 * np.sin(p[..., 2] * 50), p[..., 2] * 11, p[..., 1] * 11], -1).astype(np.float32), 31)
            lump = 0.0042 * crease(strand)
            d = s.skin("hair") + thin + lump
            if close:
                d = smax(d, s.skin("skull") - close * (0.55 + 0.45 * soft(p[..., 2], -0.06, 0.07))+ lump, 0.004)
                side = np.abs(np.arctan2(p[..., 0], -p[..., 1] + 0.012))
                edge = line + part * p[..., 0] + 0.010 * strand - 0.016 * soft(side, 0.25, 0.62) - 0.34 * soft(side, 0.74, 1.12)
                d = smax(d, edge - p[..., 2], 0.006)
            return smax(d, s.skin("skull") - 0.010, 0.006) if hat else d

        pieces.append(Piece("hair", LOW, HIGH, hair_form, hair_paint, "head", 0.0010))
    if beard:
        k = dict(heads.PLAIN, beard=beard, hair=tuple(tone))
        lift = np.array([0, 0, marks["chin"] - (PLACE[2] - 0.110)], np.float32)
        pieces.append(Piece("beard", LOW, HIGH, lambda s: whiskers((s.p - PLACE - lift).astype(np.float32), k, s.skin("skull")), heads.hair_paint(k, 4), "head"))
    if hat:
        pieces += hat(dict(heads.PLAIN))
    return dict(pieces=pieces, grids=grids)
