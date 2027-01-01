# Building the port

How to set up a checkout and build `rs64` for desktop Linux, Windows and Android. Running it is in
[`running.md`](running.md), the tests in [`testing.md`](testing.md), and the Android app (APK) in
[`thor_app.md`](thor_app.md).

## Requirements

The build runs on Linux, or in WSL on Windows. The commands assume Ubuntu 24.04.

```sh
sudo apt install clang cmake ninja-build python3 libsdl2-dev libegl-dev libgles-dev
```

- CMake 3.20 or newer.
- SDL2 is optional on the desktop. Without it there is no window, sound output or gamepad: `rs64` runs headless or
  off screen only.
- The Android build also needs the Android NDK r30 for Linux (the commands below expect `~/android/android-ndk-r30`).
- You need your own copy of the game: Star Wars: Rogue Squadron, N64, USA, version 1.0, as a `.z64` image with sha1
  `ed42eed1ee2db646ff7ef94ba8c5421d164a4f0d`. The repository holds no game code or assets from the ROM; `rs64` reads
  the assets from the ROM at run time.

Optional, for local tests only (see [`testing.md`](testing.md)): the matching build's `build/tyler.elf` and
`build/tyler.z64`, N64Recomp and MIPS binutils for the difftests; a JDK for the app's Java unit tests.

## Setup on a fresh checkout

1. Get the submodules (`ultralib`, `tools/asm-processor`):

   ```sh
   git clone --recursive https://github.com/KramerJeff/rogue_squadron64_port.git
   # or, in an existing clone:
   git submodule update --init
   ```

   The `.gitmodules` URLs are SSH. On a machine without a GitHub SSH key, set HTTPS URLs in your local config
   instead of editing `.gitmodules`:

   ```sh
   git config submodule.ultralib.url https://github.com/decompals/ultralib.git
   ```

   and the same for `tools/asm-processor`.

2. Put the ROM at the repository root as `rogue_squadron.z64`. **Never commit it.** `.gitignore` does not list it,
   so add it to `.git/info/exclude` and check `git status` before `git add`.

3. To merge decomp changes later, add the decomp as a remote (see [`decomp_merge.md`](decomp_merge.md)):

   ```sh
   git remote add decomp https://github.com/KramerJeff/rogue_squadron64.git
   ```

## Native build (desktop Linux)

```sh
CC=clang cmake -S port -B build/native -G Ninja
cmake --build build/native
```

This compiles every `src/**/*.c` into the object library `rs64_game`, the port code in `port/src/`, and links
`build/native/rs64` and the test programs. There is no patch step and no staging copy: edit `src/`, `include/` or
`port/` and rebuild.

A new header in `port/include/` that shadows one further down the include path (`include/`, `ultralib/include`)
needs a clean build, because ninja does not notice the shadowing:

```sh
cmake --build build/native --clean-first
```

`make` and the decomp's `Makefile` are not maintained in this repository and may no longer build a matching ROM.

## Windows build (x86-64)

The Windows program is built on Linux or in WSL, with clang and the MinGW-w64 toolchain:

```sh
sudo apt install gcc-mingw-w64-x86-64-posix
bash tools/port/fetch_sdl2.sh
bash tools/port/fetch_angle.sh
cmake -S port -B build/windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=$PWD/port/cmake/windows.toolchain.cmake
cmake --build build/windows
ctest --test-dir build/windows
```

SDL2 is built into `rs64.exe`. Without its source the program has no window, sound or gamepad.

Drawing needs ANGLE's `libEGL.dll` and `libGLESv2.dll` next to the program; the build copies them from `RS64_ANGLE_DIR`.
`fetch_angle.sh` downloads Electron 43.10.1, checks its sha256 and unpacks the DLLs and their licences into
`build/angle/files/`. Electron 44 and later no longer have them as separate files. Without them `rs64.exe` says why there
is no window and runs headless.

The build also makes `RogueSquadron64.exe`, the program for players ([`releasing.md`](releasing.md)). It has no console
window and none of the debug code.

To play, start `rs64.exe` on Windows with `--rom` and `--save-dir`, as on Linux ([`running.md`](running.md)). From WSL,
`ctest` starts the `.exe` files on Windows itself. How the Windows code is laid out is in
[`architecture.md`](architecture.md), "Windows".

## Android build (arm64)

```sh
cmake -S port -B build/android -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=$HOME/android/android-ndk-r30/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-33
cmake --build build/android
```

This builds `build/android/rs64` and the test programs, which run on a device from `/data/local/tmp` through `adb`
(see [`running.md`](running.md)).

It also builds `librs64.so` and `libSDL2.so` for the app, but only when SDL2's source is present. Fetch it once:

```sh
sh tools/port/fetch_sdl2.sh
```

The script downloads SDL 2.30.12, checks its sha256 and unpacks it into `build/sdl2/`. Without it CMake prints a
note and skips the library. Packing, signing and installing the APK is done by `port/android/app/build.ps1`; see
[`thor_app.md`](thor_app.md).

The desktop-only options and tests (input scripts, the game tests) are left out of Android builds. The Android
command-line `rs64` keeps `--mission` and `--fixed-step`, to time a level on the Thor; the app does not have them.

## Build options

| CMake option | Default | Meaning |
|---|---|---|
| `RS64_OPTIMIZE` | `ON` | Game code at `-O2`, port code at `-O3`. `OFF` builds both at `-O0`, for debugging |
| `RS64_PACING_LOG` | `OFF` | Android only: a `librs64.so` that logs when each frame reaches the screen. Never ship it |
| `RS64_SDL2_ANDROID_DIR` | `build/sdl2/SDL2-2.30.12` | The SDL2 source tree that `librs64.so` is built against |
| `RS64_ANGLE_DIR` | `build/angle/files` | Windows only: the folder with ANGLE's two DLLs |
| `RS64_SDL2_DIR` | `build/sdl2/SDL2-2.30.12` | Windows only: the SDL2 source tree |
| `RS64_GL_HEADERS` | `/usr/include` | Windows only: the folder with the Khronos `EGL`, `GLES2`, `GLES3` and `KHR` headers |
| `RS64_N64RECOMP`, `RS64_N64RECOMP_INCLUDE` | `~/ppl-tools/N64Recomp-build/N64Recomp` | Where the difftests find N64Recomp |

Example: `CC=clang cmake -S port -B build/debug -G Ninja -DRS64_OPTIMIZE=OFF`.

## Compiler flags

Set in `port/CMakeLists.txt`. CTest `build_flags` checks the optimisation level and the main flags of every object.

| Flags | Applies to | Why |
|---|---|---|
| `-std=gnu89 -g` | all | The game's C dialect; debug info for backtraces |
| `-O2` (game), `-O3` (port) | all | See `RS64_OPTIMIZE` |
| `-ffp-contract=off` | all | No fused multiply-add, so float results are the same on arm64 and x86-64 |
| `-fno-delete-null-pointer-checks` | all | The compiler must not assume a pointer that was read through is never null |
| `-fasynchronous-unwind-tables` | all | Backtraces from the crash handler |
| `-DTARGET_NATIVE -D_LANGUAGE_C -DAVOID_UB` | all | Mark the native build; libultra's C headers; the game code's `AVOID_UB` branches |
| `-fno-strict-aliasing -fwrapv -fcommon` | all | The game's code relies on all three |
| `-ffreestanding -fno-builtin` | game only | The game brings its own `memcpy`, `sprintf` and friends |
| `-Wno-int-conversion` and the other `-Wno-` pointer and integer warnings | all | The game mixes pointers and integers freely |
| `-mno-ms-bitfields` | all, Windows only | Bitfields packed as on Linux; without it `Gfx` is not 8 bytes |
| `-femulated-tls` | all, Windows only | Without it, thread-local variables crash at run time (seen with clang 18 and GNU ld 2.41) |
| `-fms-extensions` | overlay files, Windows only | Turns on the `data_seg` and `bss_seg` pragmas |
| `-include port/src/windows/rs64_windows.h` | port only, Windows only | The POSIX calls that MinGW lacks |
| `-include port/include/rs64_game_prelude.h` | game and game tests | See [`architecture.md`](architecture.md) |
| `-include port/src/overlay_sections/<overlay>.h -fno-common` | each overlay's files | Puts the overlay's data and bss in their own sections |
| `-Wall -Wno-unused-parameter` | `port/src/os`, `gfx`, `gles`, `audio`, `debug` | |
| `-Wall -Wextra -Werror` | `port/src/android` | |

Link: `rs64` is linked with the version script `port/rs64.map` and exports no symbols; `librs64.so` with
`port/librs64.map` and exports only its entry points. With symbols exported, the Adreno shader compiler crashed.

## Windows checkout with the tools in WSL

If the checkout lives on the Windows side and the build tools run in WSL:

- Run every build tool (cmake, ninja, clang, python3, the NDK) in WSL against `/mnt/c/...`. Windows has no Python
  here.
- Run git on the Windows side only. Inside WSL, git refuses `/mnt/c` with "dubious ownership", and a script that
  calls `git checkout` there silently does nothing.
- `chmod` and `utime` fail on `/mnt/c`. `sed -i` prints "preserving permissions" warnings but still writes.
- Keep LF line endings. Set `core.autocrlf=false` in the repository and its submodules before checking out; Git for
  Windows defaults to `true`, and a checkout or worktree made with it has CRLF files.
- From Git Bash, call WSL like this, with the command kept literal:

  ```
  MSYS_NO_PATHCONV=1 wsl -d Ubuntu-24.04 bash -c "cd /mnt/c/<path to the checkout> && <command>" < /dev/null
  ```

  Without `MSYS_NO_PATHCONV=1`, Git Bash rewrites `/mnt/c/...` into a Windows path. Without `< /dev/null`, `wsl` can
  hang waiting on standard input. `$variables` and shell loops inside the quotes get expanded or dropped by the outer
  shell, so put anything longer in a script and run that.
- Scratch files and helper scripts stay out of the repository.

## Layout of the repository

| Path | What it holds |
|---|---|
| `src/<segment>/<name>.c` | Game code. Segments: `main`, `zlib`, `menu_overlay`, `mission_overlay`, `cinematic_overlay` |
| `include/` | The game's headers |
| `port/src/` | The port ([`architecture.md`](architecture.md) says what each folder does) |
| `port/include/` | Headers that come before the game's on the include path |
| `port/tests/` | CTest programs, CMake test scripts and input scripts (`scripts/`) |
| `port/android/` | The Android app and two small check apps |
| `port/CMakeLists.txt` | The native and Android build |
| `tools/port/` | Build and test tools for the port |
| `ultralib/` | Submodule: decompiled libultra. The port uses its headers and one source file |
| `docs/` | Documentation: `port/` (this folder), `game/`, `ISSUES.md`, `PLANS.md` |
| `build/` | Build output, golden images, local packs. Not in git |
| `Makefile`, `roguesquadron.yaml`, `symbol_files/`, the other tools in `tools/` | The decomp's own files, kept untouched so merges stay clean. Do not edit them |

## Editing game code

Edit `src/` and `include/` directly and rebuild. Keep each edit as small as the fix needs: every changed line in a
game file is a possible conflict when merging from the decomp. Code that only the port needs goes in `port/`. List
each game-code fix in [`boot_fixes.md`](boot_fixes.md) with its reason and its test, and each ruling in
[`decisions.md`](decisions.md).
