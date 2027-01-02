import hashlib
import json
import math
import multiprocessing
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
PARTS = ROOT / "build/ships/game"
OUT = ROOT / "port/data/new_ships.bin"
sys.path.insert(0, str(ROOT / "tools/port/new_buildings"))

MAGIC = 0x31425352
TINTED = 0x400
GLOWS = 0x100
SOFT = 0x800
SIDE = 2048
LEVELS = 6
PADDING = 16
STEP = 32
SHEET_STEPS = 16384
CREVICE = 0.75
CHROME = ((0.0, 0.10), (0.42, 0.16), (0.5, 0.34), (0.56, 0.95), (0.75, 0.80), (1.0, 0.62))
MODELS = {
    "xwing.body": ("xwing", ("body",)), "xwing.wing_a": ("xwing", ("wings_a",)), "xwing.wing_b": ("xwing", ("wings_b",)),
    "awing.body": ("awing", ("body",)), "awing.fin_r": ("awing", ("part_4",)), "awing.fin_l": ("awing", ("part_6",)),
    "awing.gun_r": ("awing", ("part_7",)), "awing.gun_l": ("awing", ("part_8",)), "awing.whole": ("awing", ("body", "part_4", "part_6")),
    "ywing.body": ("ywing", ("body",)), "ywing.turret": ("ywing", ("part1",)),
    "vwing.body": ("vwing", ("body",)), "vwing.flap_r": ("vwing", ("part_1",)), "vwing.flap_l": ("vwing", ("part_2",)),
    "speeder.body": ("snowspeeder", ("body",)), "speeder.cover_r": ("snowspeeder", ("part_1",)), "speeder.cover_l": ("snowspeeder", ("part_2",)),
    "speeder.brake_r": ("snowspeeder", ("part_3",)), "speeder.brake_l": ("snowspeeder", ("part_4",)),
    "speeder.whole": ("snowspeeder", ("body", "part_1", "part_2", "part_3", "part_4")),
    "falcon.body": ("falcon", ("body",)), "falcon.low": ("falcon", ("part1",)), "falcon.low_gun": ("falcon", ("part2",)),
    "falcon.high": ("falcon", ("part3",)), "falcon.high_gun": ("falcon", ("part4",)),
    "falcon.low_all": ("falcon", ("part1", "part2")), "falcon.high_all": ("falcon", ("part3", "part4")),
    "t16.body": ("t16", ("body",)),
    "naboo.body": ("koelsch", ("body",)), "naboo.flap_r": ("koelsch", ("part_1",)), "naboo.flap_l": ("koelsch", ("part_2",)),
    "probe_droid": ("probedroid", ("droid",)),
    "atat.body": ("atat", ("body",)), "atat.body_far": ("atat", ("body", "link_fr", "link_rl", "link_fl", "link_rr")),
    "atat.head": ("atat", ("head",)), "atat.neck": ("atat", ("neck",)),
    **{f"atat.{part}_{leg}": ("atat", (f"{part}_{leg}",)) for leg in ("fr", "rl", "fl", "rr") for part in ("link", "upper", "lower", "foot")},
    "atst.hip_far": ("atst", ("hip", "bar", "neck")), "atst.head_mid": ("atst", ("head", "visor_l", "visor_r")),
    "atst.head_far": ("atst", ("head", "visor_l", "visor_r", "chin", "blaster", "launcher")),
    **{f"atst.{part}": ("atst", (part,)) for part in ("hip", "neck", "head", "visor_l", "visor_r", "chin", "blaster", "launcher", "bar")},
    **{f"atst.{part}_{leg}": ("atst", (f"{part}_{leg}",)) for leg in ("r", "l") for part in ("pod", "thigh", "shin", "ankle", "heel", "foot")},
    "atst.hock_r": ("atst", ("ankle_r", "heel_r")), "atst.hock_l": ("atst", ("ankle_l", "heel_l")),
    **{f"shuttle.{part}": ("shuttle", (part,)) for part in ("body", "wing_l", "wing_r")},
    **{f"atpt.{part}": ("atpt", (part,)) for part in ("body", "mount", "guns")},
    **{f"atpt.{part}_{leg}": ("atpt", (f"{part}_{leg}",)) for leg in ("l", "r") for part in ("arm", "thigh", "shin", "toe", "foot")},
    **{f"turret.{part}": ("gunturret", (part,)) for part in ("base", "head", "mount", "barrels", "wreck")},
    "missile.base": ("misturret", ("base",)), "missile.head": ("misturret", ("head",)), "missile.arms": ("misturret", ("launchers",)),
    **{name: ("generator", ("generator",)) for name in ("generator", "generator.mid", "generator.half")},
    "landspeeder": ("landspeeder", ("landspeeder",)), "dewback": ("dewback", ("dewback", "rider", "tack")), "runner": ("blockade_runner", ("blockade_runner",)),
    "tie_fighter": ("tiefighter", ("tie_fighter",)), "tie_bomber": ("tiebomber", ("tie_bomber",)), "tie_inter": ("tieinter", ("tie_inter",)),
}
BRIGHTNESS = {"xwing": 0.83, "awing": 0.75, "ywing": 0.95, "snowspeeder": 0.86, "falcon": 0.73, "tiefighter": 0.92, "tiebomber": 0.77,
              "tieinter": 0.71, "koelsch": 0.95, "t16": 0.88, "vwing": 0.84, "probedroid": 0.72, "atat": 0.72, "atst": 0.58, "shuttle": 0.92, "atpt": 0.82, "gunturret": 0.80, "misturret": 0.70, "generator": 0.63,
              "landspeeder": 0.93, "dewback": 0.85, "blockade_runner": 0.72}
SHINES = {"falcon": {"glow": (1.0, 1.0, 1.0), "vane": (0.86, 0.93, 1.0)}, "shuttle": {"glow": (1.0, 1.0, 1.0)}}
PANES = {"landspeeder"}
LOWER = {"low": "l"}
LAID = {"falcon": {"top": 1, "under": -1}}
BAND, BAND_END = 28.3, 18.7
BAR, BAR_LONG, BAR_WIDE = (2.0, -3.375, -0.69), 1.12, 0.37
HALO = ((0.6, 0.985, (1.0, 1.0, 1.0)), (0.95, 0.90, (0.97, 0.98, 1.0)), (1.25, 0.72, (0.66, 0.77, 1.0)), (1.6, 0.54, (0.36, 0.52, 1.0)),
        (2.1, 0.34, (0.28, 0.44, 1.0)), (2.7, 0.17, (0.25, 0.41, 1.0)), (3.3, 0.06, (0.24, 0.39, 1.0)), (3.9, 0.0, (0.24, 0.38, 1.0)))
REACHES, TURNS, CONTACT, LARGE, ALIKE = (0.07, 0.14, 0.24, 0.38, 0.58, 0.85, 1.2), 16, 1.25, 3.0, 0.95
SQUEEZED = {"generator.mid": 0.8955, "generator.half": 0.4997}
TILTS = {
    "turret.wreck": ((1, 0, 0, 0), (40, 0, 0), (0, 0, 0)),
    "speeder.cover_r": ((0.975949, -0.02183, 0.020611, -0.21592), (-5.718771, -1.388378, -5.205442), (0, 0, 0)),
    "speeder.cover_l": ((0.9759, -0.021858, -0.021329, 0.216071), (5.687994, -1.385453, -5.205442), (0, 0, 0)),
    "naboo.flap_r": ((0.995965, 0.053038, -0.053355, 0.048925), (4.632316, -0.643205, 4.76769), (4.632316, -0.643205, 4.76769)),
    "naboo.flap_l": ((0.996873, 0.032482, 0.05389, -0.047801), (-4.632316, -0.643205, 4.76769), (-4.632316, -0.643205, 4.76769)),
}
VERTEX = np.dtype([("place", "<i2", 3), ("normal", "i1", 4), ("st", "<i2", 2), ("colour", "u1", 4)])


def directions(count):
    height = np.sqrt((np.arange(count) + 0.5) / count)
    around = np.arange(count) * 2.399963
    flat = np.sqrt(1 - height ** 2)
    return np.stack([flat * np.cos(around), flat * np.sin(around), height], -1)


def to_srgb(linear):
    linear = np.clip(np.asarray(linear, float), 0, 1)
    return np.where(linear <= 0.0031308, linear * 12.92, 1.055 * np.maximum(linear, 1e-9) ** (1 / 2.4) - 0.055)


def shelves(sizes, side):
    places, x, y, tall = {}, 0, 0, 0
    for name, (width, height) in sorted(sizes.items(), key=lambda s: (-s[1][1], s[0])):
        if width > side:
            return None
        if x + width > side:
            x, y, tall = 0, y + tall, 0
        places[name] = (x, y)
        x, tall = x + width, max(tall, height)
    return places if y + tall <= side else None


def cells(areas, side):
    scale = 1.0
    while True:
        sizes = {n: tuple(-(-int(np.ceil(v * scale) + 2 * PADDING) // STEP) * STEP for v in size) for n, size in areas.items()}
        places = shelves(sizes, side)
        if places:
            return {n: (*places[n], *sizes[n]) for n in areas}, scale
        scale *= 0.98


def shrunk(picture, area, width, height):
    from PIL import Image
    tall, wide = picture.shape[:2]
    left, top = np.floor(np.array(area[:2]) * (wide, tall)).astype(int)
    right, low = np.ceil(np.array(area[2:]) * (wide, tall)).astype(int)
    part = picture[np.arange(top, low) % tall][:, np.arange(left, right) % wide]
    box = (area[0] * wide - left, area[1] * tall - top, area[2] * wide - left, area[3] * tall - top)
    small = Image.fromarray(part).resize((width - 2 * PADDING, height - 2 * PADDING), Image.BOX if width > part.shape[1] else Image.LANCZOS, box=box)
    return np.pad(np.asarray(small), ((PADDING, PADDING), (PADDING, PADDING), (0, 0)), "edge")


def picture_of(material):
    return material["pictures"].get("colour")


def used_areas(parts, arrays):
    areas = {}
    for name, part in parts.items():
        for number, start, count in part["groups"]:
            path = picture_of(part["materials"][number])
            if path:
                sheet = arrays[name]["sheet"][start * 3:(start + count) * 3]
                low, high = sheet.min(0), sheet.max(0)
                old = areas.get(path, (*low, *high))
                areas[path] = (*np.minimum(old[:2], low), *np.maximum(old[2:], high))
    return areas


def from_the_top(arrays):
    out = {}
    for name in arrays:
        out[name] = arrays[name].copy()
        if not name.endswith("_open"):
            out[name]["sheet"][:, 1] = 1 - out[name]["sheet"][:, 1]
    return out


def corners(name, part, rows, seen, atlas, brightness, shines, laid=None):
    keep, sheets, colours, lit = [], [], [], []
    for number, start, count in part["groups"]:
        material, here = part["materials"][number], slice(start * 3, (start + count) * 3)
        if material["clear"] < 1:
            continue
        shade = 1 - CREVICE * (1 - (seen[here] if laid is None else unsmudged(rows[here], seen[here], material["name"] in laid)))
        path = picture_of(material)
        if path:
            x, y, width, height, area = atlas[path]
            along = (rows["sheet"][here] - area[:2]) / np.maximum(np.subtract(area[2:], area[:2]), 1e-6)
            sheet = (np.array([x, y]) + PADDING + along * (width - 2 * PADDING, height - 2 * PADDING)) / SIDE
            colour = np.ones((count * 3, 3))
        else:
            x, y, width, height, _ = atlas["white"]
            sheet = np.tile([(x + width / 2) / SIDE, (y + height / 2) / SIDE], (count * 3, 1))
            colour = np.tile(to_srgb(np.array(material["colour"]) * (1 + material["glow"])), (count * 3, 1))
        if material["chrome"]:
            up = rows["way"][here][:, 2] / 254.0 + 0.5
            colour = colour * np.interp(up, *zip(*CHROME))[:, None]
        if material["glow"]:
            shade = np.ones_like(shade)
        keep.append(np.arange(here.start, here.stop))
        sheets.append(sheet)
        shine = shines.get(material["name"])
        colours.append(colour * shade[:, None] * brightness if shine is None else np.tile(np.array(shine, float), (count * 3, 1)))
        lit.append(np.full(count * 3, shine is not None))
    keep = np.concatenate(keep)
    return keep, np.concatenate(sheets), np.concatenate(colours), np.concatenate(lit)


def heights(corners, spots, wide, high):
    page = np.full((high, wide), -np.inf)
    for tall, spot in zip(corners, spots):
        low, top = np.maximum(np.floor(spot.min(0)).astype(int), 0), np.minimum(np.ceil(spot.max(0)).astype(int) + 1, (wide, high))
        (ax, ay), (bx, by), (cx, cy) = spot
        whole = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
        if abs(whole) < 1e-9 or (low >= top).any():
            continue
        x, y = np.arange(low[0], top[0]) + 0.5, (np.arange(low[1], top[1]) + 0.5)[:, None]
        b = ((x - ax) * (cy - ay) - (cx - ax) * (y - ay)) / whole
        c = ((bx - ax) * (y - ay) - (x - ax) * (by - ay)) / whole
        z = np.where((b >= -1e-6) & (c >= -1e-6) & (b + c <= 1 + 1e-6), tall[0] + b * (tall[1] - tall[0]) + c * (tall[2] - tall[0]), -np.inf)
        here = page[low[1]:top[1], low[0]:top[0]]
        np.maximum(here, z, out=here)
    return page


def contact(rows, laid, side, area, wide, high):
    flat = np.column_stack([rows["place"][laid][:, :2].astype(float), np.ones(laid.sum())])
    fit = np.linalg.lstsq(flat, rows["sheet"][laid].astype(float), rcond=None)[0]
    spots = np.column_stack([rows["place"][:, :2].astype(float), np.ones(len(rows))]) @ fit
    spots = ((spots - area[:2]) / np.subtract(area[2:], area[:2]) * (wide, high)).reshape(-1, 3, 2)
    tall = side * rows["place"][:, 2].reshape(-1, 3).astype(float)
    faces = laid.reshape(-1, 3)[:, 0]
    ground, over = heights(tall[faces], spots[faces], wide, high), heights(tall, spots, wide, high)
    bare = ~np.isfinite(ground)
    ground = np.where(bare, 0, np.maximum(ground, over))
    dense = np.abs(fit[:2]).max(0) / np.subtract(area[2:], area[:2]) * (wide, high)
    dark = np.zeros((high, wide))
    for turn in np.arange(TURNS) * math.tau / TURNS:
        rise = np.zeros((high, wide))
        for reach in REACHES:
            dx, dy = (int(round(v)) for v in (math.cos(turn) * reach * dense[0], math.sin(turn) * reach * dense[1]))
            if dx or dy:
                far = np.pad(over, ((abs(dy),) * 2, (abs(dx),) * 2), constant_values=-np.inf)[abs(dy) + dy:, abs(dx) + dx:][:high, :wide]
                np.maximum(rise, (far - ground) / reach, out=rise)
        dark += rise / np.sqrt(1 + rise * rise)
    shade = np.clip(1 - CONTACT * dark / TURNS, 0.1, 1)
    shade[bare] = 1
    return shade


def even(rows, seen, large, shown=1.0):
    corners = rows["place"].reshape(-1, 3, 3).astype(float)
    out = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    size = np.linalg.norm(out, axis=1)
    out /= np.maximum(size, 1e-9)[:, None]
    group, edges = list(range(len(corners))), {}

    def first(face):
        while group[face] != face:
            face = group[face]
        return face

    for face in np.flatnonzero(large):
        spots = [tuple(spot) for spot in np.rint(corners[face] * 1000).astype(int)]
        for edge in zip(spots, spots[1:] + spots[:1]):
            for other in edges.setdefault(tuple(sorted(edge)), []):
                if out[face] @ out[other] > ALIKE:
                    group[first(face)] = first(other)
            edges[tuple(sorted(edge))].append(face)
    group = np.array([first(face) for face in range(len(corners))])
    faces, weight = seen.reshape(-1, 3).copy(), size * large * shown
    mean = np.bincount(group, faces.mean(1) * weight) / np.maximum(np.bincount(group, weight), 1e-9)
    faces[large] = mean[group[large]][:, None]
    return faces.reshape(-1)


def unsmudged(rows, seen, laid):
    if laid:
        return np.where(np.repeat(np.abs(rows["way"][:, 2].reshape(-1, 3)).mean(1) > 38, 3), 1.0, seen)
    corners = rows["place"].reshape(-1, 3, 3).astype(float)
    large = np.linalg.norm(corners - np.roll(corners, 1, 1), axis=2).max(1) > LARGE
    return even(rows, seen.astype(float), large)


def grounded(page, name, parts, arrays, atlas):
    for part in parts:
        rows = arrays[part]
        for number, start, count in parts[part]["groups"]:
            material = parts[part]["materials"][number]
            if material["name"] in LAID.get(name, {}):
                x, y, width, height, area = atlas[picture_of(material)]
                laid = (np.arange(len(rows)) >= start * 3) & (np.arange(len(rows)) < (start + count) * 3)
                inner = np.s_[y + PADDING:y + height - PADDING, x + PADDING:x + width - PADDING]
                shade = contact(rows, laid, LAID[name][material["name"]], area, width - 2 * PADDING, height - 2 * PADDING)
                page[inner] = np.rint(page[inner] * shade[..., None]).astype(np.uint8)


def shining_last(indices, shines):
    shines = shines.reshape(-1, 3)[:, 0]
    faces = indices.reshape(-1, 3)
    return np.concatenate([faces[~shines], faces[shines]]).reshape(-1), int((~shines).sum()) * 3


def turn_of(quaternion):
    w, x, y, z = np.array(quaternion) / np.linalg.norm(quaternion)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def in_game(rows):
    return rows[:, [0, 2, 1]] * [1, -1, 1]


def untilted(name, places, ways):
    if name not in TILTS:
        return places, ways
    quaternion, there, here = TILTS[name]
    turn = turn_of(quaternion)
    return (places - there) @ turn + here, ways @ turn


def squeezed(name, places, ways):
    share = SQUEEZED.get(name)
    if share is None:
        return places, ways
    ways = ways / (1, 1, share)
    return places * (1, 1, share), ways / np.linalg.norm(ways, axis=1, keepdims=True)


def beside(parts, first, part, places, ways):
    if part == first or "pose" not in parts[part]:
        return places, ways
    base, pose = (np.vstack([parts[p]["pose"], (0, 0, 0, 1)]) for p in (first, part))
    turn = np.linalg.inv(base) @ pose
    return places @ turn[:3, :3].T + turn[:3, 3], ways @ turn[:3, :3].T


def shells(count, wide=1.0):
    radii = np.linspace(HALO[-1][0], HALO[0][0], count + 1)
    solid = np.interp(radii, [r for r, _, _ in HALO], [s for _, s, _ in HALO])
    colours = np.array([np.interp(radii[1:], [r for r, _, _ in HALO], [c[k] for _, _, c in HALO]) for k in range(3)]).T
    alphas = 1 - (1 - solid[1:]) / (1 - solid[:-1])
    return [(float(r) * wide, float(a), c) for r, a, c in zip(radii[:-1], alphas, colours)]


def looked_through(miss, count=28):
    colour, solid = np.zeros(3), 0.0
    for radius, alpha, here in shells(count):
        if radius > miss:
            colour, solid = colour * (1 - alpha) + here * alpha, solid + alpha * (1 - solid)
    return np.append(colour / max(solid, 1e-9), solid)


def band(share):
    angle = math.asin(BAND_END / BAND) * share
    out = np.array((math.sin(angle), -math.cos(angle), 0))
    return out * BAND, out, np.array((math.cos(angle), math.sin(angle), 0))


def bar(side):
    return lambda share: (np.array((side * BAR[0] + BAR_LONG * share, *BAR[1:])), np.array((0, -1, 0)), np.array((1, 0, 0)))


def halo(low):
    along, round_, count, caps = (16, 8, 14, 1) if low else (16, 10, 28, 2)
    return swept((band,), along, round_, caps, count, 1.0)


def bars(low):
    round_, count, caps = (8, 10, 1) if low else (10, 16, 2)
    return swept((bar(-1), bar(1)), 1, round_, caps, count, BAR_WIDE)


def swept(paths, along, round_, caps, count, scale):
    places, colours, faces = [], [], []
    for (radius, alpha, colour), path in ((shell, path) for shell in shells(count, scale) for path in paths):
        past = max(0.0, radius - HALO[1][0] * scale)
        ends = [math.pi / 2 * i / caps for i in range(caps, 0, -1)]
        rings = [(-1.0, -past * math.sin(e), radius * math.cos(e)) for e in ends]
        rings += [(2 * i / along - 1, 0.0, radius) for i in range(along + 1)]
        rings += [(1.0, past * math.sin(e), radius * math.cos(e)) for e in ends[::-1]]
        first = sum(len(p) for p in places)
        spots = []
        for share, beyond, wide in rings:
            middle, out, side = path(share)
            for i in range(round_):
                turn = math.tau * i / round_
                spots.append(middle + out * wide * math.cos(turn) + side * beyond + np.array((0, 0, wide * math.sin(turn))))
        places.append(np.array(spots))
        colours.append(np.tile(np.append(colour, alpha), (len(spots), 1)))
        for ring in range(len(rings) - 1):
            for i in range(round_):
                a, b = first + ring * round_ + i, first + ring * round_ + (i + 1) % round_
                faces += [(a, a + round_, b + round_), (a, b + round_, b)]
    places = np.concatenate(places)
    corners = places[np.array(faces)]
    way = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    whole = np.linalg.norm(way, axis=1) > 1e-9
    faces = np.array(faces)[whole]
    if np.einsum("ij,ij->i", corners[:, 0], way).sum() < 0:
        faces = faces[:, ::-1]
    return in_game(places), np.concatenate(colours), faces.reshape(-1)


def panes(parts, arrays):
    places, colours = [], []
    for name, part in parts.items():
        for number, start, count in part["groups"]:
            material = part["materials"][number]
            if material["clear"] < 1:
                places.append(in_game(arrays[name]["place"][start * 3:(start + count) * 3]))
                colours.append(np.tile((*to_srgb(material["colour"]), material["clear"]), (count * 3, 1)))
    places = np.concatenate(places)
    faces = np.arange(len(places)).reshape(-1, 3)
    return places, np.concatenate(colours), np.stack([faces, faces[:, [0, 2, 1]]], 1).reshape(-1)


def glows(atlas, made):
    x, y, width, height, _ = atlas["white"]
    places, colours, indices = made
    steps = steps_for(places)
    vertices = packed(places, np.tile((0.0, 0.0, 1.0), (len(places), 1)), np.tile([(x + width / 2) / SIDE, (y + height / 2) / SIDE], (len(places), 1)),
                      colours[:, :3], steps)
    vertices["colour"][:, 3] = np.rint(colours[:, 3] * 255)
    return vertices, indices.astype("<u2"), steps, 0, 0


def joined(model, light):
    vertices, indices, steps, plain, hard = model
    more, order, scale, _, _ = light
    assert steps == scale and len(vertices) + len(more) <= 65536
    return np.concatenate([vertices, more]), np.concatenate([indices, order + len(vertices)]).astype("<u2"), steps, plain, hard


def lit(name, models, atlas, low, parts, arrays):
    if name in PANES:
        models[name] = joined(models[name], glows(atlas, panes(parts, arrays)))
    if name == "falcon":
        models["falcon.glow"] = glows(atlas, halo(low))
    if name == "shuttle":
        models["shuttle.body"] = joined(models["shuttle.body"], glows(atlas, bars(low)))
    return models


def packed(places, ways, sheets, colours, steps):
    out = np.zeros(len(places), VERTEX)
    out["place"] = np.rint(places * steps)
    ways = ways / np.maximum(np.linalg.norm(ways, axis=1), 1e-6)[:, None]
    out["normal"][:, :3] = np.rint(ways * 127)
    out["st"] = np.rint(sheets * SHEET_STEPS)
    out["colour"][:, :3] = np.rint(np.clip(colours, 0, 1) * 255)
    out["colour"][:, 3] = 255
    return out


def steps_for(places):
    return next(n for n in (2048, 1024, 512, 256) if np.abs(places).max() * n < 32000)


def from_the_page(area, rows):
    rows["sheet"] = np.clip(rows["sheet"], area[:2], area[2:])
    return rows


def lowered(name, wanted, atlas):
    parts = json.loads((PARTS / f"{name}_{wanted}.json").read_text())
    arrays = from_the_top(np.load(PARTS / f"{name}_{wanted}.npz"))
    for part in parts:
        for number, start, count in parts[part]["groups"]:
            path = picture_of(parts[part]["materials"][number])
            if path:
                here = slice(start * 3, (start + count) * 3)
                arrays[part][here] = from_the_page(atlas[path][4], arrays[part][here])
    return parts, arrays


def shaped(name, parts, arrays, atlas):
    models = {}
    for model, (source, wanted) in MODELS.items():
        if source != name:
            continue
        found = []
        for part in wanted:
            rows = arrays[part]
            keep, sheets, colours, lit = corners(part, parts[part], rows, arrays[part + "_open"], atlas, BRIGHTNESS[name], SHINES.get(name, {}), LAID.get(name))
            found.append((*beside(parts, wanted[0], part, rows["place"][keep], rows["way"][keep][:, :3].astype(float)), sheets, colours, lit))
        places, ways, sheets, colours, lit = (np.concatenate(v) for v in zip(*found))
        places, ways = squeezed(model, *untilted(model, in_game(places), in_game(ways)))
        steps = steps_for(places)
        vertices, indices = np.unique(packed(places, ways, sheets, colours, steps), return_inverse=True)
        assert len(vertices) <= 65536, (model, len(vertices))
        indices, plain = shining_last(indices.reshape(-1), lit)
        models[model] = (vertices, indices.astype("<u2"), steps, plain, len(indices))
    return models


def ship(name):
    from PIL import Image
    parts = json.loads((PARTS / f"{name}.json").read_text())
    arrays = from_the_top(np.load(PARTS / f"{name}.npz"))
    areas = used_areas(parts, arrays)
    pictures = {path: np.asarray(Image.open(ROOT / path).convert("RGB")) for path in areas}
    sizes = {p: ((a[2] - a[0]) * pictures[p].shape[1], (a[3] - a[1]) * pictures[p].shape[0]) for p, a in areas.items()}
    spots, scale = cells({**sizes, "white": (1, 1)}, SIDE)
    page = np.full((SIDE, SIDE, 3), 255, np.uint8)
    for path, area in areas.items():
        x, y, width, height = spots[path]
        page[y:y + height, x:x + width] = shrunk(pictures[path], area, width, height)
    atlas = {path: (*spots[path], areas.get(path)) for path in spots}
    grounded(page, name, parts, arrays, atlas)
    models = lit(name, shaped(name, parts, arrays, atlas), atlas, False, parts, arrays)
    for wanted, mark in LOWER.items():
        few = lowered(name, wanted, atlas)
        models.update({model + mark: made for model, made in lit(name, shaped(name, *few, atlas), atlas, True, *few).items()})
    return page, scale, models


def strips(page):
    from PIL import Image
    out = []
    for level in range(LEVELS):
        size = SIDE >> level
        small = np.asarray(Image.fromarray(page).resize((size, size), Image.BOX))
        out.extend(small[y:y + 64] for y in range(0, size, 64))
    return out


def encoded(strip):
    import etc1
    return etc1.encode(strip)


def written(pages, models):
    groups = {name: [g for g in ((0, plain, TINTED), (plain, hard - plain, GLOWS), (hard, len(indices) - hard, GLOWS | SOFT)) if g[1]]
              for name, (_, _, indices, _, plain, hard) in models.items()}
    head = 12 + 16 * len(pages) + 44 * len(models) + 16 * sum(map(len, groups.values()))
    table, body = struct.pack("<3I", MAGIC, len(pages), len(models)), bytearray()

    def put(data):
        at = head + len(body)
        body.extend(data + bytes(-len(data) % 4))
        return at

    for data in pages:
        table += struct.pack("<2H3I", SIDE, SIDE, LEVELS, put(data), len(data))
    for name, (page, vertices, indices, steps, _, _) in models.items():
        table += struct.pack("<16s7I", name.encode(), len(vertices), len(indices), put(vertices.tobytes()), put(indices.tobytes()), 0, steps, len(groups[name]))
        for first, count, light in groups[name]:
            table += struct.pack("<4I", first, count, light, page + 1)
    assert len(table) == head
    return table + bytes(body)


def main():
    from PIL import Image
    names = list(dict.fromkeys(source for source, _ in MODELS.values()))
    with multiprocessing.Pool(8) as pool:
        made = pool.map(ship, names, 1)
        kept = [PARTS / f"{name}_{hashlib.sha1(page.tobytes()).hexdigest()[:16]}.etc1" for name, (page, _, _) in zip(names, made)]
        fresh = {path: strips(page) for path, (page, _, _) in zip(kept, made) if not path.exists()}
        data = iter(pool.map(encoded, [s for page in fresh.values() for s in page], 4))
    for path, page in fresh.items():
        path.write_bytes(b"".join(next(data) for _ in page))
    pages = [path.read_bytes() for path in kept]
    models = {n + mark: (names.index(MODELS[n][0]), *made[names.index(MODELS[n][0])][2][n + mark]) for mark in ("", *LOWER.values()) for n in MODELS}
    models.update({n: (names.index("falcon"), *found) for n, found in made[names.index("falcon")][2].items() if n.startswith("falcon.glow")})
    for name, (page, scale, _) in zip(names, made):
        print(name, "paint at", round(scale, 2))
        Image.fromarray(page).save(PARTS / f"{name}_page.png")
    for name, (_, vertices, indices, steps, _, _) in models.items():
        print(name, len(indices) // 3, "triangles", len(vertices), "corners", steps)
    OUT.write_bytes(written(pages, models))
    print(OUT.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
