import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import snowspeeder


def reach(corners, axis):
    values = [c[axis] for c in corners]
    return min(values), max(values)


class Snowspeeder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = snowspeeder.shapes()
        cls.corners = [c for s in cls.shapes.values() for c in s.corners]

    def test_keeps_the_moving_parts(self):
        self.assertEqual(set(self.shapes), {"body", "part_1", "part_2", "part_3", "part_4"})

    def test_keeps_the_original_size(self):
        for axis, (first, last), slack in ((0, (-8.28, 8.27), 0.15), (1, (-7.01, 11.04), 0.15), (2, (-1.63, 2.97), 0.09)):
            low, high = reach(self.corners, axis)
            self.assertAlmostEqual(low, first, delta=slack)
            self.assertAlmostEqual(high, last, delta=slack)

    def test_cannons_end_on_the_games_points(self):
        for side in (1, -1):
            tip = [c for c in self.corners if c.y > 10.7 and c.x * side > 0]
            self.assertAlmostEqual(sum(reach(tip, 0)) / 2, 3.84 * side, delta=0.03)
            self.assertAlmostEqual(sum(reach(tip, 2)) / 2, 0.24, delta=0.03)

    def test_harpoon_gun_ends_on_the_games_point(self):
        tip = [c for c in snowspeeder.harpoon().corners if c.y < -6.8]
        self.assertAlmostEqual(sum(reach(tip, 0)) / 2, 0.03, delta=0.03)
        self.assertAlmostEqual(sum(reach(tip, 2)) / 2, 2.58, delta=0.03)

    def test_flaps_hinge_where_the_games_flaps_do(self):
        for name, side in (("part_3", 1), ("part_4", -1)):
            flap = [(c.x * side, c.y, c.z) for c in self.shapes[name].corners]
            self.assertAlmostEqual(reach(flap, 0)[0], 3.49, delta=0.05)
            self.assertAlmostEqual(reach(flap, 0)[1], 5.58, delta=0.05)
            self.assertAlmostEqual(reach(flap, 1)[0], -6.98, delta=0.05)
            self.assertAlmostEqual(reach(flap, 1)[1], -5.23, delta=0.05)

    def test_hatches_lie_on_the_engine_housings(self):
        for name, side in (("part_1", -1), ("part_2", 1)):
            hatch = [(c.x * side, c.y, c.z) for c in self.shapes[name].corners]
            self.assertGreater(reach(hatch, 0)[0], 3.8)
            self.assertAlmostEqual(reach(hatch, 1)[0], -5.1, delta=0.15)
            self.assertAlmostEqual(reach(hatch, 1)[1], -2.9, delta=0.15)
            self.assertAlmostEqual(reach(hatch, 2)[1], 2.07, delta=0.08)

    def test_follows_the_studio_model(self):
        canopy = snowspeeder.canopy().corners
        self.assertAlmostEqual(reach(canopy, 2)[1], 2.97, delta=0.03)
        front = [c.y for c in canopy if c.z > 2.5]
        self.assertAlmostEqual(max(front), 3.12, delta=0.1)
        self.assertEqual(len(snowspeeder.FINS), 11)

    def test_paint_lands_on_the_right_side(self):
        body = self.shapes["body"]
        for name, axis, way in (("side_r", 0, 1), ("side_l", 0, -1)):
            places = [body.corners[v][axis] for f in body.faces if f[1] == name for v in f[0]]
            self.assertTrue(places)
            self.assertGreater(min(p * way for p in places), 0)

    def test_stays_inside_the_triangle_budget(self):
        total = sum(s.triangles() for s in self.shapes.values())
        self.assertLess(total, 24000)
        self.assertGreater(total, 10000)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Snowspeeder))
    sys.exit(not result.wasSuccessful())
