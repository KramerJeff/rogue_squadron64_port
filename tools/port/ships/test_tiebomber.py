import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import tiebomber


def reach(shape, axis, material=None):
    if material:
        values = [shape.corners[v][axis] for f in shape.faces if f[1] == material for v in f[0]]
    else:
        values = [c[axis] for c in shape.corners]
    return min(values), max(values)


class TieBomber(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = tiebomber.shapes()
        cls.ship = cls.shapes["tie_bomber"]

    def panels(self, side, low, high):
        found = []
        for f in self.ship.faces:
            if f[1] == "cells":
                middle = sum((self.ship.corners[v] for v in f[0]), self.ship.corners[0] * 0) / len(f[0])
                if middle.x * side > 0 and low <= abs(middle.z) < high:
                    found.append(f)
        return found

    def test_is_one_part_like_the_original(self):
        self.assertEqual(set(self.shapes), {"tie_bomber"})

    def test_keeps_the_original_size(self):
        for axis, reached in ((0, 12.87), (1, 10.60), (2, 8.76)):
            low, high = reach(self.ship, axis)
            self.assertAlmostEqual(low, -reached, delta=0.17)
            self.assertAlmostEqual(high, reached, delta=0.17)

    def test_cockpit_is_on_the_games_side(self):
        low, high = reach(self.ship, 0, "window")
        self.assertAlmostEqual((low + high) / 2, 4.2, delta=0.1)

    def test_bomb_chute_opens_on_the_games_point(self):
        chute = tiebomber.chute()
        mouth = [chute.corners[v] for f in chute.faces if f[1] == "pit" for v in f[0]]
        middle = sum(mouth, mouth[0] * 0) / len(mouth)
        self.assertAlmostEqual(middle.x, -3.53, delta=0.1)
        self.assertAlmostEqual(middle.y, 4.74, delta=0.1)
        self.assertAlmostEqual(reach(chute, 2)[0], -5.77, delta=0.15)

    def test_stays_inside_the_triangle_range(self):
        self.assertGreater(self.ship.triangles(), 10000)
        self.assertLess(self.ship.triangles(), 24000)

    def test_middle_of_each_wing_has_panels_on_the_outside_only(self):
        for side in (1, -1):
            self.assertEqual(len(self.panels(side, 0, 1)), 2)

    def test_bent_parts_have_two_panels_on_each_face(self):
        for side in (1, -1):
            self.assertEqual(len(self.panels(side, 3, 9)), 8)

    def test_window_is_four_fifths_of_the_pod(self):
        low, high = reach(self.ship, 0, "window")
        self.assertAlmostEqual((high - low) / 2 / tiebomber.POD, 0.79, delta=0.02)

    def test_each_pod_ends_in_two_red_lamps(self):
        lamps = [self.ship.corners[v].x for f in self.ship.faces if f[1] == "burn" for v in f[0]]
        for middle in (tiebomber.SIDE, -tiebomber.SIDE):
            near = [x - middle for x in lamps if abs(x - middle) < 2]
            self.assertAlmostEqual(max(near), -min(near), delta=0.01)
            self.assertFalse([x for x in near if abs(x) < 0.15])

    def test_cockpit_is_empty_and_open_like_the_studio_model(self):
        self.assertFalse({"glass", "suit", "helmet", "seat"} & {f[1] for f in self.ship.faces})


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(TieBomber))
    sys.exit(not result.wasSuccessful())
