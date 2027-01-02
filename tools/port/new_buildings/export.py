import functools
import hashlib
import multiprocessing
import os
import struct
import sys
from collections import namedtuple

import numpy as np
from PIL import Image

sys.dont_write_bytecode = True

import base_kit
import calamari
import corellia
import etc1
import gerrard
import jabba
import kile
import kit
import mos_eisley
import mos_eisley_worn
import rubble
import searchlight
import taloraan
import thyferra

ROOT = os.path.dirname(os.path.abspath(__file__)) + "/../../.."
OUT = os.path.join(ROOT, "port", "data", "new_buildings.bin")

PACKED = os.path.join(ROOT, "build", "new_buildings", "packed")

MAGIC = 0x31425352
LEVELS = 3
ATLAS = (1024, 512, 4)
PADDING = 8
CLOTH = (-1.12, 0.0, 1.12, 1.32)
CELLS = {
    "cl1": (8, 8, 304, 176, CLOTH),
    "cl2": (328, 8, 304, 176, CLOTH),
    "cl3": (648, 8, 304, 176, CLOTH),
    "door": (8, 200, 128, 256, (0, 0, 1, 1)),
    "win": (152, 200, 64, 128, (0, 0, 1, 1)),
    "louv": (232, 200, 128, 128, (0, 0, 1, 0.4)),
    "slat": (376, 200, 128, 256, (0, 0, 1, 1.7)),
    "vp": (520, 200, 128, 256, (0, 0, 1, 1)),
    "white": (664, 200, 32, 32, (0, 0, 1, 1)),
}
UNDERSIDE = 0.25
GLOWS = 0x100
PAINTED = 0x200
TINTED = 0x400
SOFT = 0x800
LATE = 0x2000
WINDOWS = (1024, 512, 6)
SMALL_WINDOWS = (512, 512, 6)
NIGHT_SKY = np.array([0.085, 0.092, 0.11])
MOON = np.array([-0.576, 0.628, -0.523])
IN_SHADE = 0.7
EXPOSURE = 1.9
WINDOW_LIGHT = 0.2
STRIP_LIGHT = 0.3
RAYS = 20
STEPS = (1024, 512, 256)

Town = namedtuple("Town", "source mats light levels steps cells page numbers")
towns = []


def resized(texture, width, height):
    return np.asarray(Image.fromarray(texture[..., :3]).resize((width, height), Image.LANCZOS))


def repeated(texture, area, width, height):
    h, w = texture.shape[:2]
    u = area[0] + (area[2] - area[0]) * (np.arange(width * 4) + 0.5) / (width * 4)
    v = area[1] + (area[3] - area[1]) * (np.arange(height * 4) + 0.5) / (height * 4)
    big = texture[(np.floor(v * h).astype(int) % h)[:, None], (np.floor(u * w).astype(int) % w)[None], :3]
    return np.asarray(Image.fromarray(big).resize((width, height), Image.BOX))


def atlas(textures, cells):
    width, height, _ = ATLAS
    page = np.full((height, width, 3), 255, np.uint8)
    for name, (x, y, w, h, area) in cells.items():
        cell = np.full((h, w, 3), 255, np.uint8) if name == "white" else repeated(textures[name], area, w, h)
        p = PADDING
        page[y - p:y + h + p, x - p:x + w + p] = np.pad(cell, ((p, p), (p, p), (0, 0)), "edge")
    return page


def mips(picture, levels):
    key = hashlib.sha256(repr((picture.shape, levels)).encode() + np.ascontiguousarray(picture).tobytes()).hexdigest()
    kept = os.path.join(PACKED, key)
    if os.path.exists(kept):
        with open(kept, "rb") as old:
            return old.read()
    out = b""
    for level in range(levels):
        size = (max(1, picture.shape[1] >> level), max(1, picture.shape[0] >> level))
        out += etc1.encode(np.asarray(Image.fromarray(picture).resize(size, Image.BOX)))
    os.makedirs(PACKED, exist_ok=True)
    with open(f"{kept}.{os.getpid()}", "wb") as new:
        new.write(out)
    os.replace(new.name, kept)
    return out


def to_srgb(linear):
    linear = np.asarray(linear)
    return np.where(linear <= 0.0031308, linear * 12.92, 1.055 * np.maximum(linear, 1e-9) ** (1 / 2.4) - 0.055)


def at_night(linear, emitted):
    seen = (np.asarray(linear) * NIGHT_SKY + emitted) * EXPOSURE
    return to_srgb(np.clip(seen * (2.51 * seen + 0.03) / (seen * (2.43 * seen + 0.59) + 0.14), 0, 1))


def night_picture(texture):
    linear = (texture[..., :3] / 255.0) ** 2.2
    emitted = WINDOW_LIGHT * corellia.EMF * 4 * linear * linear.max(-1, keepdims=True) ** 2
    return np.rint(at_night(linear, emitted) * 255).astype(np.uint8)


def night_picture_names():
    names = {}
    for build in corellia.BUILDINGS.values():
        for level in range(LEVELS):
            kit.LV[0] = level
            scene = base_kit.Scene()
            build(scene, corellia.mats(scene))
            used = np.unique(np.concatenate(scene.t)["m"])
            for name, number in scene.names.items():
                texture = material(scene, name)[1]
                if number in used and texture >= 0 and name not in corellia.WALLS:
                    names[name] = scene.tex[texture]
    kit.LV[0] = 0
    return names


def material(scene, name):
    values = struct.unpack("<7fif", scene.mats[scene.names[name]])
    return values[:3], values[7]


def triangles(build, mats, level):
    kit.LV[0] = level
    scene = base_kit.Scene()
    build(scene, mats(scene))
    kit.LV[0] = 0
    return scene, turned_outwards(np.concatenate(scene.t))


def directions(count):
    height = (np.arange(count) + 0.5) / count
    around = np.arange(count) * 2.399963
    flat = np.sqrt(1 - height ** 2)
    return np.stack([flat * np.cos(around), height, flat * np.sin(around)], -1)


def open_air(places, out, towards):
    a, ab, ac = places[:, 0], places[:, 1] - places[:, 0], places[:, 2] - places[:, 0]
    start = places.mean(1) + out * 1e-3
    seen = np.zeros(len(places), np.float32)
    for d in towards:
        p = np.cross(d, ac)
        size = (ab * p).sum(1)
        scale = np.where(np.abs(size) > 1e-9, 1 / np.where(size == 0, 1, size), 0)
        faces = np.nonzero(out @ d > 0.05)[0]
        if len(faces) == 0:
            continue
        across = np.linalg.svd(d[None])[2][1:].T
        flat, seen_from = places @ across, start @ across
        low, high = flat.min(1) - 1e-3, flat.max(1) + 1e-3
        cell = np.ptp(seen_from, axis=0) / max(1, (len(faces) / 256) ** 0.5) + 1e-6
        rows = np.floor((seen_from[faces] - seen_from.min(0)) / cell)
        faces = faces[np.lexsort((seen_from[faces, 1], rows[:, 0]))]
        for part in np.array_split(faces, max(1, len(faces) // 256)):
            here = seen_from[part]
            near = np.nonzero((scale != 0) & (low <= here.max(0)).all(1) & (high >= here.min(0)).all(1))[0]
            away = start[part][:, None] - a[near][None]
            u = np.einsum("ijk,jk->ij", away, p[near]) * scale[near]
            q = np.cross(away, ab[near][None])
            v = (q @ d) * scale[near]
            far = np.einsum("ijk,jk->ij", q, ac[near]) * scale[near]
            hit = (u >= 0) & (v >= 0) & (u + v <= 1) & (far > 1e-4)
            seen[part] += ~hit.any(1) * (out[part] @ d)
    return seen


def surfaces(places):
    points = np.unique(np.rint(places.reshape(-1, 3) * 1e4), axis=0, return_inverse=True)[1].reshape(-1, 3)
    joined = list(range(len(points)))

    def first(i):
        while joined[i] != i:
            joined[i] = joined[joined[i]]
            i = joined[i]
        return i

    edges = {}
    for i, corner in enumerate(points.tolist()):
        for k in range(3):
            edges.setdefault((corner[k], corner[(k + 1) % 3]), []).append(i)
    for (a, b), here in edges.items():
        there = edges.get((b, a), [])
        if len(here) == 1 and len(there) == 1:
            joined[first(here[0])] = first(there[0])
    return np.unique([first(i) for i in range(len(points))], return_inverse=True)[1]


def turned_outwards(faces):
    places = faces["p"].astype(np.float32)
    out = np.cross(places[:, 1] - places[:, 0], places[:, 2] - places[:, 0])
    area = np.linalg.norm(out, axis=1)
    out /= np.maximum(area, 1e-12)[:, None]
    towards = directions(RAYS).astype(np.float32)
    surface = surfaces(places)
    front, back = (np.bincount(surface, open_air(places, way, towards) * area) for way in (out, -out))
    wrong = (back > front * 1.05)[surface]
    faces = faces.copy()
    for field in ("p", "n", "uv"):
        faces[field][wrong] = faces[field][wrong][:, ::-1]
    faces["n"][wrong] *= -1
    return faces


def mip_levels(width, height):
    levels = 1
    while levels < 6 and width % (4 << levels) == 0 and height % (4 << levels) == 0:
        levels += 1
    return levels


def used_pictures(town, mats):
    used = {}
    for build in town.BUILDINGS.values():
        scene = base_kit.Scene()
        build(scene, mats(scene))
        numbers = np.unique(np.concatenate(scene.t)["m"])
        for name, number in scene.names.items():
            texture = material(scene, name)[1]
            if number in numbers and texture >= 0:
                used[name] = scene.tex[texture]
    return used


def in_cell(cell, uv):
    x, y, w, h, area = cell
    u = np.clip((uv[..., 0] - area[0]) / (area[2] - area[0]), 0, 1)
    v = np.clip((uv[..., 1] - area[1]) / (area[3] - area[1]), 0, 1)
    return np.stack([(x + u * w) / ATLAS[0], (y + v * h) / ATLAS[1]], -1)


def sides(normals, brightness, material):
    if callable(brightness):
        return brightness(material, normals)
    if len(np.shape(brightness)) == 1:
        return brightness
    shaded, lit = np.array(brightness)
    away = 0.5 + 0.5 * np.clip(normals[..., 0:1] + normals[..., 2:3], -1, 1)
    return lit + (shaded - lit) * away


def corners(scene, faces, town, steps, brightness):
    names = {number: name for name, number in scene.names.items()}
    out = {}
    for number in np.unique(faces["m"]):
        name = names[number]
        part = faces[faces["m"] == number]
        base, texture = material(scene, name)
        if name in town.numbers:
            uv = part["uv"]
            picture = town.numbers[name]
            shift = np.floor(uv.min(1, keepdims=True) + 1e-4)
            shift += np.where((uv - shift).max(1, keepdims=True) > 7.9, 4, 0)
            uv = uv - shift
        elif name in town.cells and texture >= 0:
            uv = part["uv"]
            if town.light == PAINTED:
                uv = uv - np.floor(uv.min(1, keepdims=True) + 1e-4)
                assert (uv.max((0, 1)) < np.array(town.cells[name][4][2:]) + 0.03).all(), name
            uv = in_cell(town.cells[name], uv)
            picture = town.page
        else:
            if texture >= 0:
                base = ((scene.tex[texture][..., :3] / 255.0) ** 2.2).mean((0, 1))
            uv = in_cell(town.cells["white"], np.full_like(part["uv"], 0.5))
            picture = town.page
            texture = -1
        emit = struct.unpack("<7fif", scene.mats[number])[5]
        glows = town.light == PAINTED and emit > 0
        if glows:
            colour, shade = np.ones(3) if texture >= 0 else to_srgb(base), np.ones((len(part), 3, 1))
        elif town.light == GLOWS:
            lamp = texture < 0 and emit > 0
            colour = np.ones(3) if texture >= 0 else to_srgb(np.asarray(base) * STRIP_LIGHT) if lamp else at_night(base, 0)
            shade = IN_SHADE + (1 - IN_SHADE) * np.maximum(0, part["n"] @ MOON)[..., None]
            if lamp:
                shade = np.ones_like(shade)
        else:
            colour = np.ones(3) if texture >= 0 else to_srgb(base)
            shade = 1 - UNDERSIDE * np.maximum(0, -part["n"][..., 1:2])
        rows = np.zeros((len(part) * 3, 14))
        rows[:, 0:3] = np.rint(part["p"].reshape(-1, 3) * [-1, -1, 1] * steps)
        rows[:, 3:6] = np.rint(part["n"].reshape(-1, 3) * [-1, -1, 1] * 127)
        rows[:, 6] = 0
        rows[:, 7:9] = np.rint(uv.reshape(-1, 2) * 4096)
        rows[:, 9:12] = np.rint((shade * colour * (1 if glows else sides(part["n"], brightness, name))).reshape(-1, 3) * 255)
        seen = town.source.see_through(name, part["p"]) if hasattr(town.source, "see_through") else None
        rows[:, 12] = 255 if seen is None else np.rint(seen.reshape(-1) * 255)
        out.setdefault((picture, GLOWS | (0 if seen is None else SOFT | LATE) if glows else town.light), []).append(rows)
    return {key: np.concatenate(rows) for key, rows in sorted(out.items())}


VERTEX = np.dtype([("place", "<i2", 3), ("normal", "i1", 4), ("st", "<i2", 2), ("colour", "u1", 4)])


def packed(rows):
    out = np.zeros(len(rows), VERTEX)
    out["place"] = rows[:, 0:3]
    out["normal"] = rows[:, 3:7]
    out["st"] = rows[:, 7:9]
    out["colour"] = rows[:, 9:13]
    return out


def building(name, number):
    town = towns[number]
    vertices, indices, groups = [], [], []
    start = count = 0
    steps = town.steps
    brightness = getattr(town.source, "BRIGHTNESS", {}).get(name, (1, 1, 1))
    if hasattr(town.source, "face_light"):
        brightness = functools.partial(town.source.face_light, name)
    for level in range(town.levels):
        scene, faces = triangles(town.source.BUILDINGS[name], town.mats, level)
        steps = steps or next(n for n in STEPS if np.abs(faces["p"]).max() * n < 32000)
        for (picture, light), rows in corners(scene, faces, town, steps, brightness).items():
            assert np.abs(rows[:, :9]).max() < 32768
            unique, order = np.unique(rows, axis=0, return_inverse=True)
            vertices.append(packed(unique))
            indices.append(order.reshape(-1) + start)
            groups.append((count, len(rows), level | light, picture + 1))
            start += len(unique)
            count += len(rows)
    assert start <= 65536
    return np.concatenate(vertices), np.concatenate(indices).astype("<u2"), groups, steps


def main():
    scene = base_kit.Scene()
    mos_eisley.mats3(scene)
    textures = {name: scene.tex[material(scene, name)[1]] for name in scene.names if material(scene, name)[1] >= 0}
    night = night_picture_names()
    pictures = ["parts"] + sorted(night)
    pages = [(atlas(textures, CELLS), ATLAS[2])]
    for name in sorted(night):
        width, height, levels = SMALL_WINDOWS if name in corellia.SMALL else WINDOWS
        pages.append((resized(night_picture(night[name]), width, height), levels))
    sky_page = len(pages)
    pages.append((atlas(used_pictures(taloraan, taloraan.mats), taloraan.CELLS), ATLAS[2]))
    pictures.append("sky_parts")
    painted = {}
    for prefix, source in (("sky_", taloraan), ("dusk_", gerrard), ("base_", kile), ("sea_", calamari), ("vale_", thyferra), ("palace_", jabba), ("lamp_", searchlight)):
        used = used_pictures(source, source.mats)
        painted[source] = {}
        for name in sorted(set(used) - set(taloraan.CELLS)):
            width, height = getattr(source, "PICTURES", {}).get(name, used[name].shape[1::-1])
            twin = next((n for n in painted[source] if np.array_equal(used[n], used[name])), None)
            if twin:
                painted[source][name] = painted[source][twin]
                continue
            painted[source][name] = len(pages)
            pages.append((resized(used[name], width, height), mip_levels(width, height)))
            pictures.append(prefix + name)
    whole = {}
    for source in (mos_eisley_worn, rubble):
        whole[source] = {}
        for name, picture in used_pictures(source, source.mats).items():
            whole[source][name] = len(pages)
            pages.append((picture[..., :3], mip_levels(*picture.shape[1::-1])))
            pictures.append(name)
    assert set(painted[jabba]) == {"b_jab_hi_0", "b_jab_hi_1"}, "bake the palace first: python bake.py jabba b_jab_hi"
    towns.extend([
        Town(mos_eisley_worn, mos_eisley_worn.mats, 0, 1, 1024, CELLS, 0, whole[mos_eisley_worn]),
        Town(corellia, corellia.mats, GLOWS, LEVELS, 512, CELLS, 0, {name: pictures.index(name) for name in night}),
        Town(taloraan, taloraan.mats, PAINTED, 1, None, taloraan.CELLS, sky_page, painted[taloraan]),
        Town(gerrard, gerrard.mats, PAINTED, 1, None, taloraan.CELLS, sky_page, painted[gerrard]),
        Town(kile, kile.mats, PAINTED, 1, None, taloraan.CELLS, sky_page, painted[kile]),
        Town(calamari, calamari.mats, PAINTED, 1, None, taloraan.CELLS, sky_page, painted[calamari]),
        Town(thyferra, thyferra.mats, PAINTED, 1, None, taloraan.CELLS, sky_page, painted[thyferra]),
        Town(jabba, jabba.mats, PAINTED, 1, None, taloraan.CELLS, sky_page, painted[jabba]),
        Town(searchlight, searchlight.mats, PAINTED, 1, None, taloraan.CELLS, sky_page, painted[searchlight]),
        Town(rubble, rubble.mats, TINTED, 1, 1024, CELLS, 0, whole[rubble]),
    ])
    with multiprocessing.Pool(4) as pool:
        made = [(name, pool.apply_async(building, (name, number)))
                for number, town in enumerate(towns) for name in town.source.BUILDINGS]
        packed_pages = pool.starmap_async(mips, pages, 1)
        built = {name: m.get() for name, m in made}
        packed_pages = packed_pages.get()
    heights = {**mos_eisley_worn.HEIGHTS, **corellia.HEIGHTS, **taloraan.HEIGHTS, **gerrard.HEIGHTS, **kile.HEIGHTS, **calamari.HEIGHTS, **thyferra.HEIGHTS, **jabba.HEIGHTS, **searchlight.HEIGHTS, **rubble.HEIGHTS}
    head = 12 + 16 * len(pages) + sum(52 + 16 * len(b[2]) for b in built.values())
    table = struct.pack("<3I", MAGIC, len(pages), len(built))
    body = b""

    def put(data):
        nonlocal body
        at = head + len(body)
        body += data + bytes(-len(data) % 4)
        return at

    for (page, levels), data in zip(pages, packed_pages):
        table += struct.pack("<2H3I", page.shape[1], page.shape[0], levels, put(data), len(data))
    for name, (vertices, indices, groups, steps) in built.items():
        table += struct.pack("<16s7I", name.encode(), len(vertices), len(indices), put(vertices.tobytes()), put(indices.tobytes()),
                             heights[name], steps, len(groups))
        for group in groups:
            table += struct.pack("<4I", *group)
        print(name, [sum(g[1] for g in groups if g[2] & 0xFF == level) // 3 for level in range(1 + max(g[2] & 0xFF for g in groups))], steps, len(vertices), len(groups))
    for name in built:
        table += struct.pack("<2I", *kile.FOOTPRINTS.get(name, (0, 0)))
    assert len(table) == head
    with open(OUT, "wb") as out:
        out.write(table + body)
    print(len(table + body), "bytes")
    if len(sys.argv) > 1:
        for (page, _), name in zip(pages, pictures):
            Image.fromarray(page).save(os.path.join(sys.argv[1], name + ".png"))


main()
