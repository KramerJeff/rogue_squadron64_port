import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import falcon


def reach(shape, axis):
    values = [c[axis] for c in shape.corners]
    return min(values), max(values)


def used(shape):
    return [shape.corners[v] for face in shape.faces for v in face[0]]


class Falcon(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = falcon.shapes()

    def test_keeps_the_two_turrets_and_their_guns_apart(self):
        self.assertEqual(set(self.shapes), {"body", "part1", "part2", "part3", "part4"})

    def test_the_slats_before_the_engine_catch_its_light(self):
        self.assertEqual({face[1] for face in falcon.vanes().faces}, {"vane"})
        self.assertIn("vane", {face[1] for face in falcon.stern().faces})

    def test_keeps_the_original_size_without_the_glow_card(self):
        body = self.shapes["body"]
        for axis, low, high in ((0, -26.07, 27.72), (1, -28.5, 46.59), (2, -6.72, 9.43)):
            found = reach(body, axis)
            whole = high - low
            self.assertAlmostEqual(found[1] - found[0], whole, delta=whole * 0.02 + 0.05, msg=str((axis, found)))
            self.assertAlmostEqual(found[0], low, delta=whole * 0.02, msg=str((axis, found)))
            self.assertAlmostEqual(found[1], high, delta=whole * 0.02, msg=str((axis, found)))

    def test_muzzles_sit_on_the_games_points(self):
        for name, height in (("part2", -7.88), ("part4", 7.55)):
            for across in (-0.38, 1.34):
                tip = [c for c in used(self.shapes[name]) if abs(c.x - across) < 0.6 and c.y > 10.3]
                self.assertTrue(tip)
                self.assertAlmostEqual(sum(c.x for c in tip) / len(tip), across, delta=0.03)
                self.assertAlmostEqual(sum(c.z for c in tip) / len(tip), height, delta=0.03)
                self.assertAlmostEqual(max(c.y for c in tip), 10.35, delta=0.03)

    def test_turrets_stay_near_the_original_boxes(self):
        self.assertGreater(reach(self.shapes["part3"], 2)[0], 5.0)
        self.assertLess(reach(self.shapes["part3"], 2)[1], 8.7)
        self.assertLess(reach(self.shapes["part1"], 2)[1], -5.3)
        self.assertGreater(reach(self.shapes["part1"], 2)[0], -9.0)

    def test_cockpit_is_on_the_starboard_side(self):
        glass = [c for f in self.shapes["body"].faces if f[1] == "glass" for c in (self.shapes["body"].corners[v] for v in f[0])]
        self.assertGreater(min(c.x for c in glass), 20)

    def test_five_foot_model_proportions(self):
        self.assertAlmostEqual(falcon.RING / falcon.DISC, 11.5 / 48, delta=0.005)
        self.assertAlmostEqual(falcon.dome(24 * falcon.INCH) / falcon.TALL, 1.03, delta=0.03)
        self.assertAlmostEqual(falcon.COCKPIT[0] / falcon.DISC, 20.922 / 24, delta=0.02)
        self.assertEqual(len(falcon.VENTS), 6)

    def test_dish_is_round(self):
        shape = falcon.dish()
        middle = falcon.DISH
        rim = [c for f in shape.faces if f[1] == "saucer" for c in (shape.corners[v] for v in f[0])]
        far = [(c - middle).length for c in rim]
        self.assertAlmostEqual(max(far), falcon.DISH_REACH, delta=0.12)
        self.assertGreater(sum(1 for d in far if d > falcon.DISH_REACH - 0.15), 20)

    def test_no_card_behind_the_engine(self):
        self.assertGreater(reach(self.shapes["body"], 1)[0], -29.0)
        glow = [c for f in self.shapes["body"].faces if f[1] == "glow" for c in (self.shapes["body"].corners[v] for v in f[0])]
        self.assertTrue(all(math.hypot(c.x, c.y) < 27.6 for c in glow))

    def test_every_painted_face_has_a_place_on_its_sheet(self):
        for name, shape in self.shapes.items():
            for face, material, _, uv in shape.faces:
                self.assertNotIn(material, falcon.BANDS)
                self.assertNotEqual(material, "hull")
                if material in falcon.PAINTED:
                    self.assertEqual(len(uv or ()), len(face), (name, material))
                    self.assertTrue(all(-0.01 <= v <= 1.01 for spot in uv for v in spot), (name, material, uv))

    def test_triangle_count(self):
        count = sum(s.triangles() for s in self.shapes.values())
        self.assertGreater(count, 20000)
        self.assertLess(count, 40000)


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Falcon))
    sys.exit(not result.wasSuccessful())
