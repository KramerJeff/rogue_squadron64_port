import json
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Matrix, Vector

import atat

GUNS = ((-0.10, 56.89, 50.13), (5.27, 56.45, 50.12))


def box(shape):
    return [(min(c[i] for c in shape.corners), max(c[i] for c in shape.corners)) for i in range(3)]


class Walker(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = atat.shapes()
        cls.pose = [Matrix([*rows, (0, 0, 0, 1)]) for rows in json.loads(Path(atat.__file__).with_name("walker_pose.json").read_text())["atat"]]

    def test_has_a_part_for_each_moving_joint(self):
        self.assertEqual(set(atat.NODES.values()), {3, 9, 10, 11, 12, 13, 16, 17, 18, 19, 22, 23, 24, 25, 28, 29, 30, 31, 34})
        self.assertEqual(set(self.shapes), set(atat.NODES))

    def test_body_and_head_keep_the_original_size(self):
        for part, wanted in (("body", ((-12.0, 12.0), (-29.1, 26.3), (43.4, 73.4))), ("head", ((-8.9, 9.9), (31.3, 57.6), (48.0, 60.9)))):
            for (low, high), (old_low, old_high) in zip(box(self.shapes[part]), wanted):
                self.assertAlmostEqual(low, old_low, delta=1.4, msg=part)
                self.assertAlmostEqual(high, old_high, delta=1.4, msg=part)

    def test_chin_guns_end_where_the_game_fires(self):
        for spot in GUNS:
            tips = [c for c in self.shapes["head"].corners if math.dist((c.x, c.z), (spot[0], spot[2])) < 0.7 and c.y > 55]
            self.assertTrue(tips)
            self.assertAlmostEqual(max(c.y for c in tips), spot[1], delta=0.6)

    def test_stands_as_tall_as_the_original_with_its_feet_down(self):
        corners = [self.pose[atat.NODES[name]] @ c for name, shape in self.shapes.items() for c in shape.corners]
        self.assertAlmostEqual(max(c.z for c in corners), 77.4, delta=1.2)
        self.assertAlmostEqual(min(c.z for c in corners), 0.0, delta=0.9)

    def test_leg_pieces_meet_at_the_joints(self):
        for leg in atat.LEGS:
            for part, joint in (("upper", leg.knee), ("lower", leg.knee), ("lower", leg.ankle), ("foot", leg.foot), ("upper", leg.top), ("link", leg.top)):
                near = min((c - Vector(joint)).length for c in self.shapes[f"{part}_{leg.name}"].corners)
                self.assertLess(near, 5.2, (leg.name, part))

    def test_feet_are_flat_when_they_stand(self):
        for leg in atat.LEGS:
            foot = self.shapes[f"foot_{leg.name}"]
            low = min((c - Vector(leg.foot)).dot(Vector(leg.up).normalized()) for c in foot.corners)
            sole = [c for c in foot.corners if (c - Vector(leg.foot)).dot(Vector(leg.up).normalized()) < low + 0.05]
            self.assertGreaterEqual(len(sole), 20)
            self.assertAlmostEqual(low, -12.6, delta=0.5)

    def test_each_foot_has_four_toes(self):
        reach = sorted(math.degrees(math.atan2(c.y, c.x)) % 360 for c in atat.foot().corners if math.hypot(c.x, c.y) > 10)
        self.assertEqual({round(a / 90) % 4 for a in reach}, {0, 1, 2, 3})

    def test_discs_are_no_wider_than_in_the_film(self):
        self.assertLess(max(math.hypot(c.y, c.z) for c in atat.upper(19.7).corners if c.z > 1.5), 4.7)
        self.assertLess(max(math.hypot(c.y, c.z) for c in atat.lower(12.6).corners if c.z > 1.0), 4.0)

    def test_nose_is_blunt(self):
        y, _, low, _, _, _, high = atat.STATIONS[-1]
        self.assertGreater(high - low, 3.6)

    def test_louvred_plate_fills_the_middle_of_the_hull(self):
        sides = [c.y for c in atat.skirt().corners]
        self.assertGreater(max(sides) - min(sides), 18)

    def test_a_dark_recess_sits_above_the_head(self):
        body = self.shapes["body"]
        spots = [body.corners[v] for face, material, _, _ in body.faces if material == "recess" for v in face]
        self.assertTrue(spots)
        self.assertGreater(max(c.x for c in spots) - min(c.x for c in spots), 8.5)
        self.assertGreater(min(c.y for c in spots), 25.8)

    def test_stays_inside_the_triangle_range(self):
        total = sum(shape.triangles() for shape in self.shapes.values())
        self.assertGreater(total, 12000)
        self.assertLess(total, 26000)

    def test_every_painted_face_has_its_place_on_the_sheet(self):
        for name, shape in self.shapes.items():
            for _, material, _, uv in shape.faces:
                if material in atat.PAINTED:
                    self.assertIsNotNone(uv, (name, material))
                    self.assertTrue(all(-0.02 <= n <= 1.02 for spot in uv for n in spot), (name, material, uv))


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Walker))
    sys.exit(not result.wasSuccessful())
