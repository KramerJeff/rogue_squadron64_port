# Testing the port

The tests, which ones to run when, input scripts, golden images and the tools in `tools/port/`. Tests are registered
in `port/CMakeLists.txt` and `port/tests/CMakeLists.txt`; the helpers are in `port/tests/rs64_tests.cmake`.

## Running the tests

```sh
ctest --test-dir build/native -j12            # everything, one job per CPU thread
ctest --test-dir build/native -L unit -j12    # the fast set, about 16 s
ctest --test-dir build/native -R menus_bridge # one test by name
```

Tests that boot the game need `rogue_squadron.z64` at the repository root (or its path in `RS64_ROM`) and skip
without it. Tests that draw need an EGL display and skip without one.

In WSL, keep the build on the Linux disk. Thousands of small files go through the slow Windows mount otherwise. Make
`build/native` a link before the first configure (rename an older folder first), and every command stays the same:

```sh
mkdir -p ~/rs64_build/native && ln -s ~/rs64_build/native build/native
```

Each worktree needs a folder of its own there.

## Labels

Every test carries exactly one CTest label. CTest `test_labels` fails on a test with none or with two. The test
helpers label `unit` by default; a raw `add_test` needs its own label.

| Label | What it holds |
|---|---|
| `unit` | Tests under about 2 s each. The set runs in about 16 s |
| `slow` | Long difftests, audio replays, the slow scheduler cases |
| `boot` | Tests that boot the game: boot, title, audio, golden images, level loads, widescreen pictures |
| `menus` | Scripted runs through the menus and into missions |

## Which tests to run

Owner decisions of 2026-12-17 and 2026-12-19. Every port plan and agent brief cites this rule.

- **After a small fix** (one game file, or one port module with its own unit tests): the unit tests, plus the boot
  or menu test nearest the change.

  ```sh
  ctest --test-dir build/native -L unit -j12
  ctest --test-dir build/native -R menus_bridge
  ```

- **An agent ending a task or a fix**: the unit tests, the boot, menu or golden tests nearest every part it changed,
  and `cmake --build build/android`. It lists them in its report.
- **Before every commit**: the orchestrating session runs the full `ctest --test-dir build/native -j12` and
  `cmake --build build/android`, once. One full run per commit, not two.
- A failure seen only under `-j` is a bug, not a flaky test. To confirm a fix for an intermittent failure, repeat
  only the failing tests for several rounds under load, then do the one full run.
- New behaviour is written test first: the test is seen failing before the code exists.

## The fast clock

`RS64_CLOCK_SPEED=<1-16>` (desktop only) makes video, audio and game time in `rs64` run that many times faster than
the real clock. The hang watchdog and `--timeout` stay on the real clock, and a window drops display pacing.

Every test labelled `boot` or `menus` runs at 8, and the long ones with `--fixed-step` listed as `FASTEST` at 16: their
mission frames do not depend on the speed. `rs64_speed_up_game_tests`, called at the end of both `CMakeLists.txt`
files, sets it, so a new game test gets it with no extra work. Tests that need normal speed are listed there as
`REAL_TIME`:

- Tests about real time: `title_rate`, `boot_pause`, `boot_audio` and `mission_app_pause`. `frame_rate_parity` is
  `slow` and sets the clock itself: two runs at 8 and one in real time.
- Tests that need the same bottom screen from two runs, or a run and a saved picture, during a flight: `bottom_medals`,
  `bottom_page_state_*` and `golden_bottom`. The bottom screen shows the newest flight data when it is drawn, not that of
  a fixed frame. Put a new test of this kind on the list.

`golden_mission` and `golden_demo` run at 8 and skip for want of a reference. If one gets a reference, put it on the
list first. To run a game test at normal speed by hand, start `rs64` without the variable.

## Frames that are not drawn

`RS64_DRAW_EVERY=<1-1000>` (desktop only) draws one frame in that many, and every frame once the run is about to end,
so the picture a test saves is a full one. The game still runs every frame and works out its display list; only the
GPU's work is left out. With software rendering that is most of a picture test's time.

`rs64_speed_up_game_tests` sets it to 10 for every `boot` and `menus` test not listed as `EVERY_FRAME`:

- Tests that count, time or record frames: `film`, `shaders_warm`, `boot_run_log`, `mission_perf_log`,
  `extra_triangles` and `debug_logs`.
- `look_sky_*`: the new sky is made piece by piece over many drawn frames, so with frames left out it is not finished.
- `static_models_*`, `golden_*`, and `model_viewer_*`, which answers on a drawn frame.
- `level_load_*`, so one run of every level still draws every frame.

Put a new test that depends on earlier drawn frames on the list. One test should hold one comparison: several game runs
in a row in one test cannot run side by side.

## Kinds of test

### Port unit tests (`port/tests/test_*.c`)

Registered with `rs64_add_test(<name> [sources under port/src])`. Each compiles its own copy of the port files it
tests and runs on data built in the test, never on ROM data. They cover the OS layer (`test_os_*`, `test_vi_*`,
`test_eeprom_atomic`), the interpreter command by command (`test_gfx_*`), the GL backend by drawing off screen and
checking pixels (`test_gles_*`), the asset converters (`test_asset_*`), audio (`test_audio_*`, `test_musyx_cpu_mix`),
input (`test_input_*`), settings, profiles, controls and the drawer (`test_overlay_gl` writes a `drawer_*.png` of each page), the presenter and the bottom screen (`test_present*`,
`test_bottom_*`). `port/tests/rs64_test.h` is the small harness; each program ends with `<name>: ok (<n> checks)`.

Options of `rs64_add_test`: `DEFS`, `LIBS`, `GL` (links the GL backend; exit 77 skips), `SANITIZE <kinds>` (desktop
only), `LABEL`, `ARGS`, `MAIN`, `DEPENDS`, `PROPERTIES`, `NO_TEST`. `rs64_add_run` registers any other command, and
`rs64_add_rom_test` a CMake script that boots `rs64`. An unknown word or a missing value stops the configure.

### Game tests (`port/tests/test_game_*.c`, desktop only)

Registered with `rs64_add_game_test` in `port/CMakeLists.txt`. Each compiles or `#include`s game files from `src/`
with the game's own flags and checks the fields and behaviour the port depends on: struct views, byte order at read
sites, widescreen placement. `tools/port/gen_stubs.py --test` writes stubs for whatever the game file calls that the
test does not supply. Some are built with a sanitizer (address, thread or float-cast-overflow).

### Build and tool checks

| Test | Checks |
|---|---|
| `native_object_count` | Every `src/**/*.c` is in the build |
| `game_prelude_only` | Game files do not include the prelude's headers themselves |
| `layout_check_cases` | The layout check macros refuse a moved or resized field ([layout checks](architecture.md#compiling-the-game-code-natively)) |
| `build_flags` | Objects were built at the right optimisation level with the main flags |
| `undefined_symbols_current` | [`undefined_symbols.md`](undefined_symbols.md) is up to date |
| `undefined_symbols_no_hand_asm` | No hand-written assembly routine is still missing |
| `rs64_exports_nothing`, `librs64_exports_only_entry_points` | What the binaries export |
| `android_flags` | Android builds only: of the test options, `rs64` has just `--mission` and `--fixed-step`, and `librs64.so` has none |
| `shipped_objects_no_debug_code`, `librs64_no_debug_code` | No debug-only code in what ships |
| `decomp_renames` | Decomp renames were followed (see [`decomp_merge.md`](decomp_merge.md)) |
| `rom_store_java`, `relaunch_rule_java` | The app's Java unit tests (skip without a JDK) |
| `apk_contents` | The built APK: only the two libraries, no internet permission, no ROM bytes (skips without an APK) |
| `rs64_rejects_bad_rom`, `rs64_rejects_mission_demo` | Bad input is refused |
| `*_tool`, `test_recomp_funcs`, `test_rsp_replay`, `*_cases` | The tools' and test scripts' own tests |

### Difftests (`difftest_*`, `test_recomp_fr`)

They run a native routine and the original MIPS code on the same inputs and compare the results. The original code
is recompiled by N64Recomp from the matching build. They cover the hand-written routines: vector maths, pitch, the
MusyX voice and frame code, the ADPCM decoder, GSM, the spline, CPU lighting, `__sinf` and `__cosf`, `floatToInt`,
`__udivdi3` and `decrypt_ns_hmt`.

They are local only and skip unless all of these are present: `build/tyler.elf` and `build/tyler.z64` (build them in
a decomp checkout and copy them to `build/`), N64Recomp (CMake option `RS64_N64RECOMP`), and `mips-linux-gnu-nm` and
`mips-linux-gnu-objdump`. Undefined or out-of-range inputs are plain unit checks, not difftests.

### Audio replay (`audio_replay`, `test_rsp_replay`)

Recorded audio tasks are run through the original audio microcode (recompiled locally into `build/rsp_replay/` by
`tools/port/rsp_replay.py`) and through the C mixer, and the output is compared byte for byte. Captures come from
`RS64_AUDIO_CAPTURE`. Both skip without the local replay.

### Boot tests

They run `rs64` with the ROM and check its output. All fail on `unimplemented:`, a crash or a timeout.

| Test | What it does |
|---|---|
| `boot_title` | Boots headless to `title_screen`; fails on any opcode `handled no`, silent audio or a list at the command limit |
| `boot_gfx_tasks`, `boot_audio`, `boot_audio_capture` | Graphics tasks reach the renderer; the WAV dump is audible; capture works (it writes to `TMPDIR` or `/tmp`: on a busy `/mnt/c` the writes hold up the game until it times out) |
| `boot_audio_slow` | The boot reaches the title with every audio task held back 12 ms |
| `boot_demo_repeat`, `mission_fixed_repeat` | The demo, and a fixed-step mission, reach the same frame with the same craft position twice |
| `boot_pause`, `mission_app_pause` | Pause and resume, in the menus and in a mission. `boot_pause` counts retraces, which a busy computer does not slow down |
| `boot_run_log`, `settings_startup`, `title_rate` | The run log; settings at start-up; the title's frame rate |
| `level_load_<nn>` | One per level (`00` to `14` hex, without `13`): `--mission <level>` to mission frame 60, with a screenshot in `build/golden/` |
| `level_load_falcon`, `_tie`, `_naboo`, `_naboo_nokey`, `_naboo_wrongkey`, `level_load_then_menu` | Other crafts, the Naboo Starfighter's key, and back to the title |
| `mission_same_picture` | Three runs of demo 4 at two clock speeds write the same picture |
| `mission_cutscene_level_5`, `_13`, `_17`, `mission_bombs`, `mission_devastator_falls` | Chained cutscene cameras look at their targets; a Y-wing's bombs hurt an AT-AT; a World Devastator falls and the level is won |
| `mission_cutscene_mos_eisley`, `mission_slow_same`, `mission_draw_distance_*`, `mission_draw_limits` | A mission cutscene; state does not depend on speed; draw distance changes only the picture |
| `wide_<screen>_169`, `wide_<screen>_fill` | Each screen at 16:9 and Fill: where the black bars may be (`tools/port/check_bars.py`) |
| `wide_horizon_169`, `wide_horizon_fill` | A rolled view on level 3 leaves no black beside the horizon |
| `wide_swipe`, `wide_flight`, `wide_pause` | The end-of-level swipe, the HUD's place and the pause dimming in widescreen |
| `extra_triangles` | `RS64_EXTRA_TRIANGLES=10000` adds 30,000 vertices to a mission frame, and none before the mission |
| `static_models_*` | With `RS64_STATIC_MODELS=1` level 0, a destroyed fuel tank in demo 0 and level 3 look as they do without it: at most 0.1% of pixels differ. The game gives one of two pictures at these frames, so it tries up to four pairs |
| `shaders_warm` | No shader is built once level 0 runs, at N64 and at REMASTER |
| `mission_perf_log` | The PERFORMANCE LOG setting: no file when OFF, a readable one when ON |
| `menus_controller_settings` | Controller settings opens, turns through all four layouts and closes |
| `menus_options_pages` | Biographies, Elite Rogues, Passcodes, Game settings and Sound settings open and close |
| `menus_enhancements`, `mission_enhancements` | The ENHANCEMENTS rows of Options and of the pause menu open the settings drawer |
| `look_n64_same_picture`, `texture_filter`, `debug_logs` | The N64 preset is the plain picture; the SHARP filter; the debug logs |
| `held_crawl`, `held_cutscene`, `held_logo_end` | A scene held by `--screen` is the same picture a second later |
| `look_grading_*` | Colour grading alone changes the scene of levels 0 to 18 and 20, not the HUD, the title screen or a paused picture twice |
| `look_glow` | GLOW at SOFT lights part of level 5's picture, STRONG more, and the radar keeps its colours |
| `look_land` | TERRAIN at DETAIL changes the ground on level 0, and the sky and the radar keep their colours |
| `look_sun` | SUN SHADOWS at CRAFT gives the speeder on level 18 a sun shadow and removes its flat one, ALL adds more, and the radar keeps its colours |
| `look_sky_*` | SKY at REAL changes level 1's sky and leaves its radar alone, changes nothing on level 0, and its clock runs in flight |
| `look_lamps` | LAMP LIGHT changes the shuttle beside a lamp on level 5, and little else |
| `look_hills` | HILL SHADOWS alone darkens part of the ground on level 1, brightens nothing, and leaves the sky and the radar alone |
| `look_trench` | FILM TRENCH changes most of level 17, its shadows are black, and the radar keeps its colours |
| `look_buildings` | NEW BUILDINGS changes the houses in view on level 16, and little else |
| `look_buildings_night` | The same for the city in view at the start of level 3 |
| `look_buildings_sky` | The same for the platforms and balloons in view at the start of level 10 |
| `look_buildings_dusk` | The same for the city in view at the start of level 4 |
| `look_ships`, `look_ships_wingmen`, `look_ships_lava`, `look_ships_walkers` | NEW SHIPS changes the ships in view on levels 0, 12, 13 and 20, and little else |
| `backdrop_pack_title`, `backdrop_pack_original` | Backdrops from an HD pack, at WIDE and ORIGINAL |
| `bottom_logo`, `bottom_medals`, `bottom_page_state_*`, `bottom_exit`, `bottom_exit_quit` | The bottom screen's logo, medal page, switching between its three pages and behaviour as a level ends |
| `bottom_placement` | The bottom screen with every HUD item at BOTTOM, TOP and BOTH |
| `golden_*` | Golden images (below) |

### Windows tests (`port/tests/windows.cmake`)

`ctest --test-dir build/windows` runs the `.exe` files on Windows. Unit tests: `test_windows_posix`,
`test_windows_memory`, `test_overlay_state`, `test_host_clock`, `test_windows_input` (a virtual gamepad) and
`test_audio_sink_sdl`. Boot tests, which need the ROM: `windows_boot_title` and `windows_boot_mission` run headless;
`windows_window_title` opens both windows with sound and takes their pictures, and is only added when ANGLE's DLLs are
in the build folder. The other tests are not built for Windows.

### Menu tests (label `menus`)

Scripted input through the real menus: `menus_bridge`, `menus_back`, `menus_passcode_letter`, `menus_mission_start`,
`menus_hangar_naboo`, `mission_demo_complete`, `mission_fly`, `mission_roundtrip`, `mission_game_over`,
`mission_results`, and the wipe tests `backdrop_pack_wipe` and `backdrop_pack_wipe_original`. Three game tests read
the saves these runs leave (`test_game_save_readback`, `test_game_pause_save`, `test_game_results_save`), so they
carry the `menus` label too. No save data is committed: tests build their saves at run time under `build/`.

`mission_fly` runs with `--fixed-step`, so its flight is the same however busy the computer is. Of the flights from the
menus, `mission_results` (600 mission frames) and `mission_game_over` (dives into the ground) still steer with a frame
time that varies.

`frame_rate_parity` (label `slow`) checks that a mission takes the same time and gives the same results at 30 and 60. It
compares a `--fixed-step` run at 30 with one at 60 and with a real-time run at 60. A real-time run at 30 is no use here: it
counts frames, so on a busy computer its mission lasts longer.

### On Android

`cmake --build build/android` builds the port's unit tests for arm64; they can be pushed to `/data/local/tmp` and run
through `adb`. The game tests, input scripts and mission tests are desktop only.

## Input scripts

`--input <file>` (desktop only) replaces the live pad. Scripts live in `port/tests/scripts/`. Presses are keyed to
milestones, not to time, because load times differ between machines. Scripts bypass the controls remap, so tests do
not depend on settings.

| Line | Meaning |
|---|---|
| `wait <milestone>` | Do nothing until the milestone is printed. An unknown name fails when the script loads |
| `idle <n>` | Send a neutral pad for `n` controller reads |
| `press <buttons> [n]` | Hold the buttons for `n` reads (default 3), then release for 3 |
| `stick <x> <y> <n>` | Hold the stick at x, y (each -128 to 127) for `n` reads |
| `stick <x> <y> until <milestone>` | Hold the stick until the milestone is printed |
| `pad <buttons> <x> <y> <n>` | Hold buttons (`-` for none) and the stick together for `n` reads; `--save-input` writes these |
| `page` | Press the bottom-page button |
| `# ...` | Comment |

Buttons: `A B Z R L START CU CD CL CR DU DD DL DR`.

A mistake fails at load with `line N:` and the reason. A script still waiting when `--timeout` runs out prints
`input: still waiting for <milestone> (line N)`. Between screens use `wait`, not `idle`: presses during fades are
lost.

| Script | Route |
|---|---|
| `to_account_select.txt`, `to_bridge.txt`, `to_mission.txt`, `to_results.txt` | From the title to that point, on a fresh save |
| `back_to_menu.txt`, `passcode_letter.txt` | Menu navigation |
| `fly_level0.txt`, `complete_level0.txt`, `game_over.txt`, `pause_quit.txt` | Level 0 from the menus: fly, finish, lose, quit from pause |
| `demo_complete.txt` | Wait through an attract demo |
| `pause.txt`, `pause_abort.txt` | In a mission: open the pause menu; abort from it |
| `drop_bombs.txt` | In a mission: fire the secondary weapon four times, for `mission_bombs` |
| `fire.txt`, `turn.txt` | In a mission: fire and steer, for state comparisons; `turn.txt` also for `wide_horizon_*` |
| `bottom_page*.txt` | In a mission: switch the bottom page, alone or with firing, pause and back |

## Golden images

A golden image is a screenshot compared with a reference kept on your machine.

```sh
python3 tools/port/golden.py check build/native/rs64 rogue_squadron.z64 title_screen
python3 tools/port/golden.py accept title_screen
```

`check` writes `build/golden/<name>.new.png` and compares it with `build/golden/<name>.png`. `accept` makes the new
image the reference.

| CTest | `golden.py` name | Picture |
|---|---|---|
| `golden_title` | `title_screen` | The title screen |
| `golden_demo` | `demo` | Demo 0 at mission frame 300 |
| `golden_mission` | `mission` | Level 0 at mission frame 300, reached through the menus with `--fixed-step` |
| `golden_results` | `results` | Level 0's results screen |
| `golden_bottom` | `bottom` | The bottom screen of level 0 at mission frame 300 |

Rules:

- Accept a reference only after comparing it by eye with a real N64 capture of the same frame. Only the owner
  accepts.
- `build/golden/` is ignored by git. Never commit game screenshots.
- A missing reference exits 77 and the test skips.
- `golden_mission` and `golden_demo` run with no bottom screen and keep the N64's HUD; `golden_bottom` covers the
  items that moved.
- Off-screen runs draw at 320x240, so every golden image is at N64 size.

`tools/port/compare_png.py` passes when the mean channel difference is at most 2.0 and at most 1% of pixels differ
by more than 16 (`--max-mean`, `--max-bad`).

## Proving a change leaves game code alone

Keep a copy of `build/native/CMakeFiles/rs64_game.dir` from before the change, rebuild, then:

```sh
python3 tools/port/compare_game_objects.py <before> build/native/CMakeFiles/rs64_game.dir
```

It disassembles each game object on both sides and fails on any difference.

To show that a change leaves the game's behaviour alone, run both builds with `--fixed-step` and
`RS64_MISSION_STATE=<file>` and compare the files with `cmp` (see [`running.md`](running.md)).

## Tools in `tools/port/`

Each `test_<tool>.py` beside a tool is that tool's own test and runs under CTest.

| Tool | What it does |
|---|---|
| `golden.py` | Golden image check and accept (above) |
| `compare_png.py` | Compare two PNGs within limits; `--describe` prints one image's size and colour count |
| `compare_wav.py` | Check a WAV is audible, or compare it with a reference |
| `check_bars.py` | Measure the black bars at the edges of a screenshot |
| `compare_off.py` | Show that two builds draw the same pictures with widescreen off |
| `compare_game_objects.py` | Compare the game objects of two builds by disassembly (above) |
| `compare_check_counts.py` | Compare per-test check counts between two `ctest --output-junit` files, so a change cannot quietly drop checks |
| `compare_trees.py` | Compare the `src/` and `include/` trees of two roots; left from the move away from patch files |
| `gen_stubs.py` | Build step: stubs for missing functions and definitions for `port/src/data_symbols.tsv` |
| `gen_milestones.py` | Build step: the list of milestone names, from the source |
| `gen_data_symbols.py` | Build `data_symbols.tsv` rows from the matching build's ELF |
| `sky_tuner/` | Make and check a new sky for a level: [`sky_tuner.md`](sky_tuner.md) |
| `model_viewer/` | Look at everything redrawn in the game and mark changes (`model_viewer.cmd` at the root opens it): [`model_viewer.md`](model_viewer.md) |
| `undefined_symbols.py` | Regenerate or check [`undefined_symbols.md`](undefined_symbols.md): `python3 tools/port/undefined_symbols.py build/native` |
| `recomp_funcs.py` | Recompile named functions of the matching build with N64Recomp, for the difftests |
| `rsp_replay.py` | Build the local replay of the original audio microcode |
| `perf_report.py` | Compare `RS64_PERF` logs: `perf_report.py label=log [label=log ...]` |
| `performance_table.py` | Turn a PERFORMANCE LOG file into a table, a column for each level and settings: `performance_table.py [--activity flying] [--min-seconds 5] performance.log` |
| `decomp_renames.py` | The `decomp_renames` check (see [`decomp_merge.md`](decomp_merge.md)) |
| `record_decomp_merge.sh` | Record a decomp merge in `decomp_merge.txt` |
| `fetch_sdl2.sh` | Fetch SDL2's source for the Android app |
| `test_apk.py`, `test_build_flags.py` | The `apk_contents` and `build_flags` checks |

`tools/build_hd_pack.py` (outside `tools/port/`) builds HD texture packs; see [`hd_pack.md`](hd_pack.md).

## Device checks

Some things only the Thor can show. The steps for each owner check are in [`thor_app.md`](thor_app.md); the checks
still owed are listed in [`../ISSUES.md`](../ISSUES.md).
