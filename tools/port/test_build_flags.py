import json
import re
import shutil
import subprocess
import sys

GAME = "/rs64_game.dir/"
PORT = re.compile(r"/rs64_(os|gfx|gles|audio|port|io|io_app|debug)\.dir/")
POINTER_FLAG = "-fno-delete-null-pointer-checks"
PORT_FLAGS = [POINTER_FLAG]
GAME_FLAGS = [POINTER_FLAG, "-ffreestanding", "-fno-builtin"]
LEVEL = re.compile(r"-O\w+$")
CONTRACT = re.compile(r"-ffp-contract=")
REFUSED = {
    "game": ("-ffast-math", "-flto", "-mcpu", "-march"),
    "port": ("-ffast-math",),
}


def last_match(pattern, words):
    found = [word for word in words if pattern.match(word)]
    return found[-1] if found else None


def problems(commands, game_level, port_level):
    bad = []
    seen = {"game": 0, "port": 0}
    for entry in commands:
        output = "/" + entry["output"]
        words = entry["command"].split()
        if GAME in output:
            kind, level, wanted = "game", game_level, GAME_FLAGS
        elif PORT.search(output):
            kind, level, wanted = "port", port_level, PORT_FLAGS
        else:
            continue
        seen[kind] += 1
        if last_match(LEVEL, words) != level:
            bad.append(f"{output[1:]}: {kind} code is built with {last_match(LEVEL, words)}, not {level}")
        if last_match(CONTRACT, words) != "-ffp-contract=off":
            bad.append(f"{output[1:]}: {kind} code is built with {last_match(CONTRACT, words)}, not -ffp-contract=off")
        bad += [f"{output[1:]}: {kind} code is built without {flag}" for flag in wanted if flag not in words]
        bad += [f"{output[1:]}: {kind} code is built with {word}" for word in words if word.startswith(REFUSED[kind])]
    bad += [f"no {kind} objects found" for kind, count in seen.items() if count == 0]
    return bad, seen


CLEAN = {
    "game": "clang -O2 -ffp-contract=off -fno-delete-null-pointer-checks -ffreestanding -fno-builtin",
    "port": "clang -O3 -ffp-contract=off -fno-delete-null-pointer-checks",
}
CASES = [
    ("clean flags", "", 0),
    ("a later -ffp-contract=fast", " -ffp-contract=fast", 1),
    ("a later -ffp-contract=on", " -ffp-contract=on", 1),
    ("-ffast-math", " -ffast-math", 1),
    ("-ffast-math before a last -ffp-contract=off", " -ffast-math -ffp-contract=off", 1),
    ("a repeated -ffp-contract=off", " -ffp-contract=off", 0),
]


def failed_cases():
    failed = []
    for changed in CLEAN:
        for name, extra, wanted in CASES:
            commands = [{"output": f"rs64_{kind if kind == 'game' else 'os'}.dir/a.o",
                         "command": flags + (extra if kind == changed else "")} for kind, flags in CLEAN.items()]
            bad, _ = problems(commands, "-O2", "-O3")
            if len(bad) != wanted:
                failed.append(f"case {name} in {changed} code: {len(bad)} problems, not {wanted}")
    return failed


def main(argv):
    if len(argv) != 2 or argv[1] not in ("ON", "OFF"):
        print("usage: test_build_flags.py <build_dir> <RS64_OPTIMIZE: ON|OFF>", file=sys.stderr)
        return 2
    failed = failed_cases()
    if failed:
        print("\n".join(failed))
        return 1
    ninja = shutil.which("ninja")
    if ninja is None:
        print("SKIP: no ninja")
        return 77
    out = subprocess.run([ninja, "-C", argv[0], "-t", "compdb"], capture_output=True, text=True, check=True).stdout
    levels = ("-O2", "-O3") if argv[1] == "ON" else ("-O0", "-O0")
    bad, seen = problems(json.loads(out[out.index("["):]), *levels)
    for line in bad[:20]:
        print(line)
    if bad:
        print(f"{len(bad)} problems")
        return 1
    print(f"build_flags: ok ({seen['game']} game and {seen['port']} port objects)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
