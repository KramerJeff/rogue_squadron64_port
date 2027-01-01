# Star Wars: Rogue Squadron (N64): native port

A native port of **Star Wars: Rogue Squadron** for the Nintendo 64 (USA, version 1.0) to the AYN Thor (Android,
arm64, two screens), Windows and desktop Linux. The game code is the C of the
[matching decompilation](https://github.com/KramerJeff/rogue_squadron64), compiled with clang; code in `port/`
stands in for libultra and the N64 hardware, and draws with OpenGL ES 3.

This repository started as a clone of the decomp with its history. Game code in `src/` and `include/` is edited in
place for the port, so **this repository does not promise a matching ROM**: the decomp does that. Later decomp
changes come in with `git merge` (see [`docs/port/decomp_merge.md`](docs/port/decomp_merge.md)).

This repository contains no game code or assets from the ROM. You need your own legally obtained copy of the game;
`rs64` reads its assets from the ROM at run time.

## Download

Android and Windows versions are on the [releases page](https://github.com/KramerJeff/rogue_squadron64_port/releases)
once one is published. They hold no ROM: you pick your own the first time.

## Quick start

The build runs on Linux, or WSL on Windows (Ubuntu 24.04). A native Windows program can be built too
([`docs/port/building.md`](docs/port/building.md)). Put your ROM at the root as `rogue_squadron.z64`, then:

```
git submodule update --init
CC=clang cmake -S port -B build/native -G Ninja && cmake --build build/native
ctest --test-dir build/native -L unit -j4
build/native/rs64 --rom rogue_squadron.z64
```

Requirements, the Android build and every option are in the port documentation below.

## Documentation

Everything is under [`docs/`](docs/README.md), in four parts that do not overlap:

| Where | What |
|---|---|
| [`docs/port/`](docs/port/README.md) | The port: [building](docs/port/building.md), [running](docs/port/running.md), [testing](docs/port/testing.md), [how it works](docs/port/architecture.md), [the Thor app](docs/port/thor_app.md), [merging from the decomp](docs/port/decomp_merge.md) |
| [`docs/game/`](docs/game/README.md) | The original game: [code architecture](docs/game/architecture.md), file formats, game systems, and [notes per source file](docs/game/source_files/README.md) |
| [`docs/ISSUES.md`](docs/ISSUES.md) | Every known bug, fault and unconfirmed guess, in the port and in the original game code |
| [`docs/PLANS.md`](docs/PLANS.md) | Every planned feature and enhancement idea |

[`CLAUDE.md`](CLAUDE.md) holds the rules for AI agents working in this repository.

## Repository layout

| Path | What |
|---|---|
| `src/`, `include/` | Game code (the decomp's C), edited in place for the port |
| `port/` | The port: libultra stand-ins, renderer, audio, the Android app, tests |
| `tools/port/` | Build and test tools for the port |
| `docs/` | Documentation |
| `ultralib/`, `tools/asm-processor/` | Submodules |
| `tools/` | HD texture pack tools (`hd_upscale.py`, `build_hd_pack.py`) and the decomp's tools |
| `Makefile`, `*.yaml`, `*.ld`, `symbol_files/` | The decomp's matching build. Kept untouched so merges stay clean; not maintained here |

## History and acknowledgements

The project was started in November 2024 by **Taggerung**, who split the ROM with splat, worked out most of the
asset formats in `docs/game/`, and named a large part of the code. Their original README, written before the build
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

## Credits

The pilots of the new ships are based on "Star Wars X-wing Rebel Flight Suit (rigged)"
(<https://sketchfab.com/3d-models/star-wars-x-wing-rebel-flight-suit-rigged-efa36772d0984634ac6ed8a0e95f8d14>) by tegnemaskin
(<https://sketchfab.com/tegnemaskin>), licensed under CC BY 4.0 (<http://creativecommons.org/licenses/by/4.0/>), and changed.
