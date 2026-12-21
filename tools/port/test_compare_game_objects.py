import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

HERE = pathlib.Path(__file__).resolve().parent
TOOL = HERE / "compare_game_objects.py"
CC = os.environ.get("CC") or shutil.which("clang") or shutil.which("cc")


def compile_object(root, rel, source):
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    c_file = path.with_suffix("")
    c_file.write_text(source)
    subprocess.run([CC, "-O2", "-c", str(c_file), "-o", str(path)], check=True)
    c_file.unlink()


def run(before, after):
    return subprocess.run([sys.executable, "-B", str(TOOL), str(before), str(after)], capture_output=True, text=True)


@unittest.skipIf(CC is None or shutil.which(os.environ.get("RS64_OBJDUMP", "objdump")) is None,
                 "needs a C compiler and objdump")
class CompareGameObjectsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = pathlib.Path(self.tmp.name)
        self.before = base / "before"
        self.after = base / "after"
        compile_object(self.before, "patched/src/main/a.c.o", "int a(int x) { return x + 1; }\n")
        compile_object(self.after, "__/src/main/a.c.o", "int a(int x) { return x + 1; }\n")

    def tearDown(self):
        self.tmp.cleanup()

    def test_same_code_at_another_path_passes(self):
        r = run(self.before, self.after)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("1 objects disassemble the same", r.stdout)

    def test_changed_code_fails(self):
        compile_object(self.after, "__/src/main/a.c.o", "int a(int x) { return x + 2; }\n")
        r = run(self.before, self.after)
        self.assertEqual(r.returncode, 1)
        self.assertIn("differs: src/main/a.c.o", r.stdout)

    def test_object_on_one_side_fails(self):
        compile_object(self.after, "__/src/zlib/b.c.o", "int b;\n")
        compile_object(self.before, "patched/src/main/c.c.o", "int c;\n")
        r = run(self.before, self.after)
        self.assertEqual(r.returncode, 1)
        self.assertIn("only in after: src/zlib/b.c.o", r.stdout)
        self.assertIn("only in before: src/main/c.c.o", r.stdout)

    def test_changed_rodata_constant_fails(self):
        compile_object(self.before, "patched/src/main/t.c.o", "const int table[2] = {1, 2};\n")
        compile_object(self.after, "__/src/main/t.c.o", "const int table[2] = {1, 3};\n")
        r = run(self.before, self.after)
        self.assertEqual(r.returncode, 1)
        self.assertIn("differs: src/main/t.c.o", r.stdout)

    def test_changed_data_relocation_fails(self):
        compile_object(self.before, "patched/src/main/p.c.o", "extern int x, y;\nint *p = &x;\n")
        compile_object(self.after, "__/src/main/p.c.o", "extern int x, y;\nint *p = &y;\n")
        r = run(self.before, self.after)
        self.assertEqual(r.returncode, 1)
        self.assertIn("differs: src/main/p.c.o", r.stdout)

    def test_changed_bss_size_fails(self):
        compile_object(self.before, "patched/src/main/b.c.o", "int buffer[4];\n")
        compile_object(self.after, "__/src/main/b.c.o", "int buffer[8];\n")
        r = run(self.before, self.after)
        self.assertEqual(r.returncode, 1)
        self.assertIn("differs: src/main/b.c.o", r.stdout)

    def test_duplicate_key_fails(self):
        compile_object(self.after, "other/src/main/a.c.o", "int a(int x) { return x + 1; }\n")
        r = run(self.before, self.after)
        self.assertEqual(r.returncode, 2)
        self.assertIn("duplicate", r.stderr)
        self.assertIn("src/main/a.c.o", r.stderr)

    def test_no_objects_fails(self):
        empty = pathlib.Path(self.tmp.name) / "empty"
        empty.mkdir()
        r = run(empty, empty)
        self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main()
