# Settings panel and graphics options: design

Written 2026-12-19. Owner request: a settings panel in the native port, with anti-aliasing, widescreen, 60 fps, a
longer draw distance, and the HD texture pack that can be switched on and off.

## Why

The port now draws at the Thor's full resolution. The owner wants it to look and play better than the N64 on the
Thor, and to choose each improvement in the game instead of on the command line. Every option must be able to go
back to the N64's behaviour.

## Goals

- An in-game settings panel on the Thor and the desktop.
- These options, each with the N64 behaviour available:

| Option | Values | Default | Takes effect |
|---|---|---|---|
| Resolution | Full / N64 | Full | at once |
| Anti-aliasing | Off / 2x / 4x | Off | at once |
| Widescreen | Off / 16:9 / Fill | Off | at once |
| Frame rate | 30 / 60 | 30 | at once |
| Draw distance | dropped from this round (see below); the row is hidden | N64 | |
| HD textures | Off / On | Off | after a restart |
| Frame times | Off / On | Off | at once |

- Settings survive restarts.
- The defaults draw exactly what the port draws today, so the golden images and every existing test keep passing
  without a settings file.

## Non-goals

- Button remapping, dead zone, sound options, save states, CRT filters.
- Switching HD textures without a restart (owner choice).
- The bottom screen (milestone 6).
- Any change to `src/` or `include/`: game changes are port patches (CLAUDE.md rule).

## Anti-goals

- A mission that plays differently with an option at its N64 value.
- 60 fps that changes how fast the world moves, how far craft fly per second, or cutscene and speech timing.
- A longer draw distance that changes what enemies do (activation, targeting, scripted triggers). It may only change
  what is drawn.
- Widescreen that stretches the picture or cuts off HUD elements.
- Any change to the matching build.

## Constraints

- All tests are written test-first but **none are run** until every feature is merged. Then the orchestrating
  session runs the full `ctest --test-dir build/native -j4` and `cmake --build build/android` once and reports every
  failure to the owner without fixing it. Code is still compiled (`cmake --build build/native` and the Android
  build) while working: compiling is not testing. Running the game by hand is allowed on the desktop and on the
  Thor over adb (booting a level with `--mission`, timing frames, screenshots): only the ctest suite waits (owner,
  2026-12-19).
- All git work is done by a Sonnet agent. No code comments. New branch per feature; never `master`.
- Thor: OpenGL ES 3 on Adreno, top screen 2400x1080. The 4:3 picture is 1440x1080; 16:9 is 1920x1080; Fill is 2400x1080.

## Approaches

- **A. One branch, one feature at a time.** No merge conflicts; slowest.
- **B. Core first, then the features in parallel (chosen by the owner).** The settings store, the panel and a
  do-nothing switch per feature land first. Then five agents build anti-aliasing, widescreen, 60 fps, draw distance
  and the HD pack at the same time, each on its own branch from the core. The orchestrator merges them one by one
  and resolves conflicts in the renderer files.
- **C. Everything in parallel at once.** Fastest start, but the features would guess at a panel that does not exist.

## Decided by the owner

- Widescreen offers 16:9 (black bars at the sides on the Thor) and Fill (the whole screen, about 20:9 on the
  Thor; the window's own shape on the desktop). Owner, 2026-12-20, after seeing the 4:3 bars on the Thor.
- 60 fps comes from running the game loop at 60, not from blending frames.
- Select opens the panel and pauses the game. The frame-time readout Select toggles today becomes a panel option.
- HD textures take effect after a restart.
- Approach B.
- Agents may run the game by hand on the desktop and the Thor while building; only the test suite waits.
- 60 fps may be partial: 60 in flight, 30 in cutscenes, menus and speech. If flight at 60 changes how a mission
  plays (enemy fire rates, timers, AI decisions per second), the Frame rate row is hidden and the other features
  still ship.

## Calls made by the designer (owner to check)

- Changes made in the panel show when the game resumes, not on the paused frame. Redrawing a frozen frame at new
  settings would need the presenter to keep and replay display lists, real renderer work for little gain.
- Tests never read `settings.ini`: a `--no-settings` flag, passed by every existing test helper that gives a save
  folder, keeps the defaults. Settings tests use fresh temporary folders.
- Widescreen culling follows the draw-distance rule: it may change only what is drawn, never what is active.
- Widescreen 2D: a first pass moves the in-flight HUD items that sit against the side edges (found in the HUD
  drawing code and moved by port patches); every other screen (menus, briefings, hangar, cutscene text, backdrops)
  stays centred at 4:3. Judged against N64 captures, which the builder asks the owner for.

## The design

### Settings store (core)

- A plain text file `settings.ini` in the save folder (`--save-dir`; the Thor app already passes one), one
  `key=value` per line. Unknown keys and bad values are ignored and fall back to the default. Written whenever the
  panel closes after a change. Without a save folder the settings live in memory only.
- One C module (`port/src/settings.c`) owns the values: read, write, get, set, and a change counter other modules
  poll to notice a change. Thread-safe reads, since the renderer, the present thread and the game threads read it.
- Command-line flags that exist today (`--render-size`, `--hd-pack`) override the file for that run and are not
  written back.

### Panel (core)

- Select (pad) or F3 (keyboard) opens the panel and pauses the game with the existing pause gate
  (`rs64_game_request_pause`). Select, F3 or B closes it and resumes.
- While open, the pad and keys drive the panel only and the game sees no input. D-pad up and down move between
  options; left and right (or A) change the value.
- Drawn the way the frame-time readout is drawn today: rendered on the CPU into an RGBA image with the built-in
  5x7 font (extended to the full alphabet), uploaded as a texture and blitted over the finished frame, centred,
  scaled to stay readable at 1440x1080 and at N64 size. A dark box, the option name on the left, the value on the
  right, the selected row highlighted. An option that needs a restart says "restart" beside its value once changed.
- Sketch:

```
 +------------------------------+
 |  SETTINGS                    |
 |> RESOLUTION        FULL      |
 |  ANTI-ALIASING     OFF       |
 |  WIDESCREEN        OFF       |
 |  FRAME RATE        30        |
 |  DRAW DISTANCE     N64       |
 |  HD TEXTURES       OFF       |
 |  FRAME TIMES       OFF       |
 |  SELECT OR B TO CLOSE        |
 +------------------------------+
```

- The frame-time readout keeps its own corner; it is shown when Frame times is On.

### Features (parallel, each on its own branch from the core)

Each feature reads its setting from the store and acts on a change. Each comes with its own tests, written first,
not run.

- **Resolution.** Full and N64 map onto the existing render-size code (`rs64_present_set_render_size`, the
  `viewport.c` size rules). N64 means 320x240 (426x240 with 16:9; 240 high and as wide as the screen's shape with Fill).
- **Anti-aliasing.** Multisampled drawing of the game's 3D at 2x or 4x, resolved before the picture is shown.
  Clamped to what the GPU supports. Off draws exactly as today.
- **Widescreen 16:9 and Fill.** A wider render target (16:9: 1920x1080 on the Thor, the window's 16:9 area on the
  desktop; Fill: the whole screen or window), a
  wider projection with the same vertical view, the game's object culling widened to match so nothing vanishes at the
  side edges, and 2D (HUD, menus, text, backdrops) kept at its 4:3 proportions: HUD elements that sit against the
  left or right edge move out to the new edges; full-screen menus and backdrops stay centred at 4:3 with bars.
- **60 fps.** The game picks its frame pacing from `minRetraces` (the video mode block, `game_config.h`) and steps
  its world by measured elapsed time (`display_list_builder.c`). At 60 the port lets a frame be shown every retrace
  instead of every second one. The builder first measures and records in `docs/port/decisions.md` how the game uses
  elapsed time; anything still tied to a frame count (cutscenes set their own pacing in `cutscene_player.c`, speech,
  scripted timers, particle lifetimes) keeps its original speed, by forcing 30 there if needed. If 60 cannot be made
  to keep the anti-goals, the builder stops and reports instead of shipping it. The check is hand runs of level 0
  with the same scripted input at 30 and 60: the mission's outcome, timings and results-screen numbers should match.
- **Draw distance.** Far and Max push the fog start and end out and raise the game's draw cut-off for terrain and
  objects to match, through port patches. N64 changes nothing. The builder finds which distances only affect drawing
  and leaves alone any that also steer game logic.
  **Dropped from this round (owner, 2026-12-20).** The terrain grid is fixed at 64x64 cells with a 650-cell cap
  (corrected 2026-12-22: the grid is 128x128 since FS4; 650 is level 0's opening cutscene, missions have 2048) and
  already reaches about 35 cells at the N64 distance; doubling it crashed level 0, and fog alone gives only about
  1.25x before the terrain's edge shows. Enlarging the grid is logged as a future enhancement in
  `docs/port/enhancements.md`. The Draw distance row is hidden and the setting forced to N64. The record of every
  distance is in `docs/port/decisions.md` ("Settings Task 7").
- **HD textures.** Bring the loader from `claude/hd-pack-loader` (7 commits, 57 behind) forward onto the core
  branch by hand, since the renderer files it edits (`texture.c`, `tmem.c`, `gles/draw.c`, `main.c`) have changed
  since. At startup the pack is loaded when HD textures is On and a pack is found: `--hd-pack <file>` or
  `RS64_HD_PACK` first, then `texture_packs/*.zip` in the save folder. The built pack is
  `rogue_hd_astc.zip` from that branch's `build/`. The Thor app installs it into the save folder (copying it with
  `adb` into app storage is enough for now; a picker is not in scope).

### Order and merging

1. Core: settings store, panel, input routing, Frame times moved into the panel, Resolution wired, empty switches
   for the rest.
2. Five feature branches from the core, built in parallel by agents in their own worktrees.
3. The orchestrator merges them one at a time onto the core branch, in the order HD textures, anti-aliasing,
   draw distance, widescreen, 60 fps (least to most risky), resolving conflicts and compiling after each.
4. One full test run, one Android build; failures reported to the owner.

## Left to the builder

- File and function names, the exact panel colours and scale, the `settings.ini` key names.
- How multisampling is set up (multisampled renderbuffer and blit resolve is the likely route on GLES 3).
- How far Far and Max reach, chosen so Max still runs at full speed on the Thor.
- Which test tier and label each new test gets (CLAUDE.md test-label rule).
