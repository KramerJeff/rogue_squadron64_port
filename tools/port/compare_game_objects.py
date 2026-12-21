import difflib
import os
import pathlib
import re
import subprocess
import sys

HEADER = re.compile(r"^\S.*:\s+file format ")
SECTION = re.compile(r"^\s*\d+\s+(\S+)\s+([0-9a-f]+)\s")
RELOCS = re.compile(r"^RELOCATION RECORDS FOR \[(\S+)\]:")
CODE = re.compile(r"^\.text(\.|$)")


def debug_section(name):
    return name.startswith((".debug", ".rela.debug", ".rel.debug"))


def objects(root):
    found = {}
    for path in sorted(root.rglob("*.o")):
        parts = path.relative_to(root).parts
        if "src" not in parts:
            continue
        at = len(parts) - 1 - parts[::-1].index("src")
        key = "/".join(parts[at:])
        if key in found:
            print(f"compare_game_objects: duplicate object {key} under {root}: {found[key]} and {path}", file=sys.stderr)
            sys.exit(2)
        found[key] = path
    return found


def objdump(path, *args):
    tool = os.environ.get("RS64_OBJDUMP", "objdump")
    r = subprocess.run([tool, *args, str(path)], capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"compare_game_objects: {tool} failed on {path}: {r.stderr.strip()}")
    return [line for line in r.stdout.splitlines() if not HEADER.match(line)]


def sections(path):
    found = []
    for line in objdump(path, "-h"):
        m = SECTION.match(line)
        if m and not debug_section(m.group(1)):
            found.append((m.group(1), m.group(2)))
    return found


def data_relocations(path):
    lines = []
    keep = False
    for line in objdump(path, "-r"):
        m = RELOCS.match(line)
        if m:
            keep = not debug_section(m.group(1)) and not CODE.match(m.group(1))
        if keep:
            lines.append(line)
    return lines


def describe(path):
    lines = objdump(path, "-d", "-r")
    table = sections(path)
    lines += ["section %s size %s" % entry for entry in table]
    data = [name for name, _ in table if not CODE.match(name)]
    for name in data:
        lines += objdump(path, "-s", "-j", name)
    lines += data_relocations(path)
    return lines


def main(argv):
    if len(argv) != 2:
        print("usage: compare_game_objects.py <before_dir> <after_dir>", file=sys.stderr)
        return 2
    before, after = objects(pathlib.Path(argv[0])), objects(pathlib.Path(argv[1]))
    if not before or not after:
        print("compare_game_objects: no game objects found", file=sys.stderr)
        return 2
    problems = []
    same = 0
    for key in sorted(before.keys() & after.keys()):
        a, b = describe(before[key]), describe(after[key])
        if a == b:
            same += 1
            continue
        problems.append(f"differs: {key}")
        diff = list(difflib.unified_diff(a, b, "before", "after", lineterm="", n=1))
        problems += ["    " + line for line in diff[:20]]
    problems += [f"only in before: {key}" for key in sorted(before.keys() - after.keys())]
    problems += [f"only in after: {key}" for key in sorted(after.keys() - before.keys())]
    for line in problems:
        print(line)
    print(f"{same} objects disassemble the same, with the same data and section sizes")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
