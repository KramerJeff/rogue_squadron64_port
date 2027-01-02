import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import kit
import skin
import slim
import studio


class Slim(unittest.TestCase):
    def setUp(self):
        studio.clear()

    def test_faces_inside_another_part_go(self):
        outer = skin.solid("outer", kit.block((-2, -2, -2), (2, 2, 2), "a"), ["a"])
        inner = skin.solid("inner", kit.block((-1, -1, -1), (1, 1, 3), "a"), ["a"])
        slim.slim([outer, inner])
        self.assertEqual((len(outer.data.polygons), len(inner.data.polygons)), (6, 5))

    def test_a_pit_open_to_the_outside_stays(self):
        bowl = skin.solid("bowl", kit.lathe([(0.0, 0.0), (0.0, 1.0), (3.0, 1.0), (3.0, 0.8), (0.5, 0.8), (0.5, 0.0)], 8, "a"), ["a"])
        before = len(bowl.data.polygons)
        slim.slim([bowl])
        self.assertEqual(len(bowl.data.polygons), before)

    def test_flat_parts_merge_and_bends_stay(self):
        rings = [[(x, y, z) for x, z in ((0, 0), (1, 0), (1, 1), (0, 1))] for y in (0, 1, 2, 3)]
        bar = skin.solid("bar", kit.loft(rings, "a"), ["a"])
        slim.slim([bar], 1)
        self.assertEqual(skin.triangles(bar), 12)
        bent = skin.solid("bent", kit.loft([[(x, y, z + (y == 1)) for x, y, z in ring] for ring in rings], "a"), ["a"])
        before = skin.box_of(bent)[1][2]
        slim.slim([bent], 1)
        self.assertEqual(skin.box_of(bent)[1][2], before)


if __name__ == "__main__":
    done = unittest.main(argv=["test"], exit=False).result
    sys.exit(not done.wasSuccessful())
