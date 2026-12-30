import struct
from collections import namedtuple

Part = namedtuple("Part", "node mesh matrix parent corners faces name")
Face = namedtuple("Face", "corners uv material colours flags")
Point = namedtuple("Point", "name node places")

SCALE = 256.0
OBJECT_SIZE = 0x74
MATERIAL_SIZE = 0x24
HAS_UV, QUAD, ONE_EACH, COLOURED, EXTRA_CORNERS = 0x4, 0x8, 0x10, 0x20, 0x42


def u16(data, at):
    return struct.unpack_from(">H", data, at)[0]


def u32(data, at):
    return struct.unpack_from(">I", data, at)[0]


def label(data, at, size):
    return data[at:at + size].split(b"\0")[0].decode("latin1")


def read_faces(data, mesh):
    group = u32(data, mesh + 0x20)
    if not group:
        return []
    at, total = struct.unpack_from(">2I", data, group + 8)
    found = []
    for _ in range(total):
        flags, state = struct.unpack_from(">2I", data, at)
        count = 4 if flags & QUAD else 3
        corners = struct.unpack_from(f">{count}H", data, at + 12)
        here = at + 20 + (8 if flags & EXTRA_CORNERS else 0)
        colours = uv = None
        if flags & COLOURED:
            each = count if flags & ONE_EACH else 1
            colours = [struct.unpack_from(">4B", data, here + 4 * i) for i in range(each)]
            here += 4 * each
        if flags & HAS_UV:
            uv = [tuple(v / 4096 for v in struct.unpack_from(">2h", data, here + 4 * i)) for i in range(count)]
            here += 4 * count
        found.append(Face(corners, uv, u16(data, at + 8), colours, flags))
        at += (state >> 24 & 63) * 4 or here - at
    return found


def read_corners(data, mesh):
    count, places = u32(data, mesh + 0x14), u32(data, mesh + 0x24)
    return [tuple(v / SCALE for v in struct.unpack_from(">3h", data, places + 8 * i)) for i in range(count)]


def mesh_names(data, table):
    names = {}
    while table and u32(data, table):
        names[u32(data, table)] = label(data, table + 4, 6)
        table += 12
    return names


def linked(data, mesh):
    found = [mesh]
    while mesh and u32(data, mesh):
        mesh = u32(data, mesh)
        found.append(mesh)
    return found


def attach_points(data, table):
    found = []
    while table and u32(data, table):
        name, node, count = label(data, table, 6), data[table + 6], data[table + 7]
        places = [struct.unpack_from(">9f", data, table + 8 + 36 * i) for i in range(count)]
        found.append(Point(name, node, places))
        table += 8 + 36 * count
    return found


def read_object(data, index):
    at = 8 + index * OBJECT_SIZE
    prelude = u32(data, at + 0x14)
    names = mesh_names(data, u32(data, at + 0x2C))
    parts = []
    for node in range(u16(data, prelude)):
        flags, where = struct.unpack_from(">2I", data, prelude + 4 + 8 * node)
        mesh = u32(data, where + 0x10)
        matrix = struct.unpack_from(">12f", data, where + 0x1C)
        for each in linked(data, mesh):
            corners, faces = (read_corners(data, each), read_faces(data, each)) if each else ([], [])
            parts.append(Part(node, each, matrix, (flags >> 12 & 63) - 1, corners, faces, names.get(each, "")))
    return label(data, at, 16), parts, attach_points(data, u32(data, at + 0x30))


def read_objects(data):
    return [read_object(data, i) for i in range(u16(data, 0))]


def unlocked(data, key=0x050FE09C):
    plain = bytearray()
    for byte in data:
        plain.append(byte ^ key & 0xFF)
        key = (key >> 8 | (key & 0xFF) << 24) + byte & 0xFFFFFFFF
    return bytes(plain)


def read_materials(data):
    entries = (8 + i * MATERIAL_SIZE for i in range(u16(data, 0)))
    return [(bool(u16(data, at) & 1), u16(data, at + 2)) for at in entries]
