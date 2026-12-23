import argparse
import collections
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys

from compare_png import compare, read_png

ROOT = pathlib.Path(__file__).resolve().parents[2]
SCRIPTS = ROOT / "port" / "tests" / "scripts"
NAMED = ["logo", "logo_end", "legal", "title", "bridge", "hangar", "crawl", "cutscene", "results", "credits",
         "concert", "ending"]
SCREENS = {name: ["--screen", name, "--exit-at", "screen_shown"] for name in NAMED}
SCREENS["menu"] = ["--screen", "menu", "--input", str(SCRIPTS / "to_account_select.txt"), "--exit-at", "account_select"]
SCREENS["boot_title"] = ["--exit-at", "title_screen"]
SCREENS["mission"] = ["--mission", "0", "--fixed-step", "--exit-at", "mission_frame#5"]
WORDS = re.compile(r"^gfx: widescreen words (\d+)$", re.M)
OLD_TAKES = 8
NEW_TAKES = 4
Take = collections.namedtuple("Take", "picture words error")


def capture(rs64, rom, work, screen, build, take):
    save = work / f"{screen}_{build}_{take}_save"
    shot = work / f"{screen}_{build}_{take}.png"
    shutil.rmtree(save, ignore_errors=True)
    shot.unlink(missing_ok=True)
    save.mkdir(parents=True)
    (save / "settings.ini").write_text("widescreen=off\n")
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(EGL_PLATFORM="surfaceless", RS64_GFX_STATS="1")
    run = subprocess.run([rs64, "--rom", rom, "--save-dir", str(save), "--render-size", "640x480", "--timeout", "170",
                          "--screenshot", str(shot), *SCREENS[screen]], env=env, capture_output=True, text=True,
                         errors="replace")
    shutil.rmtree(save, ignore_errors=True)
    if run.returncode != 0 or not shot.exists():
        lines = [line for line in run.stderr.splitlines() if line.strip()]
        return Take(None, None, f"exit {run.returncode}: {lines[-1] if lines else 'no message'}")
    words = WORDS.search(run.stderr)
    return Take(read_png(shot), int(words.group(1)) if words else None, None)


def problem(old, new):
    for build, takes in (("old", old), ("new", new)):
        for take in takes:
            if take.error:
                return f"NO PICTURE from {build}: {take.error}"
    if any(take.words is None for take in new):
        return "NO WORD COUNT from new: it does not print 'gfx: widescreen words'"
    words = max(take.words for take in new)
    return f"DIFFERS: {words} widescreen words at OFF" if words else None


def settled(old, new):
    return problem(old, new) is not None or all(take.picture == old[0].picture for take in old + new)


def difference(a, b):
    result = compare(a, b)
    return "another size" if result is None else f"mean {result[0]:.4f} bad {result[1]:.4f}"


def judge(old, new):
    found = problem(old, new)
    if found:
        return False, found
    known = {take.picture for take in old}
    strange = [take.picture for take in new if take.picture not in known]
    if strange:
        return False, (f"DIFFERS: {len(strange)} of {len(new)} new pictures are not among the {len(known)} "
                       f"that {len(old)} runs of the old build gave; {difference(old[0].picture, strange[0])}")
    if len(known) == 1:
        return True, "same"
    return True, f"varies, but all {len(new)} new pictures are among the {len(known)} of the old build in {len(old)} runs"


def main():
    parser = argparse.ArgumentParser(
        description="Compare the pictures of two rs64 builds at WIDESCREEN OFF. A screen passes at once when two old "
                    f"pictures and one new are equal. Otherwise there are {OLD_TAKES} old and {NEW_TAKES} new, and every "
                    "new one must equal an old one.")
    parser.add_argument("old")
    parser.add_argument("new")
    parser.add_argument("rom")
    parser.add_argument("--work", required=True, type=pathlib.Path, help="folder for the pictures, outside the repository")
    parser.add_argument("--screens", default=",".join(SCREENS), help="comma-separated: " + ", ".join(SCREENS))
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    screens = args.screens.split(",")
    unknown = [s for s in screens if s not in SCREENS]
    if unknown:
        parser.error("unknown screens: " + ", ".join(unknown))
    args.work.mkdir(parents=True, exist_ok=True)
    good = True
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:

        def start(screen, build, takes):
            rs64 = {"old": args.old, "new": args.new}[build]
            return [pool.submit(capture, rs64, args.rom, args.work, screen, build, take) for take in takes]

        first = {s: (start(s, "old", range(1, 3)), start(s, "new", range(1, 2))) for s in screens}
        for screen in screens:
            old, new = ([job.result() for job in jobs] for jobs in first[screen])
            if not settled(old, new):
                more_old = start(screen, "old", range(3, OLD_TAKES + 1))
                more_new = start(screen, "new", range(2, NEW_TAKES + 1))
                old += [job.result() for job in more_old]
                new += [job.result() for job in more_new]
            ok, text = judge(old, new)
            good = good and ok
            print(f"{screen}: {text}", flush=True)
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
