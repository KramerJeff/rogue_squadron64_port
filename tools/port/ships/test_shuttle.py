import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Matrix, Vector

import shuttle


def reach(shape, axis, material=None):
    if material:
        values = [shape.corners[v][axis] for f in shape.faces if f[1] == material for v in f[0]]
    else:
        values = [c[axis] for c in shape.corners]
    return min(values), max(values)


class Shuttle(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shapes = shuttle.shapes()
        cls.body, cls.right, cls.left = (cls.shapes[n] for n in ("body", "wing_r", "wing_l"))

    def test_has_the_three_parts_the_game_turns(self):
        self.assertEqual(set(self.shapes), {"body", "wing_l", "wing_r"})

    def test_body_keeps_the_original_size(self):
        for axis, (low, high), slack in ((0, (-4.27, 4.26), 0.15), (1, (-4.54, 8.55), 0.1), (2, (-1.56, 10.38), 0.12)):
            found = reach(self.body, axis)
            self.assertAlmostEqual(found[0], low, delta=slack)
            self.assertAlmostEqual(found[1], high, delta=slack)

    def test_wings_keep_the_original_size_and_mirror_each_other(self):
        for axis, (low, high), slack in ((0, (3.74, 6.68), 0.2), (1, (-3.08, 4.33), 0.1), (2, (-0.9, 10.29), 0.15)):
            found = reach(self.right, axis)
            self.assertAlmostEqual(found[0], low, delta=slack)
            self.assertAlmostEqual(found[1], high, delta=slack)
        self.assertAlmostEqual(reach(self.left, 0)[0], -reach(self.right, 0)[1], delta=1e-4)
        self.assertEqual(self.left.triangles(), self.right.triangles())

    def test_wing_guns_end_where_the_game_fires(self):
        tips = [c for c in self.right.corners if c.y > 4.25]
        for x, z in ((4.61, 0.25), (4.96, -0.35)):
            near = [c for c in tips if math.hypot(c.x - x, c.z - z) < 0.2]
            self.assertAlmostEqual(sum(c.x for c in near) / len(near), x, delta=0.03)
            self.assertAlmostEqual(sum(c.z for c in near) / len(near), z, delta=0.03)

    def test_shoulder_scoops_are_cut_away_outside_and_painted_inside(self):
        scoop = shuttle.shoulder()
        rim = [c for c in scoop.corners if c.y > 1.9]
        near = max(c.y for c in rim if c.x < shuttle.SCOOP + 0.05)
        outer = max(c.y for c in rim if c.x > shuttle.SCOOP + 0.38)
        self.assertGreater(near - outer, 0.6)
        self.assertNotIn("dark", {face[1] for face in scoop.faces})

    def test_wing_root_stays_in_its_tube_when_the_wing_opens(self):
        hinge = Vector((3.876, 0, -0.644))
        for angle in (0, 55, 110):
            turn = Matrix.Rotation(math.radians(angle), 4, "Y")
            root = [c for c in shuttle.root_plate().corners if c.x < 4.1]
            for corner in root:
                c = hinge + turn @ (corner - hinge)
                self.assertLess(math.hypot(c.x - 3.55, c.z + 0.69), 0.72)

    def test_lights_sit_on_the_games_glow_points(self):
        for spot in ((0.95, 1.92, -1.40), (-0.95, 1.92, -1.40), (0, 0.13, 10.38)):
            near = min((self.body.corners[v] - Vector(spot)).length for f in self.body.faces if f[1] == "lamp" for v in f[0])
            self.assertLess(near, 0.25)
        near = min((self.right.corners[v] - Vector((6.52, -0.2, 10.2))).length for f in self.right.faces if f[1] == "lamp" for v in f[0])
        self.assertLess(near, 0.25)

    def test_has_two_wide_engine_bars(self):
        for side in (1, -1):
            bar = [self.body.corners[v] for f in self.body.faces if f[1] == "glow" for v in f[0] if self.body.corners[v].x * side > 0]
            self.assertGreater(max(c.x * side for c in bar) - min(c.x * side for c in bar), 2.6)
            self.assertLess(max(c.z for c in bar) - min(c.z for c in bar), 0.8)
            self.assertLess(max(c.y for c in bar), -3.0)

    def test_fin_has_the_five_sided_outline(self):
        fin = shuttle.fin()
        for y, z in ((3.45, 2.29), (4.54, 3.63), (0.13, 10.38), (-2.88, 10.38), (-4.54, 2.29)):
            self.assertLess(min(math.hypot(c.y - y, c.z - z) for c in fin.corners), 0.06)

    def test_stays_inside_the_triangle_range(self):
        total = sum(s.triangles() for s in self.shapes.values())
        self.assertGreater(total, 8000)
        self.assertLess(total, 26000)

    def test_every_painted_face_lies_on_its_sheet(self):
        for shape in self.shapes.values():
            for _, material, _, uv in shape.faces:
                if material in shuttle.PAINTED:
                    self.assertIsNotNone(uv, material)
                    for u, v in uv:
                        self.assertTrue(-0.01 <= u <= 1.01 and -0.01 <= v <= 1.01, (material, u, v))


if __name__ == "__main__":
    ok = unittest.main(argv=sys.argv[:1], exit=False).result.wasSuccessful()
    sys.exit(not ok)
