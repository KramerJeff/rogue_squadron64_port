import contextlib
import io
import importlib.util
import json
import os
import pathlib
import tempfile
import unittest

try:
    import numpy as np
    from PIL import Image
except ImportError:  # the repo's default python has neither; run with ~/venvs/rs64_hd
    np = None

TOOLS = pathlib.Path(__file__).resolve().parent


def load():
    spec = importlib.util.spec_from_file_location("hd_upscale", TOOLS / "hd_upscale.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@unittest.skipIf(np is None, "numpy and Pillow not installed")
class HdUpscaleTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.hd = load()

    def test_wrap_modes_follow_texture_flags(self):
        hd = self.hd
        self.assertEqual(hd.wrap_modes(0x4002), ("clamp", "clamp"))
        self.assertEqual(hd.wrap_modes(0x200), ("wrap", "clamp"))
        self.assertEqual(hd.wrap_modes(0x300), ("wrap", "wrap"))
        self.assertEqual(hd.wrap_modes(0x200 | 0x80 | 0x100), ("mirror", "wrap"))
        self.assertEqual(hd.wrap_modes(0x300 | 0x40), ("wrap", "mirror"))

    def test_classify_groups_by_type(self):
        hd = self.hd
        m = {
            "data/pl_crafts/xwing_HMT/00_a.png": {"kind": "hmt_textures", "ft": 0},
            "data/level/tex/0001.png": {"kind": "terrain_textures", "ft": 0x20},
            "data/explo2_IMGS/00_a.png": {"kind": "full_images", "ft": 0},
            "data/explo2_IMGS/00_a_layer.png": {"kind": "layer", "ft": 0},
            "data/fonts/normal10.png": {"kind": "partial_images", "ft": 4},
            "data/backdrop/nin.png": {"kind": "partial_images", "ft": 0},
        }
        self.assertEqual(hd.classify("data/pl_crafts/xwing_HMT/00_a.png", m), "model")
        self.assertEqual(hd.classify("data/level/tex/0001.png", m), "terrain")
        self.assertEqual(hd.classify("data/explo2_IMGS/00_a.png", m), "sprite")
        self.assertEqual(hd.classify("data/explo2_IMGS/00_a_layer.png", m), "layer")
        self.assertEqual(hd.classify("data/fonts/normal10.png", m), "ui")
        self.assertEqual(hd.classify("dbg_data/dbg_font.png", m), "ui")
        self.assertEqual(hd.classify("data/backdrop/nin.png", m), "backdrop")
        self.assertEqual(hd.classify("data/backdrop/back1.jpg", m), "backdrop")

    def test_layer_follows_its_main_images_scale_and_modes(self):
        hd = self.hd
        m = {"data/x_IMGS/00_a.png": {"kind": "full_images", "ft": 0x300}}
        self.assertEqual(hd.edge_modes("data/x_IMGS/00_a_layer.png", m, "game"), ("wrap", "wrap"))
        jobs = hd.plan_from_files(["data/x_IMGS/00_a.png", "data/x_IMGS/00_a_layer.png"], m,
                                  dict(hd.DEFAULT_SCALES, sprite=2), "game")
        self.assertEqual({j["rel"]: j["scale"] for j in jobs},
                         {"data/x_IMGS/00_a.png": 2, "data/x_IMGS/00_a_layer.png": 2})

    def test_bleed_fills_transparent_colour_without_touching_known(self):
        hd = self.hd
        rgb = np.zeros((4, 4, 3), np.float32)
        known = np.zeros((4, 4), bool)
        rgb[1, 1] = (200, 100, 50)
        known[1, 1] = True
        out = hd.bleed(rgb, known)
        self.assertTrue(np.allclose(out[1, 1], (200, 100, 50)))
        self.assertTrue(np.allclose(out, np.array([200, 100, 50], np.float32)))

    def test_pad_array_modes(self):
        hd = self.hd
        a = np.arange(3, dtype=np.float32).reshape(1, 3, 1).repeat(2, axis=0)
        wrap = hd.pad_array(a, 1, ("wrap", "clamp"))
        self.assertEqual(wrap[1, :, 0].tolist(), [2, 0, 1, 2, 0])
        mirror = hd.pad_array(a, 1, ("mirror", "clamp"))
        self.assertEqual(mirror[1, :, 0].tolist(), [0, 0, 1, 2, 2])
        clamp = hd.pad_array(a, 2, ("clamp", "clamp"))
        self.assertEqual(clamp[2, :, 0].tolist(), [0, 0, 0, 1, 2, 2, 2])

    def test_process_gives_exact_integer_size_for_every_scale_and_method(self):
        hd = self.hd
        rgba = np.random.RandomState(1).randint(0, 256, (6, 10, 4)).astype(np.uint8)
        for scale in hd.ALLOWED_SCALES:
            for method in ("crisp", "smooth", "esrgan"):  # esrgan without an engine falls back to Lanczos
                out = hd.process(rgba, scale, method, ("clamp", "clamp"))
                self.assertEqual(out.shape, (6 * scale, 10 * scale, 4), (scale, method))
                self.assertEqual(out.dtype, np.uint8)

    def test_wrapping_texture_stays_seamless(self):
        hd = self.hd
        x = np.arange(16)
        ramp = (np.sin(x / 16.0 * 2 * np.pi) * 100 + 128).astype(np.uint8)
        rgba = np.zeros((16, 16, 4), np.uint8)
        rgba[..., 0] = ramp[None, :]
        rgba[..., 1] = ramp[None, :]
        rgba[..., 2] = ramp[None, :]
        rgba[..., 3] = 255
        wrapped = hd.process(rgba, 4, "smooth", ("wrap", "wrap")).astype(int)
        clamped = hd.process(rgba, 4, "smooth", ("clamp", "clamp")).astype(int)
        # distance across the seam (last column to first) against the typical step between neighbours
        seam_wrap = abs(wrapped[:, -1, 0] - wrapped[:, 0, 0]).mean()
        seam_clamp = abs(clamped[:, -1, 0] - clamped[:, 0, 0]).mean()
        inner = abs(wrapped[:, 1:, 0] - wrapped[:, :-1, 0]).mean()
        self.assertLessEqual(seam_wrap, inner * 1.5 + 1)
        self.assertGreater(seam_clamp, seam_wrap)

    def test_binary_alpha_stays_binary_enough_and_colour_is_bled(self):
        hd = self.hd
        rgba = np.zeros((8, 8, 4), np.uint8)
        rgba[2:6, 2:6] = (255, 0, 0, 255)  # red square on transparent black
        out = hd.process(rgba, 4, "smooth", ("clamp", "clamp"))
        a = out[..., 3]
        self.assertTrue(((a < 16) | (a > 239)).mean() > 0.9)
        transparent = a == 0
        self.assertTrue(transparent.any())
        self.assertGreater(out[..., 0][transparent].mean(), 200)  # bled red, not black
        self.assertLess(out[..., 1][transparent].mean(), 20)

    def test_fully_transparent_image_survives(self):
        out = self.hd.process(np.zeros((4, 4, 4), np.uint8), 2, "crisp", ("clamp", "clamp"))
        self.assertEqual(out.shape, (8, 8, 4))
        self.assertTrue((out[..., 3] == 0).all())

    def test_parse_scales(self):
        hd = self.hd
        s = hd.parse_scales("model=8,ui=2", hd.DEFAULT_SCALES)
        self.assertEqual((s["model"], s["ui"], s["terrain"]), (8, 2, 4))
        self.assertEqual(set(hd.parse_scales("all=2", hd.DEFAULT_SCALES).values()), {2})
        with self.assertRaises(SystemExit):
            hd.parse_scales("model=3", hd.DEFAULT_SCALES)
        with self.assertRaises(SystemExit):
            hd.parse_scales("bogus=2", hd.DEFAULT_SCALES)

    def test_end_to_end_resume_and_verify(self):
        hd = self.hd
        with tempfile.TemporaryDirectory() as d:
            src, dst = os.path.join(d, "png"), os.path.join(d, "hd")
            os.makedirs(os.path.join(src, "data", "fonts"))
            os.makedirs(os.path.join(src, "data", "a_HMT"))
            Image.fromarray(np.full((4, 4, 4), 200, np.uint8), "RGBA").save(os.path.join(src, "data/fonts/f.png"))
            Image.fromarray(np.full((8, 4, 4), 90, np.uint8), "RGBA").save(os.path.join(src, "data/a_HMT/00_t.png"))
            Image.new("RGB", (16, 8), (10, 20, 30)).save(os.path.join(src, "data/pic.jpg"))
            json.dump({"data/a_HMT/00_t.png": {"kind": "hmt_textures", "ft": 0x300, "width": 4, "height": 8}},
                      open(os.path.join(src, "manifest.json"), "w"))
            self.assertEqual(hd.main(["x", "--src", src, "--dst", dst, "--method", "lanczos", "--scales", "model=2"]), 0)
            self.assertEqual(Image.open(os.path.join(dst, "data/a_HMT/00_t.png")).size, (8, 16))
            self.assertEqual(Image.open(os.path.join(dst, "data/fonts/f.png")).size, (16, 16))
            self.assertEqual(Image.open(os.path.join(dst, "data/pic.png")).size, (64, 32))
            self.assertEqual(hd.main(["x", "--src", src, "--dst", dst, "--verify"]), 0)
            mtime = os.path.getmtime(os.path.join(dst, "data/fonts/f.png"))
            hd.main(["x", "--src", src, "--dst", dst, "--method", "lanczos", "--scales", "model=2"])
            self.assertEqual(os.path.getmtime(os.path.join(dst, "data/fonts/f.png")), mtime)
            Image.new("RGBA", (5, 5)).save(os.path.join(dst, "data/fonts/f.png"))
            self.assertEqual(hd.main(["x", "--src", src, "--dst", dst, "--verify"]), 1)

    def test_match_colour_restores_the_source_average(self):
        hd = self.hd
        src = np.full((8, 8, 3), 100, np.float32)
        src[:, 4:] = 160
        up = hd.resize(src, (32, 32)) + 25
        out = hd.match_colour(up, src)
        self.assertLess(abs(out.mean() - src.mean()), 1.0)
        self.assertEqual(out.shape, up.shape)

    def test_sharpen_strengthens_edges_without_halos(self):
        hd = self.hd
        a = np.full((32, 32, 3), 80, np.float32)
        a[:, 16:] = 160
        soft = hd.gaussian(a, 2.0)
        look = hd.STRONG["model"]
        out = hd.sharpen(soft, look)
        self.assertGreater(out[16, 18, 0] - out[16, 13, 0], soft[16, 18, 0] - soft[16, 13, 0] + 5)
        self.assertGreaterEqual(out.min(), 80 - look["room"] - 0.01)
        self.assertLessEqual(out.max(), 160 + look["room"] + 0.01)

    def test_dark_lines_finds_thin_lines_and_not_broad_shapes(self):
        hd = self.hd
        luma = np.full((40, 80, 1), 150, np.float32)
        luma[:, 20:23] = 90
        luma[:, 50:] = 60
        out = hd.dark_lines(luma)
        self.assertEqual(out[20, 21, 0], 60)
        self.assertEqual(out[20, 65, 0], 0)
        self.assertEqual(out[20, 35, 0], 0)

    def test_no_strong_recipe_makes_the_source_s_own_contrast_much_larger(self):
        hd = self.hd
        src = np.random.RandomState(8).randint(80, 170, (32, 32, 3)).astype(np.float32)
        src = hd.gaussian(src, 1.5) * 3 - 250
        up = hd.resize(src, (128, 128), Image.BILINEAR)
        for name, look in hd.STRONG.items():
            out = hd.strengthen(up, src, look)
            ratio = hd.contrast(hd.resize(out, (32, 32), Image.BOX)) / hd.contrast(src)
            self.assertLess(ratio, look["contrast"] + 0.03, name)
            self.assertGreater(ratio, 0.9, name)

    def test_keeping_the_average_leaves_black_black(self):
        rgb = np.zeros((16, 16, 3), np.float32)
        rgb[4:12, 4:12] = 200
        up = np.zeros((64, 64, 3), np.float32)
        up[18:46, 18:46] = 200
        out = self.hd.keep_average(up, np.full((64, 64), 255), rgb, np.full((16, 16), 255))
        self.assertEqual(out[0, 0].max(), 0)
        self.assertLess(abs(out.mean() - rgb.mean()), 1)

    def test_every_strong_recipe_keeps_the_average_colour(self):
        hd = self.hd
        rgba = np.random.RandomState(5).randint(60, 200, (24, 24, 4)).astype(np.uint8)
        rgba[..., 3] = 255
        rgba[4:20, 4:20, :3] = (250, 8, 2)
        for name, look in hd.STRONG.items():
            out = hd.process(rgba, 4, "esrgan", ("wrap", "wrap"), look=look)
            drift = np.abs(out[..., :3].mean(axis=(0, 1)) - rgba[..., :3].mean(axis=(0, 1))).max()
            self.assertLess(drift, 1, name)

    def test_regrain_puts_back_lost_grain_only_where_the_source_has_it(self):
        hd = self.hd
        src = np.full((32, 32, 3), 128, np.float32)
        src[:, :16] += np.random.RandomState(2).normal(0, 12, (32, 16, 1))
        flat = np.full((128, 128, 3), 128, np.float32)
        out = hd.regrain(flat, src, 1.0)
        self.assertGreater(out[:, 8:48].std(), 5)
        self.assertLess(out[:, 80:120].std(), 1.5)
        self.assertLess(abs(out.mean() - 128), 1.0)
        self.assertTrue(np.array_equal(out, hd.regrain(flat, src, 1.0)))

    def test_strong_keeps_alpha_and_plain_output(self):
        hd = self.hd
        rgba = np.random.RandomState(3).randint(0, 256, (12, 12, 4)).astype(np.uint8)
        rgba[..., 3] = 255
        rgba[:4, :4, 3] = 0
        plain = hd.process(rgba, 4, "esrgan", ("wrap", "clamp"))
        strong = hd.process(rgba, 4, "esrgan", ("wrap", "clamp"), look=hd.STRONG["model"])
        self.assertTrue(np.array_equal(plain[..., 3], strong[..., 3]))
        self.assertFalse(np.array_equal(plain[..., :3], strong[..., :3]))

    def test_fingerprint_changes_only_for_the_new_options(self):
        hd = self.hd
        base = hd.fingerprint(b"x", "model", "esrgan", 4, ("wrap", "wrap"), "m")
        self.assertEqual(base, hd.fingerprint(b"x", "model", "esrgan", 4, ("wrap", "wrap"), "m", ""))
        self.assertNotEqual(base, hd.fingerprint(b"x", "model", "esrgan", 4, ("wrap", "wrap"), "m", "strong"))

    def cut_sheet(self):
        y, x = np.mgrid[0:15, 0:28]
        big = np.zeros((15, 28, 4), np.uint8)
        big[..., 0] = 128 + 80 * np.sin(x / 28.0 * 2 * np.pi) + 20 * np.cos(y / 3.0)
        big[..., 1] = big[..., 2] = big[..., 0]
        big[..., 3] = 255
        big = np.concatenate([big, big[:, :1]], axis=1)
        images = {}
        grid = []
        for r in range(2):
            grid.append([])
            for c in range(4):
                rel = f"t{r}{c}.png"
                images[rel] = big[r * 7:r * 7 + 8, c * 7:c * 7 + 8]
                grid[r].append(rel)
        return {"overlap": 1, "wrap_x": True, "grid": grid}, images

    def test_sheet_padding_uses_the_real_neighbours(self):
        hd = self.hd
        sheet, images = self.cut_sheet()
        out = hd.pad_from_sheet(sheet, images, "t01.png", 4)
        self.assertEqual(out.shape, (16, 16, 4))
        self.assertTrue(np.array_equal(out[4:12, 4:12], images["t01.png"]))
        self.assertTrue(np.array_equal(out[4:12, 12:], images["t02.png"][:, 1:5]))
        self.assertTrue(np.array_equal(out[4:12, :4], images["t00.png"][:, 3:7]))
        self.assertTrue(np.array_equal(out[12:, 4:12], images["t11.png"][1:5]))
        wrapped = hd.pad_from_sheet(sheet, images, "t00.png", 4)
        self.assertTrue(np.array_equal(wrapped[4:12, :4], images["t03.png"][:, 3:7]))

    def test_shared_edges_match_after_upscaling(self):
        hd = self.hd
        sheet, images = self.cut_sheet()
        noise = np.random.RandomState(4)
        up = {k: np.clip(hd.process(v, 4, "smooth", ("clamp", "clamp")).astype(np.float32) +
                         noise.normal(0, 6, (32, 32, 4)), 0, 255).astype(np.uint8) for k, v in images.items()}
        out = hd.match_edges(sheet, images, up, 4)
        g = sheet["grid"]
        for r in range(2):
            for c in range(4):
                a, b = out[g[r][c]].astype(int), out[g[r][(c + 1) % 4]].astype(int)
                self.assertLessEqual(abs(a[:, -4:, :3] - b[:, :4, :3]).max(), 2)
        for c in range(4):
            a, b = out[g[0][c]].astype(int), out[g[1][c]].astype(int)
            self.assertLessEqual(abs(a[-4:, :, :3] - b[:4, :, :3]).max(), 2)
        self.assertTrue(np.array_equal(out["t01.png"][12:20, 12:20], up["t01.png"][12:20, 12:20]))

    def test_edge_changes_leave_no_streaks_inside_the_tile(self):
        hd = self.hd
        images = {"a.png": np.full((16, 16, 4), 100, np.uint8), "b.png": np.full((16, 16, 4), 100, np.uint8)}
        up = {k: np.full((64, 64, 4), 100, np.uint8) for k in images}
        up["a.png"][::2] = 130
        up["a.png"][1::2] = 70
        out = hd.match_edges({"overlap": 1, "grid": [["a.png", "b.png", "a.png"]]}, images, up, 4)
        self.assertLess(out["b.png"][8:56, 5:59, 0].astype(int).std(), 1.0)

    def test_edges_that_differ_in_the_source_are_left_alone(self):
        hd = self.hd
        images = {"a.png": np.full((8, 8, 4), 50, np.uint8), "b.png": np.full((8, 8, 4), 200, np.uint8)}
        up = {k: np.repeat(np.repeat(v, 4, 0), 4, 1) for k, v in images.items()}
        out = hd.match_edges({"overlap": 1, "grid": [["a.png", None, "a.png", "b.png"]]}, images, up, 4)
        for k in up:
            self.assertTrue(np.array_equal(out[k], up[k]))

    def test_layout_with_an_unknown_look_is_an_error(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "layout.json")
            with open(path, "w") as f:
                json.dump({"sheets": [{"overlap": 1, "look": "skye", "grid": [["a.png"]]}]}, f)
            with self.assertRaisesRegex(SystemExit, "skye"):
                self.hd.load_sheets(path, [])

    def test_layout_run_joins_tiles_and_leaves_the_rest_unchanged(self):
        hd = self.hd
        sheet, images = self.cut_sheet()
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "png")
            os.makedirs(src)
            for k, v in images.items():
                Image.fromarray(v, "RGBA").save(os.path.join(src, k))
            Image.fromarray(images["t00.png"], "RGBA").save(os.path.join(src, "lone.png"))
            with open(os.path.join(d, "layout.json"), "w") as f:
                json.dump({"sheets": [sheet]}, f)
            base = ["x", "--src", src, "--method", "lanczos", "--dst"]
            self.assertEqual(hd.main(base + [os.path.join(d, "a")]), 0)
            self.assertEqual(hd.main(base + [os.path.join(d, "b"), "--layout", os.path.join(d, "layout.json")]), 0)

            def px(folder, name):
                return np.asarray(Image.open(os.path.join(d, folder, name))).astype(int)

            self.assertTrue(np.array_equal(px("a", "lone.png"), px("b", "lone.png")))
            seam = {f: abs(px(f, "t01.png")[:, -4:] - px(f, "t02.png")[:, :4]).max() for f in ("a", "b")}
            self.assertGreater(seam["a"], 2)
            self.assertLessEqual(seam["b"], 2)
            self.assertEqual(hd.main(["x", "--src", src, "--dst", os.path.join(d, "b"), "--verify"]), 0)

    def test_tiles_finished_for_another_sheet_are_kept_and_the_rest_join_them(self):
        hd = self.hd
        sheet, images = self.cut_sheet()
        shared = dict(sheet, flipbook={"t01.png": ["m1.png"], "t02.png": ["n1.png"]}, fixed=["t01.png"])
        images = {**images, "m1.png": images["t01.png"].copy(), "n1.png": images["t02.png"].copy()}
        with tempfile.TemporaryDirectory() as d:
            src, dst = os.path.join(d, "png"), os.path.join(d, "out")
            os.makedirs(src)
            os.makedirs(dst)
            for k, v in images.items():
                Image.fromarray(v, "RGBA").save(os.path.join(src, k))
            kept = {}
            for i, k in enumerate(("t01.png", "m1.png")):
                kept[k] = np.asarray(Image.fromarray(images[k], "RGBA").resize((32, 32), 0)).copy()
                kept[k][..., 0] = 60 + 90 * i
                Image.fromarray(kept[k], "RGBA").save(os.path.join(dst, k))
            with open(os.path.join(d, "s.json"), "w") as f:
                json.dump({"sheets": [shared]}, f)
            self.assertEqual(hd.main(["x", "--src", src, "--method", "lanczos", "--dst", dst, "--layout",
                                      os.path.join(d, "s.json")]), 0)

            def px(name):
                return np.asarray(Image.open(os.path.join(dst, name))).astype(int)

            for k, v in kept.items():
                self.assertTrue(np.array_equal(px(k), v), k)
            self.assertLessEqual(abs(px("t02.png")[:, :4] - px("t01.png")[:, -4:]).max(), 2)
            self.assertLessEqual(abs(px("n1.png")[:, :4] - px("m1.png")[:, -4:]).max(), 2)

    def test_every_picture_of_a_flipbook_is_joined_and_the_still_tiles_are_kept(self):
        hd = self.hd
        sheet, images = self.cut_sheet()
        moving = dict(sheet, flipbook={"t01.png": ["m1.png", "m2.png"], "t02.png": ["n1.png"]})
        extra = {"m1.png": images["t01.png"].copy(), "m2.png": images["t01.png"].copy(),
                 "n1.png": images["t02.png"].copy()}
        for i, picture in enumerate(extra.values()):
            picture[3:5, 3:5, :3] = 40 * i
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "png")
            os.makedirs(src)
            for k, v in {**images, **extra}.items():
                Image.fromarray(v, "RGBA").save(os.path.join(src, k))
            for name, used in (("still", sheet), ("moving", moving)):
                with open(os.path.join(d, name + ".json"), "w") as f:
                    json.dump({"sheets": [used]}, f)
                args = ["x", "--src", src, "--method", "lanczos", "--dst", os.path.join(d, name), "--layout",
                        os.path.join(d, name + ".json")]
                self.assertEqual(hd.main(args), 0)

            def px(folder, name):
                return np.asarray(Image.open(os.path.join(d, folder, name))).astype(int)

            for k in images:
                self.assertTrue(np.array_equal(px("still", k), px("moving", k)), k)
            for k in ("m1.png", "m2.png"):
                self.assertGreater(abs(px("still", k)[:, :4] - px("still", "t00.png")[:, -4:]).max(), 2)
                self.assertLessEqual(abs(px("moving", k)[:, :4] - px("moving", "t00.png")[:, -4:]).max(), 2)
            self.assertLessEqual(abs(px("moving", "m1.png")[:, -4:] - px("moving", "n1.png")[:, :4]).max(), 2)
            with open(os.path.join(d, "moving", "manifest.json")) as f:
                before = f.read()
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hd.main(args), 0)
            self.assertIn("0 upscaled", out.getvalue())
            with open(os.path.join(d, "moving", "manifest.json")) as f:
                self.assertEqual(before, f.read())

    def test_no_grain_leaves_grain_out_of_the_named_textures(self):
        hd = self.hd
        rng = np.random.RandomState(3)
        with tempfile.TemporaryDirectory() as d:
            src, dst = os.path.join(d, "src"), os.path.join(d, "dst")
            for name in ("wall", "snow"):
                folder = os.path.join(src, "data", name + "_HMT")
                os.makedirs(folder)
                a = np.full((32, 32, 4), 255, np.uint8)
                a[..., :3] = rng.randint(60, 180, (32, 32, 1))
                Image.fromarray(a, "RGBA").save(os.path.join(folder, "00_a.png"))
            with open(os.path.join(src, "manifest.json"), "w") as f:
                json.dump({}, f)

            def run(*extra):
                self.assertEqual(hd.main(["x", "--src", src, "--dst", dst, "--method", "lanczos", "--strong", *extra]), 0)
                return {n: np.asarray(Image.open(os.path.join(dst, "data", n + "_HMT", "00_a.png"))).astype(int)
                        for n in ("wall", "snow")}

            grainy = run()
            smooth = run("--no-grain", "wall_HMT")
            self.assertGreater(np.abs(grainy["wall"] - smooth["wall"]).max(), 0)
            self.assertEqual(np.abs(grainy["snow"] - smooth["snow"]).max(), 0)
            again = run()
            self.assertEqual(np.abs(grainy["wall"] - again["wall"]).max(), 0)


if __name__ == "__main__":
    unittest.main()
