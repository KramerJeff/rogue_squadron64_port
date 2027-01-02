import math

import bpy
import numpy as np
import openvdb

FAR = 0.09


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def soft(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def band(x, a, b, edge=0.0015):
    return soft(x, a - edge, a + edge) * (1 - soft(x, b - edge, b + edge))


def smin(a, b, k):
    h = np.maximum(k - np.abs(a - b), 0) / k
    return np.minimum(a, b) - h * h * k * 0.25


def smax(a, b, k):
    return -smin(-a, -b, k)


def ball(p, c, r):
    q = p - np.asarray(c, np.float32)
    r = np.asarray(r, np.float32)
    a = np.sqrt(((q / r) ** 2).sum(-1))
    b = np.sqrt(((q / (r * r)) ** 2).sum(-1))
    return a * (a - 1) / np.maximum(b, 1e-6)


def rod(p, a, b, ra, rb=None):
    rb = ra if rb is None else rb
    a, b = np.asarray(a, np.float32), np.asarray(b, np.float32)
    d = b - a
    t = np.clip(((p - a) @ d) / (d @ d), 0, 1)
    return np.linalg.norm(p - a - t[..., None] * d, axis=-1) - (ra + (rb - ra) * t)


def block(p, c, half, r=0.004, turn=None):
    q = p - np.asarray(c, np.float32)
    if turn is not None:
        q = q @ np.asarray(turn, np.float32)
    q = np.abs(q) - (np.asarray(half, np.float32) - r)
    return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0) - r


def yaw(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], np.float32)


MIX = np.random.default_rng(11).permutation(256).astype(np.int32)
MIX = np.concatenate([MIX, MIX, MIX])
LEVEL = np.random.default_rng(12).uniform(-1, 1, 768).astype(np.float32)


def noise(p, seed=0):
    p = np.asarray(p, np.float32) + np.float32(seed * 7.31)
    low = np.floor(p)
    f = p - low
    f = f * f * (3 - 2 * f)
    i = low.astype(np.int32) & 255
    x, y, z = i[..., 0], i[..., 1], i[..., 2]
    fx, fy, fz = f[..., 0], f[..., 1], f[..., 2]
    a, b = MIX[x], MIX[x + 1]
    rows = []
    for k in (0, 1):
        sides = []
        for m in (a, b):
            sides.append(MIX[m + y + k])
        for up in (0, 1):
            one, two = LEVEL[sides[0] + z + up], LEVEL[sides[1] + z + up]
            rows.append(one + (two - one) * fx)
    near, far = rows[0] + (rows[2] - rows[0]) * fy, rows[1] + (rows[3] - rows[1]) * fy
    return near + (far - near) * fz


def fuzz(p, scale, seed=0, rounds=2):
    return sum(noise(p * (scale * 2 ** i), seed + i * 3) * 0.55 ** i for i in range(rounds))


def crease(n):
    return 1 - 2 * np.abs(n) ** 0.8


class Grid:
    def __init__(s, low, high, step, values=None):
        s.step, s.low = step, np.round(np.asarray(low) / step).astype(int)
        s.size = np.round(np.asarray(high) / step).astype(int) - s.low + 1
        s.values = np.full(s.size, FAR, np.float32) if values is None else values

    def part(s, low, high):
        a = np.maximum(np.floor(np.asarray(low) / s.step).astype(int) - s.low, 0)
        b = np.minimum(np.ceil(np.asarray(high) / s.step).astype(int) - s.low + 1, s.size)
        return tuple(slice(i, j) for i, j in zip(a, b))

    def points(s, cut):
        axes = [((np.arange(c.start, c.stop) + l) * s.step).astype(np.float32) for c, l in zip(cut, s.low)]
        return np.stack(np.meshgrid(*axes, indexing="ij"), -1)

    def at(s, p):
        q = p / s.step - s.low
        q = np.clip(q, 0, s.size - 1.001)
        i = q.astype(int)
        f = (q - i).astype(np.float32)
        v, (x, y, z) = s.values, i.T
        fx, fy, fz = f.T
        low = (v[x, y, z] * (1 - fx) + v[x + 1, y, z] * fx) * (1 - fy) + (v[x, y + 1, z] * (1 - fx) + v[x + 1, y + 1, z] * fx) * fy
        top = (v[x, y, z + 1] * (1 - fx) + v[x + 1, y, z + 1] * fx) * (1 - fy) + (v[x, y + 1, z + 1] * (1 - fx) + v[x + 1, y + 1, z + 1] * fx) * fy
        return low * (1 - fz) + top * fz

    def slope(s, p, h):
        out = np.stack([s.at(p + o) - s.at(p - o) for o in np.eye(3) * h], -1)
        return unit(out)

    def blurred(s, width):
        v = s.values
        n = max(1, int(round(width / s.step)))
        for _ in range(2):
            for axis in range(3):
                pad = [(n + 1, n) if a == axis else (0, 0) for a in range(3)]
                c = np.cumsum(np.pad(v, pad, mode="edge"), axis=axis, dtype=np.float64)
                take = lambda a, b: c[tuple(slice(a, b) if k == axis else slice(None) for k in range(3))]
                v = ((take(2 * n + 1, None) - take(None, -(2 * n + 1))) / (2 * n + 1)).astype(np.float32)
        return Grid(s.low * s.step, (s.low + s.size - 1) * s.step, s.step, v)

    def mesh(s, skip=1):
        g = openvdb.FloatGrid(FAR)
        first = -s.low % skip
        g.copyFromArray(s.values[first[0]::skip, first[1]::skip, first[2]::skip].copy(), ijk=tuple(int(i) for i in (s.low + first) // skip))
        g.transform = openvdb.createLinearTransform(s.step * skip)
        points, quads = g.convertToQuads(0.0)
        quads = quads.astype(int)
        faces = np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
        t = points[faces]
        if np.einsum("ij,ij->", t[:, 0], np.cross(t[:, 1], t[:, 2])) < 0:
            quads = quads[:, ::-1]
        return points, quads


class Shape:
    def __init__(s, p, body=None, cut=None):
        s.p, s.body, s.cut, s.held = p, body, cut, {}
        s.x, s.y, s.z = p[..., 0], p[..., 1], p[..., 2]
        s.ax = np.abs(s.x)

    def skin(s, name="body"):
        if name not in s.held:
            g = s.body[name]
            s.held[name] = g.values[s.cut] if s.cut is not None else g.at(s.p.reshape(-1, 3)).reshape(s.p.shape[:-1])
        return s.held[name]


class Piece:
    def __init__(s, name, low, high, form, paint, bone=None, lean=0.0):
        s.lean = lean
        s.name, s.low, s.high, s.form, s.paint, s.bone = name, np.asarray(low), np.asarray(high), form, paint, bone


def built(pieces, low, high, step, body=None, rough=4):
    grid = Grid(low, high, step)
    for piece in pieces:
        cut = grid.part(piece.low - 0.05, piece.high + 0.05)
        count = [c.stop - c.start for c in cut]
        axes = [((c.start + (np.arange((n + rough - 1) // rough) + 0.5) * rough - 0.5 + l) * step).astype(np.float32) for c, n, l in zip(cut, count, grid.low)]
        far = piece.form(Shape(np.stack(np.meshgrid(*axes, indexing="ij"), -1), body)).astype(np.float32)
        full = far
        for axis, n in enumerate(count):
            at = np.clip((np.arange(n) + 0.5) / rough - 0.5, 0, full.shape[axis] - 1)
            first = np.minimum(at.astype(int), max(full.shape[axis] - 2, 0))
            share = (at - first).astype(np.float32).reshape([-1 if k == axis else 1 for k in range(3)])
            full = np.take(full, first, axis) * (1 - share) + np.take(full, np.minimum(first + 1, full.shape[axis] - 1), axis) * share
        near = np.abs(full) < rough * step * 1.3 + 0.006
        where = np.stack(np.nonzero(near), -1)
        p = ((where + [c.start for c in cut] + grid.low) * step).astype(np.float32)
        if len(p):
            full[near] = piece.form(Shape(p, body))
        grid.values[cut] = np.minimum(grid.values[cut], full)
    return grid


def owner(pieces, p, body=None):
    best, who = np.full(len(p), 1e9), np.zeros(len(p), int)
    for i, piece in enumerate(pieces):
        near = ((p > piece.low - 0.05) & (p < piece.high + 0.05)).all(1)
        if near.any():
            d = piece.form(Shape(p[near].astype(np.float32), body)) - piece.lean
            at = np.where(near)[0]
            win = d < best[at] - 1e-5
            best[at[win]], who[at[win]] = d[win], i
    return who


def outermost(points, quads):
    first = np.arange(len(points))
    while True:
        low = first[quads].min(1)
        fresh = first.copy()
        for k in range(4):
            np.minimum.at(fresh, quads[:, k], low)
        fresh = fresh[fresh]
        if (fresh == first).all():
            break
        first = fresh
    group = first[quads[:, 0]]
    t = points[quads]
    volume = np.einsum("ij,ij->i", t[:, 0], np.cross(t[:, 1], t[:, 2]) + np.cross(t[:, 2], t[:, 3])) / 6
    names, where = np.unique(group, return_inverse=True)
    total = np.bincount(where, volume)
    keep = total[where] > 0.002 * total.max()
    used, index = np.unique(quads[keep], return_inverse=True)
    return points[used], index.reshape(-1, 4)


def distance(grid, points, quads, away):
    made = openvdb.FloatGrid.createLevelSetFromPolygons(points.astype(np.float32), quads=quads.astype(np.uint32), transform=openvdb.createLinearTransform(grid.step), halfWidth=away / grid.step + 3)
    out = Grid(grid.low * grid.step, (grid.low + grid.size - 1) * grid.step, grid.step)
    made.copyToArray(out.values, ijk=tuple(int(i) for i in out.low))
    return out


def closed(grid, gap):
    grown = distance(grid, *outermost(*grid.mesh()), gap)
    grown.values -= gap
    out = distance(grid, *outermost(*grown.mesh()), gap)
    out.values += gap
    return out


def parted(grid, high):
    x, z = ((np.arange(n) + l) * grid.step for n, l in zip(grid.size[[0, 2]], grid.low[[0, 2]]))
    below = z < high
    grid.values[:, :, below] = np.maximum(grid.values[:, :, below], (0.006 - np.abs(x))[:, None, None])
    return grid


def fisted(grid, wrist, middle, half):
    for side in (-1, 1):
        centre = np.array(middle) * (side, 1, 1)
        reach = np.array(half) + 0.06
        cut = grid.part(centre - reach, centre + reach)
        p = grid.points(cut)
        fist = block(p, centre, half, 0.024)
        arm = np.maximum(grid.values[cut], side * p[..., 0] - wrist)
        grid.values[cut] = np.minimum(arm, fist)
    far = np.abs((np.arange(grid.size[0]) + grid.low[0]) * grid.step) > middle[0] + half[0] + 0.03
    grid.values[far] = FAR
    return grid


def lowered(points, quads, count, care=None, sharp=78):
    mesh = bpy.data.meshes.new("low")
    mesh.from_pydata(points.tolist(), [], quads.tolist())
    thing = bpy.data.objects.new("low", mesh)
    bpy.context.collection.objects.link(thing)
    bpy.context.view_layer.objects.active = thing
    first = thing.modifiers.new("first", "DECIMATE")
    first.ratio = min(1, 6 * count / (2 * len(quads)))
    keep = thing.modifiers.new("low", "DECIMATE")
    keep.ratio = min(1, count / (6 * count))
    if care is not None:
        group = thing.vertex_groups.new(name="care")
        levels = np.round(np.clip(care, 0, 1) * 6).astype(int)
        for k in range(9):
            group.add(np.where(levels == k)[0].tolist(), k / 8, "REPLACE")
        keep.vertex_group, keep.vertex_group_factor = "care", 1.0
        keep.invert_vertex_group = True
    thing.select_set(True)
    bpy.ops.object.modifier_apply(modifier="first")
    bpy.ops.object.modifier_apply(modifier="low")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.uv.smart_project(angle_limit=math.radians(sharp), island_margin=0.006, area_weight=0.3)
    bpy.ops.object.mode_set(mode="OBJECT")
    mesh = thing.data
    corners = np.array([v.co[:] for v in mesh.vertices])
    faces = np.array([p.vertices[:] for p in mesh.polygons])
    sheet = np.zeros(len(mesh.loops) * 2, np.float32)
    mesh.uv_layers.active.data.foreach_get("uv", sheet)
    sheet = sheet.reshape(-1, 3, 2)
    bpy.data.objects.remove(thing)
    bpy.data.meshes.remove(mesh)
    return corners, faces, sheet


def texels(faces, sheet, wide, high):
    who, where = np.full((high, wide), -1), np.zeros((high, wide, 3), np.float32)
    size = np.array([wide, high])
    for f, tri in enumerate(sheet * size):
        a, b = np.floor(tri.min(0) - 1).astype(int), np.ceil(tri.max(0) + 1).astype(int)
        a, b = np.maximum(a, 0), np.minimum(b, size - 1)
        if (b < a).any():
            continue
        x, y = np.meshgrid(np.arange(a[0], b[0] + 1) + 0.5, np.arange(a[1], b[1] + 1) + 0.5)
        d = np.array([tri[1] - tri[0], tri[2] - tri[0]])
        area = d[0, 0] * d[1, 1] - d[0, 1] * d[1, 0]
        if abs(area) < 1e-9:
            continue
        px, py = x - tri[0, 0], y - tri[0, 1]
        v = (px * d[1, 1] - py * d[1, 0]) / area
        w = (py * d[0, 0] - px * d[0, 1]) / area
        u = 1 - v - w
        inside = (u > -0.03) & (v > -0.03) & (w > -0.03)
        block_ = who[a[1]:b[1] + 1, a[0]:b[0] + 1]
        fill = inside & ((block_ < 0) | ((u >= 0) & (v >= 0) & (w >= 0)))
        block_[fill] = f
        where[a[1]:b[1] + 1, a[0]:b[0] + 1][fill] = np.stack([u, v, w], -1)[fill]
    return who, where


def spreadout(picture, known, steps=10):
    for _ in range(steps):
        total, count = np.zeros_like(picture), np.zeros(known.shape)
        for a in (-1, 0, 1):
            for b in (-1, 0, 1):
                total += np.roll(picture * known[..., None], (a, b), (0, 1))
                count += np.roll(known, (a, b), (0, 1))
        fresh = ~known & (count > 0)
        picture[fresh] = total[fresh] / count[fresh][:, None]
        known = known | fresh
    return picture


def baked(grid, pieces, corners, faces, sheet, wide, high, body=None, depth=1.0, sharp=0.8):
    who, where = texels(faces, sheet, wide, high)
    used = who >= 0
    f, w = who[used], where[used]
    p = (corners[faces[f]] * w[..., None]).sum(1)
    flat = smooth_ways(grid, corners)
    low = unit((flat[faces[f]] * w[..., None]).sum(1))
    p = p + low * 0.012
    for _ in range(10):
        p = p - low * np.clip(grid.at(p), -0.01, 0.01)[:, None]
    for _ in range(3):
        d = grid.at(p)
        p = p - grid.slope(p, grid.step) * np.clip(d, -0.02, 0.02)[:, None]
    fine = grid.slope(p, grid.step * sharp)
    shade = np.ones(len(p))
    for h, much in ((0.008, 0.45), (0.02, 0.45), (0.045, 0.40)):
        shade *= 1 - much * np.clip(1 - grid.at(p + fine * h) / h, 0, 1)
    light = unit(np.array([0.12, -0.45, 0.88]))
    shade *= np.clip(1 + depth * ((fine - low) @ light), 0.55, 1.35)
    shade *= 0.93 + 0.07 * fine[:, 2]
    colour, mine = np.zeros((len(p), 3)), owner(pieces, p, body)
    for i, piece in enumerate(pieces):
        pick = mine == i
        if pick.any():
            colour[pick] = piece.paint(Shape(p[pick].astype(np.float32), body), fine[pick])
    picture = np.zeros((high, wide, 3))
    picture[used] = np.clip(colour * shade[:, None], 0, 1)
    return spreadout(picture, used)


def smooth_ways(grid, corners):
    return grid.slope(corners, grid.step * 2.2)
