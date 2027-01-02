import os
import subprocess
import sys

rs64 = sys.argv[1]
missing_rom = "/nonexistent/rogue_squadron.z64"
failures = 0


def run(args):
    return subprocess.run([rs64] + args, capture_output=True, text=True, timeout=60)


def rejected(label, args):
    global failures
    r = run(["--rom", missing_rom] + args)
    if r.returncode != 1 or "usage:" not in r.stderr:
        print(f"{label}: exit {r.returncode}: {r.stderr}")
        failures += 1


for name, value in [("RS64_CLOCK_SPEED", v) for v in ("0", "17", "x", "")] + [("RS64_DRAW_EVERY", v) for v in ("0", "1001", "x", "")]:
    r = subprocess.run([rs64, "--rom", missing_rom], capture_output=True, text=True, timeout=60,
                       env={**os.environ, name: value})
    if r.returncode != 1 or f"{name} must be" not in r.stderr:
        print(f"{name}={value!r}: exit {r.returncode}: {r.stderr}")
        failures += 1

help_text = run(["--help"]).stdout
for flag in ("--mission <level>", "--craft <0-8>", "--cutscene", "--cheat <code>", "--one-screen",
             "--screenshot-bottom <file.png>", "--screen <name>", "--paint-bars"):
    if flag not in help_text:
        print(f"usage lacks {flag}: {help_text}")
        failures += 1

rejected("--mission with --demo", ["--mission", "0", "--demo", "0"])
rejected("--demo with --mission", ["--demo", "0", "--mission", "0"])
for level in ("19", "21", "-1", "x", "", "0x14"):
    rejected(f"--mission {level!r}", ["--mission", level])
rejected("--one-screen with --screenshot-bottom", ["--one-screen", "--screenshot-bottom", "b.png"])
rejected("--headless with --screenshot", ["--headless", "--screenshot", "t.png"])
rejected("--craft 9", ["--mission", "0", "--craft", "9"])
rejected("--craft without --mission", ["--craft", "2"])
rejected("--cutscene without --mission", ["--cutscene"])
rejected("a 7-character cheat", ["--cheat", "HALIFAX"])
rejected("a fifth cheat", ["--cheat", "AAAAAAAA", "--cheat", "BBBBBBBB", "--cheat", "CCCCCCCC", "--cheat", "DDDDDDDD",
                           "--cheat", "EEEEEEEE"])

rejected("an unknown --screen", ["--screen", "nowhere"])
rejected("--screen without a name", ["--screen"])
rejected("--screen with --mission", ["--screen", "credits", "--mission", "0"])
rejected("--demo with --screen", ["--demo", "0", "--screen", "credits"])

r = run(["--rom", missing_rom, "--paint-bars", "--screen", "credits"])
if r.returncode != 2 or "usage:" in r.stderr:
    print(f"valid screen flags: exit {r.returncode}: {r.stderr}")
    failures += 1

r = run(["--rom", missing_rom, "--headless", "--screenshot-bottom", "b.png"])
if r.returncode != 2 or "usage:" in r.stderr:
    print(f"--headless with --screenshot-bottom: exit {r.returncode}: {r.stderr}")
    failures += 1

r = run(["--rom", missing_rom, "--mission", "0", "--craft", "2", "--cutscene", "--cheat", "AAAAAAAA"])
if r.returncode != 2 or "usage:" in r.stderr:
    print(f"valid mission flags: exit {r.returncode}: {r.stderr}")
    failures += 1

sys.exit(1 if failures else 0)
