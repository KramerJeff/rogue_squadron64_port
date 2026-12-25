import pathlib
import subprocess
import sys
import tempfile

HEADER = "layout_check.h"
TYPES = """
struct real { void *next; unsigned short flags; float row[3]; };
struct view { char pad[sizeof(void *)]; unsigned short flags; };
struct moved { char pad[4]; unsigned short flags; };
struct wide { char pad[sizeof(void *)]; unsigned int flags; };
struct inside { char pad[__builtin_offsetof(struct real, row) + 4]; float y; };
"""
CASES = [
    ("the same place and size", "RS64_SAME_FIELD(struct real, flags, struct view, flags);", True),
    ("another place", "RS64_SAME_FIELD(struct real, flags, struct moved, flags);", False),
    ("another size", "RS64_SAME_FIELD(struct real, flags, struct wide, flags);", False),
    ("the same place, size left out", "RS64_SAME_PLACE(struct real, flags, struct wide, flags);", True),
    ("another place, size left out", "RS64_SAME_PLACE(struct real, flags, struct moved, flags);", False),
    ("the right place in an array", "RS64_PLACE_INSIDE(struct real, row, 4, struct inside, y);", True),
    ("the wrong place in an array", "RS64_PLACE_INSIDE(struct real, row, 8, struct inside, y);", False),
    ("a file field at its place", "RS64_AT(struct moved, flags, 4);", True),
    ("a file field that moved", "RS64_AT(struct moved, flags, 6);", False),
]


def compiles(compiler, include, source):
    with tempfile.TemporaryDirectory() as folder:
        path = pathlib.Path(folder) / "case.c"
        path.write_text(source)
        command = [compiler, "-std=gnu89", "-fsyntax-only", f"-I{include}", str(path)]
        result = subprocess.run(command, capture_output=True, text=True)
    return result.returncode == 0, result.stderr


def main(compiler, include):
    failed = 0
    built, errors = compiles(compiler, include, f'#include "{HEADER}"\n{TYPES}')
    if not built:
        print(f"FAIL the header does not compile on its own\n{errors}")
        return 1
    for name, check, wanted in CASES:
        built, errors = compiles(compiler, include, f'#include "{HEADER}"\n{TYPES}{check}\n')
        refused_by_check = "static assertion failed" in errors or "static_assert failed" in errors
        if built != wanted or (not wanted and not refused_by_check):
            print(f"FAIL {name}: {'compiled' if built else 'refused'}\n{errors}")
            failed += 1
    print(f"{len(CASES) - failed} of {len(CASES)} cases passed")
    return 1 if failed else 0


sys.exit(main(sys.argv[1], sys.argv[2]))
