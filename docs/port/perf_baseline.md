# Thor port: performance baseline

Measured on 2026-12-20 by Task 0 of the simplify plan (now in git history; what is left is in `../PLANS.md`), at
branch `claude/simplify-lane-0` (Task A1 landed, nothing
sped up yet). Later tasks compare against these numbers.

## How it was measured

`RS64_PERF=1` turns on the per-stage timers in `port/src/perf.c`. Every 60 presented frames `rs64` prints one
`perf:` line to stderr, and at exit one `perf-summary:` line for the whole run. Stage times are milliseconds per
frame; counters are counts per frame. `tools/port/perf_report.py label=log ...` turns logs into the tables below.

The four fixed points use the golden tests' flags (`tools/port/golden.py`), each from a fresh save directory:

| Point | Flags |
|---|---|
| title | `--exit-at title_screen --screenshot` |
| demo 0, mission frame 300 | `--demo 0 --exit-at mission_frame#5 --screenshot` |
| level 0, mission frame 300 | `--input port/tests/scripts/to_mission.txt --fixed-step --exit-at mission_frame#5 --screenshot` |
| results screen | `--input port/tests/scripts/to_results.txt --fixed-step --complete-mission 300 --exit-at results_screen+3 --screenshot` |
| bottom screen (extra) | `--mission 0 --fixed-step --exit-at mission_frame#5 --headless --screenshot-bottom` |

"At the point" is the last full 60-frame window before the run exited. "Whole run" averages every frame from boot.

What each stage covers, and on which thread:

| Stage | Covers | Thread |
|---|---|---|
| game | a game thread holding the scheduler's turn (`wait_turn` return to the next `wait_turn`); includes `audio` and any host wait made while holding the turn | game threads |
| interpret | `rs64_gfx_interpret` for one display list; includes the decode half of `texture` | RCP |
| texture | `rs64_gfx_texture_for_tile` (hash, lookup, decode) plus `upload_frame_textures` (GL upload) | RCP and present |
| gl_submit | `rs64_gles_draw_frame` for the top screen; includes the upload half of `texture` | present |
| audio | the C mixer for one audio task | game |
| bottom | `bottom_present`: rebuild, draw and show the bottom screen | present |
| present_wait | the RCP thread waiting in `rs64_present_submit` for a free frame slot | RCP |
| swap | `SDL_GL_SwapWindow` for the top window | present |
| gpu | GPU time of the top-screen draw, from `GL_EXT_disjoint_timer_query`; `-` without the extension | GPU |

`gl_calls` counts every GL call made in `port/src/gles/` through the `RS64_GL` macro (not the calls in `present.c`,
`overlay_gl.c`, `panel_gl.c` or the timer queries themselves). `program_changes` counts `glUseProgram` calls.
`draws` and `vertices` count `glDrawArrays` calls for both screens.

## Desktop

WSL2 Ubuntu 24.04 on Windows 10, Mesa through EGL off screen (no window opened, so `swap` is 0), `-O2` build,
default render size. Another worktree may have been building during part of the runs; the load average after them
was 1.0 to 1.4 on 12 threads. Single runs, so read differences under about 20% as noise.

At the point:

| Stage (ms per frame) | title | demo0_f300 | level0_f300 | results | bottom_level0 |
|---|---|---|---|---|---|
| game | 0.712 | 2.167 | 2.124 | 1.754 | 2.265 |
| interpret | 0.724 | 1.410 | 1.582 | 1.055 | 1.416 |
| texture | 0.522 | 0.704 | 0.815 | 0.729 | 0.594 |
| gl_submit | 1.917 | 3.913 | 3.727 | 3.288 | 4.205 |
| audio | 0.265 | 1.137 | 1.168 | 1.049 | 1.248 |
| bottom | 0.000 | 0.000 | 0.000 | 0.000 | 1.381 |
| present_wait | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| swap | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| gpu | 0.360 | 0.603 | 0.579 | 0.753 | 14.135 |

| Counter (per frame) | title | demo0_f300 | level0_f300 | results | bottom_level0 |
|---|---|---|---|---|---|
| draws | 150.9 | 365.0 | 368.4 | 295.7 | 393.3 |
| vertices | 934.6 | 3812.7 | 3986.3 | 3538.2 | 9439.0 |
| tex_decodes | 5.2 | 6.7 | 17.3 | 6.9 | 6.6 |
| tex_uploads | 0.2 | 1.4 | 5.4 | 0.0 | 3.1 |
| tmem_hashes | 155.8 | 513.7 | 493.6 | 484.7 | 476.9 |
| gl_calls | 3678.3 | 9849.2 | 9859.3 | 7290.5 | 10315.0 |
| program_changes | 150.9 | 365.0 | 368.4 | 295.7 | 393.3 |
| thread_switches | 14.9 | 23.7 | 24.9 | 24.2 | 24.8 |
| bottom_rebuilds | 0.0 | 0.0 | 0.0 | 0.0 | 1.0 |

Whole run:

| Whole run (ms per frame) | title | demo0_f300 | level0_f300 | results | bottom_level0 |
|---|---|---|---|---|---|
| frames | 1500 | 3790 | 6514 | 6982 | 341 |
| game | 1.766 | 1.711 | 2.539 | 2.514 | 2.534 |
| interpret | 0.831 | 0.918 | 1.068 | 1.042 | 1.339 |
| texture | 0.586 | 0.576 | 0.588 | 0.568 | 0.589 |
| gl_submit | 2.365 | 2.680 | 2.767 | 2.698 | 4.100 |
| audio | 0.645 | 0.626 | 1.503 | 1.462 | 0.905 |
| bottom | 0.000 | 0.000 | 0.000 | 0.000 | 1.217 |
| present_wait | 0.102 | 0.145 | 0.066 | 0.030 | 0.000 |
| swap | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| gpu | 0.556 | 0.466 | 0.543 | 0.540 | 12.395 |

Top three port stages at the point (game left out):

- title: gl_submit 1.917, interpret 0.724, texture 0.522
- demo0_f300: gl_submit 3.913, interpret 1.410, audio 1.137
- level0_f300: gl_submit 3.727, interpret 1.582, audio 1.168
- results: gl_submit 3.288, interpret 1.055, audio 1.049
- bottom_level0: gl_submit 4.205, interpret 1.416, bottom 1.381

The bottom run's 14 ms GPU time is suspect: that run is headless and draws the 1240x1080 bottom target every frame,
and on Mesa the top screen's timer query seems to take in bottom-screen work queued before it (open guess 137).

## Thor

AYN Thor, Android 13, the arm64 `build/android/rs64` run from `/data/local/tmp/rs64` with `--render-size 320x240`
(the CLAUDE.md command), off screen through EGL, so `swap` is 0. The Adreno driver has
`GL_EXT_disjoint_timer_query`.

Level 0 frame 300 and the results screen were **not measured on the Thor**: the Android `rs64` has no `--input`,
`--mission`, `--fixed-step` or `--complete-mission` flags (desktop only in `main.c`), so neither point can be
reached from the command line there. The bottom screen likewise needs `--mission`.

At the point:

| Stage (ms per frame) | title | demo0_f300 |
|---|---|---|
| game | 4.466 | 4.509 |
| interpret | 1.306 | 4.639 |
| texture | 1.387 | 2.612 |
| gl_submit | 3.137 | 5.480 |
| audio | 1.250 | 3.024 |
| bottom | 0.000 | 0.000 |
| present_wait | 0.000 | 0.000 |
| swap | 0.000 | 0.000 |
| gpu | 0.052 | 0.230 |

| Counter (per frame) | title | demo0_f300 |
|---|---|---|
| draws | 84.7 | 378.4 |
| vertices | 518.6 | 3948.7 |
| tex_decodes | 4.7 | 6.7 |
| tex_uploads | 2.6 | 1.5 |
| tmem_hashes | 86.1 | 535.8 |
| gl_calls | 2180.3 | 10620.3 |
| program_changes | 84.7 | 378.4 |
| thread_switches | 25.1 | 23.7 |
| bottom_rebuilds | 0.0 | 0.0 |

Whole run:

| Whole run (ms per frame) | title | demo0_f300 |
|---|---|---|
| frames | 1407 | 3544 |
| game | 3.008 | 2.871 |
| interpret | 2.750 | 2.937 |
| texture | 3.088 | 2.153 |
| gl_submit | 4.174 | 3.744 |
| audio | 1.794 | 1.747 |
| bottom | 0.000 | 0.000 |
| present_wait | 0.007 | 0.005 |
| swap | 0.000 | 0.000 |
| gpu | 0.088 | 0.118 |

Top three port stages at the point (game left out):

- title: gl_submit 3.137, texture 1.387, interpret 1.306
- demo0_f300: gl_submit 5.480, interpret 4.639, audio 3.024

The Thor's title window ended just before the `title_screen` milestone, the desktop's just after, so their title
draw counts differ (85 against 151).

## Pixels

The timers change no pixel. At every point the screenshot from the build without them, the build with them and
perf off, and the build with `RS64_PERF=1` were compared (`compare_png.py --max-bad 0`). Title, demo 0 and bottom
match byte for byte. Level 0 frame 300 and the results screen each come out as one of two images from run to run,
*with the build from before the timers too*: two runs of that build differ by 0.07% of pixels (level 0) and 30%
(results), and every image from the new build matches one of the two. The results screen's run-to-run change would
fail `golden_results` on some runs.

The Thor's title matches the desktop's within the CLAUDE.md 2% threshold (0.00% bad pixels, mean 0.059).

## Against the plan's table

The plan ranked texture handling first, GL submission second and the interpreter third. Measured, in mission frames
on both machines:

1. **GL submission** is the largest port stage everywhere (3.3 to 4.2 ms desktop, 5.5 ms Thor), at about 27 GL
   calls per draw (9,850 calls for 365 draws), as the plan guessed. The GPU itself is idle most of that time (0.2 to
   0.6 ms).
2. **Interpreter** is second (1.1 to 1.6 ms desktop, 4.6 ms Thor in demo 0). Its time includes the texture decode
   half.
3. **Audio** is third in mission frames (about 1.1 ms desktop, 3.0 ms Thor), ahead of texture handling.
4. **Texture handling** is smaller than the plan thought in steady state: textures are not rebuilt every frame.
   The decoded-texel cache and the GL texture cache already hold, so a mission frame decodes 7 to 17 textures and
   uploads 1 to 5. What remains is about 500 TMEM hashes of 4 KB per frame (0.6 to 0.8 ms desktop, 2.6 ms Thor in
   demo 0). Texture handling is the second stage on the Thor's title.
5. **Bottom screen** costs 1.4 ms on the desktop when shown and is rebuilt every frame (`bottom_rebuilds` 1.0).
6. **Thread switches** are about 24 per frame; their cost is not timed separately.
7. **Present wait** and **swap** are zero off screen: these runs are not paced by a display.

## Extra triangles through today's path (2026-12-24)

Phase 1 of "Drawing models on the GPU" ([`../PLANS.md`](../PLANS.md)). These are newer than the numbers above and
the first for a level on the Thor.

`RS64_EXTRA_TRIANGLES=<count>` draws a made-up mesh over each mission frame through the interpreter and the GL
backend. Each run was, from a fresh save directory:

`RS64_PERF=1 RS64_EXTRA_TRIANGLES=<count> rs64 --rom rogue_squadron.z64 --save-dir <new dir> --mission 0 --fixed-step --render-size 1920x1080 --exit-at mission_frame#5 --screenshot <file> --timeout 200`

The numbers are ms per frame in the last full 60-frame window, the median of three runs. All runs drew off screen.

AYN Thor, build with the timing switch and no phase 2 change:

| Extra triangles | game | interpret | gl_submit | gpu | vertices | draws |
|---|---|---|---|---|---|---|
| off | 1.37 | 6.01 | 2.69 | 0.41 | 4,158 | 376 |
| 100 | 1.42 | 5.98 | 2.69 | 0.43 | 4,458 | 377 |
| 1,000 | 1.40 | 6.39 | 2.66 | 0.43 | 7,158 | 377 |
| 10,000 | 1.40 | 9.45 | 3.13 | 0.44 | 34,158 | 377 |

Desktop (software Mesa in WSL; load average 3 to 6 on 12 threads, so slightly noisy, and its GPU time means little):

| Extra triangles | game | interpret | gl_submit | gpu |
|---|---|---|---|---|
| off | 1.09 | 2.11 | 4.55 | 2.87 |
| 100 | 1.12 | 2.11 | 4.69 | 1.86 |
| 1,000 | 1.13 | 2.17 | 5.11 | 3.18 |
| 10,000 | 1.13 | 2.65 | 7.15 | 1.70 |

**Gate: 10,000 extra triangles fit a 16.7 ms frame on the Thor.** They cost 3.4 ms of `interpret`, 0.4 ms of
`gl_submit` and 0.03 ms of GPU time. The three CPU stages run on their own threads, and the longest is 9.4 ms. Added
up as if they ran one after another, they are 14.0 ms (10.1 ms without the mesh).

What the gate leaves out:

- **The made-up mesh skips the game's own lighting and list-building cost** (`transformAndEmitFaceVertices`,
  `emitTexturedFaceDl`). A real model of 10,000 lit triangles costs more than this, in the `game` stage.
- 10,000 is for the whole frame. By the same slope, 20,000 would add about 7 ms of `interpret`.
- One scene, three runs of a few seconds each. Heat over a long flight, and a run paced by the display, were not
  measured.

**Shader links on the Thor** took 5 to 24 ms each. Level 0 built 14 after the save loaded, six of them (18 to 24 ms
each) as the mission began. This was a one-off probe, since removed, and `rs64.app` may have been open beside it.

With the shaders built before the first picture (phase 2), `gl_submit` in the 60-frame window where level 0 starts fell
from 5.41 to 3.79 ms a frame on the Thor (medians of four runs each, taken in turn; ranges 5.18 to 5.50 and 3.56 to
3.93), about 95 ms in all. Later windows did not change, and every screenshot was byte-identical.

## Extra triangles as a stored model (2026-12-24)

Phase 3 of "Drawing models on the GPU". The command is the one above, with and without `RS64_STATIC_MODELS=1`. "Old" sends
the made-up mesh through the interpreter every frame. "New" keeps it in GPU buffers, and also draws level 0's own
opaque meshes as models. Median ms per frame in the last full 60-frame window, with the lowest and highest run.

AYN Thor, 1920x1080 off screen, old and new taken in turn, 3 runs each (8 at 10,000 and 20,000):

| Extra triangles | interpret, old | interpret, new | gl_submit, old | gl_submit, new | gpu, old | gpu, new |
|---|---|---|---|---|---|---|
| off | 6.05 (6.02-6.18) | 6.03 (6.00-6.05) | 2.78 (2.71-3.91) | 4.31 (3.14-4.45) | 0.41 | 0.43 |
| 100 | 6.05 (6.02-6.09) | 6.05 (5.98-9.05) | 3.85 (2.89-3.96) | 4.48 (3.40-4.51) | 0.43 | 0.45 |
| 1,000 | 6.36 (6.33-12.27) | 5.94 (5.93-6.08) | 3.81 (2.98-3.82) | 3.96 (3.18-4.50) | 0.44 | 0.45 |
| 10,000 | 12.45 (9.24-15.47) | 8.72 (5.84-12.24) | 4.27 (3.29-4.45) | 4.27 (3.11-4.70) | 0.45 | 0.46 |
| 20,000 | 18.52 (12.69-21.77) | 6.01 (4.27-14.81) | 4.94 (3.69-5.06) | 4.23 (3.06-4.67) | 0.47 | 0.48 |

- **The spread is large.** `interpret` jumps between levels about 1.5 and 2 times the lowest, by both paths, probably the
  CPU's clock steps; that was not checked. The lowest runs are the fairest comparison: 10,000 triangles add 3.2 ms by the
  old path and nothing measurable by the new one; 20,000 add 6.7 ms and nothing measurable.
- **The new path costs about 0.4 ms (lowest runs) to 1.5 ms (medians) more `gl_submit` with no extra triangles**, because
  level 0's meshes are small and each model needs its own buffers and numbers. It pays off from somewhere between 1,000 and
  10,000 triangles.
- The game still writes the original faces, so its own cost (`game`) is the same by both paths.

Desktop (software Mesa, which transforms the vertices on the CPU, so its `gl_submit` is not a guide to a real GPU; 3 runs
each, load average about 13):

| Extra triangles | interpret, old | interpret, new | gl_submit, old | gl_submit, new |
|---|---|---|---|---|
| off | 2.61 | 2.83 | 5.46 | 6.39 |
| 100 | 2.94 | 3.29 | 6.61 | 9.40 |
| 1,000 | 2.81 | 2.92 | 7.09 | 7.21 |
| 10,000 | 3.78 | 2.98 | 10.18 | 11.11 |
| 20,000 | 3.82 | 2.68 | 10.62 | 11.58 |

## Faster texture loads (2026-12-30)

Two changes in `tmem.c`: whole 8-byte words are copied at once by every kind of load, and a load clears only the texture
labels that are set. AYN Thor, level 3, the new graphics on with 4X, old and new taken in turn, 3 runs each, on cores 3
to 7. The command was `RS64_PERF=1 taskset f8 rs64 --rom rogue_squadron.z64 --save-dir <dir> --mission 3 --fixed-step
--render-size 2400x1080 --exit-at mission_frame#8 --screenshot <file>`. Ms per frame over the last 360 frames:

| Stage | Before | After |
|---|---|---|
| interpret | 10.26, 10.33, 10.36 | 8.01, 8.01, 8.01 |
| gl_submit | 2.97, 2.66, 2.77 | 2.77, 2.82, 2.61 |
| gpu | 10.63, 10.61, 10.70 | 10.69, 10.70, 10.69 |

The ship hardly moves in this run, so other scenes will differ. The pictures match as closely as two runs of the old build do.
A profile of the old build put about a quarter of `interpret` in the smooth terrain (`ground.c`, `round_ground`).

`ground.c` now also keeps the heights of up to 2,048 terrain tiles (about 3 MB) and works a tile out again only when one of
its inputs changes. The same command, 3 runs each, with the texture change in both:

| Stage | Before | After |
|---|---|---|
| interpret | 8.55, 8.07, 8.63 | 7.53, 7.52, 7.53 |

Two of the "before" runs had a slow spell. Outside it the gain was 0.4 to 0.7 ms.

One flight of level 3 in the app before both changes and one after (205 s), with the same settings (HD textures off,
colour grading on), from the PERFORMANCE LOG:

| | Before | After |
|---|---|---|
| draw list, average ms | 9.8 | 6.9 |
| draw list, 95% of frames under | 12.1 | 9.0 |
| draw list, 99% of frames under | 12.6 | 12.2 |
| frames per second | 59.7 | 59.9 |

The two flights did not follow the same path, so the controlled runs above are the better measure of each change. The
flights show no saving in power or heat: 3.8 W and 52.8 °C at the hottest before, 4.3 W and 56.0 °C after.
