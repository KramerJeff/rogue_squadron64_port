import importlib.util
import json
import os
import pathlib
import struct
import tempfile
import unittest
import zipfile

try:
    import numpy as np
    from PIL import Image
except ImportError:
    np = None

TOOLS = pathlib.Path(__file__).resolve().parent


def load():
    spec = importlib.util.spec_from_file_location("build_hd_pack", TOOLS / "build_hd_pack.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@unittest.skipIf(np is None, "numpy and Pillow not installed")
class BuildHdPackTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bp = load()

    def test_mip_chain_and_alpha_bleed(self):
        bp = self.bp
        rgba = np.zeros((8, 4, 4), np.uint8)
        rgba[2:6, 1:3] = (200, 40, 20, 255)
        mips = bp.generate_mips(rgba)
        self.assertEqual([(w, h) for w, h, _ in mips], [(8, 4)[::-1], (2, 4), (1, 2), (1, 1)])
        trans = mips[0][2][..., 3] == 0
        self.assertTrue(trans.any())
        self.assertGreater(mips[0][2][..., 0][trans].mean(), 150)

    def test_ktx2_rgba8_round_trip_and_smallest_first_layout(self):
        bp = self.bp
        rgba = np.random.RandomState(42).randint(0, 256, (8, 12, 4)).astype(np.uint8)
        ktx, n_levels = bp.encode_ktx2_from_rgba(rgba, "rgba8")
        self.assertEqual(n_levels, 4)
        vk, w, h, levels = bp.verify_ktx2(ktx)
        self.assertEqual((vk, w, h), (bp.VK_FORMAT_R8G8B8A8_UNORM, 12, 8))
        self.assertGreater(levels[0][2], levels[3][2])
        off0, len0 = levels[0][2], levels[0][3]
        self.assertEqual(len0, 12 * 8 * 4)
        self.assertEqual(ktx[off0:off0 + len0], rgba.tobytes())

    def test_ktx2_verify_rejects_corrupt_level_size(self):
        bp = self.bp
        rgba = np.full((4, 4, 4), 128, np.uint8)
        ktx, _ = bp.encode_ktx2_from_rgba(rgba, "rgba8")
        bad = bytearray(ktx)
        struct.pack_into("<Q", bad, bp.KTX2_HEADER_STRUCT.size + 8, 12)
        with self.assertRaises(bp.PackBuildError):
            bp.verify_ktx2(bytes(bad))

    def test_dfd_uses_linear_transfer_function_for_unorm(self):
        bp = self.bp
        for dfd in (bp.build_dfd_astc_4x4(), bp._pack_dfd_rgba8()):
            self.assertEqual(dfd[14], bp.KHR_DF_TRANSFER_LINEAR)
        rgba = np.full((4, 4, 4), 128, np.uint8)
        ktx, _ = bp.encode_ktx2_from_rgba(rgba, "rgba8")
        dfd_off = bp.KTX2_HEADER_STRUCT.unpack_from(ktx, 0)[10]
        bad = bytearray(ktx)
        bad[dfd_off + 14] = 2
        with self.assertRaises(bp.PackBuildError):
            bp.verify_ktx2(bytes(bad))

    def test_build_and_verify_zip_stored_pack_rgba8(self):
        bp = self.bp
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "hd_src")
            out_zip = os.path.join(d, "pack.zip")
            cache = os.path.join(d, "cache")
            os.makedirs(os.path.join(src, "data", "pl_crafts", "xwing_HMT"))
            os.makedirs(os.path.join(src, "data", "fonts"))
            Image.fromarray(np.full((16, 16, 4), 200, np.uint8), "RGBA").save(
                os.path.join(src, "data/pl_crafts/xwing_HMT/00_xnose.png")
            )
            Image.fromarray(np.full((8, 8, 4), 255, np.uint8), "RGBA").save(
                os.path.join(src, "data/fonts/m_gold.png")
            )
            with open(os.path.join(src, "manifest.json"), "w") as f:
                json.dump({
                    "data/pl_crafts/xwing_HMT/00_xnose.png": {
                        "src_size": [4, 4], "scale": 4, "category": "model", "mode_s": "wrap", "mode_t": "mirror"
                    }
                }, f)
            meta = bp.build_pack(src, out_zip, fmt="rgba8", cache_dir=cache, workers=2)
            self.assertEqual(meta["count"], 2)
            self.assertEqual(bp.verify_pack(out_zip), [])
            with zipfile.ZipFile(out_zip, "r") as zf:
                pjson = json.loads(zf.read("manifest.json").decode("utf-8"))
                e = pjson["entries"]["data/pl_crafts/xwing_HMT/00_xnose"]
                self.assertEqual((e["n64_width"], e["n64_height"], e["gpu_width"], e["gpu_height"]), (4, 4, 16, 16))
                self.assertEqual((e["mode_s"], e["mode_t"], e["levels"]), ("wrap", "mirror", 5))
                for info in zf.infolist():
                    self.assertEqual(info.compress_type, zipfile.ZIP_STORED)
            rows = bp.read_index(out_zip)
            self.assertEqual(sorted(rows), ["data/fonts/m_gold", "data/pl_crafts/xwing_HMT/00_xnose"])
            off, size, vk, w, h, n64_w, n64_h = rows["data/pl_crafts/xwing_HMT/00_xnose"]
            self.assertEqual((vk, w, h, n64_w, n64_h), (bp.VK_FORMAT_R8G8B8A8_UNORM, 16, 16, 4, 4))
            with open(out_zip, "rb") as f, zipfile.ZipFile(out_zip) as zf:
                f.seek(off)
                self.assertEqual(f.read(size), zf.read("data/pl_crafts/xwing_HMT/00_xnose.ktx2"))

    def test_base_pack_keeps_the_entries_that_are_not_replaced(self):
        bp = self.bp
        with tempfile.TemporaryDirectory() as d:
            old, new = os.path.join(d, "old"), os.path.join(d, "new")
            for folder, name, value in ((old, "a", 10), (old, "b", 20), (new, "b", 200), (new, "c", 250)):
                os.makedirs(os.path.join(folder, "data"), exist_ok=True)
                Image.new("RGBA", (8, 8), (value,) * 4).save(os.path.join(folder, "data", name + ".png"))
            base, out = os.path.join(d, "base.zip"), os.path.join(d, "out.zip")
            self.assertEqual(bp.main(["x", "--src", old, "--out", base, "--format", "rgba8", "--cache", ""]), 0)
            self.assertEqual(bp.main(["x", "--src", new, "--out", out, "--format", "rgba8", "--cache", "",
                                      "--base", base]), 0)
            self.assertEqual(bp.verify_pack(out), [])
            self.assertEqual(sorted(bp.read_index(out)), ["data/a", "data/b", "data/c"])
            with zipfile.ZipFile(base) as zb, zipfile.ZipFile(out) as zo:
                self.assertEqual(zb.read("data/a.ktx2"), zo.read("data/a.ktx2"))
                self.assertNotEqual(zb.read("data/b.ktx2"), zo.read("data/b.ktx2"))
                self.assertEqual(json.loads(zo.read("manifest.json"))["count"], 3)
            with self.assertRaises(bp.PackBuildError):
                bp.copy_base_entries(base, None, {}, "astc4x4")

    def test_a_base_pack_with_a_wrong_backdrop_size_stops_the_build(self):
        bp = self.bp
        with tempfile.TemporaryDirectory() as d:
            old, new = os.path.join(d, "old"), os.path.join(d, "new")
            os.makedirs(os.path.join(old, "data", "backdrop"))
            os.makedirs(os.path.join(new, "data"))
            Image.new("RGBA", (640, 448)).save(os.path.join(old, "data", "backdrop", "title.png"))
            Image.new("RGBA", (8, 8)).save(os.path.join(new, "data", "a.png"))
            base, out = os.path.join(d, "base.zip"), os.path.join(d, "out.zip")
            check, bp.check_backdrop = bp.check_backdrop, lambda *args: None
            try:
                bp.build_pack(old, base, fmt="rgba8")
            finally:
                bp.check_backdrop = check
            self.assertEqual(bp.read_index(base)["data/backdrop/title"][3:], (640, 448, 640, 448))
            bp.build_pack(new, out, fmt="rgba8", base=base)
            with zipfile.ZipFile(base) as z:
                meta = json.loads(z.read("manifest.json"))
                ktx = z.read("data/backdrop/title.ktx2")
            meta["entries"]["data/backdrop/title"]["n64_height"] = 1792
            with zipfile.ZipFile(base, "w") as z:
                z.writestr("manifest.json", json.dumps(meta))
                z.writestr("data/backdrop/title.ktx2", ktx)
            with self.assertRaisesRegex(bp.PackBuildError, "src_size"):
                bp.build_pack(new, out, fmt="rgba8", base=base)

    def pack_backdrop(self, name, pixels, src_size):
        bp = self.bp
        with tempfile.TemporaryDirectory() as d:
            folder = os.path.join(d, "data", "backdrop")
            os.makedirs(folder)
            Image.new("RGB", pixels, (9, 9, 9)).save(os.path.join(folder, name + ".png"))
            if src_size is not None:
                with open(os.path.join(d, "manifest.json"), "w") as f:
                    json.dump({f"data/backdrop/{name}.png": {"src_size": src_size}}, f)
            out = os.path.join(d, "out.zip")
            bp.build_pack(d, out, fmt="rgba8")
            return bp.read_index(out)[f"data/backdrop/{name}"][3:]

    def test_wider_backdrops_keep_their_recorded_size(self):
        self.assertEqual(self.pack_backdrop("title", (800, 448), [800, 448]), (800, 448, 800, 448))
        self.assertEqual(self.pack_backdrop("back7", (400, 224), [800, 448]), (400, 224, 800, 448))
        self.assertEqual(self.pack_backdrop("planet_2", (640, 128), [640, 128]), (640, 128, 640, 128))
        self.assertEqual(self.pack_backdrop("credits", (334, 150), [668, 300]), (334, 150, 668, 300))
        self.assertEqual(self.pack_backdrop("title", (637, 448), [637, 448]), (637, 448, 637, 448))

    def test_a_backdrop_without_its_recorded_size_stops_the_build(self):
        with self.assertRaisesRegex(self.bp.PackBuildError, "src_size"):
            self.pack_backdrop("title", (800, 448), None)

    def test_other_pictures_need_no_recorded_size(self):
        self.assertEqual(self.pack_backdrop("level1", (64, 40), None), (64, 40, 64, 40))

    def test_astc4x4_pack_when_astcenc_available(self):
        bp = self.bp
        astcenc = bp.find_astcenc()
        if not astcenc:
            self.skipTest("astcenc not installed")
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "hd_src")
            out_zip = os.path.join(d, "pack_astc.zip")
            os.makedirs(os.path.join(src, "data", "level", "tex"))
            rgba = np.random.RandomState(7).randint(0, 256, (16, 16, 4)).astype(np.uint8)
            Image.fromarray(rgba, "RGBA").save(os.path.join(src, "data/level/tex/0000.png"))
            meta = bp.build_pack(src, out_zip, fmt="astc4x4", quality="fastest", astcenc_bin=astcenc)
            self.assertEqual(meta["vk_format"], bp.VK_FORMAT_ASTC_4x4_UNORM_BLOCK)
            self.assertEqual(bp.verify_pack(out_zip), [])


class BackdropSizeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bp = load()

    def test_sizes_that_fit_are_accepted(self):
        for name, pixels, src_size in (
                ("title", (512, 448), [512, 448]), ("title", (3200, 1792), [800, 448]), ("title", (637, 448), [637, 448]),
                ("credits", (2672, 1200), [668, 300]), ("planet_3", (2560, 512), [640, 128]), ("level1", (9, 9), None)):
            with self.subTest(name=name, pixels=pixels, src_size=src_size):
                self.bp.check_backdrop("data/backdrop/" + name, src_size, *pixels)

    def test_wrong_sizes_are_refused(self):
        for name, pixels, src_size, words in (
                ("title", (800, 448), None, "src_size"),
                ("title", (512, 448), None, "src_size"),
                ("title", (800, 448), [512, 448], "shape"),
                ("title", (512, 448), [800, 448], "shape"),
                ("title", (500, 448), [500, 448], "narrower"),
                ("music", (512, 448), [512, 448], "300"),
                ("title", (800, 448), "wide", "src_size"),
                ("title", (800, 448), [800, 0], "src_size")):
            with self.subTest(name=name, pixels=pixels, src_size=src_size):
                with self.assertRaisesRegex(self.bp.PackBuildError, words):
                    self.bp.check_backdrop("data/backdrop/" + name, src_size, *pixels)


def make_ktx2(bp, w, h, vk):
    body = w * h * 4 if vk == bp.VK_FORMAT_R8G8B8A8_UNORM else ((w + 3) // 4) * ((h + 3) // 4) * 16
    body_off = bp.KTX2_HEADER_STRUCT.size + bp.KTX2_LEVEL_STRUCT.size
    header = bp.KTX2_HEADER_STRUCT.pack(bp.KTX2_MAGIC, vk, 1, w, h, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0)
    return header + bp.KTX2_LEVEL_STRUCT.pack(body_off, body, body) + bytes([0xCD]) * body


class PackIndexTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bp = load()

    def legacy_pack(self, d):
        bp = self.bp
        path = os.path.join(d, "old.zip")
        ktx_a = make_ktx2(bp, 16, 8, bp.VK_FORMAT_R8G8B8A8_UNORM)
        ktx_b = make_ktx2(bp, 32, 16, bp.VK_FORMAT_ASTC_4x4_UNORM_BLOCK)
        manifest = ('{"version":1,"vk_format":37,"entries":{'
                    '"data\\/pl_crafts\\/xwing_HMT\\/00_xnose":{"ktx2":"data\\/pl_crafts\\/xwing_HMT\\/00_xnose.ktx2",'
                    '"n64_width":4,"n64_height":2,"gpu_width":16,"gpu_height":8},'
                    '"data/level/sky":{"ktx2":"data/level/sky.ktx2","n64_width":8,"n64_height":4},'
                    '"data/missing":{"ktx2":"data/missing.ktx2"}}}')
        with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as zf:
            zf.writestr("data/pl_crafts/xwing_HMT/00_xnose.ktx2", ktx_a)
            zf.writestr("data/level/sky.ktx2", ktx_b)
            zf.writestr("manifest.json", manifest)
        return path, ktx_a, ktx_b

    def test_add_index_converts_a_pack_made_before_the_index(self):
        bp = self.bp
        with tempfile.TemporaryDirectory() as d:
            path, ktx_a, ktx_b = self.legacy_pack(d)
            count, skipped = bp.add_index(path)
            self.assertEqual(count, 2)
            self.assertEqual(len(skipped), 1)
            rows = bp.read_index(path)
            self.assertEqual(sorted(rows), ["data/level/sky", "data/pl_crafts/xwing_HMT/00_xnose"])
            self.assertEqual(rows["data/pl_crafts/xwing_HMT/00_xnose"][1:],
                             (len(ktx_a), bp.VK_FORMAT_R8G8B8A8_UNORM, 16, 8, 4, 2))
            self.assertEqual(rows["data/level/sky"][1:],
                             (len(ktx_b), bp.VK_FORMAT_ASTC_4x4_UNORM_BLOCK, 32, 16, 8, 4))
            with open(path, "rb") as f:
                for key, data in (("data/pl_crafts/xwing_HMT/00_xnose", ktx_a), ("data/level/sky", ktx_b)):
                    f.seek(rows[key][0])
                    self.assertEqual(f.read(len(data)), data)
            with zipfile.ZipFile(path) as zf:
                self.assertIsNone(zf.testzip())
                self.assertIn("manifest.json", zf.namelist())
                self.assertEqual(zf.getinfo(bp.INDEX_NAME).compress_type, zipfile.ZIP_STORED)
            self.assertFalse(os.path.exists(path + ".tmp"))

    def test_add_index_twice_keeps_one_index(self):
        bp = self.bp
        with tempfile.TemporaryDirectory() as d:
            path, _, _ = self.legacy_pack(d)
            self.assertEqual(bp.main(["build_hd_pack.py", "--add-index", path]), 0)
            self.assertEqual(bp.main(["build_hd_pack.py", "--add-index", path]), 0)
            with zipfile.ZipFile(path) as zf:
                self.assertEqual(zf.namelist().count(bp.INDEX_NAME), 1)

    def test_verify_reports_a_missing_index(self):
        bp = self.bp
        with tempfile.TemporaryDirectory() as d:
            path, _, _ = self.legacy_pack(d)
            self.assertTrue(any(bp.INDEX_NAME in p for p in bp.verify_pack(path)))


if __name__ == "__main__":
    unittest.main()
