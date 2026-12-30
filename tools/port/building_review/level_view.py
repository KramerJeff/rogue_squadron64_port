import math
import struct

import numpy as np
from PIL import Image

import originals
import pictures

AROUND = 48
STANDING = {0x0D: ("imp_stuff/gun_turret", "i_gtu_hi"), 0x1E: ("imp_stuff/mis_turret", "i_mtu_hi"), 0x2A: ("gnrc_stuff/radardish", "b_lrsp")}


def turned(degrees):
    x, y, z = np.radians(np.array(degrees) * (-1, -1, 1))
    a = np.array([[1, 0, 0], [0, math.cos(x), -math.sin(x)], [0, math.sin(x), math.cos(x)]])
    b = np.array([[math.cos(y), 0, math.sin(y)], [0, 1, 0], [-math.sin(y), 0, math.cos(y)]])
    c = np.array([[math.cos(z), -math.sin(z), 0], [math.sin(z), math.cos(z), 0], [0, 0, 1]])
    return c @ b @ a


def put(scene, faces, turn, scale, place):
    faces = faces.copy()
    faces["p"] = ((faces["p"].reshape(-1, 3) * scale) @ turn.T + place).reshape(-1, 3, 3)
    normals = (faces["n"].reshape(-1, 3) / scale) @ turn.T
    faces["n"] = (normals / np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)).reshape(-1, 3, 3)
    scene.t.append(faces)


def ground(scene, level, middle, flip):
    data = level.file(f"level/lv_{level.code}/hmp")
    names = level.file(f"level/lv_{level.code}_TEX")
    height_scale = struct.unpack_from(">f", data, 0x10)[0]
    first, (width, height) = struct.unpack_from(">I", data, 0x1C)[0], struct.unpack_from(">2H", data, 0x24)
    cells = np.frombuffer(data, ">u2", width * height, 0x28).reshape(height, width) & 0x1FFF
    x0, z0 = -middle[0] - AROUND, middle[2] - AROUND
    left, right = max(0, int(x0 / 2)), min(width, int(x0 / 2 + AROUND) + 1)
    near, far = max(0, int(z0 / 2)), min(height, int(z0 / 2 + AROUND) + 1)
    rows = np.zeros(((far - near) * 4 + 1, (right - left) * 4 + 1))
    kinds = {}
    for j in range(near, far):
        for i in range(left, right):
            at = first + int(cells[j, i]) * 30
            kinds[j, i] = struct.unpack_from(">H", names, struct.unpack_from(">H", data, at)[0] * 4)[0]
            b, a = (j - near) * 4, (i - left) * 4
            rows[b:b + 5, a:a + 5] = np.frombuffer(data, np.int8, 25, at + 5).reshape(5, 5)
    y = -rows * height_scale
    slope_z, slope_x = np.gradient(y, .5)
    xs, zs = -(left * 2 + np.arange(rows.shape[1]) * .5), near * 2 + np.arange(rows.shape[0]) * .5
    places = np.stack(np.broadcast_arrays(xs[None], y, zs[:, None]), -1)
    normals = np.stack([slope_x, np.ones_like(y), -slope_z], -1)
    normals /= np.linalg.norm(normals, axis=-1, keepdims=True)
    tiles = level.file("level/tex")
    edge = lambda n: .5 / 64 + (1 - 1 / 64) * n / 4
    for kind in sorted(set(kinds.values()) - {0xFFFF}):
        wide, high, pixels = originals.ground_picture(tiles, kind)
        image = np.asarray(Image.frombytes("RGBA", (wide, high), pixels).resize((256, 256), Image.BICUBIC)).copy()
        image[..., 3] = 128
        material = scene.mat(f"ground {kind}", (1, 1, 1), 0, .95, 0, 0, scene.texture(image))
        p, n, uv = [], [], []
        for (j, i), here in kinds.items():
            if here != kind:
                continue
            for b in range(4):
                for a in range(4):
                    r, c = (j - near) * 4 + b, (i - left) * 4 + a
                    four = [(r, c, a, b), (r, c + 1, a + 1, b), (r + 1, c + 1, a + 1, b + 1), (r + 1, c, a, b + 1)]
                    for one in ((0, 1, 2), (0, 2, 3)):
                        p.append([places[four[k][:2]] for k in one])
                        n.append([normals[four[k][:2]] for k in one])
                        uv.append([(1 - edge(four[k][2]) if flip & 1 else edge(four[k][2]), 1 - edge(four[k][3]) if flip & 2 else edge(four[k][3])) for k in one])
        scene.add(np.array(p), np.array(n), np.array(uv), material)


def sky(level, eye, at, fov, size, threads):
    scene = pictures.Scene()
    for model in level.pack(f"level/sky_{level.code}").values():
        for face, picture in model:
            if not picture:
                continue
            name = str(picture)
            if name not in scene.names:
                scene.mat(name, (1, 1, 1), 0, 1, 1., 0, scene.texture(Image.open(picture)))
            for one in ([0, 1, 2], [0, 2, 3])[:len(face.corners) - 2]:
                scene.add(np.array(face.corners)[one][None], np.tile([0., 1, 0], (1, 3, 1)), np.array(face.uv)[one][None], scene.names[name])
    way = np.subtract(at, eye) / np.linalg.norm(np.subtract(at, eye))
    return pictures.render(scene, (0, 0, 0), way, fov, size, 4, (0, 1, 0), (0, 0, 0), np.zeros((4, 8, 3), np.float32), threads=threads)


def behind(sky, horizon):
    seen = sky[..., 3:]
    part = np.where(seen > .999, np.clip(sky[..., :3].max(-1, keepdims=True) / .03, 0, 1), 1)
    return sky[..., :3] * part + np.array(horizon) * (1 - np.where(seen > .999, part, seen))


def picture(level, data, view, make, width, rays, threads):
    eye, at, fov, size = view["eye"], view["at"], view["fov"], (width, width * 9 // 16)
    light = data["light"]
    scene = pictures.Scene()
    ground(scene, level, at, light["flip"])
    built, plain = {}, len(scene.mats)

    def add(name, maker, turn, scale, place):
        if name not in built:
            part = pictures.Scene()
            part.mats, part.tex, part.names = scene.mats, scene.tex, scene.names
            maker(part)
            scene.mats, scene.tex, scene.names = part.mats, part.tex, part.names
            built[name] = np.concatenate(part.t)
        put(scene, built[name], turn, np.array(scale), np.array(place))

    standing = {**STANDING, **{int(kind, 0): found for kind, found in data.get("standing", {}).items()}}
    close = lambda place: abs(place[0] - at[0]) < AROUND and abs(place[2] - at[2]) < AROUND
    for thing in originals.things(level.data()):
        if not close(thing.place):
            continue
        if thing.name:
            add(thing.name, lambda part, name=thing.name: make(part, name), turned(originals.standing(thing.turn)), thing.scale, thing.place)
        elif thing.kind in standing:
            pack, name = standing[thing.kind]
            add(name, lambda part, p=pack, n=name: pictures.add_original(part, level.pack(p)[n]), turned(thing.turn), thing.scale, thing.place)
    for i in range(plain, len(scene.mats)):
        r, g, b, *rest = struct.unpack("<7fif", scene.mats[i])
        scene.mats[i] = struct.pack("<7fif", *(c * light["lift"] for c in (r, g, b)), *rest)
    front = pictures.render(scene, eye, at, fov, size, rays, view["sun"], light["sun"], pictures.surroundings(*light["around"]),
                            fog=light["fog"], limit=4, threads=threads)
    back = sky(level, eye, at, fov, size, threads)
    back = behind(back, light["horizon"])
    alpha = np.clip(front[..., 3:], 0, 1)
    out = pictures.toned(front[..., :3] + back * (1 - alpha), light["exposure"])
    return Image.fromarray((out * 255 + .5).astype(np.uint8))
