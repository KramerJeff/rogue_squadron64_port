import pathlib
import re
import shutil
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parents[2]
OUTPUT = REPO / "docs" / "port" / "undefined_symbols.md"
OBJECT_LIST = "rs64_game_objects.txt"
PORT_OBJECT_LIST = "rs64_port_objects.txt"

CLASSES = ["libultra", "hand_written_asm", "asm_rodata", "linker", "libc", "other"]
LIBC = {"memcpy", "memset", "strlen", "strcpy", "sprintf", "bcopy", "bzero", "bcmp", "fabs", "fabsf"}
OTHER_NOTES = {
    "func_entry_80000400": "the boot entry point, from the splat entry segment; the native port supplies the program start and heap bounds",
    "func_entry_8000040C": "the boot entry segment's second routine; the native port replaces the boot sequence",
    "rspbootTextStart": "the RSP boot microcode, copied from the ROM; the native renderer and audio HLE need no microcode, so the port defines an empty stand-in",
    "rspbootTextEnd": "the end of the RSP boot microcode; the port defines it equal to rspbootTextStart",
}
LINKER_SUFFIXES = ("_ROM_START", "_ROM_END", "_VRAM", "_BASEROM_START", "_ROM_SIZE")
MAIN_VRAM_OFFSET = 0x80000000 - 0xC00
HAND_WRITTEN_ROM_RANGES = [
    (0x080E0, 0x08120),
    (0x192E0, 0x1A410),
    (0x25480, 0x25610),
    (0x6B8B0, 0x6BC00),
    (0x8F970, 0x94F50),
    (0x9E3D0, 0x9E9D0),
    (0xA2360, 0xA5A00),
]
HAND_WRITTEN_BSS = [(0x80149470, 0x80149470 + 0x580)]
DOC_FUNCTIONS = re.compile(r"`([A-Za-z_]\w*)`")

C_DEF = re.compile(
    r"^(?!typedef|extern|return|if|else|while|for|switch|do\b)[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\([^;]*$",
    re.M,
)
ASM_DEF = re.compile(r"^\s*(?:LEAF|XLEAF|NESTED|glabel)\s*\(?\s*([A-Za-z_]\w*)", re.M)
SYMBOL_LINE = re.compile(r"^\s*([A-Za-z_]\w*)\s*=\s*(0x[0-9A-Fa-f]+)\s*;", re.M)
LD_ASSIGN = re.compile(r"^\s*([A-Za-z_]\w*)\s*=", re.M)
RODATA = re.compile(r'INCLUDE_RODATA\(\s*"[^"]*"\s*,\s*([A-Za-z_]\w*)\s*\)')


def classify(symbol, tables):
    if symbol in tables.get("hand_written_asm", ()):
        return "hand_written_asm"
    if symbol in tables.get("libc", ()):
        return "libc"
    if symbol in tables.get("libultra", ()):
        return "libultra"
    if symbol in tables.get("asm_rodata", ()):
        return "asm_rodata"
    if symbol.endswith(LINKER_SUFFIXES) or symbol in tables.get("linker", ()):
        return "linker"
    return "other"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def in_hand_written(addr):
    for start, end in HAND_WRITTEN_ROM_RANGES:
        if start + MAIN_VRAM_OFFSET <= addr < end + MAIN_VRAM_OFFSET:
            return True
    return any(start <= addr < end for start, end in HAND_WRITTEN_BSS)


def build_tables(root):
    libultra = set()
    for path in (root / "ultralib" / "src").rglob("*.c"):
        libultra.update(C_DEF.findall(read(path)))
    for path in (root / "ultralib" / "src").rglob("*.s"):
        libultra.update(ASM_DEF.findall(read(path)))
    libultra.update(name for name, _ in SYMBOL_LINE.findall(read(root / "symbol_files" / "libultra.txt")))

    hand_written = set()
    for name, addr in SYMBOL_LINE.findall(read(root / "symbol_files" / "main_overlay.txt")):
        if in_hand_written(int(addr, 16)):
            hand_written.add(name)

    doc = read(root / "docs" / "game" / "hand_written_asm" / "hand_written_asm.md")
    for row in doc.splitlines():
        cells = row.split("|")
        if len(cells) > 4 and cells[1].strip().startswith("`main/"):
            hand_written.update(DOC_FUNCTIONS.findall(cells[4]))

    rodata = set()
    for path in (root / "src").rglob("*.c"):
        rodata.update(RODATA.findall(read(path)))

    linker = set(LD_ASSIGN.findall(read(root / "provisional.ld")))
    linker.update(LD_ASSIGN.findall(read(root / "undefined_syms_auto.txt")))

    return {
        "libultra": libultra,
        "hand_written_asm": hand_written,
        "asm_rodata": rodata,
        "linker": linker,
        "libc": set(LIBC),
    }


def nm_tool():
    for name in ("llvm-nm", "llvm-nm-18", "nm"):
        path = shutil.which(name)
        if path:
            return path
    raise SystemExit("no nm tool found")


def game_objects(build_dir):
    listing = build_dir / OBJECT_LIST
    if not listing.exists():
        raise SystemExit(f"no {OBJECT_LIST} in {build_dir}; configure with cmake first")
    objects = [pathlib.Path(line) for line in read(listing).splitlines() if line.strip()]
    missing = [str(o) for o in objects if not o.exists()]
    if missing or not objects:
        raise SystemExit("rs64_game objects missing; build first: " + ", ".join(missing[:3]))
    return sorted(objects)


def port_objects(build_dir):
    listing = build_dir / PORT_OBJECT_LIST
    if not listing.exists():
        return []
    return sorted(pathlib.Path(line) for line in read(listing).splitlines() if line.strip())


def rom_backed_names(tsv):
    names = set()
    for line in tsv.splitlines():
        parts = line.split("\t")
        if len(parts) == 5 and parts[1] == "rom":
            names.add(parts[0])
    return names


def remaining(undefined, port_defined, rom_backed):
    return undefined - port_defined - rom_backed


def nm_split(objects):
    defined = set()
    undefined = set()
    if not objects:
        return defined, undefined
    out = subprocess.run(
        [nm_tool(), "-P", *map(str, objects)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 2 or parts[0].endswith(":"):
            continue
        name, kind = parts[0], parts[1]
        if kind in ("U", "w", "v"):
            undefined.add(name)
        else:
            defined.add(name)
    return defined, undefined


def undefined_symbols(build_dir):
    defined, undefined = nm_split(game_objects(build_dir))
    port_defined, _ = nm_split(port_objects(build_dir))
    table = REPO / "port" / "src" / "data_symbols.tsv"
    rom_backed = rom_backed_names(read(table)) if table.exists() else set()
    return remaining(undefined - defined, port_defined, rom_backed)


def group(symbols, tables):
    classes = {c: set() for c in CLASSES}
    for symbol in symbols:
        classes[classify(symbol, tables)].add(symbol)
    return classes


def render(classes):
    total = sum(len(v) for v in classes.values())
    lines = [
        "# Symbols the native build still needs",
        "",
        "Generated by `python3 tools/port/undefined_symbols.py build/native`. Do not edit by hand.",
        "",
        f"{total} symbols are used by the `rs64_game` objects and defined by none of them.",
        "",
        "| Class | Count |",
        "|---|---:|",
    ]
    for name in CLASSES:
        if name in classes:
            lines.append(f"| {name} | {len(classes[name])} |")
    for name in CLASSES:
        if name not in classes:
            continue
        symbols = sorted(classes[name])
        lines += ["", f"## {name} ({len(symbols)})", ""]
        if name == "other":
            lines += [f"- `{s}`: {OTHER_NOTES.get(s, 'no note yet')}" for s in symbols]
        else:
            lines += [f"- `{s}`" for s in symbols]
    return "\n".join(lines) + "\n"


def check(text, path):
    if not path.exists() or read(path) != text:
        return 1
    return 0


def require_empty(classes, name, out):
    symbols = sorted(classes.get(name, ()))
    if not symbols:
        return 0
    print(f"{name} is not empty ({len(symbols)}):", file=out)
    for symbol in symbols:
        print(f"  {symbol}", file=out)
    return 1


def usage():
    print("usage: undefined_symbols.py [--check | --require-empty <class>] <build_dir>", file=sys.stderr)
    return 2


def main(argv):
    if argv and argv[0] == "--require-empty":
        if len(argv) != 3:
            return usage()
        name = argv[1]
        if name not in CLASSES:
            print(f"unknown class {name}; classes: {', '.join(CLASSES)}", file=sys.stderr)
            return 2
        classes = group(undefined_symbols(pathlib.Path(argv[2])), build_tables(REPO))
        return require_empty(classes, name, sys.stdout)
    args = [a for a in argv if a != "--check"]
    if len(args) != 1:
        return usage()
    text = render(group(undefined_symbols(pathlib.Path(args[0])), build_tables(REPO)))
    if "--check" in argv:
        status = check(text, OUTPUT)
        if status:
            print(f"{OUTPUT.relative_to(REPO)} is stale; rerun without --check", file=sys.stderr)
        return status
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_text(text, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
