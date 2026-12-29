import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import t16

GUN = (2.81, 17.12, -0.69)
SECOND = (0.0, 24.88, -10.33)


def reach(shape, axis, test=lambda c: True):
    values = [c[axis] for c in shape.corners if test(c)]
    return min(values), max(values)


class Skyhopper(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = t16.shapes()
        cls.ship = cls.shapes["body"]

    def test_is_one_body_like_the_original(self):
        self.assertEqual(set(self.shapes), {"body"})

    def test_keeps_the_size_of_the_original(self):
        for axis, (low, high) in enumerate(((-36.78, 36.78), (-9.29, 24.88), (-17.97, 43.88))):
            found = reach(self.ship, axis)
            self.assertAlmostEqual(found[0], low, delta=0.15)
            self.assertAlmostEqual(found[1], high, delta=0.15)

    def test_gun_muzzles_sit_on_the_games_points(self):
        for side in (1, -1):
            tip = [c for c in t16.guns().corners if c.x * side > 0 and c.y > GUN[1] - 0.02]
            self.assertAlmostEqual(max(c.y for c in tip), GUN[1], delta=0.03)
            self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), GUN[0] * side, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), GUN[2], delta=0.03)

    def test_second_weapon_is_the_long_barrel_under_the_nose(self):
        tip = [c for c in self.ship.corners if c.y > SECOND[1] - 0.1]
        self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), SECOND[0], delta=0.03)
        self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), SECOND[2], delta=0.03)

    def test_engine_mouth_surrounds_the_glow_point(self):
        ring = [c for c in t16.engine().corners if c.y < -5.7]
        self.assertAlmostEqual(sum(c.z for c in ring) / len(ring), 4.10, delta=0.05)
        self.assertGreater(min(c.y for c in ring), -6.11)

    def test_fin_narrows_to_a_quarter_of_its_width_at_the_ridge(self):
        low, high = reach(self.ship, 1, lambda c: c.z > 43.8)
        self.assertAlmostEqual((high - low) / (13.6 + 8.79), 0.25, delta=0.03)

    def test_fin_blade_runs_down_past_the_nose(self):
        low, high = reach(self.ship, 1, lambda c: -2.4 < c.z < -2.2 and abs(c.x) < 0.3)
        self.assertAlmostEqual(high, 20.46, delta=0.1)

    def test_wings_droop_thirty_degrees(self):
        tip = [c for c in self.ship.corners if c.x > 36.7]
        slope = (0.15 - max(c.z for c in tip)) / (max(c.x for c in tip) - 6.25)
        self.assertAlmostEqual(slope, 0.577, delta=0.02)

    def test_no_wide_parts_hide_the_open_cabin(self):
        self.assertFalse([c for c in self.ship.corners if 1.0 < abs(c.x) and c.y > 10.5 and c.z > 0.2])

    def test_stays_inside_the_triangle_range(self):
        total = self.ship.triangles()
        self.assertGreater(total, 10000)
        self.assertLess(total, 24000)

    def test_painted_faces_stay_on_their_sheets(self):
        for _, material, _, uv in self.ship.faces:
            if material in t16.PAINTED:
                self.assertIsNotNone(uv, material)
                for u, v in uv:
                    self.assertTrue(-0.002 <= u <= 1.002 and -0.002 <= v <= 1.002, (material, u, v))


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Skyhopper))
    sys.exit(not result.wasSuccessful())
