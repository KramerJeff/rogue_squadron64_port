import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import atpt
import detail
import game_export
import gunturret
import kit
import lean
import misturret
import shuttle
import studio

FULL = {gunturret: 9010 + 1656, misturret: 5174, atpt: 20752, shuttle: 24123}
MOST = {gunturret: 0.52, misturret: 0.51, atpt: 0.6, shuttle: 0.65}
PAIRS = {gunturret: "barrels", misturret: "launchers", atpt: "guns", shuttle: "body"}
MIDDLE = {atpt: 0.035}


def bounds(shape):
    return [f(c[i] for face in shape.faces for c in (shape.corners[v] for v in face[0])) for f in (min, max) for i in range(3)]


class Lean(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.full = {model: model.shapes() for model in FULL}
        cls.made = {model: lean.shapes(model) for model in FULL}

    def test_the_full_models_stay_as_they_are(self):
        for model, count in FULL.items():
            self.assertEqual(sum(s.triangles() for s in self.full[model].values()), count)
            self.assertEqual(sum(s.triangles() for s in model.shapes().values()), count)
        self.assertFalse(kit.LEAN)

    def test_the_lean_models_have_far_fewer_triangles(self):
        for model, count in FULL.items():
            self.assertLess(sum(s.triangles() for s in self.made[model].values()), count * MOST[model])

    def test_the_lean_models_have_the_same_parts_and_size(self):
        for model in FULL:
            self.assertEqual(set(self.made[model]), set(self.full[model]))
            for name, shape in self.made[model].items():
                for lean_side, full_side in zip(bounds(shape), bounds(self.full[model][name])):
                    self.assertAlmostEqual(lean_side, full_side, delta=0.12, msg=name)

    def test_guns_stay_as_round_as_the_full_ones(self):
        z = gunturret.PIVOT[1]
        for made in (self.full, self.made):
            tip = {(round(c.x, 3), round(c.z - z, 3)) for face in made[gunturret]["barrels"].faces for c in (made[gunturret]["barrels"].corners[v] for v in face[0]) if c.y < gunturret.MUZZLE + 0.001 and c.x > 0}
            self.assertEqual(len(tip), 28)

    def test_the_shade_still_comes_from_the_full_rails(self):
        count = lambda make: make(gunturret)["head"].triangles()
        self.assertEqual(count(lean.shading), count(lean.whole) + 2 * gunturret.rails().triangles())

    def test_the_game_gets_the_lean_models(self):
        for model in FULL:
            studio.clear()
            things, cover = game_export.built(model.__name__)
            for name, thing in things.items():
                self.assertEqual(sum(len(p.vertices) - 2 for p in thing.data.polygons), self.made[model][name].triangles())
            self.assertIsNot(things, cover)

    def test_the_low_models_keep_both_guns_and_every_part(self):
        for model in FULL:
            studio.clear()
            things, _ = detail.simple(model.__name__)
            for name, thing in things.items():
                count = sum(len(p.vertices) - 2 for p in thing.data.polygons)
                self.assertTrue(0 < count < self.made[model][name].triangles(), name)
                self.assertTrue(name != "wreck" or count < self.made[model][name].triangles() * 0.43)
            sides = [v.co.x - MIDDLE.get(model, 0) for v in things[PAIRS[model]].data.vertices]
            self.assertAlmostEqual(min(sides), -max(sides), delta=0.02)

    def test_the_low_models_have_no_holes(self):
        for model, part, names, wanted in ((misturret, "launchers", ("gear",), lambda c: c.y < misturret.FRONT + misturret.TUBE + 0.01), (gunturret, "wreck", ("gear", "char"), lambda c: max(abs(c.x), abs(c.y)) > 6.4)):
            studio.clear()
            things, _ = detail.simple(model.__name__)
            mesh = things[part].data
            area = lambda faces: sum(faces)
            low = area(p.area for p in mesh.polygons if mesh.materials[p.material_index].name in names and all(wanted(mesh.vertices[v].co) for v in p.vertices))
            shape = self.made[model][part]
            high = area(lean.area([shape.corners[v] for v in face[0]]) for face in shape.faces if face[1] in names and all(wanted(shape.corners[v]) for v in face[0]))
            self.assertAlmostEqual(low / high, 1, delta=0.02, msg=part)

    def test_joints_and_scoops_stay_round(self):
        for part, (y, z), reach in (("arm_r", atpt.HIP, 1.2), ("thigh_r", atpt.KNEE, 0.9), ("shin_r", atpt.ANKLE, 0.6)):
            shape = self.made[atpt][part]
            near = {(round(c.y, 3), round(c.z, 3)) for face in shape.faces for c in (shape.corners[v] for v in face[0]) if abs(math.hypot(c.y - y, c.z - z) - reach) < 0.01}
            self.assertGreaterEqual(len(near), 20, part)
        x, z, r = shuttle.TUBE
        shape = self.made[shuttle]["body"]
        rim = {round(math.atan2(c.x - x, c.z - z), 3) for face in shape.faces for c in (shape.corners[v] for v in face[0]) if abs(c.y - 2.86) < 0.001 and abs(math.hypot(c.x - x, c.z - z) - r - 0.03) < 0.001}
        self.assertGreaterEqual(len(rim), 26)

    def test_a_flying_ship_keeps_its_underside(self):
        box = kit.block((-1, -1, 0), (1, 1, 1), "skin")
        self.assertEqual(lean.seen({"a": box}, [{}])["a"].triangles(), 10)
        self.assertEqual(lean.seen({"a": box}, [{}], False)["a"].triangles(), 12)

    def test_moving_parts_keep_what_another_part_hides(self):
        with lean.leaner():
            whole = atpt.shapes()["shin_r"]
        self.assertEqual(lean.shapes(atpt)["shin_r"].triangles(), lean.seen({"a": whole}, [{}], False)["a"].triangles())

    def test_only_faces_nobody_can_see_are_dropped(self):
        box = kit.block((-1, -1, 19), (1, 1, 21), "skin")
        inner = kit.block((-0.5, -0.5, 19.5), (0.5, 0.5, 20.5), "skin")
        self.assertEqual(lean.seen({"a": kit.Shape().join(box).join(inner)}, [{}])["a"].triangles(), 12)

    def test_a_face_that_shows_when_the_guns_tilt_stays(self):
        plate = kit.block((-1, -1, 20), (1, 1, 20.1), "skin")
        lid = kit.block((-1, -1, 20.1001), (1, 1, 20.2), "skin")
        away = kit.moved(0, 0, 5)
        self.assertEqual(lean.seen({"a": plate, "b": lid}, [{}])["a"].triangles(), 10)
        self.assertEqual(lean.seen({"a": plate, "b": lid}, [{}, {"b": away}])["a"].triangles(), 12)

    def test_painted_faces_keep_their_place_on_the_sheet(self):
        for model in FULL:
            for shape in self.made[model].values():
                for face, material, _, uv in shape.faces:
                    if material in model.PAINTED:
                        self.assertEqual(len(uv), len(face))


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
