import pathlib
import re
import subprocess
import sys

ROM_SECTIONS = {".main", ".mission_overlay", ".menu_overlay", ".cinematic_overlay"}
BYTE_STRUCTS = {"AtAtColor", "CraftColor", "UnkColor4"}
ZERO_SIZE = 256
SECTION_LINE = re.compile(r"^\s*\d+\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s")
SYMBOL_LINE = re.compile(r"^([0-9a-f]+)\s.*?\s(\S+)\s+([0-9a-f]+)\s+(\S+)$")
WIDTHS = [(r"\b(f64|double)\b", 8), (r"\b(f32|float|u32|s32|int)\b", 4), (r"\b(u16|s16)\b", 2), (r"\b(u8|s8|char)\b", 1)]


def parse_sections(text):
    sections = {}
    for line in text.splitlines():
        m = SECTION_LINE.match(line)
        if m:
            sections[m.group(1)] = (int(m.group(3), 16), int(m.group(4), 16), int(m.group(2), 16))
    return sections


def parse_symbols(text):
    symbols = {}
    for line in text.splitlines():
        m = SYMBOL_LINE.match(line.strip())
        if m:
            symbols[m.group(4)] = (int(m.group(1), 16), m.group(2), int(m.group(3), 16))
    return symbols


def width_for(name, decl, byte_structs=BYTE_STRUCTS):
    if name.startswith("str"):
        return 1
    m = re.search(r"\bstruct\s+(\w+)", decl) or re.search(r"\bextern\s+(?:const\s+)?(\w+)\s", decl)
    type_name = m and m.group(1)
    if type_name in byte_structs:
        return 1
    if "struct" in decl or "*" in decl:
        return None
    for pattern, width in WIDTHS:
        if re.search(pattern, decl):
            return width
    return None


def build_rows(names, symbols, sections, decls):
    rows = []
    for name in names:
        addr, section, size = symbols.get(name, (0, "", 0))
        width = width_for(name, decls.get(name, ""))
        if section in ROM_SECTIONS and size > 0 and width is not None:
            vma, lma, _ = sections[section]
            rows.append((name, "rom", width, lma + addr - vma, size))
        else:
            rows.append((name, "zero", 1, 0, ZERO_SIZE))
    return rows


def render_tsv(rows):
    return "".join(f"{n}\t{k}\t{w}\t0x{o:X}\t{s}\n" for n, k, w, o, s in rows)


def parse_tsv(text):
    rows = []
    for line in text.splitlines():
        if line.strip():
            n, k, w, o, s = line.split("\t")
            rows.append((n, k, int(w), int(o, 16), int(s)))
    return rows


def find_decls(names, roots):
    decls = {}
    for root in roots:
        for path in sorted(pathlib.Path(root).rglob("*.[ch]")):
            text = path.read_text(errors="replace")
            for name in names:
                if name in decls:
                    continue
                m = re.search(r"extern[^;(]*\b" + re.escape(name) + r"\b\s*(\[[^\]]*\])*\s*;", text)
                if m:
                    decls[name] = m.group(0)
    return decls


def main(argv):
    if len(argv) != 3:
        print("usage: gen_data_symbols.py <tyler.elf> <repo_root> <names_file>", file=sys.stderr)
        return 2
    elf, root, names_file = argv
    names = sorted(set(pathlib.Path(names_file).read_text().split()))
    sections = parse_sections(subprocess.run(["mips-linux-gnu-objdump", "-h", elf], capture_output=True,
                                             text=True, check=True).stdout)
    symbols = parse_symbols(subprocess.run(["mips-linux-gnu-objdump", "-t", elf], capture_output=True,
                                           text=True, check=True).stdout)
    decls = find_decls(names, [pathlib.Path(root) / "include", pathlib.Path(root) / "src"])
    sys.stdout.write(render_tsv(build_rows(names, symbols, sections, decls)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
