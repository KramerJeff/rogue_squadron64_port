# Thor port: simplify and speed-up plan

> **For agentic workers:** REQUIRED SUB-SKILL: use superpowers:subagent-driven-development to run this plan task by
> task. Each task below is one Opus agent brief. Steps use checkbox (`- [ ]`) syntax.

**Status:** approved by the owner, 2026-12-20, as documentation only. Nothing here is implemented, and no task starts
until the owner says so. All six decisions at the end are settled.

**Goal:** cut the port's per-frame cost by an order of magnitude and its line count by as much as honesty allows,
with every feature and every test check kept.

**Architecture:** move the port to its own repository where game code is edited in place, measure, then five lanes
that own separate files: game code, tests, renderer, timing and audio, and source clean-up. Every speed task is
pinned by a counter test (decodes, uploads, GL calls, thread switches), not a stopwatch, so it runs in CI. Every
size task is pinned by "same output as before" (same objects, same golden images, same check counts).

**Tech stack:** C, clang, CMake/Ninja, OpenGL ES 3, SDL, Python 3 tools, Android NDK r30. All in WSL.

**Spec:** this file. Background: `docs/port/decisions.md`, `boot_fixes.md`, `f5_microcode.md`, `enhancements.md`.

## Where the code is today

| Area | Lines | Files |
|---|---|---|
| `port/tests` | 30,500 | 239 |
| `port/src` + `port/include` | 20,100 | 150 |
| `port/patches` | 16,500 | 130 |
| `tools/port` | 2,450 | 22 |
| `port/android` (code only) | 1,550 | 25 |
| CMake | 835 | 2 |
| **Total** | **about 72,000** | |

Three research passes read the patches, the tests and the runtime. Nothing was built or timed; every millisecond
figure below is an estimate until Task 0 measures it.

## What the two targets look like, honestly

**Half the size (36,000 lines).** With the port in its own repository the plan reaches about **47,000 (a 34% cut)**
over the whole tree, and **half (36,600 to about 18,000) counted as shipped code**, with no check removed:

- Patches (16,500 lines) go away entirely: the new repository edits game code in place.
- Tests are already dense: 2,281 one-line checks. Real duplication is about 17% (5,300 lines). Going further means
  deleting checks, which is why the whole-tree figure stops at 34%.
- Port source has about 2,500 lines of true duplication. The speed work adds a few hundred back.

**20x faster.** The game's own logic is fixed code; the port cannot speed it up. The target is therefore **port
overhead per frame**: display-list interpreting, texture handling, GL submission, audio mixing, the bottom screen and
thread switches. Expected, unmeasured:

| Stage | Today | After | Factor |
|---|---|---|---|
| Texture handling (decode, hash, lookup, upload) | every texture rebuilt every frame | nothing in steady state | 20x or more |
| GL submission | about 30 GL calls per draw | 2 to 4 per batch | 5 to 10x |
| Interpreter | 2 to 4 address checks and a 175-byte compare per triangle | one check per chunk | 2 to 4x |
| Audio DMA byte translation | per byte, linear searches | per region, memcpy and swap | 10x |
| Audio resampler | scalar, byte reads | NEON, 8 lanes | 4 to 8x |
| Bottom screen | rebuilt every frame | rebuilt on change | 10x or more |
| Thread switches | 2 futex trips each, 64-slot scans | direct hand-off | 2 to 3x |

Overall port overhead should fall 5 to 10x; single stages reach 20x. Task 0 replaces these guesses with numbers and
re-ranks the lanes.

## The new repository (owner decision, 2026-12-20)

The owner allows the port to edit game code, on one condition: the work moves to a new repository so the decomp
stays pure. This changes the plan's shape:

- **The decomp repository** (`rogue_squadron64`) keeps the matching build and nothing else changes there. Port work
  stops landing in it once the new repository is up.
- **The port repository** starts as a clone of the decomp with its history, so `git merge decomp/master` can bring
  in later decomp changes. Conflicts can only arise in the roughly 130 game files the port has changed.
- **Patches go away.** The patched tree is committed as the source. `port/patches`, `tools/port/patches.py`, the
  staging copy in `build/native/patched` and the `port_patches_apply` test are deleted. Game code is edited in place.
- **The port repository does not promise a matching ROM** (owner decision, 2026-12-20). Keeping that promise
  would force every game edit behind `#ifdef TARGET_NATIVE`, which is most of what the patches cost today. The
  original ROM is still needed, for assets only.
- Decomp-only files (matching tools, `asm` tooling, `docs/matching`) stay in the tree untouched at first, so merges
  from the decomp stay clean. Removing them is a later, separate choice.

## Global constraints

- All tasks run in the port repository. Nothing in this plan changes the decomp repository; its matching build and
  its rule against port edits in `src/` stay as they are.
- In the port repository, game code in `src/` and `include/` is edited in place. Keep each edit as small as the fix
  needs: every changed line is a possible conflict when merging from the decomp.
- No feature, setting, command-line flag, test or check is removed. A test may move or change shape; what it checks
  may not.
- Test tiers (owner decisions, 2026-12-17 and 2026-12-19): an agent ending a task runs
  `ctest --test-dir build/native -L unit -j4`, the boot, menu or golden tests nearest every part it changed, and
  `cmake --build build/android`, and lists them in its report. The orchestrator runs the full
  `ctest --test-dir build/native -j4` and `cmake --build build/android` once before every commit. A failure seen only
  under `-j4` is a bug.
- Every CTest keeps exactly one label (`unit`, `slow`, `boot`, `menus`); test names do not change.
- Test first: each task writes its failing test, sees it fail, then makes it pass.
- No code comments. LF line endings. Scratch files go in the scratchpad or `~/rs64_work/`.
- All git work is done by a Sonnet agent, on a branch per lane, never on `master`. Push or open a PR only when asked.
- Golden images compare equal before and after every renderer task (`golden_title`, `golden_demo`, `golden_mission`,
  `golden_results`, `golden_bottom`). A task that changes a pixel stops and reports.
- Port code may gain new compiler flags; game code keeps `-O2 -ffp-contract=off -fno-delete-null-pointer-checks
  -ffreestanding`, because changing float behaviour there could change the game.
- New guesses go in `docs/port/open_guesses.md`; new rulings in `docs/port/decisions.md`.

## Review focus

Things no single task's tests cover that are most likely to bite:

1. **A texture the game rewrites in place** (JPEG decoder output, animated palettes) with a persistent texture
   cache: the picture must update the same frame. Pinned in Task C1.
2. **A game edit lost in the move**: the baked source must equal the patched tree byte for byte. Pinned in Task A1.
3. **A game test that passes only because a missing symbol used to crash at address 0**, once generated stubs return
   0 instead. Pinned in Task B2.
4. **Pause, lid close and app resume** with vsync-driven pacing: no frame burst on resume, no hang when the surface
   is gone. Pinned in Task D1.
5. **Audio under graphics load** once audio runs on its own worker: same samples as today. Pinned in Task D3 by the
   existing audio replay tests.

## Lanes and file ownership

Two agents never write the same files at once. Within a lane, tasks run in order, one agent at a time.

| Lane | Owns | Tasks |
|---|---|---|
| 0 Baseline | `port/src/frame_stats.*`, new `port/src/perf.*`, `tools/port/perf_report.py` | 0 |
| A Game code | `src/**`, `include/**`, `port/include/**`, repository set-up, `CLAUDE.md`, `README.md` | A1 to A5 |
| B Tests | `port/tests/**`, `tools/port/gen_stubs.py`; CMake test registration in B5 only | B1 to B5 |
| C Renderer | `port/src/gfx/**`, `port/src/gles/**` | C1 to C4 |
| D Timing and audio | `port/src/os/**`, `port/src/audio/**`, pacing code in `port/src/present.c` | D1 to D5 |
| E Clean-up | `port/src/bottom/**`, `port/src/assets/**`, `overlay*`, `panel*`, `png.c`, the rest of `present.c` | E1 to E5 |

`port/CMakeLists.txt` and `present.c` are shared. Only the orchestrator edits `CMakeLists.txt` outside B5 and D5.
Lane E's `present.c` task (E3) runs after D1 lands.

## When each lane may start

- **Task A1 goes first** and needs every open port branch merged in the decomp, since it moves the work to the new
  repository in one sitting. Branches still open afterwards move across with `git format-patch`.
- **Task 0** follows A1 and runs beside B1. It adds code and changes none, so it can run beside anything.
- **Lane B** rewrites every test file. B1 needs a quiet window with no open branch that touches `port/tests`; it is
  one short sitting, then other work rebases once.
- **Lanes C, D, E** touch files the settings, HD-texture and controls work also touches. Start each when that work
  has landed in the port repository.
- A lane's branch is cut from the port repository's `master` at the time it starts.

---

## Task 0: Baseline and per-stage timers

**Files:** create `port/src/perf.c`, `port/src/perf.h`, `port/tests/test_perf.c`, `tools/port/perf_report.py`,
`docs/port/perf_baseline.md`. Modify `frame_stats.c`, `gfx/task.c`, `gles/draw.c`, `os/thread.c`, `audio/mixer.c`,
`present.c` (one call each).

**Produces:**
- `void rs64_perf_begin(enum Rs64PerfStage s); void rs64_perf_end(enum Rs64PerfStage s);` with stages `GAME`,
  `INTERPRET`, `TEXTURE`, `GL_SUBMIT`, `AUDIO`, `BOTTOM`, `PRESENT_WAIT`, `SWAP`.
- `void rs64_perf_count(enum Rs64PerfCounter c, unsigned n);` with counters `DRAWS`, `VERTICES`, `TEX_DECODES`,
  `TEX_UPLOADS`, `TMEM_HASHES`, `GL_CALLS`, `PROGRAM_CHANGES`, `THREAD_SWITCHES`, `BOTTOM_REBUILDS`.
- `const struct Rs64PerfFrame *rs64_perf_last(void);` read by tests. Later tasks assert on these counters.
- `RS64_PERF=1` prints one line per 60 frames and a summary at exit; `perf_report.py` turns a log into a table.
- GPU time through `GL_EXT_disjoint_timer_query` when present.

- [ ] Write `test_perf.c`: begin/end pairs add up; counters reset per frame; disabled perf costs no lock.
- [ ] Implement; wrap the eight stages; count `GL_CALLS` through one macro used by `gles/`.
- [ ] Run on the desktop and on the Thor at four fixed points: title, demo 0 frame 300, level 0 frame 300, results
      screen. Record stage times and counters in `docs/port/perf_baseline.md`.
- [ ] Report the measured ranking. The orchestrator reorders lanes C and D if it differs from the table above.

**Done when:** the baseline file holds numbers for all four points on both machines, and unit tests pass.

---

## Lane A: the new repository and game code, 16,500 patch lines to none

Guard for the whole lane: the game objects must disassemble the same before and after each task. A1 adds
`tools/port/compare_game_objects.py <before> <after>`; it runs `objdump -d` on each object and fails on a difference.

### Task A1: create the port repository and bake the patches in
- The repository is `https://github.com/KramerJeff/rogue_squadron64_port`. Before pushing, confirm it is empty and
  check `git status` for the ROM. A Sonnet agent clones the decomp with history, adds the
  decomp as remote `decomp`, and pushes.
- Bake: copy `build/native/patched/src` and `include` over `src/` and `include/`. Test first: a script proves the
  baked tree equals the patched tree byte for byte before anything is deleted.
- Delete `port/patches`, `tools/port/patches.py`, `tools/port/test_patches.py` and the patch steps in
  `port/CMakeLists.txt`; compile `src/**/*.c` directly. Game tests include `src/` files directly.
- Rewrite the new repository's `CLAUDE.md` and `README.md`: drop the "never edit `src/`" rule, the patch workflow
  and the matching rules; state how to merge from the decomp.
- Must land in one sitting, after every open port branch has merged in the decomp. Open branches after that move by
  `git format-patch` onto the new repository.

### Task A2: shared prelude
- `port/include/rs64_game_prelude.h` (`stddef.h`, `stdint.h`, `rs64_native.h`, `fp_asm_helpers.h`) passed with
  `-include`. Remove the per-file includes and the 55 identical `fabsfAsm|sqrtfAsm|sqrtfAsmMovable` one-liners the
  bake left behind. Fewer lines that differ from the decomp means fewer merge conflicts.

### Task A3: typed fields in place of raw offsets
- With `src/` editable, the hand-made view macros (`WM()`, `TD()`, `PO()`) and `offsetof` pad sums become real
  struct fields in the game's own headers. Start with `npc_wingman.c`, `menu_screens.c` and `npc_tank_droid.c`.
- Guard: objects identical. Each renamed field is listed for the decomp in
  `docs/port/for_decomp.md`; the decomp takes them back batch by batch (decision 4).

### Task A4: pointer-in-integer fields
- Retype fields that hold pointers (`s32` to a pointer or `intptr_t`) at the declaration, and delete the casts at
  each use. Sites that compare against `0x80000000` or mask bits are reviewed by hand.

### Task A5: merge rehearsal
- Merge the decomp's current `master` into the port repository once, record the conflicts and how long they took,
  and write the routine into the new `CLAUDE.md`. Add a CTest that fails if `src/` has unmerged decomp renames
  older than the last merge.

**Lane A done when:** no patch machinery remains, objects compare equal to the pre-bake build, and one decomp merge
has been done cleanly.

---

## Lane B: tests, 30,500 lines to about 25,000

Guard for the whole lane: the count of executed checks per test does not fall. B1 makes the harness print it; a
script compares before and after.

### Task B1: one test header
- Create `port/tests/rs64_test.h`: `check`, the failure counter, `TEST(name)` self-registration, and a `main` that
  runs tests in file order and prints `name: ok (N checks)`. 107 files drop their own copy. About 1,500 lines.
- Keep file order so tests that share static state still pass.

### Task B2: generated stubs for game tests
- Extend `tools/port/gen_stubs.py` to write weak `return 0` functions and weak data for a test's undefined symbols at
  build time. Delete the hand-kept blocks in the five `game_*_stubs.c` files (376 functions, 80 arrays) and the
  trivial stubs inside `test_*.c`. Spies with real behaviour stay. About 2,000 lines.
- Test first: list every game test that today relies on an unresolved symbol faulting; give each an explicit
  "must not be called" spy before switching.

### Task B3: layout checks at compile time
- The 52 view accessors that only return an `offsetof` become static asserts inside the view file. Same facts
  checked, at build time. About 450 lines.

### Task B4: shared fixtures
- `port/tests/fixtures.h`: byte writers (`put16`, `put32`, `putf`, `be16`, `be32`), the display-list arena builder
  with base and slot size as parameters, the fork-per-case runner, `sleep_ms`, `now_ms`, `near`. About 500 lines.

### Task B5: declarative CMake
- Source sets (`gfx`, `present`, `input`), options `DEFS`, `GL` (sets skip code 77), `SANITIZE`, and
  `rs64_add_rom_test(name SCRIPT ... TIMEOUT ... LABEL ...)`. One shared include for the ROM lookup in 13 cmake
  scripts. About 450 lines. `ctest -N` output must list the same names and labels as before.

**Lane B done when:** every test name, label and check count matches the before list.

---

## Lane C: renderer

Each task first writes a counter test using Task 0's counters, then makes it pass. Golden images stay equal.

### Task C1: textures that persist
- Today each frame decodes every texture to RGBA, frees it at the next reset, and the GL side scans 1,024 slots per
  texture. Replace with one hash map from key to GL texture that lives across frames; decode only on a miss.
- Key on the bytes the tile spans, not the whole 4 KiB TMEM. Track a load generation per TMEM range so an unchanged
  tile reuses its last key without hashing.
- Tests: the second of two identical frames reports `TEX_DECODES == 0`, `TEX_UPLOADS == 0`, `TMEM_HASHES == 0`;
  a frame that rewrites one texel of a loaded texture reports exactly one decode and shows the new texel.
- Folds the six hash functions into `port/src/hash.h` and the two texel decoders into one.

### Task C2: fewer GL calls
- Shadow GL state (program, blend, depth, scissor, bound textures); skip calls that change nothing.
- Sampler objects keyed by wrap and filter instead of `glTexParameter` per draw.
- Per-draw constants in one uniform block; adjacent draws with equal state merge into one call.
- Test: a 100-draw frame with one state reports `GL_CALLS` under 20; a state change costs under 6.

### Task C3: interpreter fast path
- Check each display-list chunk against the arena once, with an inline path; drop the two resolves per command.
- A dirty flag replaces the per-triangle copy and compare of the draw struct.
- Indexed vertices with `glDrawElements`; `vertices()` walks only the slots loaded.
- Test: existing `test_gfx_*` unchanged; new test bounds resolves per triangle at zero for an in-arena list. Every
  out-of-range list that errors today still errors.

### Task C4: HD pack index
- Replace the string keys, the two mutexes per lookup and the hand-written JSON parser (340 lines) with a binary
  index written by the pack tool and a u32 entry id stored in the TMEM tag. Read pack files off the render thread.
- Test: `test_hd_pack` checks unchanged; a lookup takes no lock when no pack is loaded.

---

## Lane D: timing and audio

### Task D1: pace from the display
- Swap interval 1; retrace messages come from swap completion (Choreographer on Android) instead of
  `clock_nanosleep`. Remove the 16 ms polling wait in the present thread. `--fixed-step` and `--headless` keep the
  timer path, so tests stay deterministic.
- Tests: `frame_rate_parity`, `boot_pause`, `test_lifecycle` unchanged; new test: resume after a 5 s pause delivers
  at most one catch-up retrace.

### Task D2: thread hand-off
- A ready bitmap by priority replaces the 64-slot scans; one `pthread_cond_signal` to the chosen thread replaces the
  broadcast. Test: `THREAD_SWITCHES` per frame recorded; a message hop wakes one thread, not all.

### Task D3: audio off the graphics path
- Audio tasks no longer wait for the display list to finish; they run on their own worker. Test: audio replay tests
  give the same samples; `AUDIO` stage time no longer includes `INTERPRET`.

### Task D4: audio data path
- A swap plan per DMA region (memcpy plus 16- and 32-bit swaps) replaces per-byte translation. DMEM kept in native
  order; the resampler written with NEON (scalar fallback on desktop, both tested against each other and against
  the difftests). Removes about 150 lines of byte-order tables.

### Task D5: build flags for port code
- `-O3`, thin LTO and `-mcpu` for the Thor's chip on port targets only. Check, with the difftests, whether game code
  can drop `-fno-builtin` so `memcpy` inlines; keep it if any difftest or golden changes.

---

## Lane E: clean-up

### Task E1: bottom screen on change only
- Compare the captured HUD state before bumping the sequence; cache text by string. Test: 60 identical frames give
  `BOTTOM_REBUILDS == 1`. `golden_bottom` unchanged.

### Task E2: one 2D path
- Overlay and panel build quads into an `Rs64GfxFrame` and draw through `gles/draw.c`, as the bottom screen already
  does. Delete `overlay_gl.c`, `panel_gl.c` and the second glyph rasteriser. About 220 lines.

### Task E3: `present.c` (after D1)
- One "run this on the present thread" item replaces the bespoke screenshot and exit-countdown items; the desktop
  bottom window and the Android bottom surface share one blit; one timed-wait helper. 1,078 lines to about 650.

### Task E4: asset loaders
- One `be16`/`be32` header (copied in 8 files today) and one trace helper (7 copies). Move `hmt`, `anim`, `hmp` and
  cutscene loaders onto the table engine in `assets/convert.c`, which only a test uses today. About 200 lines.

### Task E5: debug-only code out of the shipping binary
- `audio/capture.c`, the PNG reader and the watchdog's `/proc` diagnostics move to a debug library linked only into
  desktop and test builds. About 570 lines leave the shipped code; the features stay on the desktop.

---

## Expected result

| Area | Now | After | Change |
|---|---|---|---|
| Patches and patch tools | 16,850 | 0 | -16,850 |
| Tests | 30,500 | 25,000 | -5,500 |
| Source | 20,100 | 18,000 | -2,100 (clean-up -2,600, speed work +500) |
| CMake, other tools, Android | 4,500 | 4,300 | -200 |
| **Total** | **72,000** | **about 47,000** | **-34%** |

Counted as shipped code only (source plus patches, no tests or tools): 36,600 now, about 18,000 after. That is half.

The patch edits do not vanish: about 3,700 changed lines now live in `src/` itself, a net growth there of about 800
lines, shrinking again as A3 and A4 replace casts and offset sums with typed fields.

## Not recommended

Replacing groups of unit checks with recorded-frame comparisons would cut more test lines but makes a failure much
harder to place.

## Owner decisions (all settled 2026-12-20)

1. Decided 2026-12-20: "20x" means port overhead per frame, as measured by Task 0.
2. Decided 2026-12-20: the port repository gives up the matching ROM build. The decomp keeps it.
3. Decided 2026-12-20: the repository is `https://github.com/KramerJeff/rogue_squadron64_port`. It holds no ROM and no
   game screenshots.
4. Decided 2026-12-20: the decomp takes back the typed fields from A3, batch by batch from `docs/port/for_decomp.md`,
   each checked against the ROM hash there. That work is done in the decomp repository, outside this plan.
5. Decided 2026-12-20: D1 is accepted with no setting to fall back to the timer. Add one only if the Thor shows a
   problem.
6. Decided 2026-12-20: order is A1, then B1 and Task 0 side by side, then C1. Later lanes are ranked by Task 0's
   numbers.

## Brief template for an Opus agent

```
You are doing Task <id> of docs/port/simplify_plan.md in <worktree path>. Read that task, "Global constraints" and
"Review focus" first, then docs/port/perf_baseline.md.
You own only: <files from the lane table>. Do not edit another lane's files; only lane A edits src/ and include/.
Build and test in WSL as CLAUDE.md describes. Write the failing test first and show it failing.
Guard for this task: <baked tree identical | objects identical | goldens identical | check counts identical>.
Before you finish, run: ctest --test-dir build/native -L unit -j4, the nearest boot/menu/golden tests
(<names>), and cmake --build build/android. List each command and its result.
Do not commit; a Sonnet agent handles git. No code comments. Plain, short English in the report.
Report: what changed, counters or line counts before and after, tests run, anything you guessed
(also add it to docs/port/open_guesses.md).
```
