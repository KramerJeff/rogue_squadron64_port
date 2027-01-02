import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from mathutils import Vector, geometry
from mathutils.bvhtree import BVHTree

import blockade_runner
import kit
import landspeeder
import level_page
import skin
import slim
import studio
import today


def inside_out(thing, reach):
    parts, total, wrong = loose(thing), 0.0, {}
    for corners, faces, names in parts:
        tree = BVHTree.FromPolygons(corners, faces)
        for face, name in zip(faces, names):
            spots = [corners[i] for i in face]
            area, way, middle = geometry.area_tri(*spots), geometry.normal(spots), sum(spots, Vector()) / 3
            seen = 0
            for lean in ((0, 0, 0), (0.5, 0.2, 0), (-0.2, 0.5, 0.1), (0, -0.4, 0.5), (0.1, 0.1, -0.6)):
                ray = (way + Vector(lean) * 0.9).normalized()
                _, normal, index, _ = tree.ray_cast(middle + way * reach * 1e-4, ray)
                seen += index is not None and normal.dot(ray) > 1e-4
            total += area
            if seen >= 3:
                wrong[name] = wrong.get(name, 0) + area
    return {name: round(area / total, 3) for name, area in wrong.items() if area / total > 0.002}


def loose(thing):
    mesh = thing.data
    mesh.calc_loop_triangles()
    owner = list(range(len(mesh.vertices)))

    def top(i):
        while owner[i] != i:
            owner[i] = owner[owner[i]]
            i = owner[i]
        return i
    for edge in mesh.edges:
        owner[top(edge.vertices[0])] = top(edge.vertices[1])
    groups = {}
    for face in mesh.loop_triangles:
        groups.setdefault(top(face.vertices[0]), []).append(face)
    made = []
    for faces in groups.values():
        index = {}
        rows = [[index.setdefault(v, len(index)) for v in face.vertices] for face in faces]
        made.append(([mesh.vertices[v].co.copy() for v in index], rows, [mesh.materials[face.material_index].name for face in faces]))
    return made


class Face:
    def __init__(self, *alphas):
        self.colours = [(9, 9, 9, a) for a in alphas]


class Part:
    def __init__(self, *faces):
        self.faces = faces


class Originals(unittest.TestCase):
    def test_a_model_with_no_alpha_anywhere_is_solid(self):
        self.assertTrue(today.solid_throughout([Part(Face(0, 0, 0), Face(0, 0, 0))]))

    def test_a_model_with_some_alpha_keeps_it(self):
        self.assertFalse(today.solid_throughout([Part(Face(0, 0, 0), Face(0, 128, 255))]))


class Placed(unittest.TestCase):
    def nose(self, faces_back):
        studio.clear()
        old = skin.solid("old", kit.block((-1, -4, 2), (1, 4, 5), "a"), ["a"])
        new = skin.solid("new", kit.block((-1, -1, 0), (1, 1, 1), "a").join(kit.block((-0.1, 1, 0), (0.1, 3, 0.2), "a")), ["a"])
        level_page.placed([new], level_page.bounds([old]), True, faces_back)
        low, high = skin.box_of(new)
        self.assertEqual([round(float(v), 4) for v in (low[1], high[1], low[2])], [-4, 4, 2])
        thin = [v.co.y for v in new.data.vertices if abs(v.co.x) < 0.5]
        return max(thin, key=abs) > 0

    def test_fits_the_length_and_ground_of_the_original(self):
        self.assertTrue(self.nose(False))

    def test_turns_a_model_whose_original_faces_back(self):
        self.assertFalse(self.nose(True))
        self.assertIn("dewback", level_page.FACES_BACK)

    def test_fits_the_height_when_asked(self):
        old = skin.solid("old", kit.block((-1, -4, 2), (1, 4, 5), "a"), ["a"])
        new = skin.solid("new", kit.block((-1, -5, 0), (1, 5, 6), "a"), ["a"])
        level_page.placed([new], level_page.bounds([old]), True, by_height=True)
        low, high = skin.box_of(new)
        self.assertEqual([round(float(v), 4) for v in (low[1], high[1], low[2], high[2])], [-2.5, 2.5, 2, 5])
        self.assertIn("dewback", level_page.FIT_HEIGHT)

    def test_every_model_knows_the_box_of_its_original(self):
        for name in level_page.MODELS:
            studio.clear()
            low, high = level_page.BOXES[name]
            new = skin.solid("new", kit.block((-3, -7, -2), (3, 5, 4), "a"), ["a"])
            level_page.in_place(name, [new])
            found = skin.box_of(new)
            along = 2 if name in level_page.FIT_HEIGHT else 1
            self.assertAlmostEqual(float(found[0][along]), low[along], places=4)
            self.assertAlmostEqual(float(found[1][along]), high[along], places=4)


class Three(unittest.TestCase):
    def setUp(self):
        studio.clear()

    def sound(self, thing, limit, reach):
        self.assertLess(skin.triangles(thing), limit)
        self.assertEqual(inside_out(thing, reach), {})
        self.assertFalse([f.index for f in thing.data.polygons if f.area < 1e-9])

    def test_landspeeder(self):
        thing = landspeeder.body()
        self.sound(thing, 2100, 10)
        slim.slim([thing], landspeeder.FLAT)
        self.assertLess(skin.triangles(thing, landspeeder.windshield()), 1800)
        low, high = skin.box_of(thing)
        self.assertAlmostEqual(low[0], -high[0], delta=0.1)

    def test_blockade_runner_has_eleven_engines_in_rows_of_four_three_four(self):
        rows = [sum(1 for _, z in blockade_runner.ENGINES if z == h) for h in (9.3, 0.0, -9.3)]
        self.assertEqual(rows, [4, 3, 4])

    def test_blockade_runner(self):
        thing = blockade_runner.body()
        self.sound(thing, 5000, 126)
        low, high = skin.box_of(thing)
        self.assertAlmostEqual(high[1] - low[1], 127, delta=2)
        self.assertAlmostEqual(low[0], -high[0], delta=0.01)
        slim.slim([thing], blockade_runner.FLAT)
        self.assertLess(skin.triangles(thing), 4200)
        self.assertEqual([[round(float(v), 3) for v in side] for side in skin.box_of(thing)], [[round(float(v), 3) for v in side] for side in (low, high)])


if __name__ == "__main__":
    done = unittest.main(argv=["test"], exit=False).result
    sys.exit(not done.wasSuccessful())
