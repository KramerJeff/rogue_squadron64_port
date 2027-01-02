import hashlib
import sys
import unittest
from pathlib import Path

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

import bunker
import searchlight


def turned_out(model):
    p = model["p"]
    flat = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    return (flat * model["n"].mean(1)).sum(1)


def seen_from_behind(model, count=1500):
    p = model["p"]
    a, e, f = p[:, 0], p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]
    flat = np.cross(e, f)
    low, high = p.reshape(-1, 3).min(0), p.reshape(-1, 3).max(0)
    dice = np.random.default_rng(4)
    bad = []
    for _ in range(count):
        aim = low + (high - low) * dice.uniform(0.02, 0.98, 3)
        turn, lift = dice.uniform(0, 2 * np.pi), dice.uniform(0.05, 1.3)
        way = -np.array([np.cos(turn) * np.cos(lift), np.sin(lift), np.sin(turn) * np.cos(lift)])
        start = aim - way * 100
        h = np.cross(way, f)
        det = (e * h).sum(1)
        with np.errstate(divide="ignore", invalid="ignore"):
            s = start - a
            u = (s * h).sum(1) / det
            q = np.cross(s, e)
            v = (q @ way) / det
            t = (f * q).sum(1) / det
        hit = (np.abs(det) > 1e-12) & (u >= 0) & (v >= 0) & (u + v <= 1)
        if hit.any():
            first = np.flatnonzero(hit)[t[hit].argmin()]
            if flat[first] @ way > 0:
                bad.append(np.round(start + way * t[first], 2).tolist())
    return bad


def material(model, name):
    return model["p"][model["name"] == name].reshape(-1, 3)


def bar_width(model, name, along, axis):
    k = model["name"] == name
    p, uv = model["p"][k], model["uv"][k]
    out = []
    for q, t in zip(p, uv):
        for i in range(3):
            a, b = t[i], t[(i + 1) % 3]
            if abs(a[1 - along] - b[1 - along]) < 1e-6 and abs(a[along] - b[along]) > 0.3:
                out.append(abs(q[i][axis] - q[(i + 1) % 3][axis]) / abs(a[along] - b[along]))
    return np.array(out)


class Bunker(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.made = {shape: bunker.model(*shape) for shape in bunker.SHAPES}
        cls.usual = cls.made[bunker.USUAL]

    def test_the_usual_shape_is_the_approved_one(self):
        self.assertEqual(len(self.usual["p"]), 1022)
        self.assertEqual(hashlib.sha256(np.round(self.usual["p"] * 1000).astype("<i4").tobytes()).hexdigest()[:16], bunker.APPROVED)

    def test_it_stands_where_the_original_stands(self):
        for (wide, deep), model in self.made.items():
            p = model["p"].reshape(-1, 3) / bunker.HIGH
            self.assertTrue(np.allclose(p.max(0), (wide / 2, 1, deep / 2), atol=0.06), (wide, deep, p.max(0)))
            self.assertTrue(np.allclose(p.min(0), (-wide / 2, 0, -deep / 2), atol=0.06), (wide, deep, p.min(0)))

    def door_share(self, shape):
        door = material(self.made[shape], "blind")
        return min(np.ptp(door[door[:, 2] * way > 0][:, 0]) for way in (-1, 1)) / (shape[0] * bunker.HIGH * 5 / 9)

    def test_the_door_is_as_wide_as_the_wall_allows(self):
        usual = self.door_share(bunker.USUAL)
        for shape in self.made:
            self.assertGreater(self.door_share(shape), usual - 0.001 if shape[0] >= bunker.USUAL[0] else 0.55, shape)

    def test_no_size_has_parts_the_approved_one_lacks(self):
        for shape, model in self.made.items():
            self.assertEqual(set(model["name"]), set(self.usual["name"]), shape)
            for name in ("blind", "lamp", "mid", "mid2", "low", "slot", "louv", "frame"):
                self.assertEqual((model["name"] == name).sum(), (self.usual["name"] == name).sum(), (shape, name))

    def test_bars_are_repeated_not_stretched(self):
        for shape, model in self.made.items():
            if shape[0] < 3.2:
                continue
            for name, along, axis in (("bars", 0, 0), ("ebars", 0, 2), ("slats", 1, 2)):
                mine, usual = np.sort(bar_width(model, name, along, axis)), np.sort(bar_width(self.usual, name, along, axis))
                self.assertLess(mine.max() / usual.max(), 1.2, (shape, name))

    def test_there_are_no_gaps_to_look_through(self):
        for shape, model in self.made.items():
            bad = seen_from_behind(model, 800)
            self.assertEqual(len(bad), 0, (shape, bad[:6]))

    def test_it_stays_light(self):
        for shape, model in self.made.items():
            self.assertLess(len(model["p"]), 1400, shape)


class Searchlight(unittest.TestCase):
    def setUp(self):
        self.made = searchlight.model()

    def test_size_matches_the_original(self):
        solid = self.made["p"][self.made["part"] != searchlight.BEAM].reshape(-1, 3)
        self.assertTrue(np.allclose(solid.max(0), (4.87, 53.96, 3.37), atol=0.35), solid.max(0))
        self.assertTrue(np.allclose(solid.min(0), (-4.87, 0, -6.61), atol=0.35), solid.min(0))

    def test_the_beam_is_where_it_was(self):
        beam = self.made["p"][self.made["part"] == searchlight.BEAM].reshape(-1, 3)
        self.assertTrue(np.allclose(beam.min(0), (-13.74, 8.76, -38.64), atol=0.3), beam.min(0))
        self.assertTrue(np.allclose(beam.max(0), (13.74, 51.98, -1.55), atol=0.3), beam.max(0))

    def test_it_stays_light_and_faces_out(self):
        self.assertLess(len(self.made["p"]), 900)
        self.assertGreater(turned_out(self.made).min(), 0)

    def test_the_lamp_glows(self):
        self.assertGreater((self.made["part"] == searchlight.LAMP).sum(), 1)


if __name__ == "__main__":
    unittest.main()
