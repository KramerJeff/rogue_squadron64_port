# Port architecture

How the native port works, part by part, with the source files for each part. For why a detail is the way it is, see
[`decisions.md`](decisions.md) (rulings, each with its reason and its cost if wrong) and
[`boot_fixes.md`](boot_fixes.md) (every game-code change the port needed). How the original game works is in
[`../game/`](../game/README.md).

## Contents

- [Approach, goals and rules](#approach-goals-and-rules)
- [The parts at a glance](#the-parts-at-a-glance)
- [Compiling the game code natively](#compiling-the-game-code-natively)
- [Memory](#memory)
- [The libultra stand-ins](#the-libultra-stand-ins)
- [Start-up and the boot path](#start-up-and-the-boot-path)
- [The renderer](#the-renderer)
- [Presenting frames](#presenting-frames)
- [Audio](#audio)
- [Assets and byte order](#assets-and-byte-order)
- [Input and controls](#input-and-controls)
- [Saves and settings](#saves-and-settings)
- [The settings drawer and frame-time display](#the-settings-drawer-and-frame-time-display)
- [The bottom screen](#the-bottom-screen)
- [Missions: test hooks, frame rate and draw distance](#missions-test-hooks-frame-rate-and-draw-distance)
- [Pause, resume and the app lifecycle](#pause-resume-and-the-app-lifecycle)
- [Android](#android)
- [Debug facilities](#debug-facilities)

---

## Approach, goals and rules

**Goal.** The full game plays natively on the AYN Thor, built from the decompilation's C, not emulated, and the
Thor's second screen has a real job. The Thor runs Android 13 on 64-bit ARM. Held as it is played, the top screen is
1920x1080 (120 Hz) and the bottom 1240x1080 (60 Hz). Desktop Linux runs the same code and is the development and test
target; there the bottom screen is a second window.

**Approach (owner decision, 2026-12-13).** A thin C platform layer of our own: a libultra replacement, a display-list
renderer and an audio mixer, on SDL2 and OpenGL ES 3. Reason: the second screen is the point of the port and this
approach builds it in as a second drawing surface, and everything stays plain C. Rejected: libultraship (its own
archive format, no notion of a second screen, C++) and static recompilation with N64Recomp and RT64 (does not use the
decomp; RT64 does not run on Android).

**Rules that still hold.**

- No ROM bytes, extracted assets, game art, screenshots, game audio, or code translated from the ROM's microcode, in
  git, in shipped build output or in the APK (owner decision, 2026-12-13). The ROM is needed at run time only.
- No CPU or RSP emulation. Game code and the audio engine run as native C.
- Code copied from another project needs a licence that allows it. libultraship's Fast3D (MIT) may be used as a
  reference. GLideN64 (GPL-2) and AxioDL's GameCube MusyX decomp are read as descriptions of behaviour only and never
  copied. The Mario 64 PC port's renderer is not copied.
- A game-code fix is the smallest change that makes native behaviour match the N64's (a pointer type, a byte order,
  an N64 address). It never changes what the game does.
- Every enhancement is a setting that can go back to N64 behaviour, and only drawing and input may change: game logic,
  timing, spawning and NPC behaviour stay the N64's (owner decision, 2026-12-20; the full rules are at the top of
  [`../PLANS.md`](../PLANS.md)).
- Game code is edited in place and this repository does not promise a matching ROM (owner decision, 2026-12-20).
  Before that date every game change was a patch file applied to a copy of `src/`; that pipeline is gone.

**Non-goals.** A Vulkan renderer; iOS, consoles or other handhelds; an app-store release; online play, mods or new
content; pixel-exact RDP emulation (coverage, dither, exact blender rounding).

---

## The parts at a glance

| Part | Where | What it does |
|---|---|---|
| Game code | `src/`, `include/` | The decomp's C, compiled with clang and `-DTARGET_NATIVE` |
| Native headers | `port/include/` | Headers that come before the game's on the include path |
| OS layer | `port/src/os/` | libultra stand-ins: threads, messages, timers, PI, SI, VI, AI, SP, EEPROM |
| Memory | `port/src/rdram.c`, `port/src/host_memory.c` | The arena that stands in for RDRAM, the low block, the crash handler |
| Microcode interpreter | `port/src/gfx/` | Walks the game's display lists and builds draw records |
| GL backend | `port/src/gles/` | Draws the records with OpenGL ES 3 |
| Presenter | `port/src/present.c` | The thread that owns the GL context, the windows and the screenshots |
| Audio | `port/src/audio/` | The MusyX synth, the mixer that replaces the audio microcode, the output sink |
| Asset converters | `port/src/assets/` | Turn big-endian ROM assets into what native game code can read |
| Input | `port/src/input/`, `port/src/controls.c` | Pads, keyboard, the remap, input scripts |
| Bottom screen | `port/src/bottom/` | The Thor's second screen: flight HUD, performance page, medal page, logo |
| Settings and drawer | `port/src/settings.c`, `port/src/profiles.c`, `port/src/panel.c`, `port/src/drawer.c` | `settings.ini`, the profiles and the in-game settings drawer |
| Hand-written routines | `port/src/hand_asm.c` and others | C for the game's assembly-only functions |
| Android glue | `port/src/android/`, `port/android/` | `librs64.so` entry points and the app |
| Debug | `port/src/debug/` | Debug-only code, never linked into the app |
| Entry | `port/src/main.c`, `port/src/main_exe.c` | Options, start-up order, milestones |

---

## Compiling the game code natively

Source: `port/CMakeLists.txt`, `port/include/`, `port/src/overlay_sections/`, `tools/port/gen_stubs.py`.

**One build, every file.** CMake globs every `src/**/*.c` into the object library `rs64_game`. CTest
`native_object_count` compares the object count with the file count, so a new folder cannot be missed. The same
objects link into `build/native/rs64` and, on Android, `librs64.so`.

**Flags.** `-DTARGET_NATIVE` is the one macro that marks the native build. Game code is `-std=gnu89` with
`-ffreestanding -fno-builtin -fno-strict-aliasing -fwrapv -fcommon -DAVOID_UB -D_LANGUAGE_C` and the warnings for
integer and pointer conversions turned off. Port code uses the same list without `-ffreestanding -fno-builtin`. Both
carry `-ffp-contract=off` (so arm64 does not fuse multiply-add and change float results) and
`-fno-delete-null-pointer-checks`. The full table is in [`building.md`](building.md).

**Include order.** `port/include`, then a generated copy of `PR/gbi.h`, then `include`, then `ultralib/include`.

- `port/include/PR/ultratypes.h` shadows libultra's, whose `u32` and `s32` are `long` (64 bits on the host). It uses
  `<stdint.h>` types and `_Static_assert`s the sizes.
- The generated `PR/gbi.h` (in `<build>/port_include/`) is ultralib's with three `long` declarations made `int`
  (`Mtx_t`, `Gsetcolor.color`, the texture-rectangle words). CMake stops if ultralib's text no longer matches.
- `port/include/fp_asm_helpers.h` gives `fabsfAsm`, `sqrtfAsm` and `sqrtfAsmMovable` as compiler builtins; on the N64
  they are inline assembly.
- `port/include/rs64_native.h` declares everything game code calls in the port: milestones, asset loaders, byte-order
  helpers, widescreen and draw-distance helpers, test hooks.
- `port/include/compiler/gcc/` holds small `memory.h` and `string.h` stand-ins.

**The prelude.** Every game object and game test gets `port/include/rs64_game_prelude.h` through `-include`. It
brings in `stddef.h`, `stdint.h`, `rs64_native.h` and `fp_asm_helpers.h`, so game files never include those
themselves. CTest `game_prelude_only` checks that.

**Shadowing needs a clean build.** A new header in `port/include/` that shadows one further down the include path
needs `cmake --build build/native --clean-first`; ninja does not notice the shadowing.

**Assembly.** `INCLUDE_ASM` and `INCLUDE_RODATA` compile to nothing natively. The functions that existed only as
assembly (about 100, in seven blocks) are written as C from the assembly's behaviour, never from recompiler output:

| File | Routines |
|---|---|
| `port/src/hand_asm.c` | `zmemcpy`, matrix and vector helpers, `swizzleTextureRowsToTmem`, `floatToInt`, `__udivdi3`, `decrypt_ns_hmt` |
| `port/src/spline.c` | `evalCubicSplineAtTime` |
| `port/src/lit_faces.c` | `transformAndEmitFaceVertices` and its helpers: the game's CPU lighting |
| `port/src/collider.c` | `transformObjectColliderCenter` |
| `port/src/n64_libm.c` | `__sinf`, `__cosf` |
| `port/src/audio/` | The MusyX synth, pitch maths and GSM decoder (see [Audio](#audio)) |

Two behaviours to know: `floatToInt` truncates toward zero and returns `0x7FFFFFFF` for NaN and out-of-range values,
as the R4300 does with the trap off; `decrypt_ns_hmt` returns at once for a size of 0 or less. The difftests compare
these routines with the original code (see [`testing.md`](testing.md)).

**Symbols the N64 linker supplied.** `port/src/data_symbols.tsv` lists data the game reads that no C file defines.
`tools/port/gen_stubs.py` turns it into definitions: zeroed blocks, and rows marked `rom` that
`rs64_rom_symbols_load` (`port/src/rom_symbols.c`) fills from the user's ROM at start. `tools/port/gen_data_symbols.py`
builds the table from the matching build's ELF. `port/src/data_templates.c` defines a few font templates by hand.

**Missing functions.** `gen_stubs.py` also writes a stub for every function the game calls and nothing defines. A
stub prints `unimplemented: <name>` and exits 3 (`port/src/os/unimplemented.c`). An undefined data symbol fails the
build. `tools/port/undefined_symbols.py` keeps [`undefined_symbols.md`](undefined_symbols.md) as the list of what is
left, and CTest `undefined_symbols_current` fails when that file is stale.

**Overlays.** On the N64 the three overlays share one address range and are loaded one at a time. Natively all three
are linked into one program and the loader's DMA is skipped. To keep the N64's behaviour of fresh data on each load,
each overlay's data and bss go into their own sections: `port/src/overlay_sections/<overlay>.h` is force-included
into that overlay's files (`#pragma clang section`, with `-fno-common`). `port/src/overlay_state.c` copies each data
section at start (`rs64_overlay_snapshot`), and on every real overlay switch `loadOverlay` calls
`rs64_overlay_restore`, which puts the data back and zeroes the bss. Reason for this design: it gives the N64's
behaviour with no per-file work, and the alternatives (auditing statics, per-file reset functions) fail silently when
one is missed.

**Views of structs.** Game code often reads one struct through another. Natively these are fixed by field name, never
by N64 offset, and each gets a test that compiles the game file and checks the fields it reads
(`port/tests/test_game_*.c`). Many layout facts are `_Static_assert`s.

**Layout checks.** `port/layout_checks/<segment>_<file>.c` includes one game file and compares the structs in it that
describe the same memory, field by field (`layout_check.h`). The game objects depend on these files, so a field that
moves on one side only stops the build, on desktop and on Android. They are in `port/` so that game files gain no lines.

| Macro | Checks |
|---|---|
| `RS64_SAME_FIELD` | Same place and same size |
| `RS64_SAME_PLACE` | Same place; the sizes differ on purpose |
| `RS64_PLACE_INSIDE` | A field that lies some bytes into an array of the other struct |
| `RS64_AT` | A level-file struct keeps its N64 place |

When you add a struct that is a view of another one, add its fields to that game file's checks. The checks only cover
the pairs listed there. In game code, use a field name, or `offsetof` and `sizeof`, not a number added to an address.

---

## Memory

Source: `port/src/rdram.c`, `port/src/host_memory.c`, `port/src/gfx/addr.c`, `port/src/fn_handle.c`, `port/src/smoke_ramps.c`.

**Pointer width.** The game assumes 32-bit pointers and big-endian data. The port is 64-bit and little-endian.
Integer fields that hold pointers became `uintptr_t` where the game allowed it; byte offsets and sizes that assumed
4-byte pointers became `offsetof` and `sizeof`. Where a pointer must stay in a 32-bit field, the target is kept at an
address that fits (below).

**The arena.** A 32 MiB block mapped at the fixed address `0x10000000` stands in for RDRAM wherever the game works
with N64 addresses: the heap, framebuffers, loaded assets. Because the address is low and fixed, heap and asset
addresses fit in 32-bit fields. A pointer held in an `s32` survives only while its target is inside the arena.

**The low block.** A 1 MiB block at `0x0F000000` (`rs64_low_alloc`) holds the few things outside the heap that the
game addresses through 32-bit words, such as the smoke colour ramps and one string a cutscene sends as an address.

**Function handles.** Where the game keeps a function pointer in a 32-bit field, `rs64_fn_handle` gives a small
number and `rs64_fn_ptr` turns it back.

**The low-memory guard.** On desktop Linux and Windows `rs64_guard_low_memory` reserves every free range below 4 GiB with no
access before game memory is used, so a pointer cut to 32 bits faults at once instead of reading other memory. It is
off inside the Android app, where the runtime needs that space.

**Windows.** `port/src/host_memory.h` lists what each system does its own way: mapping a fixed address, finding the
program image, the low-memory guard and the crash handler. `port/src/host_memory.c` is the Linux and Android version and
`port/src/windows/host_memory.c` the Windows one. `port/src/windows/posix.c` and `rs64_windows.h` supply the POSIX calls
MinGW lacks (`pread`, `fsync`, a `rename` that replaces the target, an exact sleep), so the other port files stay the
same. The program is linked at a fixed address clear of the arena, so it never has to restart itself. Overlay data is
grouped by section name with a marker at each end (`overlay_state.c`), because Windows has no `__start_` symbols.

**Where the program sits.** Display lists hold 32-bit addresses of game globals, so the program image must not cross
a 4 GiB boundary and must not overlap the arena. On the desktop `rs64` checks this at start and re-executes itself
until it is placed well (the try count travels in `RS64_IMAGE_TRIES`). In the app the bounds come from
`dl_iterate_phdr`, and a bad placement asks the activity to relaunch once (see [`thor_app.md`](thor_app.md)).

**Crashes.** `rs64_install_crash_handler` prints the signal, address, pc and a backtrace, with the image's load
address so frames resolve with `addr2line`, and exits with 128 plus the signal number.

---

## The libultra stand-ins

Source: `port/src/os/`. The game uses about 55 libultra functions. They are written here against ultralib's
prototypes; the only ultralib source compiled is `ultralib/src/io/vitbl.c` (the VI mode table).

**Threads and messages (`thread.c`, `mesg.c`).** N64 threads run one at a time, by priority, and the game depends on
it. Each game thread is a host thread that waits on its own condition variable under one global mutex, so exactly one
runs. Ready threads are kept first-in first-out per priority. A switch happens only at an OS call. A message posted
from a host thread (VI, PI, a finished task) makes the receiver ready, and the switch happens when the running thread
next enters the OS; a full queue drops the message, as libultra's interrupt handler does. Messages live in the game's
own `OSMesgQueue` fields. The stack argument of `osCreateThread` is ignored.

- A bare busy-wait never yields, so the game's `while (1);` spins call `rs64_os_idle()` natively.
- The watchdog dumps every thread (id, entry symbol, priority, state) and aborts when a thread spins with no OS call
  for 5 s of processor time while another is ready, or 10 s alone. It stays quiet while the game is paused or a thread is blocked in a
  host call.
- `--timeout <seconds>` dumps the threads and exits 4. `RS64_OS_TRACE=1` prints every switch.

**Time (`time.c`).** `osGetTime` is the host's monotonic clock at 46,875,000 counts per second, less the time spent
paused.

**ROM and PI (`rom.c`, `pi.c`, `sha1.c`).** The ROM is read whole at start. It must be a `.z64` image with sha1
`ed42eed1ee2db646ff7ef94ba8c5421d164a4f0d`; byte-swapped dumps and other ROMs are refused with a message that says
which, and exit code 2. `osPiStartDma` copies from the ROM image.

**VI (`vi.c`, `choreographer.c`).** A host thread posts the game's retrace message 60 times a second.
`osViSwapBuffer` shows the frame whose colour image it names. In a window (and not with `--fixed-step`) retraces come
from the display instead: swap completion on the desktop, `AChoreographer` frame callbacks on Android.
`rs64_vi_display_frame` turns display frames at any refresh rate into 60 Hz retraces, and the timer thread stays as
the fallback when no display frame arrives for 25 ms. Off screen, headless and fixed-step runs always use the timer,
so tests are repeatable.

**SP (`sp.c`).** `osSpTaskStartGo` hands a graphics task to the renderer and an audio task to the mixer, each on its
own worker thread, and posts the SP event (and the DP event for graphics) when the work is done. `osSpTaskYield` is
modelled, so the game can run an audio task while a long display list is still being interpreted.
`rs64_sp_wait_idle` waits for both workers; pause and overlay switches use it.

**SI (`si.c`, `eeprom.c`).** Controller port 0 always reads as connected, even with no device, so the game never
latches "no controller"; ports 1 to 3 report nothing. The Controller Pak is always absent; the game saves to the
4K EEPROM. A Rumble Pak is reported on port 0 only when a rumble sink is set, which is on Android only.

**AI (`ai.c`).** A host audio clock consumes the buffers the game queues at the rate the game set, and posts the AI
event for each, even when nothing plays sound. So the game's audio thread never stalls a headless run.

**Others.** `gu.c` holds the three `gu` matrix calls the game uses, `libc.c` and `misc.c` small helpers, and
`exit.c` the one exit path (`rs64_exit`).

---

## Start-up and the boot path

Source: `port/src/main.c` (`rs64_main`), `port/src/main_exe.c`, `port/src/app_start.c`, `port/src/exit_at.c`.

The order in `rs64_main`:

1. Check where the program image sits (re-execute or relaunch if needed) and reserve low memory on the desktop.
2. Install the crash handler and parse the options ([`running.md`](running.md) lists them).
3. Load and check the ROM, then fill the ROM-backed data symbols.
4. Set the save paths, load `settings.ini`, apply overrides from options, and mount an HD pack if HD textures are on.
5. Pick the present mode (window, off screen or headless), load the bottom screen's art, start the presenter.
6. Open the audio sink, hook the renderer to graphics tasks, choose the pacing, start input.
7. Snapshot the overlay data and call `rs64_os_run(rs_main)`: the game's own boot function runs as the first game
   thread, and from there the game starts its threads as on the N64.

Natively the game's boot skips clearing bss (the host zeroes it) and the boot DMA.

**Milestones.** Game code and port code call `rs64_milestone("<name>")` at fixed points; each prints
`milestone: <name>` on standard output. Tests, `--exit-at`, `--pause-at` and input scripts key off these names, never
off time, because load times differ between machines. `tools/port/gen_milestones.py` collects the names from the
source at build time, so an input script that waits for an unknown name fails when it loads. The list is in
[`running.md`](running.md).

**Exit codes.** 0 normal; 1 bad options; 2 bad ROM or memory placement; 3 an unimplemented function was called;
4 timeout; 77 no EGL for a screenshot; 128 + signal after a crash.

---

## The renderer

Two layers. `port/src/gfx/` interprets the game's display lists and produces draw records that know nothing about GL.
`port/src/gles/` draws those records with OpenGL ES 3.

### The microcode interpreter (`port/src/gfx/`)

The game's graphics microcode is Factor 5's own. It is Nintendo's older F3D plus Factor 5 commands (a vertex colour
base, a triangle generator over packed grids, triangles with inline colour and texture data, a rectangle built from a
vertex, and others). The command formats are in [`f5_microcode.md`](f5_microcode.md).

**Design (owner's pick).** The microcode's behaviour is rewritten in C by hand, one function per command, from the
game's own code that builds each command and from published descriptions. Where the two disagree, the game's code
wins. Rejected: patching the game to call a renderer API (many changes in the hardest drawing code) and emulating the
microcode and RDP at run time (heavy on the Thor, and it blocks widescreen and the second screen).

| File | Job |
|---|---|
| `task.c` | Runs one graphics task: interpret, then hand the frame to the presenter; `RS64_GFX_STATS` |
| `interp.c` | Walks the list, dispatches commands, keeps RSP and RDP state |
| `geometry.c` | Vertices, matrices, triangles, the grid generator |
| `ground.c` | The rounder shape of a ground tile |
| `rect.c` | Rectangles and texture rectangles |
| `tmem.c` | Texture memory as the N64 has it, with the odd-row word swap; texture loads |
| `texture.c` | Decodes TMEM into RGBA: RGBA16/32, CI4/CI8 (both palette types), IA4/8/16, I4/I8 |
| `addr.c` | Resolves 32-bit addresses; image placement checks |
| `frame.c` | The draw-record frame (`Rs64GfxFrame`) |
| `mips.c` | Which textures get smaller copies for the SHARP texture filter |
| `static_model.c` | The table of static models: port-owned copies of vertices, indices and groups |
| `vi_place.c` | Where the picture sits in the VI's visible area, and the even zoom for bordered pictures |
| `hd_pack.c`, `hd_find.c` | HD texture packs |

**Display lists stay as the game writes them.** `Gfx` is 8 bytes with 32-bit words, because commands carry inline
data words. The interpreter resolves each 32-bit address as: inside the arena, used as is; a segment address, through
the segment table; otherwise an address in the program image, taking the high 32 bits from the image's load address.

**Robustness.** An address that resolves nowhere is reported with its opcode and list offset, and that command is
skipped. The walk stops after 1,000,000 commands or a call depth of 32. A load larger than TMEM (4 KiB) is clamped.
An unknown opcode is counted and skipped; `RS64_GFX_STATS=1` lists every opcode with `handled yes|no`, and the boot
tests fail on any `no`.

**Lighting and fog.** The game lights vertices on the CPU (`transformAndEmitFaceVertices` writes the colour block),
so the interpreter needs no lights. Fog arrives by move-word commands and is carried in each vertex's shade alpha.

**Texture data stays in N64 byte order.** The renderer reads texels as TMEM bytes. Game code that writes 16- or
32-bit texture or palette data on the CPU would write host order, so each such store has a fix in the game file
(`jfif_handling.c` and `texture_loader.c` so far).

**Port-only words.** The game writes a few extra display-list words that only this interpreter understands
(`RS64_WIDE_MARK_*`, `RS64_FAR_SKY_MARK` in `rs64_native.h`). They mark which screen area a draw belongs to, shift or
stretch a HUD element for widescreen, and mark the far sky. They are written only when the matching setting is on, so
at defaults the lists are the N64's.

### HD texture packs

`hd_pack.c` mounts a zip or a folder of KTX2 textures with a binary index. The game tags texture addresses with asset
keys as it loads them (`rs64_gfx_tag_texture_addr` and friends), and the renderer swaps in the pack's texture when a
tagged one is drawn. With HD textures off, decoding and drawing are unchanged. The pack format, the backdrop rules
and the MENU ART setting are in [`hd_pack.md`](hd_pack.md); how a pack is found is in [`running.md`](running.md).

### The GL backend (`port/src/gles/`)

| File | Job |
|---|---|
| `draw.c` | Draws a frame: vertex upload, state changes, texture cache, scissors, side bars |
| `shader.c` | Builds a shader per combiner and blender mode on demand, cached by mode |
| `warm.c` | Builds the 16 shaders most missions use, and 10 more with sun shadows on, before the first picture, so none is built as a level starts |
| `egl.c` | Off-screen EGL contexts (surfaceless first, then a pbuffer) |
| `msaa.c` | The multisampled target for anti-aliasing |
| `supersample.c` | The double-size target for supersampling |
| `land.c` | Colour, bumps and relief light on the ground, by the level's look in `port/src/land_look.c`, from the map `port/src/land.c` makes of a level's heights and the grain picture `port/src/land_grain.c` makes |
| `glow.c` | GLOW: the small picture of the lights and its blur. `draw_lights` in `draw.c` fills it, with the solid shapes joined and drawn black |
| `grade.c` | Colour grading of the 3D scene, before the 2D is drawn |
| `sky.c`, `sky_shader.c` | The new sky: its settings per level, the cloud map and the shader |
| `model.c` | The GPU buffers of static models, and their place in the picture |
| `scale.c` | Scaling rules for sizes above 320x240 |
| `gpu_timer.c` | GPU time for the performance numbers |

- An unknown combiner builds on demand. If a shader fails to compile, the draw falls back to vertex colour.
- The backend keeps a shadow of the GL state and skips calls that change nothing. Per-draw constants travel in one
  uniform block. Adjacent draws with equal state go out as one call.
- A lost GL context is handled: shaders are rebuilt and cached textures uploaded again on the next frame
  (`rs64_gles_context_lost`).

### The new sky

At SKY REAL, a level with a table in `gles/sky.c` gets its sky from a shader. Working clouds out for every pixel of every
frame is too slow for the Thor, so they are painted into a square map of the whole sky dome, up to 1024 pixels a side,
1/128 of it every picture, or 1/256 when the clouds have `separate` colours, which cost more. When a map is full the sky fades to it while the next is painted. Between paintings the map
slides with the wind and the camera, so the clouds move evenly. With `streaks` the clouds are bands around the horizon
(`sk_ring`), which slide less the stronger they are and change shape over time instead. The first map is painted whole, when the level starts. At `streaks` 1 nothing slides, so a jump of
the camera does not paint the map again.

The sky's own draws are found by their far depth (`rs64_gles_sky_kind`) and get the new shader; anything see-through
there, such as Barkhesh's moon, is hidden by the clouds in front of it. The clock is game time, so a paused sky stands
still. How a level's sky is tuned is in [`sky_tuner.md`](sky_tuner.md).

### Static models

A static model stays in GPU buffers, and the vertex shader puts it in place, so its cost on the CPU does not grow with its
triangles. `rs64_model_add` (`gfx/static_model.h`) copies a shape into a table of 1,024 and returns a number that is not
given again until a slot has been reused 16,383 times. A shape is vertices (place, normal, texture place, colour; places
and texture places in the units of the game's display lists), 16-bit indices, and up to 256 groups. A group is a range
of indices that is drawn with one render state.

The state is not in the shape. The display list keeps the game's own state, texture commands and faces, and
`RS64_MODEL_MARK` stands before the faces of one material ([`f5_microcode.md`](f5_microcode.md)). While the model exists,
the interpreter gives the mark its own draw, copies the matrices, fog numbers, lights and index range into the frame, and
steps over the faces up to the next mark or the end of that list. When the model is gone it draws the faces, so removing a
model can never leave a hole, whatever lists are still on their way.

**The game's side** is `mesh_cover.c`. `submitSceneNodeRender` calls `rs64_mesh_cover` before the faces of each opaque
material. It asks the model source for a model the first time it meets those faces, and writes the lights and the mark. It
writes mark 0, which leaves the faces to be drawn, when:

- the mesh's vertices or colours are rewritten each frame or alternate (mesh flags 0x20, 0x40, 0x200, 0x80, 0x100);
- the faces differ in culling, lighting or lit material, or there are more than 8 direction and point lights;
- the faces' places, normals, texture places or colours have changed since the model was made. That model is removed, and
  those faces are left alone until the mesh is released.

See-through faces, flat meshes and sprites never reach it. `rs64_mesh_uncover` removes a mesh's models when the game rewrites
a kept list, and `rs64_mesh_forget` when a mesh is released, or an object file is freed or loaded over the same memory.

**Lighting and fog** are in the vertex shader and copy `lit_faces.c` and `rs64_gfx_fog_alpha`. Lights go in the list just
before the mark (`model_lights.c`), in the mesh's own space. **Glow** draws models for depth, and the **sun's** two depth maps
draw them as casters without culling, as they do faces.

`gles\/model.c` uploads a model when it is first drawn and again after a lost context, and deletes its buffers three pictures
after the last one that used it, once it has been removed.

The only model source so far is debug code: `RS64_STATIC_MODELS=1` builds each model from the mesh's own faces at run time.

### New buildings

NEW BUILDINGS on the LOOK page (`look_buildings`) draws ten Mos Eisley buildings (levels 0, 16 and 20), the eight
Corellia buildings (level 3), sixteen Taloraan models (level 10: buildings, platforms, canisters, balloon and turret),
the eight Gerrard V buildings (level 4), the twelve Kile II buildings (level 7), the five Calamari buildings (level 15),
the four Thyferra buildings (level 14), Jabba's palace (level 0), the Imperial bunker (11 levels),
the searchlight tower (levels 5, 6, 9, 11, 13 and 14) and the rubble that destroyed buildings leave (18 levels) from new models.

- **The models** are in `port/data/new_buildings.bin`, built into the program by `new_buildings_data.c`: 137 ETC1 pictures and,
  for each building, vertices, indices and groups, for one distance (Corellia: three). `tools/port/new_buildings/export.py` makes the file from
  the designs in `mos_eisley_worn.py`, `corellia.py`, `taloraan.py`, `gerrard.py`, `kile.py`, `calamari.py`, `thyferra.py`, `jabba.py`, `searchlight.py` and `rubble.py` (about 8 minutes the first time, then under 3: packed pictures are kept in `build/new_buildings/packed`; it needs `numpy` and `Pillow`, and the palace's paint from `bake.py`, below). It turns every surface towards open air, because
  the designs were drawn with both sides lit. Buildings and ships together may have 255 pictures (`RS64_MODEL_PICTURES`; a
  model without one is black), and `test_new_ships` counts them.
- **Mos Eisley comes from Blender:** `mos_eisley_blender.py` builds each of the ten twice, a worn, detailed one and a plain one with few triangles, and
  bakes the first onto the second as one picture with its shadows. It writes `mos_eisley_models/`, which `mos_eisley_worn.py` reads. To make one again:
  `blender -b --factory-startup --python tools/port/new_buildings/mos_eisley_blender.py -- b_me4_hi` (about a minute each, one Blender at a time), then
  `test_mos_eisley_blender.py` and `export.py` in WSL. Run that test by hand: CTest's Python has no `numpy`. `PAINT` sets each picture's brightness,
  measured in the game over level 0 from eight sides: 4 to 11% above the originals, the vaporator 4% below. The older set in `mos_eisley.py` is no
  longer in the game, but its pictures and heights are still used.
- **Rubble:** `rubble_blender.py` makes the four wrecks (`bld_a_dst`, `bld_b_dst`, `bld_c_dst`, `fueltnk_dst`; 568 to 886 triangles each) the same way as
  Mos Eisley's and writes `rubble_models/`, which `rubble.py` reads; `test_rubble.py` checks them by hand in WSL. Unlike the other new buildings
  they take the ships' light and the level's tint (0x400 in the file), because the same four appear in 18 levels. Wrecks that the level squashes to nothing stay hidden.
- **Cropped rubble:** the level sets the size of each wreck on each axis, from stumps to sheets 50 times as wide as they are high. When the three axes differ
  by more than 26% the renderer (`whole_model` in `geometry.c`) asks `gfx/rubble.c` for rubble made to that size. It crops a 16 by 16 picture of debris
  to the footprint, lets the heap fall to the ground at the edge, runs a broken wall round the outline, and adds slabs, stones and beams at their real size.
  Each size is made once and matched within 0.4%, because the size read from the matrix wobbles by about 0.02% as the camera turns. `NATURAL` lies where no level has a
  wreck: at 1.25 some changed shape from view to view. `rubble_field.py` bakes the two pictures (`rubble_field`, `rubble_walls`) in Blender, and the entry
  `rubble_kit` in the file carries them. `SHEETS` in `rubble.py` sets their brightness. CTest `test_rubble` checks the sizes and that nothing is stretched.
- **Bunkers:** a level stores the Imperial bunker at its own proportions and then scales each copy on each axis, so only the finished size says what it
  looks like: 13 shapes, from 1.8 to 6 times as wide as high. `ibun` in `kile.py` makes each one (`i_bun_<width>x<depth>` in the file, in hundredths of the height)
  from the approved Kile II design: the same parts in the same places, the door across the whole middle, and bars repeated, not stretched. `new_buildings.c` gives each
  level's mesh a kind of its own (5 to 7, in the same bits as the rubble's) and the renderer asks `gfx/bunker.c` for the shape nearest to the finished size. Their light
  follows the level (`rs64_bunker_tint`, from the brightest colour the level leaves on the original, up to 1.2 times level 7's), which other painted buildings do not. CTest
  `test_bunker` checks the choice; `test_bunker.py` checks all 13 models and the searchlight by hand in WSL.
- **Searchlight:** `searchlight.py` builds the lattice mast, the flared lamp of the landing platform in Return of the Jedi, and the beam. The beam has the original's
  shape, fades with distance and is see-through (`SOFT`, 0x800, with the alpha of each corner from `see_through`). It is also `LATE` (0x2000): the game
  draws each object in two turns, solid parts first and see-through parts after the whole scene, and a late group waits for the second.
- **Finding them:** `rs64_hob_load` offers each file's objects to `new_buildings.c`, which matches the object names and keeps the
  mesh. Some levels use a building at another size, so the model is scaled to the height of the original mesh. A model with a footprint in the
  file (`FOOTPRINTS` in `kile.py`, stored after the last building) is used only where the level keeps its proportions: several levels stretch the
  barracks, silos and fuel tank, and those keep the original. That is
  about meshes of another shape. A copy that the level itself places at a stretched size, as most of Calamari's are, needs nothing: its matrix
  stretches the new model too. The far vaporator
  card `b_vap_lo` gets the vaporator.
- **Moving parts:** a mesh of the object after the first is looked up as `name/1`, `name/2`. The Taloraan turret has three
  (base, dome and gun), so the game still turns the dome and aims the gun.
- **Drawing them:** level buildings have their display lists built once, when the level loads. So the choice is made when the
  frame is put together: `beginFrameDLChunk` writes `RS64_WHOLE_MARK` before and after the call of a mesh's list. The interpreter
  draws the model at the first triangle in that list and steps over the rest. The switch therefore works in flight. If the model
  is missing, the original faces are drawn.
- **Light:** the level's first light gives the direction, and the brightest face colour the level left on the original gives the
  tint. The models cast and take sun shadows.
- **Night buildings:** Corellia's groups carry `GLOWS`. They take no light, tint or sun shadow from the level: `export.py`
  paints the night light and the lit windows into their pictures and corner colours. They still cast shadows.
- **Painted models:** Taloraan's, Gerrard V's, Kile II's, Calamari's, Thyferra's and the palace's groups carry `PAINTED`. They take the level's light direction but white light and no tint,
  because the pictures already have the original's baked colours. `BRIGHTNESS` in `taloraan.py` brings each model to the
  original's brightness, measured in the game. In `gerrard.py` and `kile.py` each building has two values, for the sides turned to +x and +z
  and for the others, because the originals are shaded differently on each (Gerrard V: dark blue on the first, warm on the second). A part with
  a glow of its own in such a design (the bunker's light strips, the bacta tank's windows) becomes a `GLOWS` group, so it stays bright on dark walls. Calamari's
  originals are shaded by direction, with bright tops and one dark side, so `face_light` in `calamari.py` gives each face its brightness from the
  way it points, and paints the shadow under the spire's roof. `thyferra.py` and `jabba.py` have the same.
- **Baked paint:** the palace has two 2048 x 2048 pictures of its own, one spot for each face, with wear and soft shade painted in by
  Blender: `tools/port/new_buildings/bake.py jabba b_jab_hi`. They are in `build/`, which git ignores, so run it before `export.py` on a
  fresh checkout. `export.py` stops if the paint is missing or older than the model.
- **Distance:** the close, most detailed model is drawn at every distance (`WHOLE_LEVEL` in `geometry.c`). The file also
  holds a middle and a far model for each Corellia building, which nothing draws.

### New ships

NEW SHIPS on the LOOK page (`look_ships`) draws the twenty-two models of `tools/port/ships` in place of the originals: the nine
craft, the TIE fighter and the TIE bomber, the wingmen's own copies of the craft, the AT-AT, the AT-ST,
the AT-PT, the Imperial shuttle, the Imperial probe droid, the Imperial gun turret and missile turret, the Rebel shield
generator, the landspeeder, the dewback with its rider and the Blockade Runner.

- **The models** are in `port/data/new_ships.bin` (81 MB, one 2048x2048 ETC1 picture for each ship), in the format of the new
  buildings. `model_book.c` reads both files. To make it: `game_export.py` in Blender writes each moving part and how open to
  the sky each corner is, then `game_pack.py` in WSL puts a ship's paint on one picture and writes the file. Each part is one
  draw, and a part with its own light has a second one (`GLOWS`): the materials in `SHINES` in `game_pack.py`, which `BRIGHTNESS`
  leaves alone. The Falcon's engine band and the shuttle's two engine bars have it.
- **Contact shadows in the paint:** for the sheets in `LAID` in `game_pack.py` (the Falcon's top and underside) the shade between
  pieces is worked out for every dot of the paint. Shade kept only at the corners of large plates smears into soft smudges.
- **The pilots** come from one seated figure, `tools/port/ships/pilot/figure.npz`, dressed by `crew.py` from four pictures beside it.
  To make them again, unpack the download and run `pilot_pose.py` (Blender: pose, trim) and `pilot_paint.py` (WSL: outfits) on
  it. They are changed from "Star Wars X-wing Rebel Flight Suit (rigged)"
  (<https://sketchfab.com/3d-models/star-wars-x-wing-rebel-flight-suit-rigged-efa36772d0984634ac6ed8a0e95f8d14>) by tegnemaskin
  (<https://sketchfab.com/tegnemaskin>), licensed under CC BY 4.0 (<http://creativecommons.org/licenses/by/4.0/>). Keep this credit
  and `pilot/license.txt` wherever the models go.
- **Which part goes where:** the table `parts` in `new_ships.c` names the object, its number of nodes, the number of the mesh
  and the model, or hides a mesh the new model covers (windows, chrome). Engine glows and flames stay the original's,
  except the Falcon's: its light card becomes `falcon.glow`, nested see-through shells made by `halo` in `game_pack.py`
  (white inside, blue outside, group flag `SOFT`). It does not flicker with the card. The shuttle's light cards are part of
  the original's body, so its new body brings its own: a third, soft draw made by `bars`. The
  number of nodes keeps the Buick, whose object is also called `vwing`, and the small snowspeeder in the file `opkg`.
- **Walkers:** the AT-AT, AT-ST and AT-PT are one part for each joint, modelled round that joint. The table `walkers` in `new_ships.c`
  goes by the joint's number, because the game draws them at several distances with fewer joints each time. Where a distant copy
  has lost a joint (`lacks`), its neighbour gets a model that holds both pieces. `walker_pose.json` has the standing pose, which
  Blender uses for pictures and for how open to the sky each corner is. Large flat panels get one such value, or they show dark triangles.
- **Turrets:** `gunturret.py` and `misturret.py` share the tower in `turret.py`. `turret_plates.py` cuts each wall into plates; the paint and
  the raised pieces use the same cut, so change both by its seeds. The game tilts the guns 0 to 45 degrees round the middle of the head, which is
  also the middle of the toothed drums. A destroyed missile turret becomes the gun turret's wreck, as in the original. The wreck stands
  40 units to the side in Blender, so the tower does not shade it; `TILTS` moves it back.
- **Shield generator:** the original (`r_pgn_hi`) is one shape at four sizes, squeezed along its length on levels 5 (half) and 18 (nine tenths).
  `fit` in `new_ships.c` measures the mesh the level loaded, scales the model to it and picks `generator`, `generator.mid` or `generator.half`;
  `SQUEEZED` in `game_pack.py` makes the last two. `generator.py` builds it four times larger (`GROWN`), so bevels and contact shade fit it.
- **Shield dome:** not a model but a shader, part of the remaster with no row of its own (`rs64_look_remastered`), whatever NEW SHIPS says. `npcShieldUpdate` hands each dome's clock, height and hits to `port/src/gfx/dome.c`
  (`rs64_dome_show`, `rs64_dome_hit`), `rs64_building_words` marks the display list, and `add_dome` in `geometry.c` puts a round shell in place of
  the 200 faces: a halo, then the far side, then the near side. `port/src/gles/dome.c` draws it. The rising ring and the four sweeping bands come from
  the dome's clock; the hits and the shut-down are the game's own. The World Devastators' shield parts keep the N64 effect.
- **Lean models:** the game draws the turrets, the shuttle, the AT-PT and the shield generator from `lean.py`, with about half to two thirds of the triangles of the full ones in
  their own files. It leaves out small bevels, uses fewer steps on round pieces (`kit.LEAN`, `kit.fine`) and drops every face that no one can see. The turrets
  are checked together at every gun angle with the ground under them; each part of the shuttle and the AT-PT is checked alone and from all sides, because wings and
  legs move. The generator stands on the ground (`GROUND`). The shade is worked out before the hidden faces go. `game_export.py` and `detail.py` use the lean shapes for the ships in `lean.SHIPS`.
- **Landspeeder, dewback and Blockade Runner:** `level_page.py` turns and scales each to the box of its original (`BOXES`). Their contact shade is in the
  paint (`skin.py`), so `game_export.py` adds none. `slim.py` drops every face nothing outside can see and merges flat areas. The landspeeder has a size of its own
  in the files of levels 0, 16 and 20 (20 places none at the start); `fit` in `new_ships.c` scales it. Its windscreen (`PANES` in `game_pack.py`) is a second, see-through draw with both sides.
- **The Blockade Runner's engine lights** are the game's own glows (`glwa`), one for each engine. The original has ten and the film ship eleven, so `rs64_ship_glows`
  gives the ship eleven and `rs64_ship_glow` puts them behind the new engines (`runner_lights`). With the originals showing, the ten stay at their own places and the eleventh is not drawn.
- **Hinges:** the game moves the original's nodes, so wings, flaps, guns and brakes follow. Four flaps have a tilt stored in
  their node; `TILTS` in `game_pack.py` takes it out of the model.
- **Light:** the original ships have their light in their face colours, multiplied once when a level loads. New
  ships (`TINTED` groups) take the sun and the light all round from the level: `rs64_light_on` in `level_light.c` works them out from
  the level's own colours. In menus the light is white (`own_light`). The ship's brightest colour or the level's
  dimming, whichever is darker, scales it. Shaded sides are brighter than the buildings'. `BRIGHTNESS` in `game_pack.py` sets each ship's paint, measured in the game.
- **Distance:** the same model is drawn at every distance, apart from the walkers' merged pieces.
- **SHIP DETAIL** (`ship_detail`) picks the full models or the `low` ones, about a fifth to a third of the triangles, on the same
  picture. `detail.py` (Blender) makes them: it drops tiny pieces, thins the rest and leaves the parts in `KEEP` alone, such as
  the snowspeeder's barrel teeth. In the file their names end in `l`. `detail_page.py` (WSL) writes a page that shows both in 3D.
  The walkers, the shuttle, the turrets, the shield generator, the probe droid and the Falcon are built again in a plain form (`kit.SIMPLE`: no bevels, half the sides) and
  lose their smallest pieces instead, about a third to a half of the triangles (the lean ones start from their lean shapes), because thinning bent their guns and plates.
- **Not replaced:** the TIE droid, the cockpits, the Buick, the wrecked Y-wing of the cutscenes, the AT-ST's wreck (`atstdest`), the other turrets and the
  other shuttles (`v_hls_hi`, `mshuttle`, `raptor`).

### Ground people

The stormtroopers, civilians and Rebel pilots on foot are 3D models in place of the original's two crossed picture cards (`gt_strun`, `gt_stsht`,
`gt_civrun`, `gt_rprun`), in missions and in the hangar. Like the shield dome they are part of the remaster with no row of their own (`rs64_look_remastered`).

- **The models** are in `port/data/new_people.bin` (7 MB, the format of the new ships): one trooper, six civilians and five pilots, 480 to 552 triangles each, with a 768x512 picture each.
  `tools/port/people/mock.py` makes them in Blender (see [`decisions.md`](decisions.md), "Ground people") and `export.py` writes the file in WSL (15 seconds).
- **Poses, not bones:** each pose is a full copy of the corners, and its group's level is the pose's number: 20 for a run, then 30 for the trooper's shot. So one person is one
  model in the table, and the word `RS64_WHOLE_POSE_MARK` picks the group to draw. In the file the entry's height is the length of a stride.
- **Who is who:** `new_people.c` knows the cards' meshes from the file that loaded them. `traverseSceneGraphRecursive` tells it each object before it is drawn (`rs64_people_object`) and which lists
  that object got (`rs64_people_drawn`); `beginFrameDLChunk` asks for the words of each list. Each new object gets the next look of its kind, so a crowd is an even mix and nobody changes while they live.
- **Running** follows the ground they cover, so feet do not slide. **Shooting** follows the game's own picture clock (`getPoolEntryPhase`), so the flash comes when the game fires.
- **Light:** the ships' light and the level's tint (`TINTED`), and only outer faces are drawn (0x1000 in the file, `closed`), because the cape's two sides lie close together. The flash is a `GLOWS` and `SOFT` group.

### Making another new model

What went wrong before, so it does not happen again:

- **Know which light the model gets.** `GLOWS`: none, all light is painted in. `PAINTED`: white light, no tint. `TINTED`: the level's
  light, made for ships. No flag: the warm light and the tint. The game dims every side that faces away from the sun. The
  originals mostly have their light painted in, so they stay bright all round.
- **Set the brightness in the game, never on a preview page or in Blender.** The new ships were first matched on a page with
  another light. The paint was darkened there and the game's light dimmed it again: they came out 17 to 46% darker than the originals.
- **How to measure:** take the same `--fixed-step` picture with the old model, the new model and no model. The pixels that differ from
  the last one are the model. Compare the average brightness of old and new, from all sides (eight views round the model were
  used for the ships). One side is not enough: the T-16 was right on average and far too dark from the front.
- **Aim** for about 5 to 15% above the original's average, so the shaded sides do not look dark next to it. Go higher if the shaded side
  is the one the player sees.
- **Check dark and bright levels** before calling it done, for instance 3 and 13 (dark) and 16 and 18 (bright), and look at the
  pictures as well as the numbers.
- **Change paint with the model's own `BRIGHTNESS`**, not the light in `level_light.c`: that light is shared by every model with the same flag.
- **Pin it with a test**, like `the_paint_has_the_brightness_measured_in_the_game` in `test_new_ships.c`.
- **Look at the paint the right way up**, at moving parts, and at the model from close by. Compare every face with the original.

### Render size

One render target at the picture's exact size. 3D and 2D are drawn into it in the game's own order and the window
shows it 1:1. Rejected: 3D at full size with 2D at 320x240 (the game mixes 2D and 3D within a frame, and 2D would
stay blocky) and a whole multiple of 320x240 scaled up (soft).

The size rule (`port/src/viewport.c`): `--render-size` wins; otherwise in a window it is the picture area of the
drawable, never below 320x240; off screen it is 320x240, so every golden image stays at N64 size. The RESOLUTION
setting's N64 value keeps 240 lines in a window too. The presenter rebuilds the target when the wanted size changes.

Three rules make large sizes correct (`scale.c`, `shader.c`): the decal depth offset grows with the target height;
both edges of a scissor are rounded the same way so neighbouring areas meet; point-filtered 2D is sampled so texels
look equally wide at uneven scales. At 320x240 all three are off and the output is unchanged.

### Widescreen

Source: `port/src/widescreen.c`, `port/src/screen_area.c`, `port/src/viewport.c`, `port/src/gfx/vi_place.c`.

The WIDESCREEN setting is Off, 16:9 or Fill. It gives a wider render target and a wider projection with the same
vertical view, widens object culling to match without changing what is active, and keeps 2D at its 4:3 proportions:
HUD items that sit against an edge move out with it. The picture is never stretched and no HUD element is cut off.

Every screen fills the display when widescreen is on (the "full screen everywhere" rulings in `decisions.md`):
bordered pictures such as cutscenes and menus are zoomed evenly, flight is zoomed until its visible lines fill the
height, full-screen fades and the end-of-level swipe are stretched across, and 3D screens draw into the sides. The
title, menus and results keep black sides unless an HD pack supplies wider backdrops. With widescreen off none of
this runs.

**Behind the sky.** At every widescreen setting, `sky.c` fills the whole view with the level's haze colour before the sky
is drawn, so a gap between the sky and the ground shows haze, not black or the last picture. With widescreen off the
last column and row are left out. Level 10 has no fill: its closed sky covers the view. With widescreen on, all eight parts of the sky are drawn (`boot_fixes.md`, "Black triangles beside the
horizon").

### Other picture settings

- **Anti-aliasing** (`msaa.c`): 3D is drawn into a multisampled buffer and resolved before anything reads it, so
  screenshots and the panel are unaffected. Off means no extra buffer. At 2x and 4x the edges inside cut-out textures
  are smoothed too: `shader.c` gives each edge pixel a share of its samples (`GL_SAMPLE_ALPHA_TO_COVERAGE`).
- **Supersampling** (`supersample.c`): the game picture, 2D included, is drawn at twice the width and height and
  averaged down into the usual target as the last step, after grading and anti-aliasing. Screenshots, the window and
  the panel read the usual target and never see the big one. Off, or too big for the GPU, means no extra buffer.
- **Texture filter** (`gfx/mips.c`): SHARP gives ground, ships and buildings smaller copies of their textures so they
  shimmer less far away. N64, the default, draws as before.

---

### Lamp light

LAMP LIGHT on the LOOK page (`look_lamps`) lets the game's lamps light ships and buildings; the game itself uses them for the ground only. `port/src/lamps.c` holds a copy of every
lamp: `load_level_hmp` puts in the level's own, and `terrainPointLightNpcHandler` puts in, moves and takes out those of explosions and bolts. For the flight camera it picks
the nearest 16 within 110 units and `setupCameraMatrices` sends them to the renderer. `lamp_light` in `gles/sun.c` adds them up for every pixel of an object, with the
game's own fall-off, and the light goes on after the sun's shadow, so a lamp shows in the shade. The ground is left alone. Bolts (`_laser`, `engybeam`) are
marked bright by the casts word and take none. With no lamp in reach the picture is the same as at OFF.

### Hill shadows

HILL SHADOWS on the LOOK page (`look_hills`) works with SUN SHADOWS at any setting. Hills are not drawn into the shadow maps, which reach only 16 units. Instead
`rs64_land_shade` (`port/src/land.c`) walks once over the level's height grid, away from the sun, and notes four things for every quarter unit: how deep the ground is in
shade, how high the shade reaches, how soft its edge is (softer further from the hill) and how far the ground faces the sun. `gles/hills.c` keeps them in one
texture, made again when the level or its sun changes. `hill_shade` in `gles/sun.c` reads it once a pixel: the ground by depth, ships and buildings by their
height. Where a hill hides the sun completely, the 24 reads of the shadow map are skipped. `strength` in
`Rs64LandMap` says how much of the shade a level takes: all of it, or a quarter on Kile II.

### Film trench

FILM TRENCH on the LOOK page (`look_trench`) works on level 17 only. `port/src/trench.c` builds it once from the level's height grid: walls, floor and surface out of panels,
about 600,000 triangles in 289 parts, always the same. No panel stands where a ship can fly, so what you hit does not change. It also draws one relief picture (4 units
wide, 1024 texels) that holds how the sun lights fine detail on the floor, on walls along x and on walls along z, and makes panelled models for the blocks `i_mod5`,
`i_mod6` and `i_bld2`.

`gles/trench.c` draws the shell where the game's first ground triangle would be and leaves the game's ground out. Parts out of view are skipped. Small
pieces stand out in full up to 16 units and sink into their panel by 32, where they are no longer drawn; `w` in that shader is 256 per unit. Parts past the game's
far limit are drawn first with a depth range of their own, which is then cleared, or into a thin band of depth if the game has already drawn something nearer than
its stars. No two visible faces may share a plane, and every inner corner has a post behind it: without them the walls blink (`test_trench`). The tiny wall lights have a picture of their own, so they dim with distance; sharing the shading's channel behind a cutoff made them blink (`test_gles_trench`). The shadows of the walls come from one
4096 x 4096 depth map of the whole level, drawn once; ships and blocks still use the sun's own maps. The sun itself moves: `rs64_light_towards` asks
`rs64_light_film` first, so ships and shadows follow it. The colour grade is `rs64_grade_film`.

## Presenting frames

Source: `port/src/present.c`, `port/src/png.c`.

The present thread owns the GL context. The renderer submits finished frames to it; two can be in flight, and a
submit blocks only while both are queued. A frame is shown when the game calls `osViSwapBuffer` with its colour
image.

Three modes: **window** (SDL2, the default when `DISPLAY` or `WAYLAND_DISPLAY` is set; 960x720 on the desktop),
**off screen** (EGL, used for screenshots without a window) and **headless** (no GL at all; frames are interpreted
and dropped). Without SDL2 in the build, or without a display, there is no window: the run is headless, or off screen
when a screenshot is asked for.

Screenshots are written when the run exits, as 8-bit RGBA PNGs by the port's own writer. With `--exit-at`
the picture is always the second frame the game sends after the milestone: the game stops there (`rs64_frame_sent`) and
the present thread writes the picture when that frame is drawn. Frames still queued at the milestone do not count.

The same thread draws the bottom screen ([below](#the-bottom-screen)) and, over the finished frame at window size,
the frame-time display and the settings panel (`port/src/window_text.c`, `port/src/quads.c`).

---

## Audio

Source: `port/src/audio/`, `port/src/os/ai.c`. Formats: [`f5_audio_microcode.md`](f5_audio_microcode.md).

The game's sound engine is Factor 5's MusyX. Each tick it builds a parameter block of voice records and submits an
audio task; on the N64 the RSP runs Factor 5's own mixer microcode over it.

| File | Job |
|---|---|
| `musyx_hw.c`, `musyx_frame.c`, `musyx_voice.c` | The MusyX synth, which was assembly-only in the game, as C |
| `musyx_cpu_mix.c` | The ADPCM decoder and sample expansion |
| `pitch.c` | Pitch, volume and pan maths |
| `gsm.c` | The GSM 06.10 decoder for speech |
| `mixer.c`, `resample.c` | The audio task: a C version of the mixer microcode |
| `swap.c` | Byte-order tables for the mixer's memory |
| `sink.c`, `wav.c` | Output: SDL audio, a null sink that only keeps time, and a WAV dump |

**Design.** The mixer is written in C from the microcode's disassembly and from a CPU mixer that sits unused in the
game, and is checked byte for byte against the original microcode on recorded tasks (CTest `audio_replay`).
Rejected: shipping recompiled microcode (code derived from the ROM) and basing the mixer on the PC MusyX backend
(another sample format, and it cannot be shown to match). A mixer that sounds right but was never compared with the
original is not accepted.

**Output.** SDL audio plays when there is a window or with `--audio`; otherwise the null sink keeps time.
`--audio-dump` writes every consumed buffer to a WAV file in any mode.

**Byte order.** The sound banks (`proj`, `pool`, `sdir`, songs) are parsed in place with mixed 32-, 16- and 8-bit
reads, so each has its own converter in `port/src/assets/snd.c`; a blanket swap would be wrong. Sample data is a
byte stream and is not swapped.

---

## Assets and byte order

Source: `port/src/assets/`, `port/src/byte_order.h`, `port/src/byteswap.c`. The file formats themselves are in
[`../game/`](../game/README.md).

Asset files are big-endian and hold 32-bit file offsets where native structs hold 8-byte pointers. On the N64 the
game fixes offsets up in place after loading. Natively each format takes one of two routes:

- **Rebuild into native layout** after load, where the file holds offsets: HOB models (`hob.c`), HMT textures
  (`hmt.c`), images (`images.c`), animations (`anim.c`), the HMP header (`hmp.c`).
- **Swap in place** and keep the N64 layout, with fixes at the read sites: DAT level files (`dat.c`), cutscenes
  (`cuts.c`), sound banks (`snd.c`), demos (`demo.c`), weapon and medal tables (`weapon_info.c`, `medal_info.c`).

`convert.c` is a table-driven core for the first route: field tables describe a struct, an offset field becomes a
pointer to its converted target, each file offset is converted once so shared and circular links resolve to one
object, and an offset past the end of the file fails the conversion and names the struct.

Rules:

- Raw file bytes in N64 layout are read with the helpers in `byte_order.h` (`be16`, `be32`) and named constants,
  never through native structs.
- Pixel data stays in N64 byte order, because the renderer reads it as TMEM bytes.
- A DAT item type the converter does not know fails the load loudly and names the type.
- Every asset fix has a test on synthetic data built in the test, never on ROM data (`port/tests/test_asset_*.c`).
- Byte and halfword views of big-endian words fail silently: no crash, a wrong value. Look for them before running
  new code, not after. `RS64_BE8`, `RS64_BE16` and `RS64_BE16_INDEX` in `rs64_native.h` are the index fixes for
  such views.

The Naboo Starfighter's texture file is encrypted. The key comes from the game's own cheat entry, and the port checks
the decrypted header before use (`rs64_hmt_naboo_check`).

`RS64_ASSET_TRACE=1` prints a line for each converted asset.

---

## Input and controls

Source: `port/src/input/input.c`, `port/src/controls.c`, `port/src/controls_actions.c`, `port/src/input/script.c`,
`port/src/input/rumble.c`.

SDL gamepad and keyboard state become one N64 pad, which `osContGetReadData` returns for port 0. The left stick is
scaled to the N64's range of ±80; inside the dead zone it reads exactly 0. Triggers and right-stick directions count
as pressed past half travel. With several pads, port 0 is the Thor's built-in controls unless they are absent, so a
Bluetooth pad cannot take over.

**The remap (`controls.c`).** Thor inputs are mapped to N64 buttons inside the port. Reason: it is small, works in
every screen including menus, and leaves the game's own control layouts working on top. Rejected: editing the game's
binding table (covers missions only) and a remap in Java (the desktop would not get it).

- Every N64 button always has exactly one input. Binding an input that is in use swaps the two.
- Select always opens and closes the settings drawer and cannot be bound. The drawer's own buttons are fixed.
- The N64 D-pad follows the pad's D-pad unless a direction is bound to a button.
- The left stick is always the N64 stick. Dead zone, response curve (linear or smooth) and invert Y are settings.
- BOTTOM PAGE and PAGE BACK are extra bindable actions that turn the bottom screen to its next page and the one before.
  LOOK TOGGLE is another: it swaps between the N64 look and the player's.

Defaults, keyboard keys and how to rebind are in [`running.md`](running.md).

**Rumble.** `osMotorStart` and `osMotorStop` reach a sink: SDL controller rumble first, else the app's vibrate call.
The desktop sets no sink, so the game sees no Rumble Pak there.

**Input scripts** (desktop only) replace the live pad with a text file of presses keyed to milestones. They bypass
the remap, so tests do not depend on settings. The syntax is in [`testing.md`](testing.md).

---

## Saves and settings

**Saves** (`port/src/os/eeprom.c`). The game's 512-byte EEPROM is the file `<save-dir>/eeprom.bin`. Each write goes
to a `.tmp` file that is then renamed, so a kill in mid-save never leaves half a file. Without `--save-dir` the save
lives in memory only.

**Settings** (`port/src/settings.c`). `<save-dir>/settings.ini` holds one `key=value` per line. Unknown keys and bad
values fall back to defaults. It is written, through a `.tmp` file, when the drawer closes after a change. One module
owns the values; other threads read them atomically and poll a generation counter to notice changes. An option on the
command line overrides a setting for that run and is not written back.

| Key | Values (default first) | Notes |
|---|---|---|
| `resolution` | `full`, `n64` | |
| `anti_aliasing` | `off`, `2x`, `4x` | |
| `supersampling` | `off`, `on` | Works with `anti_aliasing` at any value |
| `widescreen` | `off`, `16:9`, `fill` | |
| `frame_rate` | `30`, `60` | 60 applies in flight only |
| `draw_distance` | `n64`, `far`, `max` | |
| `ship_detail` | `high`, `low` | Only matters with NEW SHIPS on |
| `hd_textures` | `off`, `on` | Takes effect after a restart |
| `frame_times` | `off`, `on` | |
| `performance_log` | `off`, `on` | Records each frame in a file; see "Performance log" |
| `menu_art` | `wide`, `original` | Only matters with an HD pack that has wide backdrops |
| `texture_filter` | `n64`, `sharp` | Shown as Distant textures, N64 or Smooth |
| `medal_page` | `on`, `off` | |
| `look` | `n64`, `remaster`, `custom` | Set by the profile; it has no row. LOOK TOGGLE swaps it for the run without saving |
| `look_grading` | `off`, `on` | Colour grading on levels 0 to 18 and 20; read at `custom` |
| `look_water` | `n64`, `smooth`, `real` | The sea on levels 2, 3, 4 and 15; read at `custom` |
| `look_shine` | `medium`, `high`, `low` | How bright the light on the REAL sea is; read at `custom` |
| `look_glow` | `off`, `soft`, `strong` | Light around engines, bolts, flashes and fire; read at `custom` |
| `look_sun` | `off`, `craft`, `all` | Shadows cast from the sun by the player's craft, or by every object; read at `custom` |
| `look_sky` | `n64`, `real` | The new sky, on level 1 only; read at `custom` |
| `look_land` | `n64`, `detail` | Fine bumps, relief light and rounder hills on the ground; read at `custom` |
| `look_buildings` | `off`, `on` | New models for the buildings of Mos Eisley, Corellia, Taloraan, Gerrard V, Kile II, Calamari and Thyferra, for Jabba's palace, for the Imperial bunker and the searchlight tower, and for the rubble of destroyed buildings; read at `custom` |
| `look_ships` | `off`, `on` | New models for the craft, the wingmen and the TIEs; read at `custom` |
| `look_lamps` | `off`, `on` | Explosions, bolts and lamps light ships and buildings; read at `custom` |
| `look_hills` | `off`, `on` | Hills cast shadows from the sun; read at `custom` |
| `look_trench` | `off`, `on` | The Trench Run built from panels and lit like the film; read at `custom` |
| `look_hdr`, `look_fog` | `off`, `on` | Rows hidden in the panel; nothing reads them yet |
| `bottom_logo` | `on`, `off` | |
| `performance_page` | `on`, `off` | |
| `hud_radar`, `hud_shields`, `hud_weapon` | `bottom`, `top`, `both` | The screen that shows the radar, the shields and lives, and the weapon |

**Profiles** (`port/src/profiles.c`). A profile holds every setting above except `frame_times` and `performance_log`. N64
and Remaster are built in and cannot change; the player has up to six more. The keys above are the values in use, and
these are added:

| Key | Value |
|---|---|
| `profile` | `n64`, `remaster`, or the number of the player's own profile, `1` to `6` |
| `profile_<n>_name` | Up to 13 letters |
| `profile_<n>_<key>` | The profile's value for each key above |

Changing a setting on a built-in profile first makes a copy. A file with no `profile` line, from an older build, becomes
the player's own `Profile 1` with the values it had, so nothing changes on screen. If a file was edited by hand, the
values in use win over the ones stored in the player's current profile.

The controls keys (`bind_*`, `stick_dead_zone`, `stick_response`, `invert_y`) live in the same file and are owned by
`controls.c`.

With no settings file, the picture is what the port drew before the panel existed, except the four settings whose
default is the new behaviour (`menu_art`, `medal_page`, `bottom_logo`, `performance_page`). Tests never read a settings file: every test
helper that gives a save folder also passes `--no-settings`.

---

## The settings drawer and frame-time display

| File | Job |
|---|---|
| `port/src/panel.c` | Input and state: the page, the row, the profile menu, renaming, the preview |
| `port/src/text_entry.c` | The keyboard while a profile is renamed |
| `port/src/panel_rows.c` | One entry per setting: its page, label, values and help line |
| `port/src/profiles.c` | The profiles (see [Saves and settings](#saves-and-settings)) |
| `port/src/drawer.c` | Draws what `rs64_panel_view` returns, in 1280x720 units scaled to the window |
| `port/src/ui_font.c` | The drawer's font: resamples `port/data/ui_font.bin` to the sizes in use, in one texture |
| `port/src/window_text.c`, `overlay.c`, `font.c`, `frame_stats.c` | The frame-time display and the LOOK TOGGLE label |
| `port/src/device_stats.c` | Load, clocks, heat, memory and battery, for the performance log and the performance page |

The settings drawer covers the left side of the window and pauses the game. Three things open it: Select (F3), the
ENHANCEMENTS row in the game's Options menu, and the ENHANCEMENTS row in its pause menu. Both rows call
`rs64_panel_request_open`. With the cheat that fills Options up, the row is in Game settings instead.

Its pages are Picture, Performance, Look, Controls and Second screen, with the profile row above every page. While it
is open the game sees no input, and input stays swallowed after it closes until everything is released, so the closing
press never reaches the game. How the drawer and the game's own pause menu interact is ruled in `decisions.md`
("Settings panel and the pause menu").

**Typing a name.** `port/src/text_entry.c` starts SDL text input while a profile is being renamed, which brings up the
on-screen keyboard on Android, and passes typed text, Backspace, Enter and Escape to `panel.c`. Until the rename ends, the
keys that stand for pad buttons are only letters; the pad and the arrow keys still pick letters one by one.

**Preview.** After a change the game runs for four frames, or half a second at most, with an empty pad and no sound or
rumble, and stops again (`rs64_game_request_preview` in `lifecycle.c`). The picture beside the drawer then shows the
change. If something else had already stopped the game, there is no preview.

The frame-time display (the FRAME TIMES setting) shows frames per second, average and worst frame time and the
renderer's share, refreshed once a second, and writes the same numbers to the log.

It uses the port's own 5x7 font. The drawer uses a smooth font made from Ubuntu Sans by `tools/port/make_ui_font.py`; its
licence is in `port/data/ui_font_licence.txt` and inside the program. Neither uses game art.

**Performance log** (`port/src/perf_log.c`, the PERFORMANCE LOG setting). While it is ON the present thread writes a text
file, `performance.log`, in the folder of the run log (`files/logs` in the app, `<save-dir>/logs` on the desktop unless
`--log-dir` is given). Turning it ON, or starting the game with it ON, begins a new file; the two before it are kept as
`performance_2.log` and `performance_3.log`. A file stops at 32 MB, more than an hour of play. Nothing is sent anywhere.

| Line | When | What |
|---|---|---|
| `columns` | Once | The names of the numbers in an `f` line |
| `f` | Each frame | Time, stage times, the core each thread ended its stage on, GPU time, counters; `-` for a missing number |
| `s` | At the start and on a change | Every setting, with the LOOK effects as they are on screen |
| `v` | At the start and on a change | The level and `flying`, `paused`, `cutscene`, `menu` or `other` (`perf_scene.c`) |
| `b` | Once a second | Battery current in mA, voltage in mV, and 1 if plugged in; left out where it cannot be read |
| `device_columns` | Once | The names of the numbers in a `d` line |
| `d` | Once a second | The device numbers below; `-` for a missing one |
| `end` | At the end | `off` or `full`; a file without it ended with the game |

GPU time covers the 3D picture only, not the copy to the window or the bottom screen, and arrives a frame or two late.
The texture stage is not timed, because it runs thousands of times a frame. While the setting is OFF no file is made and the stage timers are off.
`tools/port/performance_table.py` turns a file into a table.

**Device numbers** (`port/src/device_stats.c`). A thread of its own reads them once a second, and only while the log
records or the performance page shows. A number that cannot be read is missing, never 0; most are on the desktop.

| Number | Source |
|---|---|
| GPU load and clocks | `/sys/class/kgsl/kgsl-3d0/`: `gpu_busy_percentage`, `gpuclk`, `max_gpuclk` |
| Graphics memory | `/sys/class/kgsl/kgsl/proc/<pid>/kernel`, what the graphics driver has given this app |
| CPU clocks | The core with the highest `scaling_cur_freq`, and that core's `cpuinfo_max_freq` |
| Temperature | The hottest thermal zone whose type starts with `cpu-0-` or `cpu-1-` |
| Memory | This app from `/proc/thread-self/smaps_rollup`, the device from `/proc/meminfo` |
| Battery | Android's `BatteryManager`, through `GameActivity.battery` |
| Time left | The battery's charge divided by the average current of the last 60 readings |

Not planned: sound options, save states, CRT filters, switching HD textures without a restart.

---

## The bottom screen

Source: `port/src/bottom/`, `port/src/present.c`, `port/src/android/bottom_surface.c`.

**Purpose.** The N64 crowds the radar and status into the corners of a 320x240 picture. On the Thor they move to the
bottom screen, which clears the top for flying and makes the radar readable.

**Content rule.** The bottom screen shows only what the game tracks, or what the port and the device measure (the
performance page). No invented readouts and no touch controls.
Objectives show their text and a done or open box; shields show by colour; the radar is the game's own map, blips and
cone.

**What moves** (owner, 2026-12-20). Radar, shields, lives and the secondary weapon leave the top screen by
default. The top keeps crosshairs, targeting markers, messages and subtitles, and the cockpit model's own radar panel. Objectives
exist on the bottom only.

**Placement** (`placement.c`). Three settings (`hud_radar`, `hud_shields` for the shields and lives, `hud_weapon`) say
bottom, top or both; bottom is the default. Both the game's top-HUD drawing and the bottom builder read them. With the
radar on the top only, the bottom uses its second layout (`RS64_BOTTOM_NO_RADAR`): large objectives in the radar's
place, and the other items at the top of the right column. Placement follows the bottom surface live: while no bottom
screen can be drawn, items fall back to the top in the same frame, so nothing vanishes from both screens. A run with no
bottom screen draws the N64's HUD.

**How it is drawn.** Not by the game's drawing code. The game's HUD draw takes a snapshot of its own HUD state each
frame (`snapshot.c`); the present thread reads the latest snapshot and port code builds a second draw-record frame
from it (`build.c`, `draw.c`, `layout.c`), using the game's own textures and fonts read from the ROM (`art.c`).
Reason: the game's radar is a mesh in its 3D overlay list and its HUD sprites assume one 320x240 screen. Rejected:
cutting the HUD out of the top picture (a 320x240 radar stretched large is blurry).

The bottom has its own render target at 1240x1080 and its own GL state, so the two screens never see each other's
state. It is rebuilt only when the snapshot changes and never blocks the top screen's swap.

**Pages and states.**

- **Flight HUD**: radar, objectives, shields, lives, weapon.
- **Performance page** (`performance_page.c`, from the numbers `port/src/performance.c` gathers): frames per second, a
  30-second graph and how steady it is, then GPU, CPU, heat, power, memory and the time since the start. It is redrawn
  twice a second. Only frames of flight count: not menus, cutscenes or pauses. The PERFORMANCE PAGE setting turns it off.
- **Medal page** (`medals.c`, `medal_live.c`, `medal_page.c`, `page.c`): what each medal needs and where the player
  stands now. The BOTTOM PAGE button (RB by default; Tab on the desktop) goes flight, performance, medals,
  and PAGE BACK (LB) the other way round. The MEDAL PAGE setting turns it off.
- **Page hints** (`page_hints.c`): the strip below every page (from y 1000) names the page before and after this one, with
  the button that opens each and a dot per page. With two pages only the next one is named, with one page nothing shows.
- **Logo** (`logo.c`): outside flight, the game's own logo art, read from the ROM at start or from an HD pack. The
  BOTTOM LOGO setting turns it off. The bottom fades between states.

**Surfaces.** On the desktop the bottom is a second SDL window that shares the GL context; `--one-screen` drops it.
`--screenshot-bottom` draws it off screen and counts as a bottom screen, so headless tests cover the whole path. On
Android it is an EGL window surface on the Thor's second display (see [Android](#android)).

What the device showed is in [`thor_app.md`](thor_app.md) and [`thor_display_probe.md`](thor_display_probe.md).

---

## Missions: test hooks, frame rate and draw distance

Source: `port/src/mission_hooks.c`, `port/src/first_demo.c`, `port/src/frame_rate.c`, `port/src/draw_distance.c`,
`port/src/draw_room.c`, `port/src/far_props.c`.

**Reaching a mission.** Three ways, all kept for tests: the attract demo (`--demo`), scripted input through the
menus (`--input`), and `--mission`, which after the save loads makes the same calls the game's own level loop makes.
`--complete-mission` calls the game's own "mission complete" request at a chosen frame, because live flight is not
repeatable and a scripted full mission would be long and fragile; everything after the objectives then runs
unchanged. `--fixed-step` makes every mission frame take a fixed time so runs repeat. Of these, the Android
command-line `rs64` has only `--mission` and `--fixed-step` (`port/src/debug/timing_flags.c`), and the app has none. A scripted path never pokes game state to get past a menu.

**Frame rate.** The FRAME RATE setting's 60 runs the game loop at 60 in flight, by letting a frame show every
retrace; cutscenes, menus and speech stay at 30. Frames are not blended, and how fast the world moves does not
change.

**Draw distance.** N64, Far (1.5 times) and Max (2 times, less on wide pictures). A longer distance changes only what
is drawn, never what is active: activation, targeting, triggers and the random sequence stay the N64's. Far things
that stand still get stand-ins that are only drawn (`far_props.c`); `draw_room.c` gives the display-list and matrix
buffers the extra room. The rulings are in `decisions.md` ("Draw distance").

---

## Pause, resume and the app lifecycle

Source: `port/src/lifecycle.c`, `port/src/app_pause.c`, `port/src/os/thread.c`, `port/src/os/time.c`.

One path serves the desktop, the app and the settings panel. Pausing stops the game's threads at a scheduling point
(a gate in the scheduler), waits for RSP work to finish, pauses audio and freezes the clock. Resuming reverses the
order. Paused time is subtracted from `osGetTime` and the retrace timer, so the first frame after a resume is a
normal frame and the game does not jump forward. The game must not run, and sound must not play, with the Thor's lid
closed.

`app_pause.c` records that the app was paused, and the game opens its own pause menu when a mission resumes.
If the settings panel was open when the app went away, nothing asks for that menu (`present.c`).

---

## Android

Source: `port/src/android/`, `port/android/`. Build steps and everything the device showed are in
[`thor_app.md`](thor_app.md).

**Design (2026-12-17).** SDL2 for Android, packed by our own script with the SDK's command-line tools; no Gradle.
Reason: SDL gives the window, sound, gamepad, rumble and lifecycle, and the desktop already uses it. SDL2's source is
fetched once into `build/sdl2/` with its version and sha256 pinned (`tools/port/fetch_sdl2.sh`).

**`librs64.so`.** The game and the port as one shared library. It exports only `SDL_main` and the `Java_rs64_app_*`
functions (`port/librs64.map`); CTest `librs64_exports_only_entry_points` checks that. The command-line `rs64`
exports nothing (`port/rs64.map`). Reason: with symbols exported, the Adreno shader compiler crashed.

| File | Job |
|---|---|
| `port/src/android/sdl_main.c` | `SDL_main`: opens the run log, sets the app hooks, calls `rs64_main` |
| `port/src/android/jni_bridge.c` | Calls between C and `GameActivity`: relaunch, fatal message, ROM rejected, vibrate, the built-in pads |
| `port/src/android/bottom_surface.c` | The EGL window surface on the second display |
| `port/android/app/` | The app: `GameActivity`, `RelaunchActivity`, `RomStore`, `RelaunchRule`, `BottomPresentation`, manifest, `build.ps1` |
| `port/android/check/` | The first on-device check app |
| `port/android/display_probe/` | The probe that showed how the Thor's two displays behave |

**The app.** Package `rs64.app`, arm64 only, no internet permission, a generated icon with no game art. On first
launch it asks for the ROM with the system file picker, copies it into app storage and checks its sha1; later
launches go straight into the game. There is no launcher or menu, Back closes the app, and closing the app is like
switching an N64 off. Saves survive an update install.

**The second display.** A `Presentation` on the Thor's presentation display holds a `SurfaceView`. Native code makes
an EGL window surface on it and the present thread draws to both surfaces with SDL's one GL context. Losing either
surface stops drawing to it. No second display means the N64's HUD on the top screen.

**Fast cores** (`port/src/fast_cores.c`, Android app only). At start the app reads each core's top speed. Cores under
three quarters of the fastest are slow; on the Thor that is cores 0 to 2. While the player flies, the game's threads, the
display list thread and the present thread are kept on the others. In menus, cutscenes and the pause menu Android
chooses, which saves power. The request is repeated once a second, because Android drops it when the app goes away and
comes back. Equal cores, unreadable speeds or a refusal leave everything as Android has it. The desktop builds never
start it.

**Run log.** In the app, standard error goes to `files/logs/last_run.log`; the previous run's log is kept beside it
(`port/src/run_log.c`).

---

## Debug facilities

Source: `port/src/debug/`, `port/src/perf.c`.

`port/src/debug/` builds the static library `rs64_debug`. It is linked into the command-line `rs64` (desktop and
Android) and the tests, and never into `librs64.so`: CTests `shipped_objects_no_debug_code` and
`librs64_no_debug_code` check that. `main_exe.c` installs it through hooks, so the shipped code has no `#ifdef` for
it.

| File | What it gives |
|---|---|
| `capture.c`, `capture_musyx.c` | `RS64_AUDIO_CAPTURE`: records audio tasks for the replay check; also adds the debug options |
| `audio_slow.c` | `RS64_AUDIO_SLOW`: hold every audio task back |
| `screens.c` | `--screen <name>`: boot straight to one menu screen or cutscene and hold it |
| `bars.c` | `--paint-bars`: paint the widescreen side bars magenta |
| `sky_tool.c` | `RS64_SKY_LOOK` and `RS64_SKY_SHOTS`: a sky from a settings file, and the pictures for the [sky tuner](sky_tuner.md) |
| `draw_survey.c`, `draw_survey_run.c` | `RS64_DRAW_SURVEY`: what kinds of draws make up each picture |
| `extra_triangles.c` | `RS64_EXTRA_TRIANGLES`: a made-up mesh over each mission frame, to time the drawing path; one stored model when `RS64_STATIC_MODELS` is on |
| `static_models.c` | `RS64_STATIC_MODELS`: turns on the static model path, with models made from the game's own meshes at run time |
| `timing_flags.c` | `--mission` and `--fixed-step` for the Android command-line `rs64` |
| `draw_limits.c` | `RS64_DRAW_LIMITS`: peak use of the buffers a longer draw distance fills |
| `state_print.c` | `RS64_MISSION_STATE`: per-frame state hashes, to compare two builds |
| `mission_event.c`, `mission_event_run.c` | `RS64_MISSION_EVENT`: set a mission counter or flag, start a cutscene camera, hurt an item or move the player at a frame |
| `pacing_log.c`, `pacing_run.c`, `pacing_stats.c` | `RS64_PACING_LOG`: when each picture reached the screen |
| `wipe.c` | `RS64_WIPE_DIRECTION`: force the menu wipe's direction |
| `png_read.c` | A PNG reader for tests |

`port/src/perf.c` (always built) times the stages of a frame and counts draws, uploads and GL calls when
`RS64_PERF=1`; `tools/port/perf_report.py` compares logs. The baseline numbers are in
[`perf_baseline.md`](perf_baseline.md).

Every option and environment variable is listed in [`running.md`](running.md).
