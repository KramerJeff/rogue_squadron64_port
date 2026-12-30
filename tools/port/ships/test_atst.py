import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector

import atst
import imperial

FEET = ("foot_r", "foot_l")


def box(shape):
    return [(min(c[i] for c in shape.corners), max(c[i] for c in shape.corners)) for i in range(3)]


class ScoutWalker(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = atst.shapes()
        cls.pose = imperial.poses("atst")
        cls.whole = {name: [cls.pose[atst.NODES[name]] @ c for c in shape.corners] for name, shape in cls.shapes.items()}

    def test_has_a_part_for_each_moving_joint(self):
        self.assertEqual(set(self.shapes), set(atst.NODES))
        self.assertEqual(sorted(atst.NODES.values()), [n for n in range(3, 24)])

    def test_faces_the_way_the_game_walks(self):
        self.assertGreater(max(c.y for c in self.whole["chin"]), max(c.y for c in self.whole["head"]))
        self.assertLess(sum(c.x for c in self.whole["blaster"]) / len(self.whole["blaster"]), -10)
        self.assertGreater(sum(c.x for c in self.whole["launcher"]) / len(self.whole["launcher"]), 10)

    def test_keeps_the_original_size(self):
        for part, wanted in (("head", ((-13.8, 13.6), (-21.6, 15.6), (-9.8, 23.8))), ("chin", ((-4.5, 4.5), (-10.8, 4.3), (-3.4, 6.1))), ("foot_r", ((-7.2, 7.3), (-14.6, 4.2), (-2.4, 1.9)))):
            for axis, ((low, high), (old_low, old_high)) in enumerate(zip(box(self.shapes[part]), wanted)):
                self.assertAlmostEqual(low, old_low, delta=1.5, msg=(part, axis))
                self.assertAlmostEqual(high, old_high, delta=2.6, msg=(part, axis))

    def test_chin_barrels_end_where_the_game_fires(self):
        for x in (-1.2, 1.2):
            tips = [c for c in self.shapes["chin"].corners if math.dist((c.x, c.z), (x, 5.1)) < 0.9 and c.y < -9]
            self.assertTrue(tips)
            self.assertAlmostEqual(min(c.y for c in tips), -10.8, delta=0.4)

    def test_neighbours_meet_at_their_joints(self):
        for a, b, joint in (("thigh_r", "shin_r", 13), ("shin_r", "ankle_r", 14), ("ankle_r", "foot_r", 16), ("thigh_l", "shin_l", 19), ("shin_l", "ankle_l", 20), ("ankle_l", "foot_l", 22), ("pod_r", "thigh_r", 12), ("pod_l", "thigh_l", 18), ("hip", "neck", 4), ("head", "neck", 5)):
            spot = self.pose[joint].translation
            for part in (a, b):
                low = [min(c[i] for c in self.whole[part]) - 1.0 for i in range(3)]
                high = [max(c[i] for c in self.whole[part]) + 1.0 for i in range(3)]
                self.assertTrue(all(low[i] <= spot[i] <= high[i] for i in range(3)), (part, joint))

    def test_legs_are_as_thick_as_in_the_film(self):
        head = box(self.shapes["head"])[0]
        wide = head[1] - head[0]
        for part, share in (("thigh_r", 0.21), ("shin_r", 0.17)):
            low, high = box(self.shapes[part])[0]
            self.assertGreater((high - low) / wide, share, part)

    def test_window_shields_hang_down_in_front(self):
        for name in ("visor_l", "visor_r"):
            low, high = box(self.shapes[name])[2]
            self.assertGreater(high - low, 1.8)

    def test_soles_are_flat(self):
        for name in FEET:
            self.assertGreaterEqual(sum(abs(c.z + 2.4) < 0.05 for c in self.shapes[name].corners), 16)

    def test_stays_inside_the_triangle_range(self):
        total = sum(shape.triangles() for shape in self.shapes.values())
        self.assertGreater(total, 9000)
        self.assertLess(total, 24000)

    def test_every_painted_face_has_its_place_on_the_sheet(self):
        for name, shape in self.shapes.items():
            for _, material, _, uv in shape.faces:
                if material in atst.PAINTED:
                    self.assertIsNotNone(uv, (name, material))
                    self.assertTrue(all(-0.02 <= n <= 1.02 for spot in uv for n in spot), (name, material, uv))


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(ScoutWalker))
    sys.exit(not result.wasSuccessful())
