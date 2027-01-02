import functools

import numpy as np

STEEL, LAMP, BEAM = 0, 1, 2
HIGH, HALF, BAYS = 43.0, 3.1, 6
POST, CROSS, TIE = 0.27, 0.17, 0.2
CELLS = dict(steel=(0, 0, 0.25, 1), lamp=(0.25, 0, 0.75, 0.5), back=(0.25, 0.5, 0.75, 1))
NEAR, FAR = 0.95, 0.02
BEAM_COLOUR, BEAM_STRENGTH = (0.70, 0.71, 0.76), 0.62


class Maker:
    def __init__(self):
        self.p, self.n, self.uv, self.part, self.fade = [], [], [], [], []

    def face(self, points, sheet, part=STEEL, fade=None):
        points = np.asarray(points, float)
        sheet, fade = np.asarray(sheet, float), np.asarray([1.0] * len(points) if fade is None else fade)
        for i in range(1, len(points) - 1):
            k = [0, i, i + 1]
            way = np.cross(points[i] - points[0], points[i + 1] - points[0])
            self.p.append(points[k])
            self.n.append(np.tile(way / np.linalg.norm(way), (3, 1)))
            self.uv.append(sheet[k])
            self.part.append(part)
            self.fade.append(fade[k])


def spot(cell, u, v):
    x0, y0, x1, y1 = CELLS[cell]
    return x0 + (x1 - x0) * (0.02 + 0.96 * u), y0 + (y1 - y0) * (0.01 + 0.98 * (1 - v))


def bar(m, a, b, r, n, up=(0, 1, 0), turn=0.0, caps=False):
    a, b = np.array(a, float), np.array(b, float)
    way = (b - a) / np.linalg.norm(b - a)
    side = np.cross(way, up)
    side /= np.linalg.norm(side)
    other = np.cross(way, side)
    t = turn + np.arange(n) * 2 * np.pi / n
    ring = (np.cos(t)[:, None] * side + np.sin(t)[:, None] * other) * r
    long = np.linalg.norm(b - a) / 43
    for i in range(n):
        j = (i + 1) % n
        m.face([a + ring[i], a + ring[j], b + ring[j], b + ring[i]], [spot("steel", i / n, 0), spot("steel", (i + 1) / n, 0), spot("steel", (i + 1) / n, long), spot("steel", i / n, long)])
    if caps:
        m.face(b + ring, [spot("steel", 0.5 + 0.4 * np.cos(q), 0.5 + 0.01 * np.sin(q)) for q in t])


def box(m, low, high, cell="steel"):
    (x0, y0, z0), (x1, y1, z1) = low, high
    P = [(x0, y0, z1), (x1, y0, z1), (x1, y0, z0), (x0, y0, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)]
    for f in ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)):
        m.face([P[i] for i in f], [spot(cell, *c) for c in ((0, 0), (1, 0), (1, 0.2), (0, 0.2))])


def mast(m):
    corners = [(-HALF, HALF), (HALF, HALF), (HALF, -HALF), (-HALF, -HALF)]
    for x, z in corners:
        bar(m, (x, 0, z), (x, HIGH, z), POST * 2 ** 0.5, 4, (1, 0, 0), np.pi / 4)
    step = HIGH / BAYS
    for k in range(4):
        (ax, az), (bx, bz) = corners[k], corners[(k + 1) % 4]
        for i in range(BAYS + 1):
            y = min(max(i * step, TIE), HIGH - TIE)
            bar(m, (ax, y, az), (bx, y, bz), TIE * 2 ** 0.5, 4, (0, 1, 0), np.pi / 4)
        for i in range(BAYS):
            bar(m, (ax, i * step, az), (bx, (i + 1) * step, bz), CROSS * 1.25, 3)
            bar(m, (bx, i * step, bz), (ax, (i + 1) * step, az), CROSS * 1.25, 3)


def lamp(m):
    near, far = np.array([(-3.54, 47.15, -0.52), (3.54, 47.15, -0.52)]), np.array([(4.87, 53.05, -6.61), (-4.87, 53.05, -6.61)])
    front = np.vstack([near, far])
    out = np.cross(front[1] - front[0], front[2] - front[0])
    out /= np.linalg.norm(out)
    if out[2] > 0:
        front, out = front[[1, 0, 3, 2]], -out
    middle = front.mean(0)
    thick = 1.27
    ring = lambda k, d: middle + (front - middle) * k + out * d
    levels = [ring(1, 0), ring(1, -thick * 0.55), ring(0.9, -thick), ring(0.5, -thick * 1.75)]
    rim, glass = ring(0.8, 0), ring(0.8, -0.3)
    flat = np.array([(0, 0), (1, 0), (1, 1), (0, 1)], float)
    inner = 0.5 + (flat - 0.5) * 0.8
    for i in range(4):
        j = (i + 1) % 4
        m.face([front[i], front[j], rim[j], rim[i]], [spot("lamp", *q) for q in (flat[i], flat[j], inner[j], inner[i])])
        m.face([rim[i], rim[j], glass[j], glass[i]], [spot("lamp", *q) for q in (inner[i], inner[j], inner[j], inner[i])])
        for a, b, v in zip(levels[:-1], levels[1:], (0.1, 0.4, 0.7)):
            m.face([a[j], a[i], b[i], b[j]], [spot("steel", 0, v), spot("steel", 1, v), spot("steel", 1, v + 0.06), spot("steel", 0, v + 0.06)])
    m.face(glass, [spot("lamp", *q) for q in inner], LAMP)
    m.face(levels[-1][::-1], [spot("back", *q) for q in flat[::-1]])


def beam(m):
    start = np.array([(3.32, 51.98, -5.53), (2.46, 48.12, -1.55), (-2.46, 48.12, -1.55), (-3.32, 51.98, -5.53)])
    end = np.array([(13.74, 25.26, -38.64), (10.04, 8.76, -21.63), (-10.04, 8.76, -21.63), (-13.74, 25.26, -38.64)])
    sheet = [spot("steel", 0.5, 0.5)] * 4
    for i in range(4):
        j = (i + 1) % 4
        pts = [start[i], end[i], end[j], start[j]]
        way = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        if way @ (np.mean(pts, 0) - (start.mean(0) + end.mean(0)) / 2) < 0:
            m.face([start[i], start[j], end[j], end[i]], sheet, BEAM, (NEAR, NEAR, FAR, FAR))
        else:
            m.face(pts, sheet, BEAM, (NEAR, FAR, FAR, NEAR))


@functools.lru_cache(None)
def model():
    m = Maker()
    mast(m)
    box(m, (-3.37, HIGH - 0.3, -3.37), (3.37, HIGH + 0.12, 3.37))
    bar(m, (0, HIGH, 0), (0, 47.9, 0), 0.6, 8, (1, 0, 0))
    lamp(m)
    beam(m)
    return dict(p=np.array(m.p), n=np.array(m.n), uv=np.array(m.uv), part=np.array(m.part), fade=np.array(m.fade))


def mats(scene):
    import searchlight_paint
    sheet = scene.texture(np.rint(searchlight_paint.searchlight_sheet() * 255).astype(np.uint8))
    return dict(steel=scene.mat("steel", tex=sheet), lamp=scene.mat("lamp", emit=1.0, tex=sheet), beam=scene.mat("beam", BEAM_COLOUR, emit=1.0))


def build(scene, m):
    made = model()
    for part, name in ((STEEL, "steel"), (LAMP, "lamp"), (BEAM, "beam")):
        mine = made["part"] == part
        scene.add(made["p"][mine].astype("f4"), made["n"][mine].astype("f4"), made["uv"][mine].astype("f4"), m[name])


def see_through(name, places):
    return BEAM_STRENGTH * np.where(places[..., 1] > HIGH, NEAR, FAR) if name == "beam" else None


BUILDINGS = dict(i_ltsrc_hi=build)
HEIGHTS = dict(i_ltsrc_hi=13814)
BRIGHTNESS = dict(i_ltsrc_hi=(0.6, 0.6, 0.6))
