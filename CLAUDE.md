# CLAUDE.md

Native port of **Star Wars: Rogue Squadron (N64, USA 1.0)** to the AYN Thor (Android, arm64) and desktop Linux. The
game code is the C of the matching decompilation (`rogue_squadron64`), compiled with clang; port code in `port/`
stands in for libultra and the N64 hardware. This repository started as a clone of the decomp with its history, so
later decomp changes come in with `git merge`.

**This repository does not promise a matching ROM** (owner decision, 2026-12-20). Game code in `src/` and `include/`
is edited in place for the port. The original ROM is still needed, for its assets only: `rs64` reads them at run time.

`README.md` is the overview for human developers and `docs/README.md` the index of the documentation. This file has
the agent-specific rules; where it and the docs differ on environment details, this file is the one for this machine.

## Environment (Windows checkout, tools in WSL)

The checkout is `C:\Users\jeffk\projects\rogue_squadron64_port`. Read and edit files with the normal file tools.
Every build tool (cmake, ninja, clang, python3, the Android NDK) runs in WSL `Ubuntu-24.04` against
`/mnt/c/Users/jeffk/projects/rogue_squadron64_port`. From the Bash tool:

```
MSYS_NO_PATHCONV=1 wsl -d Ubuntu-24.04 bash -c "cd /mnt/c/Users/jeffk/projects/rogue_squadron64_port && <command>" < /dev/null
```

- Without `MSYS_NO_PATHCONV=1`, Git Bash rewrites `/mnt/c/...` into `C:/Program Files/Git/mnt/c/...`. Without
  `< /dev/null`, wsl can hang waiting on stdin.
- `$variables` and shell loops inside `bash -c "..."` get expanded or dropped. Keep the command literal, or put
  anything non-trivial in a script in the scratchpad and run that.
- Windows has no Python (only the Store stub). Run every `python3` in WSL.
- Run git **on the Windows side only**. Inside WSL, git fails with "dubious ownership" because `/mnt/c` is mounted
  as uid 0. Scripts that revert with `git checkout` inside WSL silently do nothing.
- `chmod`/`utime` fail on `/mnt/c`. `sed -i` prints "preserving permissions" warnings but still writes.
- Keep LF line endings: set `core.autocrlf=false` in the repository and its submodules. Git for Windows sets
  `core.autocrlf=true` system-wide, and a checkout or worktree made with it has CRLF files.

## Setup on a fresh checkout

1. Put the original ROM at the root as `rogue_squadron.z64`. Never commit it. `.gitignore` does not cover it, so
   add it to `.git/info/exclude` and check `git status` before `git add`.
2. `git submodule update --init` (`ultralib`, `tools/asm-processor`). The `.gitmodules` URLs are SSH. On a machine
   without a GitHub SSH key, set HTTPS URLs locally rather than editing `.gitmodules`.
3. Add the decomp as a remote, to merge its changes later:
   `git remote add decomp https://github.com/KramerJeff/rogue_squadron64.git`

## Game code is edited in place

- Edit `src/` and `include/` directly, then rebuild. There is no patch step and no staging copy.
- Keep each edit as small as the fix needs. Every changed line in a game file is a possible conflict when merging
  from the decomp. Prefer port-only code in `port/` when the fix does not have to be in the game file.
- Game code that writes 16- or 32-bit texture or palette data on the CPU writes PC byte order natively; the renderer
  reads N64 order, so each such store needs a game-code fix (`jfif_handling.c`, `texture_loader.c` so far).
- A new header in `port/include/` that shadows one further down the include path (`include/`, `ultralib/include`)
  needs `cmake --build build/native --clean-first`: ninja does not notice the shadowing.
- Decomp-only files (the `Makefile`, splat yaml and symbol files, the matching tools in `tools/`) stay in the tree
  untouched so merges stay clean. Do not edit them; their rules (matching, `check_func.py`,
  `OBJECT MATCH`) do not apply here. `make` is not maintained in this repository and may no longer match.

## Merging from the decomp

Do the merge on a branch, never on `master`. The remote is `decomp` (some checkouts call it `rs64`).

```
git fetch decomp
git merge --no-ff --no-commit decomp/master
git diff --cached --stat HEAD                       # what the merge really changes
sh tools/port/record_decomp_merge.sh MERGE_HEAD     # before the commit, in Git Bash
git add docs/port/decomp_merge.txt
git diff --cached --diff-filter=D --name-only HEAD -- port docs/port tools/port   # must print nothing
git commit                                          # after the tests below
```

- The decomp's `master` still holds the port. `port/`, `docs/port/`, `tools/port/`, `CLAUDE.md` and `README.md` here
  always win. If the check above prints anything (the record script also fails then), or the staged diff rolls any of
  them back, stop and ask the owner: if the decomp deletes them, git removes the files this repository never changed
  without a conflict.
- The documentation is laid out differently here (owner decision, 2026-12-23). Game docs the decomp keeps in
  `docs/<topic>/` and `docs/matching/reports/` live in `docs/game/<topic>/` and `docs/game/source_files/`; move what
  a merge adds at the old paths. The decomp's process docs (`docs/HISTORY.md`, `docs/ROADMAP.md`, `docs/matching/*.md`,
  `docs/mips_to_c/`, `docs/code_audit/`, `docs/superpowers/`) are deleted here and stay deleted; carry a new open
  item from `docs/code_audit/ISSUES.md` into `docs/ISSUES.md`. Details are in `docs/port/decomp_merge.md`.
- `git log --stat HEAD..decomp/master` shows no files for merge commits; trust the staged diff.
- Conflicts can arise in any file both sides changed: the game files under `src/` and `include/`, and the port's own
  folders. In game files keep the port's change on top of the decomp's new code.
- CTest `decomp_renames` reads `docs/port/decomp_merge.txt` (no git, no remote) and fails if a file the decomp
  renamed is still at its old path or missing at its new one, or `src/` or `include/` code still uses a renamed
  `symbol_files/` name. It also fails when `symbol_files/` differs from what was recorded. It cannot see a skipped
  record step after a merge that only renames files, or renames of struct fields, types, locals and names that are not
  in `symbol_files/`.
- Then build, run the unit tests and the boot tests, and list them in the report.

## Native build and tests

```
CC=clang cmake -S port -B build/native -G Ninja && cmake --build build/native
ctest --test-dir build/native               # object count, undefined-symbol list, port and game tests
python3 tools/port/undefined_symbols.py build/native   # regenerate docs/port/undefined_symbols.md
```

- The build compiles every `src/**/*.c` with clang and `-DTARGET_NATIVE` into the `rs64_game` object library, and
  links `build/native/rs64`. Game tests (`port/tests/test_game_*.c`) compile or `#include` the game files from `src/`.
- The game code builds at `-O2` and the port at `-O3`, both with `-ffp-contract=off
  -fno-delete-null-pointer-checks`; configure with `-DRS64_OPTIMIZE=OFF` for an `-O0` build to debug. Game code keeps
  `-ffreestanding`; port code is built without it.
- Which native tests to run (owner decision, 2026-12-17). Every test carries one CTest label: `unit` (under about
  2 s; the set runs in about 16 s), `slow` (long difftests and audio replays), `boot` (boot, title, audio, golden)
  or `menus` (scripted menu runs); `test_labels` fails on a test without exactly one. The test helpers label `unit`
  by default; a raw `add_test` needs its own label.
- After a small fix (one game file, or one port module with its own unit tests), run
  `ctest --test-dir build/native -L unit -j12` plus the boot or menu test nearest the change (`-R menus_bridge`).
  An agent ending a task or a fix runs the unit tests, the boot, menu or golden tests nearest every part it changed,
  and `cmake --build build/android`, and lists them in its report. The orchestrating session runs the full
  `ctest --test-dir build/native -j12` and `cmake --build build/android` once, before every commit (owner decision,
  2026-12-19: one full run per commit, not two). A failure seen only under `-j` is a bug, not a flaky test. To
  confirm a fix for an intermittent failure, repeat only the failing tests several rounds under load, then the one
  full run. Every port plan and agent brief cites this rule.
- Keep `build/native` on the Linux disk: make it a link to a folder there (`docs/port/testing.md`). Game tests draw one
  frame in ten (`RS64_DRAW_EVERY`); a test that depends on every drawn frame goes on the `EVERY_FRAME` list.
- The difftests (`difftest_*`, `test_recomp_fr`) compare native game functions with the original code recompiled
  from the matching build's `build/tyler.elf` and `build/tyler.z64`, and skip without them. Build those two files in
  a decomp checkout and copy them to `build/`.
- To prove a change leaves game code alone, keep a copy of `build/native/CMakeFiles/rs64_game.dir` from before and
  run `python3 tools/port/compare_game_objects.py <before> build/native/CMakeFiles/rs64_game.dir`: it disassembles
  each game object on both sides and fails on any difference.

## Running the game

The build links `build/native/rs64`, which boots the game from the ROM:
`build/native/rs64 --rom rogue_squadron.z64 --exit-at save_loaded` (milestones `main_loop`, `first_frame`,
`save_loaded`, `title_screen` once the title has faded in; `--timeout N` dumps the threads and exits 4). It opens
an SDL window when there is a display (`--window` insists, `--headless` never opens one) and draws each frame with
OpenGL ES 3. `--screenshot out.png` writes the last frame off screen through EGL when the run exits (exit 77 if
there is no EGL). Desktop builds only: `--mission <level>` (decimal 0-18 or 20, with `--craft <0-8>`, `--cutscene`
and up to four `--cheat <code>`) boots straight into a level after the save loads, and CTest `level_load_<nn>` runs
one to mission frame 60. With a display, desktop builds also open a second window for the Thor's bottom screen
(radar, objectives, shields, lives, weapon); `--one-screen` keeps one window and the N64 HUD, and
`--screenshot-bottom out.png` writes the 1240x1080 bottom screen at exit, also with `--headless` (CTest
`golden_bottom`: level 0, mission frame 300).

- `RS64_GFX_STATS=1` prints per-task command counts and, at exit, every opcode with `handled yes|no`.
  `RS64_OS_TRACE=1` prints every thread switch. A crash prints the signal, address, pc and a backtrace; resolve
  frames with `addr2line -f -i -e build/native/rs64`.
- The renderer is `port/src/gfx/` (the Factor 5 microcode in C; command formats are in `docs/port/f5_microcode.md`)
  and `port/src/gles/`.
- CTests that boot the game need `rogue_squadron.z64` at the root and skip without it. Each fix the boot needed is
  listed in `docs/port/boot_fixes.md`; add new ones there. Rulings go in `docs/port/decisions.md`. Guesses no screen
  has confirmed yet are in `docs/ISSUES.md` ("Port: open guesses"); add one whenever a ruling rests on a guess.

## Golden images

`python3 tools/port/golden.py check build/native/rs64 rogue_squadron.z64 title_screen` writes
`build/golden/title_screen.new.png` and compares it with `build/golden/title_screen.png`;
`golden.py accept title_screen` makes the new image the reference. Accept only after comparing it by eye with a
real N64 capture. `build/golden/` is ignored: never commit game screenshots. CTest `golden_title` runs the check;
`golden_demo` does the same for demo 0's mission frame 300 (`golden.py check ... demo`), `golden_mission` for level
0's frame 300 after the scripted launch and `golden_results` for its results screen, both with `--fixed-step`
(mission frames take 1/30 s each, desktop only). A missing reference exits 77 and skips.

## Android and the Thor

An arm64 Android build uses the Linux NDK in WSL (`~/android/android-ndk-r30`):
`cmake -S port -B build/android -G Ninja -DCMAKE_TOOLCHAIN_FILE=$HOME/android/android-ndk-r30/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-33 && cmake --build build/android`.
Its `rs64` and test programs run on the device from `/data/local/tmp` through the Windows `adb`
(`%LOCALAPPDATA%\Android\Sdk\platform-tools\adb.exe`).

On the Thor, push `rs64` and the ROM to `/data/local/tmp/rs64`, run
`./rs64 --rom rogue_squadron.z64 --save-dir save --exit-at title_screen --render-size 320x240 --screenshot title.png --timeout 120`,
pull `title.png` to `build/golden/thor_title_screen.png` and compare it with
`python3 tools/port/compare_png.py build/golden/title_screen.png build/golden/thor_title_screen.png --max-bad 0.02`
(2%: the Thor's driver rounds texel ties in the stretched photo the other way from Mesa). `rs64` exports no
symbols (`port/rs64.map`); with them exported, the Adreno shader compiler crashed. Wireless `adb` needs the device's
current pairing port each session (`adb connect <ip>:<port>`). The app is described in `docs/port/thor_app.md`.

## Layout

- `src/<segment>/<name>.c`: game code. Segments are `main`, `zlib`, `menu_overlay`, `mission_overlay` and
  `cinematic_overlay`. Each overlay's data and bss go in their own sections natively
  (`port/src/overlay_sections/<overlay>.h`, forced in by `port/CMakeLists.txt`).
- `include/<segment>/<file>.h`: per-file prototypes. Game-wide types and globals are in `include/*.h`.
- `port/src/`: the port (libultra stand-ins in `os/`, renderer in `gfx/` and `gles/`, audio in `audio/`, the bottom
  screen in `bottom/`, asset converters in `assets/`, Android glue in `android/`, debug-only audio capture and PNG
  reader in `debug/`). `port/include/`: headers that
  come before `include/` on the include path (`rs64_native.h`, fixed-width `PR/ultratypes.h`, `fp_asm_helpers.h`).
  Every game object and game test gets `rs64_game_prelude.h` through `-include` (`stddef.h`, `stdint.h`,
  `rs64_native.h`, `fp_asm_helpers.h`), so game files do not include those themselves (CTest `game_prelude_only`).
- `port/tests/`: CTest programs, CMake test scripts and input scripts (`scripts/`). `port/android/`: the app.
- `tools/port/`: build and test tools for the port.
- `docs/`: four parts that do not overlap (`docs/README.md`). `docs/port/` is the port only: building, running,
  testing, architecture, rulings. `docs/game/` is the original game only: file formats, systems and notes per source
  file; check it before guessing a struct layout. `docs/ISSUES.md` holds every bug, fault and open guess, in the port
  and in the original game code: add a fault there when you find one and remove it in the commit that fixes it.
  `docs/PLANS.md` holds every planned feature and idea, one titled section each. Do not start new files for bugs or
  plans, and do not add plan or spec files to the repository.

## Coordination and git

- Scratch files and helper scripts go in the session scratchpad (or `~/rs64_work/` in WSL), never in the repo.
- Default branch is `master`. Work on a branch; push or open a PR only when asked.
- Before committing, run the tests the test-tier rule above names for the change.
