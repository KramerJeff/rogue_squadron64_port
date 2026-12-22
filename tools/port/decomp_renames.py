import concurrent.futures
import hashlib
import os
import pathlib
import re
import sys

LIST = "docs/port/decomp_merge.txt"
SKIP = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
WORD = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")


def symbol_hash(root):
    digest = hashlib.sha256()
    for path in sorted(p.relative_to(root).as_posix() for p in (root / "symbol_files").rglob("*") if p.is_file()):
        digest.update(f"{path}\n".encode())
        digest.update((root / path).read_bytes().replace(b"\r", b""))
    return digest.hexdigest()


def stale(root):
    lines = (root / LIST).read_text().splitlines()
    head = lines[0].split() if lines else []
    if len(head) != 4 or head[0] != "merged" or head[2] != "symbols":
        return [f"{LIST}: no merged commit and symbol hash on the first line"]
    if len(lines) < 2:
        return [f"{LIST}: holds no renames; run tools/port/record_decomp_merge.sh"]
    present = {
        pathlib.Path(folder, name).relative_to(root).as_posix()
        for top in ("src", "include")
        for folder, _, names in os.walk(root / top)
        for name in names
    }
    problems = []
    if symbol_hash(root) != head[3]:
        problems.append("symbol_files/ changed since the list was recorded; run tools/port/record_decomp_merge.sh")
    symbols = {}
    for line in lines[1:]:
        kind, old, new = line.split()
        if kind == "symbol":
            symbols[old] = new
            continue
        if old in present:
            problems.append(f"{old} was renamed to {new}" if new != "-" else f"{old} was renamed away")
        if new != "-" and new not in present:
            problems.append(f"{new} is missing; the decomp renamed {old} to it")
    sources = sorted(path for path in present if path.endswith((".c", ".h")))
    with concurrent.futures.ThreadPoolExecutor(32) as pool:
        texts = pool.map(lambda path: (root / path).read_text(errors="replace"), sources)
        for where, text in zip(sources, texts):
            text = SKIP.sub(lambda m: "\n" * m.group().count("\n") + " ", text)
            for number, code in enumerate(text.split("\n"), 1):
                for word in dict.fromkeys(WORD.findall(code)):
                    if word in symbols:
                        fate = "away" if symbols[word] == "-" else f"to {symbols[word]}"
                        problems.append(f"{where}:{number}: {word} was renamed {fate}")
    return problems


def main(args):
    root = pathlib.Path(args[0]).resolve()
    if not (root / LIST).is_file():
        print(f"{LIST} is missing; run tools/port/record_decomp_merge.sh")
        return 1
    problems = stale(root)
    for problem in problems:
        print(problem)
    print(f"decomp_renames: {len(problems)} stale" if problems else "decomp_renames: ok")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
