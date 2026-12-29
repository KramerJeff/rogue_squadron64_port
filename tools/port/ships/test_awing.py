import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import awing


def reach(shape, axis, material=None):
    if material:
        values = [shape.corners[v][axis] for f in shape.faces if f[1] == material for v in f[0]]
    else:
        values = [c[axis] for c in shape.corners]
    return min(values), max(values)


class AWing(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = awing.shapes()

    def test_keeps_the_moving_parts(self):
        self.assertEqual(set(self.shapes), {"body", "part_4", "part_6", "part_7", "part_8"})

    def test_keeps_the_original_size(self):
        whole = [[f(reach(s, axis)[i] for s in self.shapes.values()) for i, f in enumerate((min, max))] for axis in range(3)]
        for (low, high), (first, last), slack in zip(whole, ((-7.53, 7.53), (-11.35, 11.36), (-4.05, 3.92)), (0.15, 0.1, 0.08)):
            self.assertAlmostEqual(low, first, delta=slack)
            self.assertAlmostEqual(high, last, delta=slack)
        self.assertAlmostEqual(reach(awing.hull(), 0)[1], 6.72, delta=0.13)

    def test_guns_sit_on_the_games_points(self):
        for name, side in (("part_7", 1), ("part_8", -1)):
            tip = [c for c in self.shapes[name].corners if c.y > 2.9]
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), 7.03 * side, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), -0.54, delta=0.03)
            self.assertAlmostEqual(reach(self.shapes[name], 1)[1], 3.61, delta=0.05)

    def test_engines_sit_on_the_games_points(self):
        mouth = [c for c in awing.engine().corners if c.y < -9.15]
        self.assertAlmostEqual((min(c.x for c in mouth) + max(c.x for c in mouth)) / 2, 3.47, delta=0.03)
        self.assertAlmostEqual((min(c.z for c in mouth) + max(c.z for c in mouth)) / 2, -0.41, delta=0.03)
        self.assertAlmostEqual(min(c.y for c in mouth), -9.2, delta=0.1)

    def test_fins_carry_the_rear_hoops_and_lean_in_at_the_top(self):
        for name, side in (("part_4", 1), ("part_6", -1)):
            fin = self.shapes[name]
            self.assertAlmostEqual(reach(fin, 1)[0], -11.35, delta=0.05)
            top = [c.x * side for c in fin.corners if c.z > 3.6]
            low = [c.x * side for c in fin.corners if c.z < -3.8]
            self.assertGreater(min(low), max(top))

    def test_hull_follows_the_studio_model(self):
        hull = awing.hull()
        self.assertAlmostEqual(reach(hull, 1)[0], -2.46, delta=0.05)
        self.assertAlmostEqual(reach(hull, 1)[1], 11.36, delta=0.03)
        self.assertAlmostEqual(max(c.x for c in hull.corners if c.y > 11.3), 2.3, delta=0.05)
        self.assertAlmostEqual(reach(hull, 1, "slot")[1], 10.3, delta=0.2)
        self.assertAlmostEqual(reach(hull, 1, "slot")[0], 2.6, delta=0.2)

    def test_nose_notch_is_open(self):
        hull = awing.hull()
        front = [c for f in hull.faces for c in (hull.corners[v] for v in f[0]) if c.y > 10.2]
        self.assertGreater(min(abs(c.x) for c in front), 0.05)

    def test_belly_fittings_lie_on_the_belly(self):
        for c in awing.belly().corners:
            if c.y > 3:
                self.assertLess(abs(c.z - awing.curve(awing.LOW, c.y)), 0.12)

    def test_stays_inside_the_triangle_budget(self):
        total = sum(s.triangles() for s in self.shapes.values())
        self.assertLess(total, 29000)
        self.assertGreater(total, 8000)

    def test_deck_and_belly_have_their_own_paint(self):
        hull = awing.hull()
        for name, up in (("top", 1), ("bottom", -1)):
            heights = [hull.corners[v].z for f in hull.faces if f[1] == name for v in f[0]]
            self.assertTrue(heights)
            self.assertGreater(sum(heights) / len(heights) * up, 0)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(AWing))
    sys.exit(not result.wasSuccessful())
