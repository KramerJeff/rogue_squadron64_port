# The port

A native port of **Star Wars: Rogue Squadron** (Nintendo 64, USA, version 1.0) to the AYN Thor (Android, arm64, two
screens) and desktop Linux.

The game code is the C of the [matching decompilation](https://github.com/KramerJeff/rogue_squadron64), compiled with
clang. Code in `port/` stands in for libultra and the N64 hardware: it schedules the game's threads, interprets the
game's display lists and draws them with OpenGL ES 3, mixes the game's audio, and reads the game's assets from the
user's own ROM at run time. Nothing is emulated. The repository holds no game code or assets from the ROM.

This folder documents the port only. How the original game works (file formats, game systems, per-file notes) is in
[`../game/`](../game/README.md).

## Status

- The game boots from the ROM to the title and through the menus; every level loads and flies; a mission runs through
  results and back to the menus (desktop tests cover each). The Thor app runs the same code; what was checked on the
  device is in `thor_app.md`. A full play-through is still planned.
- Sound, speech, saves, controller input with rebinding, rumble (Thor) and the attract demos work.
- The Thor's bottom screen shows the radar, objectives, shields, lives and weapon, a performance page, a medal page, and the game's logo
  outside flight. On the desktop it is a second window.
- Options beyond the N64's picture, each with an N64 setting to go back to: full-resolution rendering,
  anti-aliasing, supersampling, widescreen (16:9 and fill), 60 fps in flight, longer draw distance, a sharper texture
  filter and HD texture packs.
- The Android app asks for the ROM once and then starts straight into the game.
- This repository does not promise a matching ROM. Game code in `src/` and `include/` is edited in place.

What is broken or unconfirmed is in [`../ISSUES.md`](../ISSUES.md). What is planned is in
[`../PLANS.md`](../PLANS.md).

## Where to start

| You want to | Read |
|---|---|
| Build it | [`building.md`](building.md) |
| Run it, or look up an option | [`running.md`](running.md) |
| Make a trailer | [`trailers.md`](trailers.md) |
| Run or write tests | [`testing.md`](testing.md) |
| Understand how it works | [`architecture.md`](architecture.md) |
| Build or install the Android app | [`thor_app.md`](thor_app.md) |
| Put a new version on GitHub | [`releasing.md`](releasing.md) |
| Merge new decomp work | [`decomp_merge.md`](decomp_merge.md) |

## Every file in this folder

**Guides**

| File | What it holds |
|---|---|
| [`README.md`](README.md) | This index |
| [`architecture.md`](architecture.md) | How the port works, part by part, with source files, design reasons and non-goals |
| [`building.md`](building.md) | Requirements, setup, the native and Android builds, build options and flags, WSL notes |
| [`running.md`](running.md) | Every `rs64` option, environment variable and milestone; windows, keys, saves, HD packs, the Thor over `adb` |
| [`testing.md`](testing.md) | Test labels, which tests to run, the kinds of test, input scripts, golden images, the tools in `tools/port/` |
| [`releasing.md`](releasing.md) | How to make a GitHub release for Android and Windows |
| [`decomp_merge.md`](decomp_merge.md) | How to merge from the decomp, and what happens to its documentation |

**Reference**

| File | What it holds |
|---|---|
| [`f5_microcode.md`](f5_microcode.md) | The Factor 5 graphics microcode: command formats and what the renderer draws for each |
| [`f5_audio_microcode.md`](f5_audio_microcode.md) | The Factor 5 audio microcode: the parameter block and voice records the mixer reads |
| [`hd_pack.md`](hd_pack.md) | HD texture packs: format, backdrops, adding wider backdrops, the MENU ART setting, sky tiles that meet |
| [`sky_tuner.md`](sky_tuner.md) | How to tune a new sky for a level and put it in the game |
| [`model_viewer.md`](model_viewer.md) | The page for judging the new models in the game's own light and marking what to change |
| [`thor_app.md`](thor_app.md) | The Android app: building and installing it, what the Thor showed, and the owner's device checks |
| [`terrain_tuner.md`](terrain_tuner.md) | The slider page for tuning each level's ground, and how its settings get into the game |
| [`building_review.md`](building_review.md) | How to compare a level's new buildings with the originals and make its approval page |
| [`trailers.md`](trailers.md) | Making trailers of the game from a text file, and saving your own flying for them |
| [`trailer_design.md`](trailer_design.md) | What makes a good trailer: rules, the study of real trailers, camera lessons, and good moments in the game |
| [`thor_display_probe.md`](thor_display_probe.md) | What the probe app showed about the Thor's two displays |
| [`bottom_screen_mockup.png`](bottom_screen_mockup.png), [`.html`](bottom_screen_mockup.html) | The owner-approved mockup the bottom screen's layout was built from |

**Records**

| File | What it holds |
|---|---|
| [`decisions.md`](decisions.md) | Every ruling made while building the port: decision, reason, cost if wrong. Add new rulings here |
| [`boot_fixes.md`](boot_fixes.md) | Every game-code change the port needed, with its reason and its test. Add new fixes here |
| [`perf_baseline.md`](perf_baseline.md) | Performance numbers measured on 2026-12-20, before the speed-up work |
| [`shadow_notes.md`](shadow_notes.md) | What the sun shadow and ambient occlusion mockups of 2026-12-24 showed, and the facts needed to build them |
| [`for_decomp.md`](for_decomp.md) | Struct field names the port worked out, for the decomp to take back |

**Generated (do not edit by hand)**

| File | What it holds |
|---|---|
| [`undefined_symbols.md`](undefined_symbols.md) | What the game objects still need from outside. Regenerate with `python3 tools/port/undefined_symbols.py build/native` |
| `decomp_merge.txt` | The record of the last decomp merge, read by CTest `decomp_renames`. Written by `tools/port/record_decomp_merge.sh` |

## Where things go

- A bug, a fault seen on screen, or a ruling that rests on a guess: [`../ISSUES.md`](../ISSUES.md).
- Future work or an enhancement idea: [`../PLANS.md`](../PLANS.md).
- A ruling: [`decisions.md`](decisions.md). A game-code fix: [`boot_fixes.md`](boot_fixes.md).
- A fact about the original game: [`../game/`](../game/README.md).

The task and milestone names in `decisions.md` and `boot_fixes.md` ("Task 7", "3a Task 4", "Simplify plan, Task A1",
"FS2") are those of the port's finished plans. The plans themselves are in git history; their lasting design facts are
in [`architecture.md`](architecture.md).
