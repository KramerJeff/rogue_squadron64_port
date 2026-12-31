import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import misturret as turret


def bounds(shape):
    return [f(c[i] for c in shape.corners) for f in (min, max) for i in range(3)]


class MissileTurret(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.made = turret.shapes()

    def test_has_the_parts_the_game_moves(self):
        self.assertEqual(list(self.made), ["base", "head", "launchers"])

    def test_parts_keep_the_size_of_the_original(self):
        original = {"base": (-8.79, -8.81, -0.01, 8.79, 8.81, 12.25), "head": (-6.93, -6.88, 12.41, 6.94, 6.87, 22.96), "launchers": (-12.08, -13.96, 15.82, 12.07, 8.96, 20.80)}
        for name, box in original.items():
            for made, wanted in zip(bounds(self.made[name]), box):
                self.assertAlmostEqual(made, wanted, delta=0.65, msg=name)

    def test_missile_tubes_are_open_where_the_missiles_start(self):
        ends = [c for face, material, _, _ in self.made["launchers"].faces if material == "dark" for c in [self.made["launchers"].corners[v] for v in face] if abs(c.y - turret.FRONT - turret.TUBE) < 0.01]
        self.assertGreater(len(ends), 15)
        self.assertAlmostEqual(sum(abs(c.x) for c in ends) / len(ends), 7.94, delta=0.4)
        self.assertAlmostEqual(sum(c.z for c in ends) / len(ends), 18.3, delta=0.5)

    def test_every_painted_face_has_a_place_on_its_sheet(self):
        for name, shape in self.made.items():
            for face, material, _, uv in shape.faces:
                if material in turret.PAINTED:
                    self.assertIsNotNone(uv, (name, material))
                    self.assertTrue(all(-0.001 <= v <= 1.001 for spot in uv for v in spot), (name, material))
                else:
                    self.assertIn(material, ("dark", "gear", "steel", "slat"))


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
