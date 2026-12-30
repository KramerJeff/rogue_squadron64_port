import struct
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import compare_page
import game_pack as pack


class Pack(unittest.TestCase):
    def test_cells_never_overlap_and_stay_inside(self):
        spots, scale = pack.cells({"a": (900, 500), "b": (300, 700), "c": (1, 1), "d": (640, 640)}, 1024)
        used = np.zeros((1024, 1024), int)
        for x, y, width, height in spots.values():
            self.assertEqual((x % 32, y % 32, width % 32, height % 32), (0, 0, 0, 0))
            used[y:y + height, x:x + width] += 1
        self.assertEqual(used.max(), 1)
        self.assertLess(scale, 1)

    def test_paint_that_runs_over_the_edge_wraps_round(self):
        sheet = np.zeros((64, 64, 3), np.uint8)
        sheet[:, :32] = 200
        out = pack.shrunk(sheet, (0.5, 0.0, 1.5, 1.0), 96, 96)
        self.assertTrue((out[48, 20] < 5).all() and (out[48, 75] > 195).all())

    def test_the_top_of_a_picture_stays_at_the_top(self):
        rows = np.zeros(2, [("sheet", "f4", 2)])
        rows["sheet"] = [(0.25, 1.0), (0.25, 0.1)]
        turned = pack.from_the_top({"body": rows, "body_open": np.ones(2)})
        np.testing.assert_allclose(turned["body"]["sheet"], [(0.25, 0.0), (0.25, 0.9)], atol=1e-6)
        np.testing.assert_allclose(rows["sheet"][0], (0.25, 1.0))

    def test_up_on_the_ship_is_up_in_the_game(self):
        out = pack.packed(pack.in_game(np.array([[1.0, 2.0, 3.0]])), pack.in_game(np.array([[0.0, 0.0, 1.0]])), np.array([[0.5, 1.0]]), np.ones((1, 3)), 256)
        self.assertEqual(out["place"][0].tolist(), [256, -768, 512])
        self.assertEqual(out["normal"][0].tolist(), [0, -127, 0, 0])
        self.assertEqual(out["st"][0].tolist(), [8192, 16384])

    def test_a_tilted_part_goes_back_to_its_own_frame(self):
        quaternion, there, here = pack.TILTS["speeder.cover_r"]
        flat = np.array([[1.8, 0.0, 0.0], [0.0, 0.0, 2.6]])
        ship = flat @ pack.turn_of(quaternion).T + there
        self.assertLess(ship[0, 1], there[1] - 0.6)
        back, ways = pack.untilted("speeder.cover_r", ship, np.array([[0.0, -1.0, 0.0]]) @ pack.turn_of(quaternion).T)
        self.assertTrue(np.allclose(back, flat) and np.allclose(ways, [[0, -1, 0]]))
        self.assertTrue(np.allclose(pack.untilted("speeder.body", ship, ship)[0], ship))

    def test_a_merged_part_moves_to_the_joint_of_the_first(self):
        hip = [[1, 0, 0, 5], [0, 1, 0, 0], [0, 0, 1, 10]]
        knee = [[0, -1, 0, 5], [1, 0, 0, 0], [0, 0, 1, 4]]
        parts = {"hip": dict(pose=hip), "knee": dict(pose=knee), "wing": {}}
        places, ways = pack.beside(parts, "hip", "knee", np.array([[1.0, 0, 0]]), np.array([[1.0, 0, 0]]))
        np.testing.assert_allclose(places, [[0, 1, -6]], atol=1e-9)
        np.testing.assert_allclose(ways, [[0, 1, 0]], atol=1e-9)
        same = pack.beside(parts, "wing", "wing", places, ways)
        np.testing.assert_allclose(same[0], places)

    def test_glass_is_left_out_and_crevices_are_darker(self):
        rows = np.zeros(9, compare_page.ROW)
        rows["way"][:, 2] = 127
        material = dict(name="m", colour=[0.5] * 3, glow=0, clear=1.0, chrome=False, pictures={})
        part = dict(materials=[material, dict(material, clear=0.1), dict(material, glow=0.5)], groups=[[0, 0, 1], [1, 1, 1], [2, 2, 1]])
        seen = np.array([1, 0, 0, 1, 1, 1, 0, 0, 0], np.float32)
        keep, _, colours = pack.corners("p", part, rows, seen, {"white": (0, 0, 32, 32, None)}, 1.0)
        self.assertEqual(keep.tolist(), [0, 1, 2, 6, 7, 8])
        self.assertLess(colours[1, 0], colours[0, 0])
        self.assertAlmostEqual(colours[3, 0], colours[4, 0])

    def test_every_model_name_fits_and_names_a_known_ship(self):
        for name, (source, parts) in pack.MODELS.items():
            self.assertLessEqual(len(name), 16)
            self.assertIn(source, compare_page.SHIPS)
            self.assertIn(source, pack.BRIGHTNESS)
            self.assertTrue(parts)

    def test_lower_detail_names_fit_and_never_clash(self):
        names = [name + mark for name in pack.MODELS for mark in ("", *pack.LOWER.values())]
        self.assertLessEqual(max(map(len, names)), 16)
        self.assertEqual(len(set(names)), len(names))

    def test_lower_detail_stays_on_its_ships_picture(self):
        rows = np.zeros(3, [("sheet", "f4", 2)])
        rows["sheet"] = [(0.1, 0.5), (0.5, 0.5), (0.9, 1.2)]
        kept = pack.from_the_page((0.2, 0.2, 0.8, 0.8), rows)
        np.testing.assert_allclose(kept["sheet"], [(0.2, 0.5), (0.5, 0.5), (0.8, 0.8)])

    def test_the_file_points_at_its_data(self):
        vertices = np.zeros(3, pack.VERTEX)
        data = pack.written([b"12345678"], {"one": (0, vertices, np.arange(3, dtype="<u2"), 512)})
        self.assertEqual(struct.unpack_from("<3I", data), (pack.MAGIC, 1, 1))
        at, size = struct.unpack_from("<2I", data, 12 + 8)
        self.assertEqual(data[at:at + size], b"12345678")
        fields = struct.unpack_from("<16s7I", data, 28)
        self.assertEqual((fields[1], fields[2], fields[6], fields[7]), (3, 3, 512, 1))
        self.assertEqual(data[fields[4]:fields[4] + 6], bytes([0, 0, 1, 0, 2, 0]))
        self.assertEqual(struct.unpack_from("<4I", data, 28 + 44), (0, 3, pack.TINTED, 1))


if __name__ == "__main__":
    unittest.main()
