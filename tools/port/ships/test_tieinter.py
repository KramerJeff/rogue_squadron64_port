import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import tieinter

GUNS = ((7.46, 3.03), (-7.44, -3.03), (7.46, -3.03), (-7.44, 3.03))


def reach(shape, axis, material=None):
    if material:
        values = [shape.corners[v][axis] for f in shape.faces if f[1] == material for v in f[0]]
    else:
        values = [c[axis] for c in shape.corners]
    return min(values), max(values)


class TieInterceptor(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = tieinter.shapes()
        cls.ship = cls.shapes["tie_inter"]

    def test_is_one_part_like_the_original(self):
        self.assertEqual(set(self.shapes), {"tie_inter"})

    def test_keeps_the_original_size(self):
        for axis, (low, high), slack in ((0, (-8.07, 8.07), 0.15), (1, (-5.02, 15.77), 0.35), (2, (-7.79, 7.93), 0.15)):
            found = reach(self.ship, axis)
            self.assertAlmostEqual(found[0], low, delta=slack)
            self.assertAlmostEqual(found[1], high, delta=slack)

    def test_gun_muzzles_sit_on_the_games_points(self):
        for x, z in GUNS:
            near = [c for c in self.ship.corners if c.x * x > 0 and c.z * z > 0]
            front = max(c.y for c in near)
            tip = [c for c in near if c.y > front - 0.01]
            self.assertAlmostEqual(front, 15.44, delta=0.08)
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), x, delta=0.05)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), z, delta=0.05)

    def test_stays_inside_the_triangle_range(self):
        self.assertGreater(self.ship.triangles(), 10000)
        self.assertLess(self.ship.triangles(), 24000)

    def test_cut_out_between_the_daggers_is_open(self):
        inside = [c for c in self.ship.corners if abs(c.x) > 6.5 and 3.6 < c.y and abs(c.z) < 2.5]
        self.assertEqual(inside, [])

    def test_each_wing_has_five_dark_panels_on_each_face(self):
        for side in (1, -1):
            panels = [f for f in self.ship.faces if f[1] == "cells" and self.ship.corners[f[0][0]].x * side > 0]
            self.assertEqual(len(panels), 10)

    def test_window_is_three_fifths_of_the_ball(self):
        low, high = reach(tieinter.window(), 0)
        self.assertAlmostEqual(high / tieinter.BALL, 0.604, delta=0.02)
        self.assertAlmostEqual(low, -high, delta=0.01)

    def test_engines_sit_level_on_either_side_of_the_rear_window(self):
        low, high = reach(tieinter.engines(), 0, "burn")
        self.assertAlmostEqual((high - 0.17) / tieinter.BALL, 0.74, delta=0.04)
        self.assertAlmostEqual(low, -high, delta=0.01)

    def test_cockpit_is_empty_like_the_studio_model(self):
        self.assertFalse({"suit", "helmet", "seat", "lens"} & {f[1] for f in self.ship.faces})

    def test_strut_covers_stand_proud_of_the_frames(self):
        low, high = reach(tieinter.strut_side(), 2)
        self.assertGreater(high - tieinter.THICK, 0.2)

    def test_hub_fins_flank_the_front_guns(self):
        fins = [c for c in self.ship.corners if 7.3 < c.x < 7.7 and c.y > 3.0 and 0.68 < abs(c.z) < 1.0]
        self.assertGreaterEqual(len(fins), 4)

    def test_both_sides_match(self):
        self.assertAlmostEqual(sum(c.x for c in self.ship.corners if abs(c.x) > 4) / len(self.ship.corners), 0, delta=0.02)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(TieInterceptor))
    sys.exit(not result.wasSuccessful())
