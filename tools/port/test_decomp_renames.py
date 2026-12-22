import contextlib
import io
import pathlib
import shutil
import subprocess
import tempfile
import unittest

import decomp_renames

TOOLS = pathlib.Path(__file__).resolve().parent
RECORD = TOOLS / "record_decomp_merge.sh"
LIST = "docs/port/decomp_merge.txt"
BODY = "int one(void) { return 1; }\nint two(void) { return 2; }\nint three(void) { return 3; }\n"


class DecompRenames(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fixture = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.fixture.cleanup)
        builder = cls()
        builder.root = pathlib.Path(cls.fixture.name)
        builder.build()
        builder.record()

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
        shutil.copytree(self.fixture.name, self.root, dirs_exist_ok=True)

    def build(self):
        self.git("init", "-q")
        self.write("src/main/04080.c", BODY)
        self.write("src/main/user.c", "void use(void) { func_80001000(); gKept++; }\n")
        self.write("port/keep.c", BODY)
        self.write("docs/port/keep.md", "keep\n")
        self.write("tools/port/keep.py", "keep = 1\n")
        self.write("symbol_files/main.txt",
                   "func_80001000 = 0x80001000; // type:func\n"
                   "D_80002000    = 0x80002000;\n"
                   "gKept         = 0x80003000;\n"
                   "gDropped      = 0x80004000;\n")
        self.commit()
        self.git("mv", "src/main/04080.c", "src/main/dma.c")
        self.commit()
        self.write("src/main/user.c", "void use(void) { bootGame(); gKept++; }\n")
        self.write("symbol_files/main.txt",
                   "bootGame      = 0x80001000; // type:func\n"
                   "gFrameCount   = 0x80002000;\n"
                   "gKeptAlias    = 0x80003000;\n"
                   "gMiddle       = 0x80004000;\n")
        self.commit()
        self.write("symbol_files/main.txt",
                   "bootGame      = 0x80001000; // type:func\n"
                   "gFrameCount   = 0x80002000;\n"
                   "gKeptAlias    = 0x80003000;\n")
        self.commit()

    def git(self, *args):
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", "-c", "core.autocrlf=false", *args],
                       cwd=self.root, check=True, capture_output=True)

    def write(self, path, text):
        file = self.root / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(text, newline="\n")

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-qm", "c")

    def record(self):
        subprocess.run(["sh", str(RECORD), "HEAD"], cwd=self.root, check=True, capture_output=True)
        return (self.root / LIST).read_text()

    def check(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = decomp_renames.main([str(self.root)])
        return subprocess.CompletedProcess([], code, out.getvalue(), "")

    def test_records_file_and_symbol_renames(self):
        lines = self.record().splitlines()
        self.assertRegex(lines[0], r"^merged [0-9a-f]{40} symbols [0-9a-f]{64}$")
        self.assertEqual(sorted(lines[1:]), [
            "file src/main/04080.c src/main/dma.c",
            "symbol D_80002000 gFrameCount",
            "symbol func_80001000 bootGame",
            "symbol gDropped -",
        ])

    def test_clean_tree_passes(self):
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_stale_file_fails(self):
        self.write("src/main/04080.c", BODY)
        result = self.check()
        self.assertEqual(result.returncode, 1)
        self.assertIn("src/main/04080.c was renamed to src/main/dma.c", result.stdout)

    def test_missing_new_file_fails(self):
        (self.root / "src/main/dma.c").unlink()
        result = self.check()
        self.assertEqual(result.returncode, 1)
        self.assertIn("src/main/dma.c is missing", result.stdout)

    def test_stale_symbol_fails(self):
        self.write("src/main/user.c", "void use(void) {\n    func_80001000();\n}\n")
        result = self.check()
        self.assertEqual(result.returncode, 1)
        self.assertIn("src/main/user.c:2: func_80001000 was renamed to bootGame", result.stdout)

    def test_old_name_in_comment_or_string_passes(self):
        self.write("src/main/user.c", '/* func_80001000 */\n// D_80002000\nchar *s = "func_80001000";\n')
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_use_of_a_dropped_symbol_fails(self):
        self.write("src/main/user.c", "int x = gDropped;\n")
        result = self.check()
        self.assertEqual(result.returncode, 1)
        self.assertIn("src/main/user.c:1: gDropped was renamed away", result.stdout)

    def test_repeated_use_on_a_line_is_reported_once(self):
        self.write("src/main/user.c", "void use(void) { func_80001000(); func_80001000(); }\n")
        result = self.check()
        self.assertEqual(result.stdout.count("func_80001000 was renamed"), 1, result.stdout)

    def test_changed_symbol_files_fail(self):
        self.write("symbol_files/main.txt", "newerName = 0x80001000;\n")
        result = self.check()
        self.assertEqual(result.returncode, 1)
        self.assertIn("symbol_files/ changed since the list was recorded", result.stdout)

    def test_line_endings_do_not_change_the_hash(self):
        path = self.root / "symbol_files/main.txt"
        path.write_bytes(path.read_bytes().replace(b"\n", b"\r\n"))
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_list_without_renames_fails(self):
        first = (self.root / LIST).read_text().splitlines()[0]
        self.write(LIST, first + "\n")
        result = self.check()
        self.assertEqual(result.returncode, 1)
        self.assertIn("holds no renames", result.stdout)

    def test_record_refuses_deleted_port_files(self):
        for path in ("port/keep.c", "docs/port/keep.md", "tools/port/keep.py"):
            with self.subTest(path=path):
                (self.root / LIST).unlink(missing_ok=True)
                self.git("rm", "-q", path)
                result = subprocess.run(["sh", str(RECORD), "HEAD"], cwd=self.root, capture_output=True, text=True)
                self.assertEqual(result.returncode, 1)
                self.assertIn(path, result.stderr)
                self.assertFalse((self.root / LIST).exists())
                self.git("reset", "-q", "--hard")

    def test_missing_list_fails(self):
        (self.root / LIST).unlink()
        self.assertEqual(self.check().returncode, 1)


if __name__ == "__main__":
    unittest.main()
