import struct
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import compare_page
import game_pack as pack
import level_page


class Pack(unittest.TestCase):
    def test_the_engine_glow_is_white_inside_and_fades_out_blue(self):
        for low in (False, True):
            places, colours, indices = pack.halo(low)
            faces = places[indices.reshape(-1, 3)]
            self.assertLess(len(faces), 4200 if low else 11500)
            through = lambda miss: pack.looked_through(miss)
            self.assertTrue((through(0.3)[:3] > 0.93).all() and through(0.3)[3] > 0.9)
            red, _, blue, solid = through(2.0)
            self.assertTrue(red < 0.5 and blue > 0.95 and 0.25 < solid < 0.6)
            self.assertLess(through(3.3)[3], 0.12)
            self.assertEqual(through(4.5)[3], 0)
            fade = [through(miss)[3] for miss in np.arange(0.9, 4, 0.05)]
            self.assertLess(max(a - b for a, b in zip(fade, fade[1:])), 0.09)

    def test_the_shuttles_two_engine_bars_glow_apart_and_stay_behind_the_hull(self):
        for low in (False, True):
            places, colours, indices = pack.bars(low)
            faces = places[indices.reshape(-1, 3)]
            self.assertLess(len(faces), 1300 if low else 4000)
            out = np.cross(faces[:, 1] - faces[:, 0], faces[:, 2] - faces[:, 0])
            self.assertGreater(np.einsum("ij,ij->i", faces[:, 0], out).sum(), 0)
            np.testing.assert_allclose(places[:, 0].min(), -places[:, 0].max(), atol=1e-6)
            core = places[(colours[:, :3] > 0.98).all(1)]
            self.assertGreater(len(core), 0)
            self.assertGreater(np.abs(core[:, 0]).min(), 0.6)
            self.assertLess(np.abs(core[:, 0]).max(), 3.4)
            self.assertTrue((colours[0, 2] > 0.95) and colours[0, 0] < 0.4 and colours[0, 3] < 0.15)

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
        keep, _, colours, _ = pack.corners("p", part, rows, seen, {"white": (0, 0, 32, 32, None)}, 1.0, {})
        self.assertEqual(keep.tolist(), [0, 1, 2, 6, 7, 8])
        self.assertLess(colours[1, 0], colours[0, 0])
        self.assertAlmostEqual(colours[3, 0], colours[4, 0])

    def plate_with_a_block(self):
        def slab(low, high, z):
            a, b, c, d = ((low[0], low[1], z), (high[0], low[1], z), (high[0], high[1], z), (low[0], high[1], z))
            return [a, b, c, a, c, d]
        rows = np.zeros(12, compare_page.ROW)
        rows["place"] = slab((0, 0), (10, 10), 0.0) + slab((4, 4), (6, 6), 1.0)
        rows["way"][:, 2] = 127
        rows["sheet"] = rows["place"][:, :2] / 10
        return rows

    def test_a_piece_throws_a_crisp_shadow_on_the_paint_beside_it(self):
        rows = self.plate_with_a_block()
        shade = pack.contact(rows, np.arange(12) < 6, 1, (0, 0, 1, 1), 200, 200)
        self.assertEqual(shade.shape, (200, 200))
        self.assertLess(shade[100, 78], 0.75)
        self.assertGreater(shade[100, 50], 0.97)
        self.assertAlmostEqual(shade[10, 10], 1, places=2)
        self.assertGreater(shade[100, 100], 0.97)

    def test_the_other_side_has_its_own_shadow(self):
        rows = self.plate_with_a_block()
        rows["place"][:, 2] *= -1
        self.assertLess(pack.contact(rows, np.arange(12) < 6, -1, (0, 0, 1, 1), 100, 100)[50, 39], 0.75)
        self.assertGreater(pack.contact(rows, np.arange(12) < 6, 1, (0, 0, 1, 1), 100, 100)[50, 35], 0.97)

    def test_laid_paint_and_large_faces_have_no_smudges(self):
        rows = self.plate_with_a_block()
        seen = np.tile([1.0, 0.0, 0.5], 4).astype(np.float32)
        np.testing.assert_allclose(pack.unsmudged(rows, seen, True)[:6], 1)
        large = pack.unsmudged(rows, seen, False)
        np.testing.assert_allclose(large[:6], 0.5)
        np.testing.assert_allclose(large[6:], seen[6:])

    def test_a_shining_paint_keeps_its_own_colour_whatever_the_brightness(self):
        rows = np.zeros(6, compare_page.ROW)
        material = dict(name="m", colour=[0.5] * 3, glow=0, clear=1.0, chrome=False, pictures={})
        part = dict(materials=[dict(material, name="glow", glow=0.35), material], groups=[[0, 0, 1], [1, 1, 1]])
        seen = np.zeros(6, np.float32)
        _, _, colours, shines = pack.corners("p", part, rows, seen, {"white": (0, 0, 32, 32, None)}, 0.5, {"glow": (0.9, 0.95, 1.0)})
        np.testing.assert_allclose(colours[:3], [(0.9, 0.95, 1.0)] * 3)
        self.assertEqual(shines.tolist(), [True] * 3 + [False] * 3)

    def test_shining_triangles_go_last_in_a_draw_of_their_own(self):
        indices, lit = pack.shining_last(np.arange(9), np.array([1, 1, 1, 0, 0, 0, 1, 1, 1], bool))
        self.assertEqual((indices.tolist(), lit), ([3, 4, 5, 0, 1, 2, 6, 7, 8], 3))
        data = pack.written([b"12345678"], {"one": (0, np.zeros(9, pack.VERTEX), indices.astype("<u2"), 512, lit, 9)})
        entry = 12 + 16
        self.assertEqual(struct.unpack_from("<16s7I", data, entry)[7], 2)
        self.assertEqual(struct.unpack_from("<8I", data, entry + 44), (0, 3, pack.TINTED, 1, 3, 6, pack.GLOWS, 1))

    def test_a_halo_goes_last_in_a_soft_draw_of_its_own(self):
        data = pack.written([b"12345678"], {"one": (0, np.zeros(9, pack.VERTEX), np.arange(9, dtype="<u2"), 512, 3, 6)})
        entry = 12 + 16
        self.assertEqual(struct.unpack_from("<16s7I", data, entry)[7], 3)
        self.assertEqual(struct.unpack_from("<12I", data, entry + 44),
                         (0, 3, pack.TINTED, 1, 3, 3, pack.GLOWS, 1, 6, 3, pack.GLOWS | pack.SOFT, 1))

    def test_a_squeezed_model_keeps_its_width_and_true_directions(self):
        places, ways = pack.squeezed("generator.half", np.array([[1.0, 2.0, 4.0]]), np.array([[0.0, 0.6, 0.8]]))
        np.testing.assert_allclose(places, [[1.0, 2.0, 4.0 * pack.SQUEEZED["generator.half"]]])
        steep = 0.8 / pack.SQUEEZED["generator.half"]
        np.testing.assert_allclose(ways, [[0.0, 0.6 / np.hypot(0.6, steep), steep / np.hypot(0.6, steep)]])
        places, ways = pack.squeezed("generator", np.ones((1, 3)), np.array([[0.0, 1.0, 0.0]]))
        np.testing.assert_array_equal(places, np.ones((1, 3)))

    def test_every_model_name_fits_and_names_a_known_ship(self):
        for name, (source, parts) in pack.MODELS.items():
            self.assertLessEqual(len(name), 16)
            self.assertIn(source, {**compare_page.SHIPS, **level_page.MODELS})
            self.assertIn(source, pack.BRIGHTNESS)
            self.assertTrue(parts)

    def test_a_windscreen_is_drawn_from_both_sides(self):
        rows = np.zeros(6, compare_page.ROW)
        rows["place"] = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 2), (1, 0, 2), (0, 1, 2)]
        clear, solid = dict(clear=0.25, colour=(1, 1, 1)), dict(clear=1.0, colour=(1, 1, 1))
        places, colours, faces = pack.panes({"a": dict(materials=[solid, clear], groups=[(0, 0, 1), (1, 1, 1)])}, {"a": rows})
        self.assertEqual(places.tolist(), [[0, -2, 0], [1, -2, 0], [0, -2, 1]])
        np.testing.assert_allclose(colours, [(1, 1, 1, 0.25)] * 3)
        self.assertEqual(faces.reshape(-1, 3).tolist(), [[0, 1, 2], [0, 2, 1]])
        self.assertTrue(pack.PANES <= set(level_page.MODELS))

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
        data = pack.written([b"12345678"], {"one": (0, vertices, np.arange(3, dtype="<u2"), 512, 3, 3)})
        self.assertEqual(struct.unpack_from("<3I", data), (pack.MAGIC, 1, 1))
        at, size = struct.unpack_from("<2I", data, 12 + 8)
        self.assertEqual(data[at:at + size], b"12345678")
        fields = struct.unpack_from("<16s7I", data, 28)
        self.assertEqual((fields[1], fields[2], fields[6], fields[7]), (3, 3, 512, 1))
        self.assertEqual(data[fields[4]:fields[4] + 6], bytes([0, 0, 1, 0, 2, 0]))
        self.assertEqual(struct.unpack_from("<4I", data, 28 + 44), (0, 3, pack.TINTED, 1))


if __name__ == "__main__":
    unittest.main()
