import pathlib
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

HERE = pathlib.Path(__file__).resolve().parent
TOOL = HERE / "compare_trees.py"


def write(root, rel, data):
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def run(patched, repo):
    return subprocess.run([sys.executable, "-B", str(TOOL), str(patched), str(repo)], capture_output=True, text=True)


class CompareTreesTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = pathlib.Path(self.tmp.name)
        self.patched = base / "patched"
        self.repo = base / "repo"
        for root in (self.patched, self.repo):
            write(root, "src/main/a.c", b"int a;\n")
            write(root, "include/a.h", b"extern int a;\n")
        write(self.repo, "tools/other.py", b"x = 1\n")

    def tearDown(self):
        self.tmp.cleanup()

    def test_equal_trees_pass(self):
        r = run(self.patched, self.repo)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("2 files equal", r.stdout)

    def test_changed_byte_fails(self):
        write(self.repo, "src/main/a.c", b"int a;\r\n")
        r = run(self.patched, self.repo)
        self.assertEqual(r.returncode, 1)
        self.assertIn("differs: src/main/a.c", r.stdout)

    def test_file_only_in_patched_fails(self):
        write(self.patched, "include/new.h", b"int n;\n")
        r = run(self.patched, self.repo)
        self.assertEqual(r.returncode, 1)
        self.assertIn("only in patched: include/new.h", r.stdout)

    def test_file_only_in_repo_fails(self):
        write(self.repo, "src/main/gone.c", b"int g;\n")
        r = run(self.patched, self.repo)
        self.assertEqual(r.returncode, 1)
        self.assertIn("only in repo: src/main/gone.c", r.stdout)

    def test_missing_patched_tree_fails(self):
        r = run(self.patched / "nowhere", self.repo)
        self.assertEqual(r.returncode, 2)

    def test_usage(self):
        r = subprocess.run([sys.executable, "-B", str(TOOL)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)
        self.assertIn("usage", r.stderr)


if __name__ == "__main__":
    unittest.main()
