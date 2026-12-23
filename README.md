# Star Wars: Rogue Squadron (N64): native port

A native port of **Star Wars: Rogue Squadron** for the Nintendo 64 (USA, version 1.0) to the AYN Thor (Android,
arm64, two screens) and desktop Linux. The game code is the C of the
[matching decompilation](https://github.com/KramerJeff/rogue_squadron64), compiled with clang; code in `port/`
stands in for libultra and the N64 hardware, and draws with OpenGL ES 3.

This repository started as a clone of the decomp with its history. Game code in `src/` and `include/` is edited in
place for the port, so **this repository does not promise a matching ROM**: the decomp does that. Later decomp
changes come in with `git merge` (see [Merging from the decomp](#merging-from-the-decomp)).

This repository contains no game code or assets from the ROM. You need your own legally obtained copy of the game;
`rs64` reads its assets from the ROM at run time.

---

## Contents

- [Getting started](#getting-started)
- [Running the game](#running-the-game)
- [Tests](#tests)
- [Android and the Thor](#android-and-the-thor)
- [Editing game code](#editing-game-code)
- [Merging from the decomp](#merging-from-the-decomp)
- [Repository layout](#repository-layout)
- [Code architecture of the game](#code-architecture-of-the-game)
- [Documentation index](#documentation-index)
- [Notes on zlib](#notes-on-zlib)
- [History and acknowledgements](#history-and-acknowledgements)

---

## Getting started

The build runs on Linux, or WSL on Windows. The commands below assume Ubuntu 24.04.

### Requirements

```sh
sudo apt install clang cmake ninja-build python3 libsdl2-dev libegl-dev libgles-dev
```

SDL2 is optional: without it `rs64` runs headless only. The Android build also needs the Android NDK r30 (see
[Android and the Thor](#android-and-the-thor)).

### Setup

1. Clone with submodules (`ultralib`, `tools/asm-processor`):
   ```sh
   git clone --recursive https://github.com/KramerJeff/rogue_squadron64_port.git
   # or, in an existing clone:
   git submodule update --init
   ```
   `.gitmodules` uses SSH URLs. Without a GitHub SSH key, point them at HTTPS in your local config
   (`git config submodule.ultralib.url https://github.com/decompals/ultralib.git`, and the same for
   `tools/asm-processor`) rather than editing `.gitmodules`.
2. Copy your ROM to the repository root as **`rogue_squadron.z64`** (sha1
   `ed42eed1ee2db646ff7ef94ba8c5421d164a4f0d`). **Never commit it.** `.gitignore` does not list it, so add it to
   `.git/info/exclude` and check `git status` before `git add`.
3. Build:
   ```sh
   CC=clang cmake -S port -B build/native -G Ninja
   cmake --build build/native
   ```
   This compiles every `src/**/*.c` with clang and `-DTARGET_NATIVE` into the `rs64_game` object library, the port
   code in `port/src/`, and links `build/native/rs64`. The game code builds at `-O2` and the port at `-O3`, both with
   `-ffp-contract=off -fno-delete-null-pointer-checks`; configure with `-DRS64_OPTIMIZE=OFF` for an `-O0` build to
   debug.

### WSL on a Windows checkout

If the checkout lives on the Windows side and the tools run in WSL:

- Run git on the Windows side only. Inside WSL, git refuses `/mnt/c` with "dubious ownership".
- `chmod` and `utime` fail on `/mnt/c`. `sed -i` prints "preserving permissions" warnings but still writes.
- Keep LF line endings: set `core.autocrlf=false` before checking out. Git for Windows defaults to `true`.

---

## Running the game

```sh
build/native/rs64 --rom rogue_squadron.z64
```

- `--exit-at <milestone>` exits when the game reaches a milestone (`main_loop`, `first_frame`, `save_loaded`,
  `title_screen` once the title has faded in); `--timeout N` dumps the threads and exits 4.
- `rs64` opens an SDL window when there is a display (`--window` insists, `--headless` never opens one) and draws
  each frame with OpenGL ES 3. `--screenshot out.png` writes the last frame off screen through EGL when the run
  exits (exit 77 if there is no EGL).
- Desktop builds only: `--mission <level>` (decimal 0-18 or 20, with `--craft <0-8>`, `--cutscene` and up to four
  `--cheat <code>`) boots straight into a level after the save loads.
- With a display, desktop builds also open a second window for the Thor's bottom screen (radar, objectives, shields,
  lives, weapon); `--one-screen` keeps one window and the N64 HUD, and `--screenshot-bottom out.png` writes the
  1240x1080 bottom screen at exit, also with `--headless`.
- `RS64_GFX_STATS=1` prints per-task command counts and, at exit, every opcode with `handled yes|no`.
  `RS64_OS_TRACE=1` prints every thread switch. `RS64_MISSION_STATE=<file>` writes the pad, random seed, object count
  and state hashes of every mission frame, to compare two builds with `cmp` (use `--fixed-step`). `RS64_DRAW_SURVEY=1`
  prints what kind of draws make up each picture (`paint` also colours them) and `RS64_PACING_LOG=1` how evenly pictures
  are shown. `RS64_SHARP_TEXTURES=1` filters distant ground and models more smoothly (off by default). A crash prints
  the signal, address, pc and a backtrace; resolve frames with `addr2line -f -i -e build/native/rs64`.

---

## Tests

```sh
ctest --test-dir build/native -j4             # everything
ctest --test-dir build/native -L unit -j4     # the fast set, about 16 s
python3 tools/port/undefined_symbols.py build/native   # regenerate docs/port/undefined_symbols.md
```

Every test carries one CTest label: `unit` (under about 2 s each), `slow` (long difftests and audio replays), `boot`
(boot, title, audio, golden) or `menus` (scripted menu runs); `test_labels` fails on a test without exactly one.
Tests that boot the game need `rogue_squadron.z64` at the root and skip without it. The difftests compare native game
functions with the original code, recompiled from the matching build's `build/tyler.elf` and `build/tyler.z64`; build
those in a decomp checkout and copy them to `build/`, or the difftests skip.

**Golden images.** `python3 tools/port/golden.py check build/native/rs64 rogue_squadron.z64 title_screen` writes
`build/golden/title_screen.new.png` and compares it with `build/golden/title_screen.png`;
`golden.py accept title_screen` makes the new image the reference. Accept only after comparing it by eye with a real
N64 capture. `build/golden/` is ignored: never commit game screenshots. CTests `golden_title`, `golden_demo`,
`golden_mission`, `golden_results` and `golden_bottom` run the checks, and skip without a reference.

**Game objects.** `python3 tools/port/compare_game_objects.py <before> <after>` disassembles each game object in two
copies of `build/native/CMakeFiles/rs64_game.dir` and fails on any difference: use it to show that a change leaves
the game code alone.

---

## Android and the Thor

An arm64 Android build uses the Linux NDK (`~/android/android-ndk-r30`):

```sh
cmake -S port -B build/android -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=$HOME/android/android-ndk-r30/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-33
cmake --build build/android
```

Its `rs64` and test programs run on the device from `/data/local/tmp` through `adb`. On the Thor, push `rs64` and
the ROM to `/data/local/tmp/rs64`, then run
`./rs64 --rom rogue_squadron.z64 --save-dir save --exit-at title_screen --render-size 320x240 --screenshot title.png --timeout 120`,
pull `title.png` to `build/golden/thor_title_screen.png` and compare it with
`python3 tools/port/compare_png.py build/golden/title_screen.png build/golden/thor_title_screen.png --max-bad 0.02`.
`librs64.so` and the app need SDL2's source, which `tools/port/fetch_sdl2.sh` fetches into `build/sdl2/`; the app
and its build are described in [`docs/port/thor_app.md`](docs/port/thor_app.md).

---

## Editing game code

Edit `src/` and `include/` in place and rebuild. Keep each edit as small as the fix needs: every changed line in a
game file is a possible conflict when merging from the decomp. Code that only the port needs goes in `port/`.
`port/include/` comes before `include/` on the include path (`rs64_native.h`, fixed-width `PR/ultratypes.h`,
`fp_asm_helpers.h`); a new header there that shadows a game header needs
`cmake --build build/native --clean-first`. Game files get `stddef.h`, `stdint.h`, `rs64_native.h` and
`fp_asm_helpers.h` from `port/include/rs64_game_prelude.h`, passed with `-include`, and do not include them.

The decomp's own files (the `Makefile`, `roguesquadron.yaml`, `symbol_files/`, the matching tools in `tools/`,
`docs/matching/`) stay in the tree unchanged so merges stay clean. `make` is not maintained here and may no longer
build a matching ROM.

Each game-code change the port needed, with its reason and its test, is listed in
[`docs/port/boot_fixes.md`](docs/port/boot_fixes.md); rulings are in [`docs/port/decisions.md`](docs/port/decisions.md).

---

## Merging from the decomp

```sh
git remote add decomp https://github.com/KramerJeff/rogue_squadron64.git   # once
git fetch decomp
git merge --no-ff --no-commit decomp/master
sh tools/port/record_decomp_merge.sh MERGE_HEAD
git add docs/port/decomp_merge.txt
git diff --cached --diff-filter=D --name-only HEAD -- port docs/port tools/port   # must print nothing
```

The decomp's `master` still holds the port. If the last command prints anything, stop and ask the owner. Conflicts can
arise in any file both sides changed, in `port/`, `docs/port/` and `tools/port/` as well as `src/` and `include/`. In
game files keep the port's change on top of the decomp's new code, then build, run the tests and commit. `CLAUDE.md` has
the full routine.

---

## Repository layout

| Path | What it holds |
|---|---|
| `src/<segment>/<name>.c` | Game code, one file per original translation unit, named for what it mostly contains. Segments are `main`, `zlib`, `mission_overlay`, `menu_overlay` and `cinematic_overlay`. |
| `include/<segment>/<file>.h` | Prototypes and local types for each source file. |
| `include/*.h` | Game-wide types and globals (`common_types.h`, `common_variables.h`, `player.h`, `hud.h`, `dat.h`, `hob.h`, `levels.h`...). |
| `port/src/` | The port: libultra stand-ins (`os/`), the renderer (`gfx/`, `gles/`), audio (`audio/`), the bottom screen (`bottom/`), asset converters (`assets/`), Android glue (`android/`), debug-only audio capture and PNG reader (`debug/`). |
| `port/include/` | Headers that come before the game's on the include path. |
| `port/tests/` | CTest programs, CMake test scripts and input scripts. |
| `port/android/` | The Android app. |
| `port/CMakeLists.txt` | The native and Android build. |
| `tools/port/` | Build and test tools for the port. |
| `ultralib/` | Submodule: decompiled libultra. The port uses its headers and a few of its sources. |
| `docs/port/` | The port's notes, rulings and open guesses. |
| `docs/` | File-format and game-system notes from the decomp. |
| `build/` | Build output. Not in git. |

---

## Code architecture of the game

### ROM and memory map

| ROM range | Segment | RAM (vram) | Contents |
|---|---|---|---|
| `0x000000` | header | | ROM header |
| `0x000040` | boot | `0xA4000040` | IPL3 boot code |
| `0x001000` | entry | `0x80000400` | entry point |
| `0x001040`-`0x0A5D30` | **main** | `0x80000440` | The resident code: engine, game systems, audio, zlib and libultra |
| `0x0A5D30`-`0x10C2D0` | **mission_overlay** | `0x800A5130` | In-mission gameplay |
| `0x10C2D0`-`0x1346C0` | **menu_overlay** | `0x800A5130` | Front end: menus, hangar, craft select, intro crawl |
| `0x137580`-`0x142D90` | **cinematic_overlay** | `0x800A5130` | Cutscene playback |
| `0x144340`-`0x1000000` | the data blob | | All assets (see [`docs/data_blob`](docs/data_blob/data_blob.md)) |
| | main bss | `0x8010D200`, size `0x47490` | Main segment's zero-initialised data |

The three overlays share one region of RAM directly after `main` (splat's `exclusive_ram_id: 800A5130_overlay`).
Only one is loaded at a time. `loadOverlay` in `main/overlay_loading` DMAs the requested overlay (0 = mission, 1 = menu,
2 = cinematic) from ROM and clears its bss, using the `*_BASEROM_START` / `*_ROM_SIZE` / `*_BSS_*` symbols from
`provisional.ld`. Overlay code calls into `main` freely. `main` calls overlay code through function pointers, for
example the NPC update functions that `setupNpcUpdateFunctions` (`0x800653B4`) installs, and the per-level objective
tables.

### Systems in `main`

`main` is laid out roughly by subsystem. Many files mix several jobs, so the table groups them by what they do.
Names describe behaviour, not the original source names, except where the code is a known SDK (libultra, zlib,
Factor 5's MusyX, the IJG JPEG decoder, GSM 06.10), which keeps the SDK's names. The naming waves of 2026-12-06/07
(`docs/HISTORY.md`) named nearly every global, function, parameter and header field; every `.c` file opens with a
comment saying what it does. A few file names are older than that and say less than the file's top comment: see the
notes below the tables.

| Area | Files (examples) | What is there |
|---|---|---|
| Boot, threads, video | `overlay_loading`, `boot_threads`, `vi_mode_timing`, `video_scheduler`, `main_game_loop` | Overlay loading, idle and video threads, VI mode, the retrace and SP task scheduler threads, frame sync, `mainGameLoop` |
| Memory and DMA | `main_heap`, `asset_dma_manifest`, `pi_dma_worker`, `service_workers`, `display_list_builder` (part) | The game's heap allocator, the eight DMA "slots" that stream data from ROM in chunks, the PI DMA worker, a registry of service threads |
| Assets | `asset_dma_manifest`, `dat_file_loading`, `asset_subchunk_loading`, `text_files`, `mesh_objects`, `resource_tracking`, `texture_loader` | Finding entries in the data blob manifest, loading and relocating assets, DAT level files, HMT textures and HOB models, text files, images, the texture lookup tables |
| Rendering | `display_list_builder` (gcc 2.7.2 `-O3`), `192E0` (asm), `math_vec_trig`, `matrix_frame_math`, `vec3_matrix_utils` | Scene graph nodes, mesh and material display lists, scene lights, the vertex cache, matrix and vector math, fast sin/atan approximations |
| Terrain and grid | `terrain_grid_raster`, `grid_layer`, `grid_cell_cache`, `grid_cell_mesh` | The HMP height-map tile grid: streaming grid cells by distance, LOD, triangle scan conversion |
| NPCs and objects | `npc_slots`, `npc_spawn_groups`, `sky`, `lookup_tables_asset_load`, `craft_npc_spawning`, `world_devastator`, `heavy_mech_effects`, `debris_npcs` | NPC slot allocation and dispatch, particle pools, lookup tables of display objects, craft records, specific NPC behaviours (vortex, shield generator, water spray) |
| Players and crafts | `effect_objects`, `player_struct_init`, `font_and_player_anim`, `level_config`, `craft_npc_spawning` | Player and vehicle state, character and craft animation channels, fonts and texture sets |
| Animation | `animation_phase_pools`, `model_animation`, `model_projection_helpers` | Animation phase pools, texture animation, model animation slots, easing helpers |
| Input | `controller_si_polling`, `controller_input`, `cheat_codes_crc` | Controller polling, the Rumble Pak, button state, cheat code entry (CRC32 based) |
| Save data | `save_eeprom_pak`, `game_settings_save` | Controller Pak, settings, high scores, account unlocks |
| Audio (MusyX) | `audio_listener_snd_load`, `speech_playback`, `musyx_synth`, `8F970` (asm), `song_sequencer`, `snd_file_parsing`, `streamed_voices_3d_audio`, `voice_pool`, `voice_decode` | Factor 5's MusyX engine: synth voices, the sound macro interpreter, the song sequencer, 3D emitters and the listener; speech streamed from ROM and decoded with GSM 06.10 (`voice_decode`), and voice subtitles (`voice_subtitles`) |
| Debug | `render_mode_profiler`, `debug_text` | A profiler bar overlay and a debug text renderer |
| Libraries | `string_utils`, `080E0`, `src/zlib/` | `rs_str*` string helpers, integer and float helpers, zlib inflate |

### `mission_overlay`: in-level gameplay

Flight physics (`player_craft_physics` and one file per player craft, `player_xwing` to `player_naboo_starfighter`), weapons and secondary weapons, targeting and turning (`npc_actor_helpers`), the HUD and
radar (`hud_and_pause_menu`, `radar_display`, `hud_targeting`), controller input and demo playback (`input_and_demo_playback`), the NPC types (`npc_*`), in-level music cues and music zones (`song_slots_cues`, `music_zones`),
mission flow and cleanup (`mission_flow`: a mode plus event-request bits), and mission objectives. Each level has its own objective script in
`level_objective_handling/lv_*.c` (`lv_0` Mos Eisley to `lv_k` the AT-ST level; functions `lvN_*`, globals `gLv<N>*`), reached through the
per-level `LevelObjectiveScript` table (see [`docs/mission_objectives`](docs/mission_objectives/mission_objectives.md), which lists the
level of each file and how to read a script).

### `menu_overlay`: the front end

The hangar and craft select (`hangar_scene`), the bridge level select (`bridge_level_select`), the menu screens
(`menu_screens`: main menu, settings, save slots and the letter wheel, the concert hall, credits, mission results), the
per-screen boot configs, unlocks and the level chooser (`menu_init_and_unlocks`), medals and rank (`medals_and_rank`),
the backdrop JPEG decode worker, screen fade and drop shadows (`format_text_elements`), the JFIF image decoder
(`jfif_handling`, with IJG names), and the mission intro crawl (`intro_crawl`). [`docs/menus`](docs/menus/menus.md)
describes them.

### `cinematic_overlay`: cutscenes

One file, `cutscene_player`: loading a cutscene file, spawning its objects, the per-frame loop, the X-wing wing moves,
particle emitters and the cutscene audio, plus two special cutscenes, the boot logos and the ending with its medal
tier. Cutscene files are described in [`docs/cutscenses`](docs/cutscenses/cutscenes.md).

### Assets

All assets are in one blob that the game reads through a manifest. It holds level DAT files (object placement and
level data), HMP height maps, HMT textures, HOB models, text, images, songs, and the `*_SND` sound banks. Many
entries are zlib-compressed, which is why zlib is in the game. The formats are documented in `docs/`; most of them
match the PC version that [ReRogue](https://github.com/dpethes/rerogue) describes.

---

## Documentation index

**The port**

| File | Topic |
|---|---|
| [`boot_fixes.md`](docs/port/boot_fixes.md) | Every game-code change the port needed, with its reason and test |
| [`decisions.md`](docs/port/decisions.md) | Rulings, each with why and what it costs if wrong |
| [`open_guesses.md`](docs/port/open_guesses.md) | Rulings no screen or test has confirmed yet |
| [`f5_microcode.md`](docs/port/f5_microcode.md), [`f5_audio_microcode.md`](docs/port/f5_audio_microcode.md) | The Factor 5 graphics and audio microcode command formats |
| [`thor_app.md`](docs/port/thor_app.md), [`thor_display_probe.md`](docs/port/thor_display_probe.md) | The Android app and what the Thor showed |
| [`enhancements.md`](docs/port/enhancements.md) | Planned work and enhancement ideas |
| [`simplify_plan.md`](docs/port/simplify_plan.md) | The simplify and speed-up plan |
| [`undefined_symbols.md`](docs/port/undefined_symbols.md) | What the game objects still need from outside |

The notes below come from reverse engineering the game, in the decomp. Read them before guessing at a struct layout.
Many folders also contain small C utilities for extracting the format they describe, or annotated m2c output of the
functions involved.

**File formats**

| Folder | Topic |
|---|---|
| [`data_blob`](docs/data_blob/data_blob.md) | The asset blob, its segment and block headers, the manifest, asset extraction |
| [`dat_files`](docs/dat_files/dat_file.md) | Level DAT files: spawn points, props, item names |
| [`hmp_files`](docs/hmp_files/hmp.md) | HMP terrain height maps, with a PNG converter |
| [`hmt_files`](docs/hmt_files/hmt_files.md) | HMT texture files |
| [`hob_files`](docs/hob_files/hob_files.md) | HOB model files, with annotated X-wing, radar dish and destroyed-building examples |
| [`image_files`](docs/image_files/image_files.md) | Images with full and partial headers |
| [`model_animations`](docs/model_animations/model_animations.md) | Model animation data |
| [`snd_files`](docs/snd_files/snd_files.md) | The `pool`, `proj`, `sdir` and `samp` sound banks |
| [`text_files`](docs/text_files/text_files.md) | Text files and their masking, with an unmasking script |
| [`cutscenses`](docs/cutscenses/cutscenes.md) | Cutscene files, with an annotated level 0 intro |

**Game systems**

| Folder | Topic |
|---|---|
| [`dma_slots`](docs/dma_slots/dma_slots.md), [`dma_linked_list`](docs/dma_linked_list/dma_linked_list.md) | How the game streams data from ROM |
| [`npc_stuff`](docs/npc_stuff/npc_stuff.md) | NPC contexts and their update functions |
| [`hud_stuff`](docs/hud_stuff/hud_stuff.md) | HUD element structs |
| [`menus`](docs/menus/menus.md) | Menu screens and their structs |
| [`mission_objectives`](docs/mission_objectives/mission_objectives.md) | Objective handles and the per-level objective tables |
| [`controller_stuff`](docs/controller_stuff/controller_stuff.md) | Controller settings |
| [`hand_written_asm`](docs/hand_written_asm/hand_written_asm.md) | The seven hand-written assembly blocks in `main` |
| [`save_data`](docs/save_data/save_data.md) | Save data and medal info |
| [`cheat_codes`](docs/cheat_codes/cheat_codes.md) | Cheat codes, their CRC32 check, and the Naboo Starfighter unlock |
| [`subtitles`](docs/subtitles/subtitles.md) | Voice subtitles |
| [`unsorted_thoughts`](docs/unsorted_thoughts/unsorted_thoughts.md) | Everything else |

**Process**

| Folder | Topic |
|---|---|
| [`ROADMAP.md`](docs/ROADMAP.md) | The decomp's roadmap |
| [`HISTORY.md`](docs/HISTORY.md) | What was done, wave by wave, with the lessons and the file-rename mapping |
| [`matching`](docs/matching/HANDOFF.md) | The decomp's matching procedures, kept unchanged for clean merges; they do not apply to this repository |
| [`code_audit`](docs/code_audit/ISSUES.md) | Open code issues (C that matches the ROM but breaks C rules, bugs from the original game), with the audit reports |
| [`mips_to_c`](docs/mips_to_c/mips_to_c.md) | Notes on using m2c (from before `tools/m2c_func.py`) |

Some of the older notes predate the matching build and use address names such as `func_800653B4`. Search
`symbol_files/` for the address (`0x800653B4`) to find the current name (`setupNpcUpdateFunctions`).

---

## Notes on zlib

The game contains the **inflate** half of zlib only. It decompresses assets and never needs to compress anything.
It is in `src/zlib/`.

Which zlib release it came from is still unclear, because parts of the code point to different versions:

- `inflate_trees_free` has two `while` loops, as in zlib 0.99. Version 0.93 has one. So it can't be earlier
  than 0.99.
- `zcalloc` lacks an `if` statement that zlib 0.99 added. So it can't be later than 0.95.
- `inflate_blocks_reset` has been inlined heavily: there are far fewer calls to it than the zlib source would
  produce.
- The version string in the ROM, which `inflateInit2_` checks the caller's against, is `"f5"` rather than a zlib
  version number. Factor 5 seems to have kept its own copy.

---

## History and acknowledgements

The project was started in November 2024 by **Taggerung**, who split the ROM with splat, worked out most of the
asset formats in `docs/`, and named a large part of the code. Their original README, written before the build
could match, is in the git history.

[Michael Frye](https://github.com/MikeSemicolonD) contributed function names from
[his fork](https://github.com/MikeSemicolonD/rogue_squadron64), and is also working on a
[recompilation of the game](https://github.com/MikeSemicolonD/RogueSquadron64Recomp). See
[CONTRIBUTORS.md](CONTRIBUTORS.md).

Tools and resources this project depends on:

- [**ReRogue**](https://github.com/dpethes/rerogue): specifications of the game's file formats (images, models,
  text, terrain), written for the PC version. Its `doc/` spec files are close enough to the N64 data to have been
  invaluable.
- [**splat**](https://github.com/ethteck/splat): splits the ROM into code, data and assets.
- [**m2c**](https://github.com/matt-kempster/m2c): the MIPS-to-C decompiler that produces first drafts.
- [**decomp-permuter**](https://github.com/simonlindholm/decomp-permuter): randomly rewrites near-miss C to find
  matching register allocation and scheduling.
- [**ultralib**](https://github.com/decompals/ultralib): the decompiled libultra. The build compiles libultra from
  its sources; it also provides the headers.
- [**ido-static-recomp**](https://github.com/decompals/ido-static-recomp): IDO 5.3 for Linux, which compiles
  libultra.
- [**sn64**](https://github.com/marijnvdwerf/sn64) and [**decompme/compilers**](https://github.com/decompme/compilers):
  the SN GCC 2.8.1 and 2.7.2 compilers.
- [**wibo**](https://github.com/decompals/wibo): runs the Windows-only compilers on Linux.
- [**asm-processor**](https://github.com/simonlindholm/asm-processor): included as a submodule.
- [**Project64**](https://www.pj64-emu.com/) and its debugger and memory viewer: used heavily while working out how
  the game behaves.
- [**pigz**](https://zlib.net/pigz/): compresses and decompresses raw zlib streams, which is essential for
  extracting assets.
- [**spng**](https://libspng.org/) and the [PNG specification](https://www.w3.org/TR/png-3/): used by the asset
  converters to write PNGs.
