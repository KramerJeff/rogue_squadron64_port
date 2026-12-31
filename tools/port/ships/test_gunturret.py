import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import gunturret as turret
import turret_plates as plates


def bounds(shape):
    return [f(c[i] for c in shape.corners) for f in (min, max) for i in range(3)]


class GunTurret(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.made = turret.shapes()

    def test_has_the_parts_the_game_moves(self):
        self.assertEqual(set(self.made), {"base", "head", "mount", "barrels", "wreck"})

    def test_parts_keep_the_size_of_the_original(self):
        original = {"base": (-8.79, -8.81, -0.01, 8.79, 8.81, 12.25), "head": (-6.84, -6.91, 12.25, 6.84, 6.91, 22.74), "mount": (-4.41, -7.30, 15.98, 4.71, -0.3, 20.02), "barrels": (-4.25, -16.9, 16.31, 4.50, -7.13, 19.81), "wreck": (-8.79, -8.81, -0.01, 8.79, 8.81, 12.25)}
        slack = {"mount": (0.4, 0.4, 0.4, 0.7, 5.0, 0.4), "barrels": (1.0, 0.1, 1.0, 1.1, 0.4, 1.0)}
        for name, box in original.items():
            for made, wanted, room in zip(bounds(self.made[name]), box, slack.get(name, (0.65,) * 6)):
                self.assertAlmostEqual(made, wanted, delta=room, msg=name)

    def test_guns_can_tilt_without_cutting_the_head(self):
        a, b = turret.SLOT
        for x in (abs(c.x) for c in self.made["mount"].corners):
            self.assertTrue(a < x < b)
        reach = [math.hypot(c.y - turret.PIVOT[0], c.z - turret.PIVOT[1]) for c in self.made["mount"].corners]
        self.assertGreater(min(reach), turret.DRUM - 0.45)

    def test_muzzles_stay_where_the_shots_start(self):
        self.assertAlmostEqual(turret.MUZZLE, -16.6, delta=0.5)
        front = [c for c in self.made["barrels"].corners if c.y < turret.MUZZLE + 0.2]
        self.assertAlmostEqual(sum(abs(c.x) for c in front) / len(front), 2.74, delta=0.2)
        self.assertAlmostEqual(sum(c.z for c in front) / len(front), 18.0, delta=0.1)

    def test_wreck_is_torn_open(self):
        top = [c.z for c in self.made["wreck"].corners]
        rim = [h for side in ("front", "back", "left", "right") for h in turret.torn_edge(side)]
        self.assertLess(min(rim), 8.5)
        self.assertLess(max(top), 12.3)

    def test_plates_fill_the_wall_once(self):
        area = plates.AREA
        whole = (area[2] - area[0]) * (area[3] - area[1])
        for seed in set(turret.SEEDS.values()):
            self.assertAlmostEqual(sum((c[2] - c[0]) * (c[3] - c[1]) for c in plates.layout(seed)), whole, places=4)

    def test_every_painted_face_has_a_place_on_its_sheet(self):
        for name, shape in self.made.items():
            for face, material, _, uv in shape.faces:
                if material in turret.PAINTED:
                    self.assertIsNotNone(uv, (name, material))
                    self.assertTrue(all(-0.001 <= v <= 1.001 for spot in uv for v in spot), (name, material))
                else:
                    self.assertIn(material, ("dark", "gear", "steel", "slat", "char"))


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
