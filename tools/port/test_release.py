import pathlib
import random
import struct
import sys
import tempfile
import unittest
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import release

ROOT = pathlib.Path(__file__).resolve().parents[2]
FAKE_ROM = random.Random(0).randbytes(0x1000000)


class Version(unittest.TestCase):
    def test_code_grows_with_every_part(self):
        codes = [release.parse_version(v)[1] for v in ("0.6.0", "0.6.1", "0.7.0", "1.0.0")]
        self.assertEqual(codes, sorted(set(codes)))
        self.assertEqual(release.parse_version("0.6.1\n"), ("0.6.1", 601))

    def test_bad_versions_are_refused(self):
        for text in ("", "1.0", "v1.0.0", "1.0.0-beta", "1.100.0", "1.0.100", "01.0.0"):
            with self.assertRaises(SystemExit, msg=text):
                release.parse_version(text)

    def test_the_repository_has_a_good_version(self):
        release.parse_version((ROOT / "port/version.txt").read_text())


class Icon(unittest.TestCase):
    def test_wraps_the_png(self):
        png = (ROOT / "port/android/app/res/mipmap-xxxhdpi/ic_launcher.png").read_bytes()
        ico = release.icon(png)
        self.assertEqual(struct.unpack_from("<HHH", ico), (0, 1, 1))
        width, height = ico[6], ico[7]
        size, offset = struct.unpack_from("<II", ico, 14)
        self.assertEqual((width, height), (192, 192))
        self.assertEqual(ico[offset:offset + size], png)


class Packing(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.temp.name)
        for folder in ("port/data", "build/angle/files", "build/sdl2/SDL2-2.30.12/src/hidapi"):
            (self.dir / folder).mkdir(parents=True)
        self.put("port/data/ui_font_licence.txt", "FONT LICENCE")
        self.put("build/sdl2/SDL2-2.30.12/LICENSE.txt", "SDL LICENCE")
        self.put("build/sdl2/SDL2-2.30.12/src/hidapi/LICENSE-bsd.txt", "HIDAPI LICENCE")
        self.put("build/angle/files/LICENSES.chromium.html", "ANGLE LICENCE")
        self.put("build/angle/files/libEGL.dll", "egl")
        self.put("build/angle/files/libGLESv2.dll", "gles")
        self.mingw = self.put("mingw", "MINGW LICENCE")
        self.exe = self.put("game.exe", "MZ game")
        self.rom = self.dir / "rom.z64"
        self.rom.write_bytes(FAKE_ROM)

    def tearDown(self):
        self.temp.cleanup()

    def put(self, name, text):
        path = self.dir / name
        path.write_text(text)
        return path

    def pack(self):
        out = self.dir / "game.zip"
        release.windows_zip(self.dir, "0.6.0", self.exe, self.mingw, out)
        return out

    def test_android_licences(self):
        text = release.licences(self.dir)
        for want in ("FONT LICENCE", "SDL LICENCE", "HIDAPI LICENCE", "tegnemaskin", "CC BY 4.0"):
            self.assertIn(want, text)
        self.assertNotIn("MINGW", text)

    def test_windows_licences_add_the_toolchain(self):
        self.assertIn("MINGW LICENCE", release.licences(self.dir, self.mingw))

    def test_the_zip_holds_the_game_and_nothing_else(self):
        out = self.pack()
        self.assertEqual(release.check_zip(out, self.rom, "0.6.0"), [])
        names = zipfile.ZipFile(out).namelist()
        self.assertTrue(all(n.startswith("RogueSquadron64-0.6.0/") for n in names))
        readme = zipfile.ZipFile(out).read("RogueSquadron64-0.6.0/README.txt").decode()
        self.assertIn("ROM", readme)

    def test_a_stray_file_is_caught(self):
        out = self.pack()
        with zipfile.ZipFile(out, "a") as z:
            z.writestr("RogueSquadron64-0.6.0/save.bin", "x")
        self.assertIn("save.bin", " ".join(release.check_zip(out, self.rom, "0.6.0")))

    def test_rom_bytes_are_caught(self):
        self.exe.write_bytes(b"MZ" + FAKE_ROM[0x1000:0x3000])
        self.assertIn("ROM bytes", " ".join(release.check_zip(self.pack(), self.rom, "0.6.0")))

    def test_checksums(self):
        out = self.dir / "SHA256SUMS.txt"
        release.checksums([self.exe], out)
        digest, name = out.read_text().split()
        self.assertEqual((len(digest), name), (64, "game.exe"))

    def test_notes_name_both_downloads(self):
        text = release.notes("0.6.0")
        for want in ("RogueSquadron64-0.6.0-android-arm64.apk", "RogueSquadron64-0.6.0-windows-x64.zip", "ROM",
                     "tegnemaskin"):
            self.assertIn(want, text)


if __name__ == "__main__":
    unittest.main()
