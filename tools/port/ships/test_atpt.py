import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import atpt
import imperial

SIZES = {
    "body": ((-2.88, 2.88), (-8.52, 7.45), (11.05, 20.15)), "mount": ((-1.38, 1.45), (5.91, 7.66), (12.32, 14.91)), "guns": ((-0.64, 0.71), (6.72, 10.24), (13.42, 13.76)),
    "arm_r": ((2.57, 4.18), (-8.63, 2.41), (11.88, 16.82)), "thigh_r": ((3.79, 5.73), (-9.64, -7.06), (7.36, 17.12)), "shin_r": ((3.91, 4.90), (-8.97, -3.23), (1.79, 9.10)),
    "toe_r": ((3.67, 5.12), (-3.85, 1.46), (0.0, 2.11)), "foot_r": ((1.59, 7.08), (-5.48, -1.95), (-0.13, 3.16)),
}


def box(corners):
    return [(min(c[i] for c in corners), max(c[i] for c in corners)) for i in range(3)]


class PersonalTransport(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = atpt.shapes()
        cls.pose = imperial.poses("atpt")

    def test_has_a_part_for_each_moving_joint(self):
        self.assertEqual(set(self.shapes), set(atpt.NODES))
        self.assertEqual(sorted(atpt.NODES.values()), [2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 15, 16])

    def test_keeps_the_original_size(self):
        for part, wanted in SIZES.items():
            for axis, ((low, high), (old_low, old_high)) in enumerate(zip(box(self.shapes[part].corners), wanted)):
                self.assertAlmostEqual(low, old_low, delta=0.3, msg=(part, axis))
                self.assertAlmostEqual(high, old_high, delta=0.3, msg=(part, axis))

    def test_left_leg_is_the_mirror_of_the_right(self):
        for part in ("arm", "thigh", "shin", "toe", "foot"):
            right, left = (box(self.shapes[f"{part}_{side}"].corners)[0] for side in "rl")
            self.assertAlmostEqual(right[0], -left[1], delta=1e-4)
            self.assertAlmostEqual(right[1], -left[0], delta=1e-4)

    def test_barrels_end_where_the_game_fires(self):
        for x in (0.55, -0.48):
            tips = [c for c in self.shapes["guns"].corners if c.y > 10.2 and abs(c.x - x) < 0.3]
            self.assertAlmostEqual(sum(c.x for c in tips) / len(tips), x, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in tips) / len(tips), 13.59, delta=0.03)

    def test_joints_are_round_about_their_hinges(self):
        for part, (y, z), reach in (("arm_r", (0.535, 13.945), 1.2), ("thigh_r", (-8.402, 8.73), 0.9), ("shin_r", (-4.625, 3.07), 0.6)):
            near = [math.hypot(c.y - y, c.z - z) for c in self.shapes[part].corners]
            self.assertGreaterEqual(sum(abs(r - reach) < 0.02 for r in near), 16, part)

    def test_upper_legs_have_their_own_dark_paint(self):
        for side in "lr":
            for part in ("arm", "thigh", "shin"):
                used = {face[1] for face in self.shapes[f"{part}_{side}"].faces}
                self.assertIn("limb", used)
                self.assertNotIn("skin", used)
            for part in ("toe", "foot"):
                self.assertNotIn("limb", {face[1] for face in self.shapes[f"{part}_{side}"].faces})

    def test_the_inner_sides_of_the_legs_have_panels_too(self):
        for part in ("thigh_r", "shin_r"):
            shape = self.shapes[part]
            inner = [f for f in shape.faces if f[1] == "dark" and max(shape.corners[v].x for v in f[0]) < 4.0]
            self.assertGreaterEqual(len(inner), 8, part)

    def test_soles_are_flat(self):
        for part in ("toe_r", "toe_l"):
            self.assertGreaterEqual(sum(abs(c.z) < 0.01 for c in self.shapes[part].corners), 4)

    def test_front_window_leans_back(self):
        glass = [self.shapes["body"].corners[v] for f in self.shapes["body"].faces if f[1] == "window" for v in f[0] if self.shapes["body"].corners[v].y > 4.9]
        top, low = max(glass, key=lambda c: c.z), min(glass, key=lambda c: c.z)
        self.assertGreater(low.y - top.y, 0.8)
        self.assertGreater(top.z - low.z, 3.0)

    def test_stays_inside_the_triangle_range(self):
        total = sum(shape.triangles() for shape in self.shapes.values())
        self.assertGreater(total, 7000)
        self.assertLess(total, 24000)

    def test_every_painted_face_has_its_place_on_the_sheet(self):
        for name, shape in self.shapes.items():
            for _, material, _, uv in shape.faces:
                if material in atpt.PAINTED:
                    self.assertIsNotNone(uv, (name, material))
                    self.assertTrue(all(-0.02 <= n <= 1.02 for spot in uv for n in spot), (name, material, uv))


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(PersonalTransport))
    sys.exit(not result.wasSuccessful())
