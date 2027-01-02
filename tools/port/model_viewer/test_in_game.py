import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))

import game
import server

LOOK = {"turn": 30, "tilt": 12, "away": 1.4, "middle": [0, 0.7, 0]}


class Picture:
    def __init__(self, data):
        end = data.index(b"\n") + 1
        self.facts = json.loads(data[:end])
        self.wide, self.tall = self.facts["map_width"], self.facts["map_height"]
        size = self.facts["width"] * self.facts["height"] * 4
        cells = self.wide * self.tall
        self.pixels = data[end:end + size]
        self.depth = struct.unpack(f"<{cells}f", data[end + size:end + size + cells * 4])
        self.part = data[end + size + cells * 4:]
        self.names = [p["name"] for p in self.facts["parts"]]


class InGame(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.folder.cleanup)
        cls.game = game.Game(next(m for m in server.models() if m["id"] == "atst"), Path(cls.folder.name))
        cls.addClassCleanup(cls.game.stop)
        cls.high = cls.ask("high")

    @classmethod
    def ask(cls, detail, **more):
        return Picture(cls.game.frame(game.request(detail, {**LOOK, **more})))

    def test_the_walker_is_in_the_middle_with_its_parts_named(self):
        self.assertIn("atst.head", self.high.names)
        self.assertIn("atst.foot_l", self.high.names)
        covered = sum(p != 0 for p in self.high.part) / len(self.high.part)
        self.assertTrue(0.03 < covered < 0.6, covered)
        for part, depth in zip(self.high.part, self.high.depth):
            self.assertEqual(part != 0, depth > 0)

    def test_it_stands_still_and_the_view_is_exact(self):
        away = self.ask("high", turn=200, away=2)
        self.assertNotEqual(away.pixels, self.high.pixels)
        for _ in range(3):
            again = self.ask("high")
            self.assertEqual(again.facts, self.high.facts)
            self.assertEqual(again.pixels, self.high.pixels)

    def test_low_has_the_same_part_names_and_the_original_has_none(self):
        low = self.ask("low")
        self.assertEqual(set(low.names), set(self.high.names))
        self.assertNotEqual(low.pixels, self.high.pixels)
        old = self.ask("original")
        self.assertEqual(old.names, [])
        self.assertNotEqual(old.pixels, self.high.pixels)

    def test_settings_change_at_once_and_change_back(self):
        remaster = {s["key"]: s["profiles"]["remaster"] for s in game.CHOICES}
        line = game.request("high", LOOK, remaster)
        bright = Picture(self.game.frame(line))
        self.assertNotEqual(bright.pixels, self.high.pixels)
        with tempfile.TemporaryDirectory() as folder:
            fresh = game.Game(next(m for m in server.models() if m["id"] == "atst"), Path(folder), remaster)
            try:
                self.assertEqual(Picture(fresh.frame(line)).pixels, bright.pixels)
            finally:
                fresh.stop()
        for s in ("look_grading", "look_sun", "anti_aliasing", "look_land"):
            one = Picture(self.game.frame(game.request("high", LOOK, {s: remaster[s]})))
            self.assertNotEqual(one.pixels, self.high.pixels, s)
        self.assertEqual(self.ask("high").pixels, self.high.pixels)


class Others(unittest.TestCase):
    def views(self, name, **look):
        model = next(m for m in server.models() if m["id"] == name)
        with tempfile.TemporaryDirectory() as folder:
            held = game.Game(model, Path(folder))
            try:
                wanted = {"turn": 30, "tilt": 12, "away": model["away"], "middle": [0, model["up"], 0], **look}
                return [Picture(held.frame(game.request(detail, wanted))) for detail in ("high", "high", "original")]
            finally:
                held.stop()

    def test_a_building_is_named_and_has_an_original(self):
        new, again, old = self.views("b_me5_hi")
        self.assertIn("b_me5_hi", new.names)
        middle = new.part[new.tall // 2 * new.wide + new.wide // 2]
        self.assertEqual(new.names[middle - 1], "b_me5_hi")
        self.assertEqual(new.pixels, again.pixels)
        self.assertNotIn("b_me5_hi", old.names)
        self.assertNotEqual(old.pixels, new.pixels)

    def test_a_building_stays_at_every_draw_distance(self):
        model = next(m for m in server.models() if m["id"] == "b_me5_hi")
        look = {"turn": 30, "tilt": 12, "away": model["away"], "middle": [0, model["up"], 0]}
        n64 = {s["key"]: s["profiles"]["n64"] for s in game.CHOICES}
        with tempfile.TemporaryDirectory() as folder:
            held = game.Game(model, Path(folder), n64)
            try:
                seen = Picture(held.frame(game.request("high", look, n64)))
            finally:
                held.stop()
        self.assertEqual(seen.facts["far"], 1)
        self.assertIn("b_me5_hi", seen.names)

    def test_the_dome_moves_and_has_an_original(self):
        new, again, old = self.views("dome")
        self.assertNotEqual(new.pixels, again.pixels)
        self.assertNotEqual(old.pixels, again.pixels)

    def test_the_view_is_exact_while_the_ground_loads_slowly(self):
        model = next(m for m in server.models() if m["id"] == "atst")
        with tempfile.TemporaryDirectory() as folder, patch.dict(os.environ, RS64_SLOW_GROUND="60"):
            held = game.Game(model, Path(folder))
            try:
                seen = [Picture(held.frame(game.request("high", {**LOOK, "turn": turn}))) for turn in (30, 200, 30)]
            finally:
                held.stop()
        self.assertEqual(seen[0].facts, seen[2].facts)
        self.assertEqual(seen[0].pixels, seen[2].pixels)


if __name__ == "__main__":
    if not (game.ROOT / "rogue_squadron.z64").is_file():
        sys.exit(77)
    unittest.main()
