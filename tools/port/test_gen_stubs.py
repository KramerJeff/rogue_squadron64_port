import importlib.util
import os
import pathlib
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("gen_stubs", HERE / "gen_stubs.py")
gen_stubs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen_stubs)


class ClassifyTest(unittest.TestCase):
    def test_calls_only_are_functions(self):
        functions, data = gen_stubs.classify_relocations({
            "f": {"R_X86_64_PLT32"},
            "g": {"R_X86_64_PLT32", "R_X86_64_PC32"},
            "h": {"R_AARCH64_CALL26"},
            "j": {"R_AARCH64_JUMP26", "R_AARCH64_CALL26"},
        })
        self.assertEqual(functions, {"f", "h", "j"})
        self.assertEqual(data, {"g"})


class ToolTest(unittest.TestCase):
    def setUp(self):
        self.saved = {k: os.environ.get(k) for k in ("RS64_NM", "RS64_CC")}

    def tearDown(self):
        for k, v in self.saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v

    def test_tool_prefers_environment(self):
        os.environ["RS64_NM"] = "/ndk/bin/llvm-nm"
        self.assertEqual(gen_stubs.tool("RS64_NM", ["nm"]), "/ndk/bin/llvm-nm")

    def test_compiler_command_splits_environment(self):
        os.environ["RS64_CC"] = "/ndk/bin/clang --target=aarch64-none-linux-android33 --sysroot=/ndk/sysroot"
        self.assertEqual(gen_stubs.compiler_command(),
                         ["/ndk/bin/clang", "--target=aarch64-none-linux-android33", "--sysroot=/ndk/sysroot"])

    def test_system_libraries_cover_glibc_and_bionic(self):
        for name in ("libc.so.6", "libm.so.6", "libc.so", "libm.so"):
            self.assertIn(name, gen_stubs.SYSTEM_LIBRARIES)

    def test_static_system_libraries_cover_glibc_nonshared(self):
        self.assertIn("libc_nonshared.a", gen_stubs.STATIC_SYSTEM_LIBRARIES)

    def test_system_symbols_include_atexit_from_libc_nonshared(self):
        path = gen_stubs.system_library_path("libc_nonshared.a")
        if path is None:
            self.skipTest("no libc_nonshared.a")
        self.assertIn("atexit", gen_stubs.system_symbols())


class RenderTest(unittest.TestCase):
    def test_sorted_and_named(self):
        text = gen_stubs.render_stubs({"b", "a"})
        self.assertLess(text.index("void a(void)"), text.index("void b(void)"))
        self.assertIn('rs64_unimplemented("a");', text)
        self.assertIn('rs64_unimplemented("b");', text)
        self.assertIn("void rs64_unimplemented(const char *name);", text)


class ParseTest(unittest.TestCase):
    def test_parse_readelf_relocations(self):
        text = (
            "Relocation section '.rela.text' at offset 0x1 contains 2 entries:\n"
            "    Offset             Info             Type               Symbol's Value  Symbol's Name + Addend\n"
            "0000000000000010  0000000500000004 R_X86_64_PLT32         0000000000000000 osGetTime - 4\n"
            "0000000000000020  0000000600000002 R_X86_64_PC32          0000000000000000 gThing + 0\n"
            "0000000000000030  0000000600000002 R_X86_64_PC32          0000000000000000 .rodata + 10\n"
        )
        self.assertEqual(gen_stubs.parse_relocations(text),
                         {"osGetTime": {"R_X86_64_PLT32"}, "gThing": {"R_X86_64_PC32"}, ".rodata": {"R_X86_64_PC32"}})


class DataTest(unittest.TestCase):
    def test_render_data(self):
        text = gen_stubs.render_data([("strA", "rom", 1, 0x20, 8), ("gZ", "zero", 1, 0, 256)])
        self.assertIn("unsigned char strA[8] __attribute__((aligned(16)));", text)
        self.assertIn("unsigned char gZ[256] __attribute__((aligned(16)));", text)
        self.assertIn("{strA, 0x20, 8, 1}", text)
        self.assertNotIn("{gZ,", text)
        self.assertIn("const unsigned int rs64_rom_symbol_count = 1;", text)


class TestStubsTest(unittest.TestCase):
    def test_wanted_drops_defined_and_reserved_names(self):
        wanted = gen_stubs.wanted_symbols({"f", "g", "__asan_init", "__tsan_read4", "_start"}, {"g"})
        self.assertEqual(wanted, {"f", "_start"})

    def test_allowed_names_come_from_marker_symbols(self):
        allowed = gen_stubs.allowed_names({"rs64_zero_stub_initActorGun", "rs64_zero_stub_gCurrentLevel", "main"})
        self.assertEqual(allowed, {"initActorGun", "gCurrentLevel"})

    def test_parse_sizes_reads_nm_sizes(self):
        text = (
            "gCurrentLevel B 0000000000000010 0000000000000004\n"
            "strName R 0000000000000000 000000000000000c\n"
            "someFunction T 0000000000000000 0000000000000020\n"
            "noSize U\n"
        )
        self.assertEqual(gen_stubs.parse_sizes(text), {"gCurrentLevel": 4, "strName": 12, "someFunction": 32})

    def test_functions_are_weak_and_return_zero(self):
        text, errors = gen_stubs.render_test_stubs({"b", "a"}, set(), set(), {})
        self.assertEqual(errors, [])
        self.assertLess(text.index("Rs64Zero a(void)"), text.index("Rs64Zero b(void)"))
        self.assertIn("typedef struct { long i; double f; } Rs64Zero;", text)
        self.assertIn('__attribute__((weak)) Rs64Zero a(void) {\n    return rs64_stub_hit("a");\n}', text)

    def test_unexpected_call_fails(self):
        text, _ = gen_stubs.render_test_stubs({"a"}, set(), set(), {})
        self.assertIn("long rs64_stub_unexpected;", text)
        self.assertIn("rs64_stub_unexpected++;", text)
        self.assertIn('dprintf(2, "FAIL unexpected call to stub %s\\n", name);', text)
        self.assertIn("if (rs64_stub_unexpected != 0) {\n        _exit(1);", text)

    def test_allowed_function_just_returns_zero(self):
        text, errors = gen_stubs.render_test_stubs({"a", "b"}, set(), {"a"}, {})
        self.assertEqual(errors, [])
        self.assertIn("__attribute__((weak)) Rs64Zero a(void) {\n    return (Rs64Zero){0, 0};\n}", text)
        self.assertIn('return rs64_stub_hit("b");', text)

    def test_allowed_data_gets_weak_storage_of_its_size(self):
        text, errors = gen_stubs.render_test_stubs(set(), {"gX", "gY"}, {"gX"}, {"gX": 6, "gY": 4})
        self.assertEqual(errors, [])
        self.assertIn("__attribute__((weak, aligned(16))) unsigned char gX[6];", text)
        self.assertNotIn("gY", text)

    def test_allowed_data_without_size_is_an_error(self):
        _, errors = gen_stubs.render_test_stubs(set(), {"gX"}, {"gX"}, {})
        self.assertEqual(errors, ["no size known for allowed data symbol gX"])

    def test_allowed_name_that_is_not_missing_is_an_error(self):
        _, errors = gen_stubs.render_test_stubs({"a"}, set(), {"a", "stale"}, {})
        self.assertEqual(errors, ["allowed stub stale is not a missing symbol"])


class DataOnlyTest(unittest.TestCase):
    def test_data_only_writes_the_table_without_a_build(self):
        with tempfile.TemporaryDirectory() as d:
            out = pathlib.Path(d) / "sub" / "stubs.c"
            self.assertEqual(gen_stubs.main(["--data-only", str(out)]), 0)
            text = out.read_text()
        self.assertIn("rs64_rom_symbol_count", text)
        self.assertIn("unsigned char D_800B1EF0[256]", text)
        self.assertNotIn("(void) {", text)


if __name__ == "__main__":
    unittest.main()
