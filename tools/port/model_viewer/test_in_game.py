import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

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


if __name__ == "__main__":
    if not (game.ROOT / "rogue_squadron.z64").is_file():
        sys.exit(77)
    unittest.main()
