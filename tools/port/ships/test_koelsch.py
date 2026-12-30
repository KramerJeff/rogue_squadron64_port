import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import koelsch

GUN = (1.66, 6.95, 1.20)


def reach(shape, axis, test=lambda c: True):
    values = [c[axis] for c in shape.corners if test(c)]
    return min(values), max(values)


class NabooStarfighter(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = koelsch.shapes()
        cls.ship = cls.shapes["body"]

    def test_wing_flaps_are_separate_like_the_original(self):
        self.assertEqual(set(self.shapes), {"body", "part_1", "part_2"})

    def test_keeps_the_size_of_the_whole_original_with_its_chrome(self):
        for axis, (low, high), slack in ((0, (-11.39, 11.39), 0.1), (1, (-30.15, 13.13), 0.3), (2, (-1.63, 4.16), 0.1)):
            found = reach(self.ship, axis)
            self.assertAlmostEqual(found[0], low, delta=slack)
            self.assertAlmostEqual(found[1], high, delta=slack)

    def test_needle_is_the_tail(self):
        low, high = reach(self.ship, 0, lambda c: c.y < -20)
        self.assertLess(high - low, 2.0)
        self.assertAlmostEqual(reach(self.ship, 1, lambda c: abs(c.x) < 0.5)[1], 12.03, delta=0.1)

    def test_gun_muzzles_sit_on_the_games_points(self):
        for side in (1, -1):
            tip = [c for c in koelsch.guns().corners if c.x * side > 0 and c.y > GUN[1] - 0.02]
            self.assertAlmostEqual(max(c.y for c in tip), GUN[1], delta=0.05)
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), GUN[0] * side, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), GUN[2], delta=0.03)

    def test_second_weapon_leaves_from_the_belly_slot(self):
        near = [c for c in self.ship.corners if abs(c.x) < 0.3 and abs(c.y - 9.39) < 0.5 and c.z < 0.9]
        self.assertTrue(min(c.z for c in near) < 0.45 < max(c.z for c in near) + 0.2)

    def test_engine_glow_sits_at_the_back_of_the_yellow_band(self):
        low, high = reach(self.ship, 2, lambda c: c.x > 9 and abs(c.y - 1.78) < 0.02)
        self.assertAlmostEqual(high, 1.28, delta=0.06)
        self.assertAlmostEqual(low, -1.28, delta=0.06)

    def test_engine_spikes_are_long(self):
        low, high = reach(self.ship, 1, lambda c: c.x > 9.3)
        self.assertAlmostEqual((1.78 - low) / (high - low), 0.46, delta=0.03)

    def test_droid_head_stands_out_of_its_socket(self):
        low, high = reach(self.ship, 1, lambda c: c.z > 3.6)
        self.assertAlmostEqual((low + high) / 2, -6.25, delta=0.12)

    def test_flaps_hang_behind_the_wings(self):
        for name, side in (("part_1", 1), ("part_2", -1)):
            across, along = reach(self.shapes[name], 0), reach(self.shapes[name], 1)
            self.assertAlmostEqual(min(abs(v) for v in across), 4.29, delta=0.1)
            self.assertGreater(across[0] * side, 0)
            self.assertAlmostEqual(along[0], 3.52, delta=0.1)
            self.assertAlmostEqual(along[1], 4.77, delta=0.1)

    def test_stays_inside_the_triangle_range(self):
        total = sum(s.triangles() for s in self.shapes.values())
        self.assertGreater(total, 10000)
        self.assertLess(total, 29000)

    def test_both_wings_wear_the_same_paint(self):
        for face, material, _, uv in self.ship.faces:
            if material in ("wing_top", "wing_low", "deck", "belly"):
                x = [self.ship.corners[v].x for v in face]
                for u, _ in uv or ():
                    self.assertTrue(-0.001 <= u <= 1.001, (material, x))

    def test_both_sides_match(self):
        self.assertAlmostEqual(sum(c.x for c in self.ship.corners if abs(c.x) > 3) / len(self.ship.corners), 0, delta=0.02)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(NabooStarfighter))
    sys.exit(not result.wasSuccessful())
