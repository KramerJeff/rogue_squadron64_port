import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import probedroid


def turn_of(corner):
    return math.degrees(math.atan2(corner.y, corner.x)) % 360


class ProbeDroid(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = probedroid.shapes()
        cls.droid = cls.shapes["droid"]

    def test_is_one_part_like_the_original(self):
        self.assertEqual(set(self.shapes), {"droid"})

    def test_keeps_the_original_size(self):
        for axis, (low, high) in enumerate(((-6.15, 6.38), (-7.04, 5.42), (-12.34, 14.62))):
            values = [c[axis] for c in self.droid.corners]
            self.assertAlmostEqual(min(values), low, delta=0.15)
            self.assertAlmostEqual(max(values), high, delta=0.15)

    def test_a_lens_sits_on_each_of_the_games_glow_points(self):
        lens = [self.droid.corners[v] for f in self.droid.faces if f[1] == "lens" for v in f[0]]
        for spot in ((-3.8, 2.7, 5.8), (4.2, 2.5, 5.8)):
            self.assertLess(min(math.dist(c, spot) for c in lens), 0.75)

    def test_head_has_one_big_black_lens(self):
        sizes = sorted(size for kind, *_, size in probedroid.EYES if kind == "big")
        self.assertEqual(len(sizes), 1)
        self.assertGreater(sizes[0], 1.0)

    def test_five_legs_one_of_them_long(self):
        ends = [min(c.z for c in probedroid.leg(*leg).corners) for leg in probedroid.LEGS]
        self.assertEqual(len(ends), 5)
        self.assertEqual(sum(end < -10 for end in ends), 1)
        self.assertEqual(sum(-8.2 < end < -6 for end in ends), 4)

    def test_ring_is_wider_than_the_head(self):
        self.assertGreater(max(r for r, _ in probedroid.RING), max(r for r, _ in probedroid.HEAD) + 0.8)

    def test_skirt_is_nearly_upright(self):
        self.assertGreater(probedroid.FOOT[0] / probedroid.TOP[0], 0.9)

    def test_stays_inside_the_triangle_range(self):
        self.assertGreater(self.droid.triangles(), 6000)
        self.assertLess(self.droid.triangles(), 21000)

    def test_every_painted_face_has_its_place_on_the_sheet(self):
        for face, material, _, uv in self.droid.faces:
            if material in probedroid.PAINTED:
                self.assertIsNotNone(uv, material)
                self.assertTrue(all(-0.01 <= n <= 1.01 for spot in uv for n in spot), (material, uv))


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(ProbeDroid))
    sys.exit(not result.wasSuccessful())
