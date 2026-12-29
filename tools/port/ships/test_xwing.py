import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import xwing


def reach(shape, axis, material=None):
    if material:
        values = [shape.corners[v][axis] for f in shape.faces if f[1] == material for v in f[0]]
    else:
        values = [c[axis] for c in shape.corners]
    return min(values), max(values)


class XWing(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = xwing.shapes()

    def test_keeps_the_three_moving_parts(self):
        self.assertEqual(set(self.shapes), {"body", "wings_a", "wings_b"})

    def test_keeps_the_original_size(self):
        self.assertAlmostEqual(max(reach(s, 0)[1] for s in self.shapes.values()), 15.89, delta=0.25)
        self.assertAlmostEqual(reach(self.shapes["body"], 1)[1], 18.80, delta=0.05)
        for name in ("wings_a", "wings_b"):
            low, high = reach(self.shapes[name], 1)
            self.assertAlmostEqual(low, -18.79, delta=0.05)
            self.assertAlmostEqual(high, 7.68, delta=0.05)

    def test_laser_tips_and_engine_glows_sit_on_the_games_points(self):
        for name, turn in (("wings_a", -1), ("wings_b", 1)):
            corners = self.shapes[name].corners
            for side in (1, -1):
                tip = max((c for c in corners if c.x * side > 0), key=lambda c: c.y)
                self.assertLess(abs(tip.x - 15.11 * side) + abs(tip.z - 1.12 * side * turn), 0.05)
                rear = [c for c in corners if c.x * side > 0 and c.y < -18.7]
                centre = sum((c.x for c in rear)) / len(rear), sum((c.z for c in rear)) / len(rear)
                self.assertLess(abs(centre[0] - 4.13 * side) + abs(centre[1] - 2.43 * side * turn), 0.05)

    def test_stays_under_the_triangle_limit(self):
        self.assertLess(sum(s.triangles() for s in self.shapes.values()), 24000)

    def test_closed_wings_do_not_cut_each_other(self):
        self.assertGreaterEqual(reach(xwing.quarter(), 2)[0], 0)

    def test_canopy_is_where_the_studio_model_has_it(self):
        low, high = reach(xwing.canopy(), 1)
        self.assertAlmostEqual(high, 2.77, delta=0.1)
        self.assertAlmostEqual(low, -4.40, delta=0.1)

    def test_belly_is_a_shallow_v(self):
        rear = [c for c in xwing.hull().corners if -14 < c.y < -7]
        keel = min(rear, key=lambda c: c.z)
        self.assertAlmostEqual(keel.x, 0, delta=0.01)

    def test_tail_is_recessed(self):
        self.assertGreater(reach(xwing.stern(), 1, "back")[1], -16.1)

    def test_wing_box_ends_where_the_studio_model_has_it(self):
        self.assertAlmostEqual(reach(xwing.wing_box(), 0)[1], 7.32, delta=0.05)

    def test_hull_has_both_deck_and_belly_paint(self):
        hull = xwing.hull()
        for name, up in (("top", 1), ("bottom", -1)):
            heights = [hull.corners[v].z for f in hull.faces if f[1] == name for v in f[0]]
            self.assertTrue(heights)
            self.assertGreater(sum(heights) / len(heights) * up, 0)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(XWing))
    sys.exit(not result.wasSuccessful())
