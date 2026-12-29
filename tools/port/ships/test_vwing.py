import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import vwing

GUN = (10.34, 5.94, -2.29)
GLOW = (2.46, -7.66, 0.18)


def reach(shape, axis, test=lambda c: True):
    values = [c[axis] for c in shape.corners if test(c)]
    return min(values), max(values)


class Airspeeder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = vwing.shapes()
        cls.ship = cls.shapes["body"]

    def test_tail_flaps_stay_separate(self):
        self.assertEqual(set(self.shapes), {"body", "part_1", "part_2"})

    def test_keeps_the_size_of_the_original(self):
        for axis, (low, high) in enumerate(((-16.10, 16.10), (-7.56, 11.42), (-3.46, 2.10))):
            found = reach(self.ship, axis)
            self.assertAlmostEqual(found[0], low, delta=0.12)
            self.assertAlmostEqual(found[1], high, delta=0.12)

    def test_flaps_sit_where_the_original_has_them(self):
        for name, side in (("part_1", 1), ("part_2", -1)):
            flap = self.shapes[name]
            for axis, (low, high) in enumerate(((4.33, 8.39), (-8.00, -5.44), (0.03, 1.25))):
                found = reach(flap, axis)
                if axis == 0 and side < 0:
                    found = (-found[1], -found[0])
                self.assertAlmostEqual(found[0], low, delta=0.12)
                self.assertAlmostEqual(found[1], high, delta=0.12)

    def test_cannon_muzzles_sit_on_the_games_points(self):
        for side in (1, -1):
            tip = [c for c in self.ship.corners if abs(c.x - GUN[0] * side) < 0.5 and c.y > GUN[1] - 0.03]
            self.assertAlmostEqual(max(c.y for c in tip), GUN[1], delta=0.05)
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), GUN[0] * side, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), GUN[2], delta=0.03)

    def test_engine_mouths_surround_the_glow_points(self):
        for side in (1, -1):
            ring = [c for c in self.ship.corners if c.y < -7.5 and c.x * side > 0]
            self.assertAlmostEqual(sum(c.x for c in ring) / len(ring), GLOW[0] * side, delta=0.05)
            self.assertAlmostEqual(sum(c.z for c in ring) / len(ring), GLOW[2], delta=0.05)

    def test_wings_droop_and_bend_like_the_original(self):
        for x, top in ((12.76, -1.29), (16.10, -3.09)):
            self.assertAlmostEqual(vwing.wing_top(x), top, delta=0.01)

    def test_nose_narrows_to_two_thirds(self):
        low, high = reach(self.ship, 0, lambda c: c.y > 11.38)
        self.assertAlmostEqual(high - low, 4.94, delta=0.1)

    def test_is_the_same_on_both_sides(self):
        craft = [self.ship.corners[v] for v in {v for f in self.ship.faces if not f[1].startswith("pilot_") for v in f[0]}]
        right = sum(1 for c in craft if c.x > 0.001)
        left = sum(1 for c in craft if c.x < -0.001)
        self.assertAlmostEqual(right, left, delta=60)

    def test_stays_inside_the_triangle_range(self):
        total = sum(shape.triangles() for shape in self.shapes.values())
        self.assertGreater(total, 8000)
        self.assertLess(total, 29000)

    def test_painted_faces_stay_on_their_sheets(self):
        for shape in self.shapes.values():
            for _, material, _, uv in shape.faces:
                if material in vwing.PAINTED:
                    self.assertIsNotNone(uv, material)
                    for u, v in uv:
                        self.assertTrue(-0.002 <= u <= 1.002 and -0.002 <= v <= 1.002, (material, u, v))


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Airspeeder))
    sys.exit(not result.wasSuccessful())
