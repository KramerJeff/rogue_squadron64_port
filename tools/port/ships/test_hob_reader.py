import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import hob_reader


def small_ship():
    data = bytearray(1024)
    struct.pack_into(">H", data, 0, 1)
    data[8:12] = b"ship"
    struct.pack_into(">I", data, 8 + 0x14, 200)
    struct.pack_into(">3I", data, 8 + 0x28, 0, 240, 260)
    struct.pack_into(">2H2I", data, 200, 1, 1, 0, 320)
    struct.pack_into(">I", data, 240, 460)
    data[244:249] = b"eng_a"
    data[260:262], data[266], data[267] = b"a\0", 0, 1
    struct.pack_into(">9f", data, 268, 1, 2, 3, 0, 0, 1, 0, 1, 0)
    struct.pack_into(">I", data, 320 + 0x10, 460)
    struct.pack_into(">12f", data, 320 + 0x1C, 1, 0, 0, 0, 1, 0, 0, 0, 1, 4, 5, 6)
    struct.pack_into(">I", data, 460 + 0x14, 3)
    struct.pack_into(">2I", data, 460 + 0x20, 600, 700)
    struct.pack_into(">2I", data, 608, 640, 1)
    struct.pack_into(">2I2H4H", data, 640, 0x4, 8 << 24, 7, 0, 0, 1, 2, 0)
    struct.pack_into(">6h", data, 660, 0, 0, 4096, 0, 0, 2048)
    struct.pack_into(">12h", data, 700, 256, 0, 0, 0, 0, 512, 0, 0, 0, 0, -256, 0)
    return bytes(data)


class ReadShip(unittest.TestCase):
    def setUp(self):
        self.name, self.parts, self.points = hob_reader.read_objects(small_ship())[0]

    def test_reads_the_part_and_its_name(self):
        self.assertEqual(self.name, "ship")
        self.assertEqual([p.name for p in self.parts], ["eng_a"])
        self.assertEqual(self.parts[0].matrix[9:], (4, 5, 6))

    def test_reads_meshes_linked_behind_the_first_one(self):
        data = bytearray(small_ship())
        struct.pack_into(">I", data, 460, 800)
        struct.pack_into(">I", data, 800 + 0x14, 1)
        struct.pack_into(">2I", data, 800 + 0x20, 0, 900)
        struct.pack_into(">4h", data, 900, 256, 512, 0, 0)
        struct.pack_into(">I", data, 252, 800)
        data[256:261] = b"wnd_a"
        parts = hob_reader.read_objects(bytes(data))[0][1]
        self.assertEqual([(p.node, p.name) for p in parts], [(0, "eng_a"), (0, "wnd_a")])
        self.assertEqual(parts[1].corners, [(1, 2, 0)])

    def test_reads_corners_in_game_units(self):
        self.assertEqual(self.parts[0].corners, [(1, 0, 0), (0, 2, 0), (0, 0, -1)])

    def test_reads_faces_with_their_picture_places(self):
        face = self.parts[0].faces[0]
        self.assertEqual((face.corners, face.material), ((0, 1, 2), 7))
        self.assertEqual(face.uv, [(0, 0), (1, 0), (0, 0.5)])

    def test_reads_attach_points(self):
        self.assertEqual((self.points[0].name, self.points[0].places[0][:3]), ("a", (1, 2, 3)))


def locked(plain, key):
    out = bytearray()
    for byte in plain:
        out.append(byte ^ key & 0xFF)
        key = (key >> 8 | (key & 0xFF) << 24) + out[-1] & 0xFFFFFFFF
    return bytes(out)


class ReadMaterials(unittest.TestCase):
    def setUp(self):
        self.plain = struct.pack(">2H2I", 1, 0, 0x2C, 0)[:8] + struct.pack(">2H", 1, 5) + bytes(0x20)

    def test_reads_plain_materials(self):
        self.assertEqual(hob_reader.read_materials(self.plain), [(True, 5)])

    def test_unlocks_the_naboo_starfighter(self):
        secret = locked(self.plain, 0x050FE09C)
        self.assertEqual(hob_reader.read_materials(hob_reader.unlocked(secret)), [(True, 5)])


if __name__ == "__main__":
    unittest.main()
