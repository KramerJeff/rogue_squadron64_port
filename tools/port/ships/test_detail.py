import math
import sys
import unittest
import unittest.mock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy

import detail
import kit
import studio


def ship():
    studio.clear()
    shape = kit.ball((0, 0, 0), (1, 5, 1), "hull", 48, 32)
    shape.join(kit.block((-0.02, 0, 1.0), (0.02, 0.04, 1.04), "bolt"))
    shape.join(kit.block((2, -1, -0.2), (4, 1, 0.2), "wing"))
    shape = kit.sheet_uv(shape, {"hull": ((0, 1), (-1, 1), (-5, 5))})
    paints = {n: kit.plain(n, (1, 1, 1)) for n in ("hull", "bolt", "wing")}
    return kit.build("body", shape, paints)


def triangles(thing):
    thing.data.calc_loop_triangles()
    return len(thing.data.loop_triangles)


class Lowered(unittest.TestCase):
    def test_each_level_has_its_share_of_the_triangles(self):
        for level, (share, _) in detail.LEVELS.items():
            thing = ship()
            before = triangles(thing)
            detail.lower([thing], level)
            self.assertLess(triangles(thing), before * share * 1.1, level)
            self.assertGreater(triangles(thing), before * share * 0.7, level)

    def test_the_outline_stays(self):
        for level in detail.LEVELS:
            thing = ship()
            before = [max(v.co[i] for v in thing.data.vertices) for i in range(3)]
            detail.lower([thing], level)
            after = [max(v.co[i] for v in thing.data.vertices) for i in range(3)]
            for a, b, whole in zip(before[:2], after[:2], (6, 10)):
                self.assertAlmostEqual(a, b, delta=whole * 0.02)

    def test_tiny_pieces_go_and_large_ones_stay(self):
        thing = ship()
        detail.lower([thing], "low")
        used = {thing.data.materials[p.material_index].name for p in thing.data.polygons}
        self.assertEqual(used, {"hull", "wing"})

    def test_paint_stays_where_it_was(self):
        thing = ship()
        detail.lower([thing], "low")
        layer = thing.data.uv_layers[0].uv
        for p in thing.data.polygons:
            if thing.data.materials[p.material_index].name == "hull":
                for loop in p.loop_indices:
                    place = thing.data.vertices[thing.data.loops[loop].vertex_index].co
                    self.assertAlmostEqual(layer[loop].vector[1], (place.y + 5) / 10, delta=0.05)

    def test_thin_rods_keep_their_thickness(self):
        studio.clear()
        shape = kit.ball((0, 0, 0), (3, 3, 3), "hull", 16, 10)
        shape.join(kit.bar((5, -10, 0), (5, 10, 0), 0.2, "rod", 12))
        shape.join(kit.bar((7, -10, 0), (7, 10, 0), 0.2, "stick", 4))
        thing = kit.build("body", shape, {n: kit.plain(n, (1, 1, 1)) for n in ("hull", "rod", "stick")})
        detail.lower([thing], "low")
        for rod in ("rod", "stick"):
            corners = {v for p in thing.data.polygons if thing.data.materials[p.material_index].name == rod for v in p.vertices}
            for end in (-1, 1):
                here = [thing.data.vertices[v].co for v in corners if thing.data.vertices[v].co.y * end > 9]
                self.assertGreater(max(c.x for c in here) - min(c.x for c in here), 0.12, rod)
                self.assertGreater(max(c.z for c in here) - min(c.z for c in here), 0.12, rod)

    def test_a_small_part_stays_whole(self):
        studio.clear()
        shape = kit.block((0, 0, 0), (2, 2, 0.05), "hull", 0.01)
        thing = kit.build("cover", shape, {"hull": kit.plain("hull", (1, 1, 1))})
        before = sorted(tuple(v.co) for v in thing.data.vertices)
        detail.lower([thing], "low")
        self.assertEqual(sorted(tuple(v.co) for v in thing.data.vertices), before)

    def test_window_spokes_stay(self):
        studio.clear()
        shape = kit.ball((0, 0, 0), (3, 10, 3), "hull", 32, 20)
        shape.join(kit.bar((0, 10, 0), (0.2, 10, 0), 0.02, "window"))
        thing = kit.build("body", shape, {n: kit.plain(n, (1, 1, 1)) for n in ("hull", "window")})
        detail.lower([thing], "low")
        names = [thing.data.materials[p.material_index].name for p in thing.data.polygons]
        self.assertEqual(names.count("window"), 12)

    def test_named_details_stay_whole_on_top_of_the_budget(self):
        studio.clear()
        shape = kit.ball((0, 0, 0), (3, 10, 3), "hull", 32, 20)
        for y in (2, 4, 20):
            shape.join(kit.bar((0, y, 3), (0.05, y, 3), 0.02, "rib"))
        thing = kit.build("body", shape, {n: kit.plain(n, (1, 1, 1)) for n in ("hull", "rib")})
        with unittest.mock.patch.dict(detail.KEEP, {"made_up": [(("rib",), 0, 10, 1)]}):
            detail.lower([thing], "low", "made_up")
        names = [thing.data.materials[p.material_index].name for p in thing.data.polygons]
        self.assertEqual(names.count("rib"), 24)


if __name__ == "__main__":
    unittest.main(argv=["test_detail"], exit=False)
