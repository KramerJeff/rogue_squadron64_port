import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import tiefighter


def reach(shape, axis, material=None):
    if material:
        values = [shape.corners[v][axis] for f in shape.faces if f[1] == material for v in f[0]]
    else:
        values = [c[axis] for c in shape.corners]
    return min(values), max(values)


class TieFighter(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = tiefighter.shapes()
        cls.ship = cls.shapes["tie_fighter"]

    def test_is_one_part_like_the_original(self):
        self.assertEqual(set(self.shapes), {"tie_fighter"})

    def test_keeps_the_original_size(self):
        for axis, (low, high), slack in ((0, (-8.30, 8.30), 0.15), (1, (-8.87, 8.80), 0.15), (2, (-11.00, 10.88), 0.2)):
            found = reach(self.ship, axis)
            self.assertAlmostEqual(found[0], low, delta=slack)
            self.assertAlmostEqual(found[1], high, delta=slack)

    def test_chin_guns_sit_on_the_games_points(self):
        for side in (1, -1):
            tip = [c for c in tiefighter.guns().corners if c.x * side > 0 and c.y > 3.38]
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), 0.75 * side, delta=0.1)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), -2.14, delta=0.1)

    def test_stays_inside_the_triangle_range(self):
        self.assertGreater(self.ship.triangles(), 10000)
        self.assertLess(self.ship.triangles(), 24000)

    def test_each_wing_has_six_dark_panels_on_each_face(self):
        for side in (1, -1):
            panels = [f for f in self.ship.faces if f[1] == "cells" and self.ship.corners[f[0][0]].x * side > 0]
            self.assertEqual(len(panels), 12)

    def test_wing_is_flat_on_top_and_pointed_fore_and_aft(self):
        rim = [c for f in self.ship.faces if f[1] == "rim" for c in (self.ship.corners[v] for v in f[0])]
        top = [c.y for c in rim if c.z > 10.8]
        points = [c.z for c in rim if abs(c.y) > 8.7]
        self.assertAlmostEqual(max(top), 6.05, delta=0.15)
        self.assertAlmostEqual(min(top), -6.05, delta=0.15)
        self.assertAlmostEqual(max(abs(z) for z in points), 0, delta=0.05)

    def test_hub_is_a_third_of_the_wing_height(self):
        low, high = reach(tiefighter.hub(True), 0)
        self.assertAlmostEqual(high / 10.94, 0.33, delta=0.02)
        self.assertAlmostEqual(low, -high, delta=0.01)

    def test_ball_and_wing_height_match_the_film_model(self):
        low, high = reach(self.ship, 2)
        self.assertAlmostEqual((high - low) / (2 * tiefighter.BALL), 3.5, delta=0.1)

    def test_both_sides_match(self):
        self.assertAlmostEqual(sum(c.x for c in self.ship.corners if abs(c.x) > 4) / len(self.ship.corners), 0, delta=0.02)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(TieFighter))
    sys.exit(not result.wasSuccessful())
