import json
import re
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.dont_write_bytecode = True

import originals
import page

PIXEL = b"\xff\xd8picture\xff\xd9"


def hob():
    mesh, faces, first, places = 0x200, 0x240, 0x260, 0x300
    out = bytearray(0x400)
    struct.pack_into(">H", out, 0, 1)
    out[8:8 + 8] = b"b_box_hi"
    struct.pack_into(">I", out, 8 + 0x14, 0x100)
    struct.pack_into(">f", out, 8 + 0x34, 2.0)
    struct.pack_into(">H", out, 0x100, 1)
    struct.pack_into(">2I", out, 0x104, 0, 0x120)
    struct.pack_into(">5I", out, 0x120, 0, 0, 0, 0, mesh)
    struct.pack_into(">2I", out, mesh + 0x14, 4, 0)
    struct.pack_into(">3I", out, mesh + 0x20, faces, places, 0)
    struct.pack_into(">2I", out, faces + 8, first, 2)
    struct.pack_into(">2I2H4H", out, first, 0x8 | 0x4, 9 << 24, 3, 0, 0, 1, 2, 3)
    struct.pack_into(">8h", out, first + 20, 0, 0, 4096, 0, 4096, 8192, 0, 8192)
    struct.pack_into(">2I2H4H", out, first + 36, 0x20, 6 << 24, 1, 0, 0, 1, 2, 0)
    struct.pack_into(">4B", out, first + 56, 255, 0, 128, 255)
    for i, place in enumerate(((0, 0, 0), (256, 0, 0), (256, -512, 0), (0, -512, 256))):
        struct.pack_into(">3h", out, places + 8 * i, *place)
    return bytes(out)


def level_data(kind, position, turn, scale, name):
    text = name.encode() + b"\0"
    item = bytearray(0x80 + len(text))
    struct.pack_into(">H", item, 0, kind)
    struct.pack_into(">I", item, 8, len(item))
    struct.pack_into(">3f", item, 0x10, *position)
    struct.pack_into(">3f", item, 0x1C, *turn)
    struct.pack_into(">3f", item, 0x28, *scale)
    struct.pack_into(">I", item, 0x5C, 0x80)
    item[0x80:] = text
    return struct.pack(">3I", 1, 8, 4) + bytes(item)


class Originals(unittest.TestCase):
    def test_reads_the_faces_of_a_model(self):
        model = originals.models(hob())["b_box_hi"]
        self.assertEqual(len(model), 2)
        first, second = model
        self.assertEqual(first.corners[2], (-1.0, 2.0, 0.0))
        self.assertEqual(first.uv[2], (1.0, 2.0))
        self.assertEqual((first.material, first.colour), (3, None))
        self.assertEqual((second.material, second.uv), (1, None))
        self.assertEqual(second.colour, (255.0, 0.0, 128.0))
        self.assertEqual(originals.triangle_count(model), 3)

    def test_reads_where_buildings_stand(self):
        found = originals.placed(level_data(0x14, (3, 4, 5), (180, 30, 180), (2, 1, 2), "b_box_hi"))
        self.assertEqual(len(found), 1)
        self.assertEqual(found[0].name, "b_box_hi")
        self.assertEqual(found[0].place, (-3.0, -4.0, 5.0))
        self.assertEqual(found[0].turn, 150.0)
        self.assertEqual(found[0].scale, (2.0, 1.0, 2.0))

    def test_reads_one_ground_picture_out_of_many(self):
        def tile(colour):
            return bytes(2048) + struct.pack(">16H", *[colour] * 16)
        pictures = tile(0x0001) + tile(0xF801)
        self.assertEqual(originals.ground_picture(pictures, 1), (64, 64, bytes((255, 0, 0, 255)) * 4096))

    def test_pictures_that_share_a_name_all_show_the_first_one(self):
        files = {i: Path(n) for i, n in enumerate(("00_wall.png", "01_roof.png", "02_wall.png", "03_b_tem_hi_stairs_a.png", "04_b_tem_hi_stairs_b.png"))}
        self.assertEqual([p.name for p in originals.as_drawn(files).values()],
                         ["00_wall.png", "01_roof.png", "00_wall.png", "03_b_tem_hi_stairs_a.png", "03_b_tem_hi_stairs_a.png"])

    def test_other_things_in_the_level_are_not_buildings(self):
        self.assertEqual(originals.placed(level_data(0x0D, (0, 0, 0), (0, 0, 0), (1, 1, 1), "b_box_hi")), [])


def review(**more):
    building = {"name": "b_box_hi", "title": "Box & lid", "kept": ["The lid"], "new": ["Deep door"]}
    return {"title": "Test town", "round": 2, "intro": "Two of them.", "buildings": [{**building, **more}], "views": [{"name": "over", "title": "From above"}]}


class Page(unittest.TestCase):
    def setUp(self):
        self.pictures = {}
        self.facts = {"b_box_hi": {"today": 12, "new": 1500, "placed": 3}}

    def made(self, data):
        def picture(kind, name, which):
            self.pictures[kind, name, which] = True
            return PIXEL
        return page.build(data, self.facts, picture)

    def test_shows_both_versions_and_every_side(self):
        out = self.made(review())
        self.assertIn("Box &amp; lid", out)
        self.assertIn("1,500 triangles", out)
        self.assertIn("36 to 4,500 triangles", out)
        for key in (("card", "b_box_hi", "today"), ("card", "b_box_hi", "new"), ("sides", "b_box_hi", "both"), ("view", "over", "today"), ("view", "over", "new")):
            self.assertIn(key, self.pictures)

    def test_needs_nothing_from_outside(self):
        self.assertEqual(re.findall(r'(?:src|href)="(?!data:)[^"]*"', self.made(review())), [])

    def test_each_round_keeps_its_own_answers(self):
        one, two = (self.made({**review(), "round": n}) for n in (1, 2))
        self.assertIn('"test-town-1"', one)
        self.assertIn('"test-town-2"', two)

    def test_says_what_was_asked_for_in_a_later_round(self):
        self.assertIn("Rounder door", self.made(review(asked="Rounder door")))
        self.assertNotIn("You asked", self.made(review()))


    def test_only_the_named_views_are_shown(self):
        data = review()
        data["views"].append({"name": "near", "title": "Up close"})
        out = page.build(data, self.facts, lambda *a: b"", ["near"])
        self.assertIn("Up close", out)
        self.assertNotIn("From above", out)

    def test_an_approved_building_is_counted_but_not_asked_about_again(self):
        data = review()
        data["buildings"].append({"name": "b_old_hi", "title": "Old hut", "kept": ["All"], "new": ["Door"], "approved": True})
        self.facts["b_old_hi"] = {"today": 10, "new": 100, "placed": 1}
        out = self.made(data)
        self.assertNotIn("Old hut", out)
        self.assertIn("46 to 4,600 triangles", out)
        self.assertNotIn(("card", "b_old_hi", "new"), self.pictures)


class Differences(unittest.TestCase):
    def setUp(self):
        try:
            import numpy
        except ImportError:
            self.skipTest("needs numpy")
        import compare
        self.np, self.compare = numpy, compare
        self.today = numpy.zeros((64, 64, 4))
        self.today[16:48, 16:48] = (.4, .4, .4, 1)

    def notes(self, new):
        return self.compare.notes(self.today, new)

    def test_the_same_picture_has_nothing_to_look_at(self):
        self.assertEqual(self.notes(self.today.copy()), [])

    def test_a_bigger_outline_is_pointed_out(self):
        new = self.today.copy()
        new[8:16, 16:48] = (.4, .4, .4, 1)
        self.assertEqual(self.notes(new), ["outline 25% off"])

    def test_a_brighter_building_is_pointed_out(self):
        new = self.today.copy()
        new[..., :3] *= 1.5
        self.assertEqual(self.notes(new), ["50% brighter"])

    def test_a_missing_light_is_pointed_out(self):
        self.today[30:34, 30:34, :3] = 1
        new = self.today.copy()
        new[30:34, 30:34, :3] = .4
        self.assertEqual(self.notes(new), ["light and dark parts differ"])


class Lamps(unittest.TestCase):
    def test_a_lamp_is_not_darkened_with_the_wall_it_sits_on(self):
        try:
            import numpy
        except ImportError:
            self.skipTest("needs numpy")
        import pictures
        corners = numpy.array([(0, 0, 0), (1, 0, 0), (1, 1, 0)], float)
        scene = pictures.Scene()
        for name, light in (("wall", 0), ("lamp", 2.0)):
            scene.add(corners[None], numpy.tile([0., 0, 1], (1, 3, 1)), numpy.zeros((1, 3, 2)), scene.mat(name, (1, 1, 1), 0, .8, light))
        dark = originals.Face([(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)], None, 0, (50, 50, 50))
        done = pictures.shaded_like(scene, [(dark, None)])
        wall, lamp = (struct.unpack("<7fif", done.mats[part["m"][0]])[0] for part in done.t)
        self.assertLess(wall, .1)
        self.assertEqual(lamp, 1)


class Borrowed(unittest.TestCase):
    def setUp(self):
        try:
            import numpy
        except ImportError:
            self.skipTest("needs numpy")
        import review
        self.review = review

    def test_a_building_of_another_level_uses_the_design_made_there(self):
        import kile
        import thyferra
        found = self.review.designed({"designs": "thyferra", "borrowed": {"i_bun_hi": "kile"}})
        self.assertIs(found["r_bacta_hi"], thyferra)
        self.assertIs(found["i_bun_hi"], kile)

    def test_materials_with_the_same_name_in_two_designs_stay_apart(self):
        import types
        import pictures

        def source(shade):
            def build(scene, m):
                scene.add([[(0, 0, 0), (1, 0, 0), (0, 1, 0)]], [[(0, 0, 1)] * 3], [[(0, 0)] * 3], m["wall"])
            return types.SimpleNamespace(BUILDINGS={"b_hut": build}, mats=lambda s: {"wall": s.mat("wall", (shade,) * 3)})

        scene = pictures.Scene()
        self.review.work.update(level=types.SimpleNamespace(building=lambda name: []), data={})
        shades = []
        for shade in (.25, .75):
            self.review.work["designs"] = {"b_hut": source(shade)}
            scene.t = []
            self.review.model("b_hut", True, scene)
            shades.append(struct.unpack("<7fif", scene.mats[scene.t[0]["m"][0]])[0])
        self.assertEqual(shades, [.25, .75])

    def test_a_borrowed_design_takes_the_size_the_building_has_here(self):
        import types
        import numpy
        import pictures
        big = numpy.array([[(-4, 0, 0), (4, 0, 0), (4, 6, 0)]], float)
        small = originals.Face([(-2, 0, 0), (2, 0, 0), (2, 3, 0)], None, 0, None)
        build = lambda scene, m: scene.add(big, [[(0, 0, 1)] * 3], [[(0, 0)] * 3], m["wall"])
        design = types.SimpleNamespace(BUILDINGS={"b_hut": build}, mats=lambda s: {"wall": s.mat("wall")})
        self.review.work.update(level=types.SimpleNamespace(building=lambda name: [(small, None)]), designs={"b_hut": design}, data={"borrowed": {"b_hut": "far"}})
        high = pictures.bounds(self.review.model("b_hut", True))[1]
        numpy.testing.assert_allclose(high, (2, 3, 0))

    def test_a_building_without_a_new_design_stays_as_it_is_today(self):
        import types
        import numpy
        import pictures
        face = originals.Face([(-2, 0, 0), (2, 0, 0), (2, 3, 0)], None, 0, None)
        self.review.work.update(level=types.SimpleNamespace(building=lambda name: [(face, None)]), designs={}, data={})
        shown = self.review.model("b_neighbour", True, pictures.Scene())
        numpy.testing.assert_allclose(pictures.bounds(shown)[1], (2, 3, 0))

    def test_a_level_without_designs_yet_has_none(self):
        self.assertEqual(self.review.designed({"designs": "not_drawn_yet"}), {})


class LevelView(unittest.TestCase):
    def setUp(self):
        try:
            import numpy
        except ImportError:
            self.skipTest("needs numpy")
        import level_view
        self.np, self.level_view = numpy, level_view

    def test_a_building_turns_the_same_way_as_in_the_game(self):
        for turn in ((0, 18, 0), (180, 162, 180)):
            along = self.level_view.turned(originals.standing(turn)) @ (0, 0, 1)
            self.assertAlmostEqual(along[0], -0.309, 3)
            self.assertAlmostEqual(along[2], 0.951, 3)

    def test_the_edge_of_the_sky_fades_into_the_horizon(self):
        sky = self.np.array([[[.4, .5, .6, 1], [.2, .25, .3, .5], [0, 0, 0, 0], [0, 0, 0, 1]]])
        out = self.level_view.behind(sky, (.4, .5, .6))
        for i in range(4):
            self.np.testing.assert_allclose(out[0, i], (.4, .5, .6))


class Palace(unittest.TestCase):
    TOWERS = {"drum": ((0, 0), 5.8, 10.5), "domed drum": ((8.3, 4.3), 2.7, 9.6), "tower": ((10.7, -1.8), 1.8, 11.3)}

    @classmethod
    def setUpClass(cls):
        try:
            import numpy
        except ImportError:
            raise unittest.SkipTest("needs numpy")
        import jabba
        import pictures
        cls.np, cls.scene = numpy, pictures.Scene()
        jabba.draft(cls.scene, jabba.mats(cls.scene))
        cls.places = numpy.concatenate([t["p"].reshape(-1, 3) for t in cls.scene.t])

    def around(self, middle, reach):
        away = self.places[:, [0, 2]] - middle
        far = self.np.hypot(*away.T)
        near = far < reach
        return away[near], far[near], self.places[near, 1]

    def test_the_three_towers_stand_where_the_game_has_them(self):
        for name, (middle, foot, top) in self.TOWERS.items():
            with self.subTest(name):
                _, far, height = self.around(middle, foot * 1.1)
                self.assertAlmostEqual(far[height < .01].max(), foot, delta=foot * .1)
                self.assertAlmostEqual(height.max(), top, delta=.35)

    def test_the_towers_are_round(self):
        for name, (middle, foot, _) in self.TOWERS.items():
            with self.subTest(name):
                away, far, height = self.around(middle, foot * 1.1)
                base = away[(height < .01) & (far > foot * .5)]
                self.assertGreaterEqual(len(self.np.unique(self.np.round(self.np.arctan2(*base.T), 3))), 18)

    def sticking_out(self, tower, low, high, near, far):
        away = self.places[:, [0, 2]] - self.TOWERS[tower][0]
        reach, height = self.np.hypot(*away.T), self.places[:, 1]
        found = away[(reach > near) & (reach < far) & (height > low) & (height < high)]
        return len(self.np.unique(self.np.round(self.np.arctan2(*found.T) / .06)))

    def test_beam_ends_stick_out_of_the_brims_the_tower_and_the_dome(self):
        for place, least in ((("drum", 5.7, 6, 6.34, 6.6), 40), (("drum", 7.5, 7.8, 5.48, 5.8), 40), (("tower", 7.2, 7.4, 1.4, 1.7), 12),
                             (("tower", 5, 5.2, 1.55, 1.8), 10), (("domed drum", 7.8, 8.1, 2.2, 2.6), 14)):
            with self.subTest(place):
                self.assertGreaterEqual(self.sticking_out(*place), least)

    def test_a_stair_winds_down_the_drum_from_the_ledge_to_the_sand(self):
        away = self.places[:, [0, 2]]
        reach = self.np.hypot(*away.T)
        steps = self.places[(reach > 6.1) & (reach < 6.3) & (self.places[:, 1] < 2)]
        self.assertGreaterEqual(len(self.np.unique(self.np.round(steps[:, 1], 2))), 15)

    def test_a_balcony_hangs_on_the_domed_drum(self):
        self.assertGreater(self.sticking_out("domed drum", 5.2, 5.5, 2.7, 3.1), 1)

    def test_the_windows_stay_dark(self):
        used = set(self.np.concatenate([t["m"] for t in self.scene.t]).tolist())
        self.assertTrue(all(struct.unpack("<7fif", self.scene.mats[m])[5] == 0 for m in used))

    def test_every_wall_looks_away_from_the_middle_of_its_tower(self):
        middles, feet = (self.np.array([t[k] for t in self.TOWERS.values()]) for k in (0, 1))
        walls = [self.scene.names[name] for name in ("wall", "small", "mast", "cap", "openings")]
        for faces in self.scene.t:
            faces = faces[self.np.isin(faces["m"], walls)]
            p = faces["p"]
            out = self.np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
            out /= self.np.linalg.norm(out, axis=1, keepdims=True)
            away = p.mean(1)[:, None, [0, 2]] - middles
            own = away[self.np.arange(len(p)), (self.np.hypot(away[..., 0], away[..., 1]) / feet).argmin(1)]
            upright = (self.np.abs(out[:, 1]) < .2) & (self.np.ptp(p[..., 1], axis=1) > .3)
            self.assertGreater((out[upright][:, [0, 2]] * own[upright]).sum(1).min(initial=1), 0)


class Levels(unittest.TestCase):
    def test_every_level_says_what_is_kept_and_what_is_new(self):
        files = sorted((Path(__file__).parent / "levels").glob("*.json"))
        self.assertTrue(files)
        for file in files:
            data = json.loads(file.read_text(encoding="utf-8"))
            names = [b["name"] for b in data["buildings"]]
            self.assertEqual(len(names), len(set(names)), file.name)
            for building in data["buildings"]:
                self.assertTrue(building["title"] and building["kept"] and building["new"], building["name"])
                self.assertNotIn("x", building["kept"] + building["new"], building["name"])
            self.assertEqual(set(data["light"]), {"flip", "sun", "around", "fog", "horizon", "exposure", "lift"})
            for view in data["views"]:
                self.assertEqual([len(view[k]) for k in ("eye", "at", "sun")], [3, 3, 3])
                self.assertTrue(view["title"] and view["fov"])

    def test_a_design_stays_under_the_triangles_its_level_allows(self):
        try:
            import numpy
        except ImportError:
            self.skipTest("needs numpy")
        import importlib
        import pictures
        for file in sorted((Path(__file__).parent / "levels").glob("*.json")):
            data = json.loads(file.read_text(encoding="utf-8"))
            for building in data["buildings"]:
                if "most" in building:
                    designs = importlib.import_module(data["designs"])
                    scene = pictures.Scene()
                    designs.BUILDINGS[building["name"]](scene, designs.mats(scene))
                    with self.subTest(building["title"]):
                        self.assertLessEqual(sum(map(len, scene.t)), building["most"])


if __name__ == "__main__":
    unittest.main()
