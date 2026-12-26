import struct
import sys
from collections import namedtuple
from pathlib import Path

sys.path.append(str(Path(__file__).resolve().parents[2]))

import convert_images

Face = namedtuple("Face", "corners uv material colour")
Placed = namedtuple("Placed", "name turn scale place kind")
Thing = namedtuple("Thing", "kind place turn scale name")

BUILDING_KINDS = (0x14, 0x4B)
OBJECT_SIZE = 0x74
NAME_SIZE = 16
MATERIAL_SIZE = 0x24
HAS_UV, QUAD, ONE_EACH, COLOURED, EXTRA_WORDS = 0x4, 0x8, 0x10, 0x20, 0x42


def u16(data, at):
    return struct.unpack_from(">H", data, at)[0]


def u32(data, at):
    return struct.unpack_from(">I", data, at)[0]


def text(data, at):
    return data[at:data.index(0, at)].decode("latin1")


def faces(data, mesh):
    count = u32(data, mesh + 0x14)
    groups, places = struct.unpack_from(">2I", data, mesh + 0x20)
    if not groups:
        return []
    corners = []
    for i in range(count):
        x, y, z = struct.unpack_from(">3h", data, places + 8 * i)
        corners.append((-x / 256, -y / 256, z / 256))
    at, total = struct.unpack_from(">2I", data, groups + 8)
    out = []
    for _ in range(total):
        flags, state = struct.unpack_from(">2I", data, at)
        n = 4 if flags & QUAD else 3
        index = struct.unpack_from(f">{n}H", data, at + 12)
        here = at + 20 + (8 if flags & EXTRA_WORDS else 0)
        colour = uv = None
        if flags & COLOURED:
            k = n if flags & ONE_EACH else 1
            each = [struct.unpack_from(">4B", data, here + 4 * i) for i in range(k)]
            colour = tuple(sum(c[i] for c in each) / k for i in range(3))
            here += 4 * k
        if flags & HAS_UV:
            uv = [tuple(q / 4096 for q in struct.unpack_from(">2h", data, here + 4 * i)) for i in range(n)]
            here += 4 * n
        out.append(Face([corners[i] for i in index], uv, u16(data, at + 8), colour))
        at += (state >> 24 & 63) * 4 or here - at
    return out


def models(data):
    out = {}
    for i in range(u16(data, 0)):
        at = 8 + i * OBJECT_SIZE
        name = data[at:at + 16].split(b"\0")[0].decode("latin1")
        parts = u32(data, at + 0x14)
        found = []
        for j in range(u16(data, parts)):
            mesh = u32(data, u32(data, parts + 8 + 8 * j) + 16)
            if mesh:
                found += faces(data, mesh)
        out[name] = found
    return out


def triangle_count(model):
    return sum(len(face.corners) - 2 for face in model)


def materials(data):
    return [(bool(u16(data, at) & 1), u16(data, at + 2)) for at in (8 + i * MATERIAL_SIZE for i in range(u16(data, 0)))]


def things(data):
    count, table = struct.unpack_from(">2I", data, 0)
    out = []
    for i in range(count):
        at = table + u32(data, table + 4 * i)
        kind = u16(data, at)
        x, y, z = struct.unpack_from(">3f", data, at + 0x10)
        turn = struct.unpack_from(">3f", data, at + 0x1C)
        scale = struct.unpack_from(">3f", data, at + 0x28)
        name = text(data, at + u32(data, at + 0x5C)) if kind in BUILDING_KINDS else None
        out.append(Thing(kind, (-x, -y, z), turn, scale, name))
    return out


def upright(turn):
    x, y, _ = turn
    return 180 - y if abs(abs(x) - 180) < 1 else y


def standing(turn):
    return 0, upright(turn), 0


def placed(data):
    return [Placed(t.name, upright(t.turn), t.scale, t.place, t.kind) for t in things(data) if t.name]


def ground_picture(data, number):
    side, size = convert_images.TERRAIN_SIDE, convert_images.TERRAIN_TILE_BYTES
    return side, side, convert_images.decode_terrain_tile(data[number * size:(number + 1) * size])


def as_drawn(pictures):
    first = {}
    return {number: first.setdefault(path.name[3:-4][:NAME_SIZE], path) for number, path in pictures.items()}


class Level:
    def __init__(self, assets, code):
        self.assets, self.code = Path(assets), code
        self.packs = {}

    def file(self, path):
        return (self.assets / "blob/files/data" / path).read_bytes()

    def pictures(self, pack):
        folder = self.assets / "png/data" / f"{pack}_HMT"
        return as_drawn({int(p.name[:2]): p for p in sorted(folder.glob("*.png"))})

    def pack(self, path):
        if path not in self.packs:
            table, pictures = materials(self.file(f"{path}_HMT")), self.pictures(path)
            self.packs[path] = {
                name: [(face, pictures.get(table[face.material][1]) if face.uv and table[face.material][0] else None) for face in model]
                for name, model in models(self.file(f"{path}_HOB")).items()}
        return self.packs[path]

    def building(self, name):
        return self.pack(f"level/lv_{self.code}/opkg")[name]

    def data(self):
        return self.file(f"level/lv_{self.code}/dat")
