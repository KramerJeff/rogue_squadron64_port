import os
import pathlib
import re
import shlex
import shutil
import subprocess
import sys

CALL_TYPES = {"R_X86_64_PLT32", "R_AARCH64_CALL26", "R_AARCH64_JUMP26"}
RELOC_LINE = re.compile(r"^[0-9a-f]+\s+[0-9a-f]+\s+(R_\w+)\s+[0-9a-f]+\s+(\S+)")


def parse_relocations(text):
    relocs = {}
    for line in text.splitlines():
        m = RELOC_LINE.match(line.strip())
        if m:
            relocs.setdefault(m.group(2), set()).add(m.group(1))
    return relocs


def classify_relocations(relocs):
    functions = {name for name, kinds in relocs.items() if kinds and kinds <= CALL_TYPES}
    return functions, set(relocs) - functions


def render_stubs(functions):
    lines = ["void rs64_unimplemented(const char *name);", ""]
    for name in sorted(functions):
        lines.append(f"void {name}(void) {{")
        lines.append(f'    rs64_unimplemented("{name}");')
        lines.append("}")
        lines.append("")
    return "\n".join(lines)


def render_data(rows):
    lines = ['#include "rom_symbols.h"', ""]
    for name, kind, width, offset, size in rows:
        lines.append(f"unsigned char {name}[{size}] __attribute__((aligned(16)));")
    rom_rows = [r for r in rows if r[1] == "rom"]
    lines.append("")
    lines.append(f"const Rs64RomSymbol rs64_rom_symbols[{max(len(rom_rows), 1)}] = {{")
    for name, kind, width, offset, size in rom_rows:
        lines.append(f"    {{{name}, 0x{offset:X}, {size}, {width}}},")
    lines.append("};")
    lines.append(f"const unsigned int rs64_rom_symbol_count = {len(rom_rows)};")
    lines.append("")
    return "\n".join(lines)


def parse_tsv(text):
    rows = []
    for line in text.splitlines():
        if line.strip():
            n, k, w, o, s = line.split("\t")
            rows.append((n, k, int(w), int(o, 16), int(s)))
    return rows


SYSTEM_LIBRARIES = ("libc.so.6", "libm.so.6", "libc.so", "libm.so")
STATIC_SYSTEM_LIBRARIES = ("libc_nonshared.a",)


def tool(env, fallbacks):
    if os.environ.get(env):
        return os.environ[env]
    for name in fallbacks:
        if shutil.which(name):
            return name
    raise SystemExit(f"none of {', '.join(fallbacks)} found")


def compiler_command():
    if os.environ.get("RS64_CC"):
        return shlex.split(os.environ["RS64_CC"])
    return [os.environ.get("CC") or shutil.which("clang") or "cc"]


TABLE = pathlib.Path(__file__).resolve().parents[2] / "port" / "src" / "data_symbols.tsv"


def read_list(path):
    return [line for line in path.read_text().splitlines() if line.strip()]


def nm_symbols(paths, defined):
    out = subprocess.run([tool("RS64_NM", ["llvm-nm", "llvm-nm-18", "nm"]), "-P", "-A", *paths], capture_output=True, text=True, check=True).stdout
    names = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 3:
            continue
        name, kind = parts[1], parts[2]
        if defined and kind not in ("U", "w", "v"):
            names.add(name)
        if not defined and kind == "U":
            names.add(name)
    return names


def system_library_path(lib):
    path = subprocess.run([*compiler_command(), f"-print-file-name={lib}"], capture_output=True, text=True).stdout.strip()
    if not path or path == lib or not pathlib.Path(path).exists():
        return None
    return path


def system_symbols():
    nm = tool("RS64_NM", ["llvm-nm", "llvm-nm-18", "nm"])
    names = set()
    libraries = [(lib, ["-D"]) for lib in SYSTEM_LIBRARIES] + [(lib, []) for lib in STATIC_SYSTEM_LIBRARIES]
    for lib, flags in libraries:
        path = system_library_path(lib)
        if path is None:
            continue
        out = subprocess.run([nm, *flags, "--defined-only", path], capture_output=True, text=True).stdout
        for line in out.splitlines():
            parts = line.split()
            if len(parts) >= 2:
                names.add(parts[-1].split("@")[0])
    return names


def readelf():
    return tool("RS64_READELF", ["llvm-readelf", "llvm-readelf-18", "readelf"])


def missing_symbols(build_dir, table_names=()):
    game = read_list(build_dir / "rs64_game_objects.txt")
    port = read_list(build_dir / "rs64_port_objects.txt")
    defined = nm_symbols(game + port, True) | system_symbols() | set(table_names)
    wanted = nm_symbols(game, False) - defined
    out = subprocess.run([readelf(), "-r", "-W", *game], capture_output=True, text=True, check=True).stdout
    relocs = {k: v for k, v in parse_relocations(out).items() if k in wanted}
    for name in wanted - set(relocs):
        relocs[name] = set()
    return classify_relocations(relocs)


ALLOW_PREFIX = "rs64_zero_stub_"

TEST_HEADER = """typedef struct { long i; double f; } Rs64Zero;

int dprintf(int fd, const char *format, ...);
void _exit(int status);

long rs64_stub_unexpected;

static Rs64Zero rs64_stub_hit(const char *name) {
    rs64_stub_unexpected++;
    dprintf(2, "FAIL unexpected call to stub %s\\n", name);
    return (Rs64Zero){0, 0};
}

__attribute__((destructor)) static void rs64_stub_check(void) {
    if (rs64_stub_unexpected != 0) {
        _exit(1);
    }
}
"""


def wanted_symbols(undefined, defined):
    return {name for name in undefined - defined if not name.startswith("__")}


def allowed_names(defined):
    return {name[len(ALLOW_PREFIX):] for name in defined if name.startswith(ALLOW_PREFIX)}


def parse_sizes(text):
    sizes = {}
    for line in text.splitlines():
        parts = line.split()
        if len(parts) >= 4:
            sizes[parts[0]] = int(parts[3], 16)
    return sizes


def render_test_stubs(functions, data, allowed, sizes):
    errors = []
    lines = [TEST_HEADER]
    for name in sorted(functions):
        body = "return (Rs64Zero){0, 0};" if name in allowed else f'return rs64_stub_hit("{name}");'
        lines.append(f"__attribute__((weak)) Rs64Zero {name}(void) {{\n    {body}\n}}\n")
    for name in sorted(data & allowed):
        if name in sizes:
            lines.append(f"__attribute__((weak, aligned(16))) unsigned char {name}[{sizes[name]}];\n")
        else:
            errors.append(f"no size known for allowed data symbol {name}")
    for name in sorted(allowed - functions - data):
        errors.append(f"allowed stub {name} is not a missing symbol")
    return "\n".join(lines), errors


def game_sizes(object_list):
    objects = read_list(object_list)
    out = subprocess.run([tool("RS64_NM", ["llvm-nm", "llvm-nm-18", "nm"]), "-P", "-S", "--defined-only", *objects],
                         capture_output=True, text=True, check=True).stdout
    sizes = parse_sizes(out)
    if TABLE.exists():
        for name, kind, width, offset, size in parse_tsv(TABLE.read_text()):
            sizes.setdefault(name, size)
    return sizes


def test_main(out, object_list, objects):
    defined = nm_symbols(objects, True)
    wanted = wanted_symbols(nm_symbols(objects, False), defined | system_symbols())
    relocs = {k: v for k, v in parse_relocations(
        subprocess.run([readelf(), "-r", "-W", *objects], capture_output=True, text=True, check=True).stdout).items()
        if k in wanted}
    for name in wanted - set(relocs):
        relocs[name] = set()
    functions, data = classify_relocations(relocs)
    text, errors = render_test_stubs(functions, data, allowed_names(defined), game_sizes(object_list))
    out = pathlib.Path(out)
    if errors:
        out.unlink(missing_ok=True)
        for error in errors:
            print(f"{out.name}: {error}", file=sys.stderr)
        return 1
    if not out.exists() or out.read_text() != text:
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text, newline="\n")
    return 0


def main(argv):
    if len(argv) >= 3 and argv[0] == "--test":
        return test_main(argv[1], pathlib.Path(argv[2]), argv[3:])
    if len(argv) != 2:
        print("usage: gen_stubs.py <build_dir> <out.c> | --data-only <out.c> | --test <out.c> <game_objects.txt> <object>...", file=sys.stderr)
        return 2
    rows = parse_tsv(TABLE.read_text()) if TABLE.exists() else []
    if argv[0] == "--data-only":
        functions, data = set(), set()
    else:
        functions, data = missing_symbols(pathlib.Path(argv[0]), [r[0] for r in rows])
    out = pathlib.Path(argv[1])
    text = render_stubs(functions) + "\n" + render_data(rows)
    if not out.exists() or out.read_text() != text:
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text, newline="\n")
    if data:
        for name in sorted(data):
            print(f"undefined data symbol: {name}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
