import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import bpy
import numpy as np
from mathutils import Matrix

import kit
import compare_page
import game_export
import studio


def two_boxes():
    studio.clear()
    paints = {"hull": kit.plain("hull", (1, 1, 1))}
    things = {name: kit.build(name, kit.block((-1, -1, -1), (1, 1, 1), "hull", 0), paints) for name in ("floor", "box")}
    things["box"].matrix_world = Matrix.Translation((0, 0, 2.02))
    bpy.context.view_layer.update()
    return things


class Export(unittest.TestCase):
    def test_a_walker_part_is_saved_round_its_own_joint(self):
        parts, arrays = game_export.gathered_parts(two_boxes(), True)
        self.assertAlmostEqual(float(arrays["box"]["place"][:, 2].min()), -1, places=4)
        self.assertAlmostEqual(float(arrays["box"]["place"][:, 2].max()), 1, places=4)
        self.assertAlmostEqual(parts["box"]["pose"][2][3], 2.02, places=4)

    def test_a_walker_part_is_shaded_where_it_stands(self):
        things = two_boxes()
        _, arrays = game_export.gathered_parts(things, True)
        rows, seen = arrays["box"], arrays["box_open"]
        self.assertLess(seen[rows["way"][:, 2] < -100].max(), 0.7)
        self.assertGreater(seen[rows["way"][:, 2] > 100].min(), 0.99)
        self.assertAlmostEqual(things["box"].matrix_world.translation.z, 2.02, places=4)

    def test_a_large_face_is_not_dark_because_its_corners_are_covered(self):
        studio.clear()
        shape = kit.block((-10, -10, -1), (10, 10, 0), "hull", 0)
        for x in (-10, 7):
            shape.join(kit.block((x - 0.5, -10.5, -1), (x + 0.5, 10.5, 3), "hull", 0))
        things = {"wall": kit.build("wall", shape, {"hull": kit.plain("hull", (1, 1, 1))})}
        _, arrays = game_export.gathered_parts(things, True)
        rows, seen = arrays["wall"], arrays["wall_open"]
        top = (rows["way"][:, 2] > 100) & (np.abs(rows["place"][:, 2]) < 0.01)
        self.assertGreater(seen[top].min(), 0.8)
        self.assertAlmostEqual(float(np.ptp(seen[top])), 0, places=5)

    def test_a_large_face_is_not_dark_because_a_plate_covers_its_middle(self):
        studio.clear()
        shape = kit.block((-10, -10, -1), (10, 10, 0), "hull", 0).join(kit.block((-8, -8, -0.1), (8, 8, 0.5), "hull", 0))
        things = {"wall": kit.build("wall", shape, {"hull": kit.plain("hull", (1, 1, 1))})}
        _, arrays = game_export.gathered_parts(things, True)
        rows, seen = arrays["wall"], arrays["wall_open"]
        wall = (rows["way"][:, 2] > 100) & (np.abs(rows["place"][:, 2]) < 0.01)
        self.assertGreater(seen[wall].min(), 0.7)

    def test_a_slightly_twisted_panel_has_one_shade(self):
        rows = np.zeros(9, compare_page.ROW)
        rows["place"] = [(0, 0, 0), (9, 0, 0), (9, 9, 1), (0, 0, 0), (9, 9, 1), (0, 9, 0), (9, 0, 0), (9, 0, -9), (9, 9, 1)]
        seen = game_export.game_pack.even(rows, np.array([1, 1, 1, 0, 0, 0, 0.2, 0.2, 0.2], np.float32), game_export.large_faces(rows))
        self.assertAlmostEqual(float(np.ptp(seen[:6])), 0, places=5)
        self.assertAlmostEqual(float(seen[8]), 0.2, places=5)

    def test_a_ship_part_keeps_its_place_on_the_ship(self):
        parts, arrays = game_export.gathered_parts(two_boxes(), False)
        self.assertAlmostEqual(float(arrays["box"]["place"][:, 2].min()), 1.02, places=4)
        self.assertNotIn("pose", parts["box"])


if __name__ == "__main__":
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Export))
    sys.exit(not result.wasSuccessful())
