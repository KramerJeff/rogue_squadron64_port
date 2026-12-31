# Plans

Every planned feature, enhancement idea and unfinished plan for the port, in one file. Bugs, known faults and
unconfirmed guesses are in [`ISSUES.md`](ISSUES.md), not here. A thing is a plan when nothing is wrong today and
someone wants more. Finished work is not listed: it is in git history, [`port/decisions.md`](port/decisions.md) and
[`port/boot_fixes.md`](port/boot_fixes.md).

Written 2026-12-23 from the plans and specs that this file replaces. Dates are the ones in those sources.

## Contents

1. [Rules for every enhancement](#rules-for-every-enhancement)
2. [Play-through (milestone 8)](#play-through-milestone-8)
3. [Polish roadmap: what is left](#polish-roadmap-what-is-left)
4. [Wider art for the title, menu and results backdrops](#wider-art-for-the-title-menu-and-results-backdrops)
5. [Remaster look](#remaster-look)
6. [One light for each level](#one-light-for-each-level)
7. [Replacement ship models](#replacement-ship-models), and [other assets to redraw](#other-assets-to-redraw)
8. [Drawing models on the GPU](#drawing-models-on-the-gpu)
9. [Enhancement ideas](#enhancement-ideas)
10. [Simplify and speed-up plan: what is left](#simplify-and-speed-up-plan-what-is-left)
11. [Windows and macOS builds](#windows-and-macos-builds)
12. [Thor app and release](#thor-app-and-release)
13. [Game code: names and format converters](#game-code-names-and-format-converters)
14. [Owner checks and captures still owed](#owner-checks-and-captures-still-owed)
15. [Work that belongs to the decomp](#work-that-belongs-to-the-decomp)

Status words used below: **approved** (the owner said yes), **for review** (written, waiting for the owner),
**idea only** (nobody has approved it), **partly done** (some of it is built; the section says what is left),
**gated** (approved, but waits for a measurement or an owner choice).

## Rules for every enhancement

These bind every section below (polish roadmap, approved 2026-12-20; remaster plan, 2026-12-20 and 2026-12-21).

- Every enhancement is a setting. The default is the N64 behaviour unless the owner says otherwise. At the defaults,
  display lists, golden images and input scripts are unchanged.
- Only drawing and input may change. Never game logic, timing, spawning, NPC behaviour or what the game culls. The
  one exception is widening the cull for drawing only, where a wider picture shows more. A caller that decides game
  behaviour keeps the N64 view (`isSphereVisibleInSceneView`, `isSphereInViewFrustumN64`).
- Effects that need the game's help get it through port-only marker words written by game code, like the widescreen
  `G_SPNOOP` words.
- Game code in `src/` and `include/` is edited in place, as small as the fix needs. Prefer port-only code in `port/`:
  every changed game line can conflict when merging from the decomp.
- Each item is its own project: own branch, a design if it is large, a plan, tests written first.
- Test tiers are the ones in the root `CLAUDE.md` ("Native build and tests"): an agent runs the unit tests, the
  nearest boot, menu or golden tests and `cmake --build build/android`; the orchestrating session runs the full
  `ctest --test-dir build/native -j4` once per commit.
- Packs and art built from the ROM (upscaled textures, wide backdrops, normal maps) stay on the owner's machine,
  like `build/golden/`. They are never committed.
- A download is asked for first, with its name, source and size.
- New rulings go in [`port/decisions.md`](port/decisions.md). A ruling that rests on a guess gets an entry in
  [`ISSUES.md`](ISSUES.md).

The port design's first rule was "no enhancements beyond widescreen and 60 fps". The owner lifted it for the polish
roadmap's items on 2026-12-20 and has since approved more. Ideas marked ⚑ under
[Enhancement ideas](#enhancement-ideas) still need the owner to lift it for them.

## Play-through (milestone 8)

**Status: not started.** The last milestone of the port design (2026-12-13).

- **Goal:** every mission, cutscene and menu is played and checked, and the renderer gaps found on the way are
  fixed.
- **Starts from:** a checklist of every mission, cutscene and menu. It does not exist yet.
- **Known to be unchecked:** playing each level to its end, the closing cutscenes of levels other than 0, and the
  results screens of those levels (left to this milestone by the "every level loads" work, 2026-12-19). CTest
  `level_load_<nn>` only takes each level to mission frame 60.
- **Feeds from:** the "not yet seen in the game" list and the open guesses in [`ISSUES.md`](ISSUES.md). Each entry
  there ends confirmed, fixed with a test, or kept as known open work.
- **Tests:** each fault found gets a test first, as everywhere. Golden images need the owner's N64 captures (see
  [Owner checks and captures still owed](#owner-checks-and-captures-still-owed)).

## Polish roadmap: what is left

**Status: approved by the owner on 2026-12-20 ("do it"); partly done.** The intent: the Thor port should feel like a
current release, not an emulator. "The same game, made cleaner": the original art and lighting, drawn sharper,
further and smoother, with modern comfort features.

Done, and so not described here: Controls, draw distance (N64, Far, Max), sharper texture filtering (TEXTURE FILTER),
the bottom screen's logo and live medal targets, and the screen for each HUD item. "Widescreen
menus" was replaced by full screen everywhere (owner, 2026-12-21), which is built. Faults left in the finished items
are in [`ISSUES.md`](ISSUES.md).

Two items are left, in the roadmap's order.

### Even frame pacing

**Status: gated (owner rulings, 2026-12-22).** The other half of the roadmap's Picture item.

- **Goal:** motion that looks even on the Thor's panel at 60 and 120 Hz: every picture stays up for the same number
  of refreshes.
- **Gate:** the fix goes ahead only if the pacing log shows uneven motion on the Thor. The owner flies level 0 for 80
  seconds at 60 Hz and at 120 Hz with the pacing build of the app. The steps and the rule for reading the log are in
  [`port/thor_app.md`](port/thor_app.md), "Pacing log". Under 99% of pictures at the ideal count means go ahead. The
  measurement has not been reported yet.
- **Settled already (owner, 2026-12-22):** up to 17 ms more input delay at 30 fps is accepted for even pacing; the
  panel's rate follows the system setting, with a 60 Hz hint to Android; pacing gets no setting.
- **What is left:** the fix itself, called tasks B2 to B4 in [`port/thor_app.md`](port/thor_app.md). No description
  of those three tasks is in the repository, so they need a short plan first. The pacing code is in
  `port/src/present.c` and `port/src/frame_rate.c`.
- **Tests:** `frame_rate_parity`, `boot_pause` and `test_lifecycle` must stay as they are; `--fixed-step` and
  `--headless` keep the timer path so tests stay deterministic.

Also left open by the same work: cut-out textures (grates, foliage) "stay unfiltered at first" (owner, 2026-12-22).
Filtering them is a possible later step; nobody has asked for it.

### Save states

**Status: approved as the roadmap's last item (2026-12-20), "as their own project"; not started.**

- **Goal:** quick save and load anywhere.
- **Needs:** every game thread stopped at a safe point, and the game's memory, heap and OS state captured. The pause
  gate from milestone 5 (lid close and resume) is the first step.
- **Needs its own design** before any plan.

### Left for later by the roadmap

- Moving menu text out to the edges of a wide picture. Menus and text do not move today.

## Wider art for the title, menu and results backdrops

**Status: gated on two owner choices (plan of 2026-12-22); the game side is done.** The owner dropped the blurred
sides on 2026-12-22: the title, main menu and results keep black sides until the HD pack has wider pictures.

**Goal:** with WIDESCREEN on, the title, main menu and results fill the Thor's top screen with real picture, with no
bars and no filler. Nothing changes at WIDESCREEN OFF or without a pack.

**What the game already does:** a pack picture wider than the N64 one is drawn wider; the original must sit exactly
in the middle. One picture serves every setting. MENU ART (WIDE or ORIGINAL) switches it. Details and the size rules
are in [`port/hd_pack.md`](port/hd_pack.md).

### The art that is needed

| Pictures | Screens | N64 size | Size for the Thor | New art on each side |
|---|---|---|---|---|
| `title`, `back1` to `back7` (8) | title, main menu, results | 512x448 | 800x448 | 144 N64 columns, 28% of the original's width |
| `credits` (1) | credits | 640x300 | 656x300 | 8 columns |
| `music`, `team` (2) | Concert Hall | 512x300 | 524x300 | 6 columns |
| `planet_0` to `planet_3` (4) | opening crawls | 640x128 | 656x128 | 8 columns |

The first row is the real work: eight pictures, each needing a wide strip of new picture on both sides. The other
seven need a sliver, which copying the edge column outward covers. At the pack's 4x scale a title-sized picture is
3200x1792: the 2048-wide upscaled original in the middle and 576 new pixels on each side.
[`port/hd_pack.md`](port/hd_pack.md) says to make each side a multiple of 32 pixels, better 64, so check the 524 and
656 widths against it before making the slivers.

### Steps

1. **See what there is.** Export the eight originals and their current HD versions to one contact sheet at the Thor's
   shape, with the empty side areas marked. No game change.
2. **Choose how the new sides are made** (owner; see below). The choice can differ per picture.
3. **Do the title first.** Make one wide title, pack it with `tools/build_hd_pack.py`, and send a screenshot at
   2400x1080 and at 16:9. Stop for the owner's verdict before doing the other seven.
4. **Do `back1` to `back7`** the same way, with one screenshot each of the menu or results screen that uses it.
5. **Do the seven slivers** with a small script that copies each edge column outward.
6. **Checks.** The packer already refuses a picture with the wrong shape. Add each new picture to the per-screen
   tests' pack run so title, menu and results record `full` with the pack. Compare OFF with the pack against OFF
   without it: the middle must be identical. Tests must not need the owner's pack.
7. **Thor.** Install the pack only on the owner's word. Then look at the title, every menu page, results and the
   menu wipe, and time the first draw of a large backdrop (a possible hitch, see [`ISSUES.md`](ISSUES.md)).

### How the new sides can be made

| Way | Result | Cost | Needs |
|---|---|---|---|
| **Generated extension** (outpainting) of each upscaled picture | Closest to real picture; quality varies, faces and logos at the edge need a retouch | About an hour a picture with retries | An image tool the owner chooses and runs or approves: a local model needs a download and a graphics card; an online one sends the pictures to a service |
| **Designed frame**: continue the picture's edge into a hand-made dark vignette or a hangar-style panel, the same on all eight | Clean and consistent, clearly a frame, not picture | A script and one round of look choices; a day for all eight | Nothing new |
| **Wider source photos** | The real thing where it exists | A search per picture; not every picture has one | Downloads the owner approves one by one |

Recommended in the plan: generated extension where it works, the designed frame as the fallback.

### What the search found (2026-12-22)

The eight pictures are on-set still photos, not film frames: `title` and `back1` to `back3` from the Yavin hangar of
A New Hope, `back4` to `back7` from the Echo Base hangar of The Empire Strikes Back. `back6` and `back7` are mirrored
in the game. A still is 3:2 at most, so no single source covers both sides. Matches were made by eye; amounts are in
widths of the game's picture, good to about 5 points. Each side needs 28%.

| Picture | Best source found | Real picture it adds | Suggested way |
|---|---|---|---|
| `title` | same photo, 1082x541 | right 12%, left none | real strip on the right, generate the rest |
| `back1` | none found | none | generate both sides |
| `back2` | same photo, 960x720 | no real gain | generate both sides |
| `back3` | same set-up, another moment, 1280x841 | right about 50%, left 7% | real right, generated left |
| `back4` | same photo, 640x379 | right 28%, left 2% | real right, generated left |
| `back5` | same photo, 639x407 | right 17%, left none | try the film's frame of the same set-up first |
| `back6` | neighbouring shot, 1280x1013 | a few percent | try the film's frame of the same set-up first |
| `back7` | same photo, 1560x891 | left 70%, right 2% | all real, if it may sit off centre |

The film has the set-up of `back5` and `back6` wide enough on both sides, at another moment and graded very blue.
Several sources are smaller than the pack's 4x scale. An online tool whose rules forbid uploading other people's
pictures is not to be used. Not confirmed: the photographers, differences between editions, and whether larger
copies exist.

### What two trials showed (2026-12-22)

Both ran on the PC and were judged in the game at 1200x540 with WIDESCREEN FILL. Nothing was put on the Thor.

- **`back7` from the real photo:** the same photo, mirrored and squeezed about 7% in width. It has 337 game columns
  of extra picture on the left and none on the right. Off centre fills both sides, with the game's picture moved right
  144 columns; at WIDESCREEN OFF that shows a shifted crop, which needs a game change to avoid. Centred fills the left
  only. The join does not show at normal brightness.
- **`back1` generated:** an SDXL inpainting model (6.94 GB) run from a script on the owner's PC (RTX 2070 SUPER,
  8 GB), about 35 s a try on 5 GB of video memory. One try in 18 was good, so each picture needs ten or more tries and
  a person choosing. The middle stays the pack upscaler's own output. FLUX Fill is tight on that card.
- **Reading:** generate the dark Yavin pictures (`title`, `back1` to `back3`); use real photos for the bright Hoth
  pictures (`back4` to `back7`) where they exist, since generating is untested on them.

### Open for the owner

1. Which way for the new sides, and with which tool if generated.
2. Whether the generated `back1` is good enough.
3. Whether `back7` goes off centre, or stays centred with a generated right side.
4. Whether results and menu pages all get art, or the title first and the rest later.

### Rules that apply

Never stretch a picture, logo or text. The original stays pixel-exact in the middle. The other rules are under
[Rules for every enhancement](#rules-for-every-enhancement).

## Remaster look

**Status: for review; partly done.** Written 2026-12-20 for the owner, updated 2026-12-21 and 2026-12-22. The owner
answered its open questions (below) but has not approved the plan as a whole; on 2026-12-23 they approved a first
version of [colour grading](#3-colour-grading), the water and the glow. Built so far: full screen everywhere
(milestone W0), the LOOK page of the settings panel, colour grading for levels 0 to 18 and 20, and the LOOK TOGGLE button.

**Intent:** the polish roadmap makes the same game cleaner. This is the next step: the original art and levels, lit
and finished the way a 2026 remaster would be. Glowing lasers and engines, smooth per-pixel lighting with highlights
on the craft, a graded and tonemapped picture, softer fog, a sun in the sky, sharp 2D, and later upscaled art, normal
maps and shadows.

### Owner decisions

- **Faithful (2026-12-20).** The original art direction, levels and lights, with a modern finish. No reimagined look
  per level.
- **AI upscaling is fine (2026-12-20)** for the art packs, with hand cleanup on the textures that matter most.
- **An N64 / remaster toggle during play: yes (2026-12-20).** One button swaps between the N64 look and the player's
  remaster settings. A later enhancement lets the player toggle individual parts.
- **Thor models (2026-12-20):** budget for the Base, Pro and Max. The Lite (Snapdragon 865) is not a target for the
  remaster look; it keeps the N64 look and the polish roadmap's settings.
- **The N64's highlight slip is left out of the remaster look (2026-12-21).** Highlights use the light's full colour
  there. The N64 look keeps the slip (item 5).
- **Full screen came first (2026-12-21).** Built.
- **LOOK page (2026-12-22):** the plain look is called N64 everywhere, never CLASSIC. The quick toggle button came
  with the first real effect. The N64 preset does not turn HD TEXTURES off for now; decide again when packs can be
  swapped live. The full rulings are in [`port/decisions.md`](port/decisions.md), "LOOK page".

### Rules particular to this plan

- An effect reads `rs64_look_value`, never `rs64_settings_get`: it gives 0 at N64, the table's value at REMASTER and
  the stored value at CUSTOM. An effect skips its whole path when it reads 0.
- A new effect's row goes before BOTTOM LOGO in `port/src/settings.h`: the effects are everything between PRESET and
  BOTTOM LOGO. The stored keys so far are `look`, `look_glow`, `look_hdr`, `look_grading`, `look_fog`, `look_water`, `look_shine`, `look_sun`, `look_sky`, `look_land`,
  `look_buildings` and `look_ships`.
- Every 0x005753xx `G_SPNOOP` word counts as a widescreen word in `interp.c`, and `tools/port/compare_off.py` fails
  on any at OFF. So a marker word is written only when the look is on.

### What the renderer gives us today

Read against the code on 2026-12-21, after the simplify plan's renderer tasks.

- `port/src/gfx/` walks the Factor 5 display lists on the RCP thread. It transforms vertices on the CPU and builds a
  frame record: one vertex array and one list of draws. The present thread draws that record in
  `port/src/gles/draw.c`.
- A vertex is 28 bytes: clip-space position, texture coordinates and one colour. The GPU never sees normals, lights,
  or view or world positions. `geometry.c` keeps the projection and modelview matrices apart until it transforms, so
  view-space positions are easy to add; the draw record does not carry them yet.
- Model lighting is computed on the CPU, on the game thread, by `transformAndEmitFaceVertices` in
  `port/src/lit_faces.c`. This is port code. It has each corner's normal and position (from the HOB mesh), the light
  list (ambient, directional and point) and each material's ambient, diffuse, specular and shininess. All of it is in
  the **mesh's own space**: the game turns the lights into that space for each mesh, although the fields are named
  `viewPos` and `viewDir`.
- `lit_faces.c` keeps what looks like a slip in the original assembly: with a specular material, the red channel is
  replaced by the blue highlight term, and the green and blue highlights are dropped.
- Terrain tiles (command `0x05`) arrive as height grids with baked per-vertex colours. The renderer has the heights,
  so it can work out terrain normals itself.
- Sprites (`0xBD`) are camera-facing quads: smoke, explosions, engine glows.
- The blender tells three cases apart: opaque, alpha blend and additive (`memory x 1`). A survey of six levels
  found no additive draws, so they do not show what glows.
- Fog is per vertex: shade alpha from window depth, then a mix toward the fog colour in the fragment shader.
- Shaders are generated per combiner setting (`shader.c`). Each draw's constants sit in one uniform block (`Draw`),
  uploaded with the vertices in one buffer. `draw.c` shadows GL state and joins neighbouring draws whose state is the
  same, so every new per-draw value can split a batch.
- 3D and 2D are one draw list in one colour image. MSAA (`msaa.c`) covers the whole frame, 2D included, and resolves
  as the last step. So there is **no** point today where the finished 3D picture exists without the 2D.
- Depth is a renderbuffer, so no shader can read it.
- The frame-time overlay and the settings panel are drawn on the window after the game picture is copied to it, so a
  post pass on the game picture never touches them.
- An HD pack can replace textures (`hd_pack.c`, a zip of KTX2 in ASTC or RGBA8, with mipmaps and anisotropy). Entries
  are found by **asset name**, not by a hash of the texels. The pack is mounted once at startup, so HD TEXTURES needs
  a restart.
- Cost: missions logged 1.4 to 4.6 ms of drawing a frame on the Thor on 2026-12-20, before the simplify plan's speed
  work. That is not GPU time. The only GPU times taken on the Thor are at 320x240 (0.23 ms in demo 0,
  [`port/perf_baseline.md`](port/perf_baseline.md)). GPU headroom at full resolution is likely large but **not
  measured**.

### Before R0 starts

State on 2026-12-23:

1. **Done.** The simplify plan's last tasks (A4, A5, B5, D5, E5) are merged, and the owner checked a later build on
   the Thor on 2026-12-22 (build aa5a8022).
2. **Open: the N64 goldens.** Only the title and bottom-screen references exist on this machine (`build/golden/`), so
   `golden_demo`, `golden_mission` and `golden_results` skip and nothing proves "the defaults are untouched". The
   owner accepts each by eye against a real N64 capture. The results screen's picture changes from run to run (see
   [`ISSUES.md`](ISSUES.md)), so it needs a fixed moment first or stays out of the byte-identical rule.
3. **Mostly done: the polish roadmap has landed, as agreed.** Its Picture item (mipmaps on the game's own textures,
   the one technical blocker for R0) is built. The pacing fix and save states are not; neither of them
   changes how textures are sampled.
4. **Open: GPU time on the Thor** at 1920x1080 and at Fill, with MSAA off and at 4x, in a heavy mission. The 6 ms
   budget below stands on that number.

### Foundation (milestone R0)

Needed by most items. Built once, in this order: the draw survey and goldens first, because they decide how the rest
works.

1. **A draw survey.** A dump listing, per level, which draws are additive, sprites, sky, terrain and lit meshes, and
   the order of 3D and 2D draws. It settles which effects really are additive before bloom relies on it, and whether
   any 3D is drawn after the 2D begins (radar, pause medals, menu meshes). *Partly there:* `RS64_DRAW_SURVEY=1` (and
   `=paint`), built for the texture filter work, prints draws, triangles and textures per class per picture, additive
   draws and each texture's place in the draw order ([`port/decisions.md`](port/decisions.md), "Picture"). Whether it
   answers both questions for every level has not been checked.
2. **Remaster goldens.** Separate references (`golden_remaster_*`) that the owner accepts by eye. The N64 goldens
   must stay byte-identical with every remaster setting at its default.
3. **The 2D boundary.** Post effects must not touch the HUD, menu text or subtitles. Game code writes one new marker
   word (`G_SPNOOP` with `w0` 0x00575304, "2D begins"; 0x00575303 is full screen's "stretch") at the start of HUD and
   menu text drawing, handled beside the widescreen words in `interp.c`. Draws before it are the scene; draws after
   it are the 2D layer. Without the marker (screens not yet tagged), the whole frame is treated as 2D and gets no
   effects, which is the safe failure. Not built: no code uses 0x00575304.
4. **Scene target and post chain.** `draw_into` in `draw.c` splits its draw list at the marker: the 3D goes to an
   offscreen target, MSAA resolves there, one post pass runs (bloom, grade, tonemap, fog extras), then the 2D is
   drawn on top. At the defaults this path is skipped entirely. The target's depth is a texture, for the items that
   read it. With SUPERSAMPLING on, the averaging down (`supersample.c`) stays the last step before the 2D.
5. **Material tags.** Three sources, cheapest first:
   - inferred by the renderer: additive means emissive, `0xBD` means particle, `0x05` means terrain, the sky mesh's
     flags mean sky;
   - a table in the pack keyed by asset name, like the pack's textures (`materials.json`: emissive, metal, glass,
     water, sky), for what inference gets wrong. Texture names are recorded only while a pack is mounted today; the
     table must turn that on by itself, or work without a pack;
   - marker words from game code, only for what only the game knows (for example "this is the player's craft").
6. **Frame light record.** For each lit face `lit_faces.c` records the normal, the position and the light list used.
   `lit_faces.c` runs on the game thread and the renderer reads later on another, so the record is a copy per frame,
   never a pointer into live game data. The renderer finds a vertex's entry by its colour address, which it already
   uses. Lights and normals stay in mesh space, so there is one light list per mesh, not per frame.
7. **More room in the shader builder.** Fragment source is built in a 4,096-byte buffer; per-pixel lighting will not
   fit. New effects are extra fields in the shader key, absent at the defaults, so the N64 shaders stay the same
   text. Remaster shaders are compiled before they are first needed, or the toggle and new effects will hitch.
8. **The LOOK page.** Built 2026-12-22: a preset row (N64, REMASTER, CUSTOM) and one hidden row per effect. CUSTOM
   joins the choices once an effect can be changed.
9. **The texture memory cap**, chosen by RAM at startup (see "Thor models" below).

### The items

Sizes: **S** one plan of a few tasks; **M** one plan of six to ten tasks; **L** its own design and a long plan;
**XL** several plans, or a large amount of art. GPU costs are estimates for the Thor's Adreno at 1920x1080 on the top
screen, to be measured with the frame-time overlay. The bottom screen (1240x1080) is 2D and gets only item 11.

#### 0. Full screen everywhere

Built (milestone W0, 2026-12-21 and 2026-12-22): with WIDESCREEN at 16:9 or FILL no screen has black bars, and the
end-of-level swipe covers the display. It follows WIDESCREEN, not the LOOK page. Left over:

- the wider backdrop art ([its own section](#wider-art-for-the-title-menu-and-results-backdrops));
- the owner's check of every screen and every cutscene at FILL on the Thor. Cutscenes were staged for the narrow
  picture: a craft may wait, appear or vanish just outside it. A shot that shows this gets its own narrower limit.
  What has and has not been seen is in [`ISSUES.md`](ISSUES.md).

#### 1. Glow on lasers, explosions and engines

**Status: built on 2026-12-23; waits for the owner's check on the Thor** ([`port/decisions.md`](port/decisions.md), "Glow"). They chose it from a video of a mock-up.

- **Player sees:** laser bolts, engine glows, explosions and flashes light up the picture around them, in their own
  colour. Night levels gain the most.
- **Setting:** a GLOW row on the LOOK page: OFF, SOFT or STRONG. It changes during play. REMASTER uses SOFT.
- **What stays as it was:** shield domes (they glow from their own shader since 2026-12-31), searchlights, shockwaves, grey smoke, the HUD and menus.
- **How:** the glowing draws are drawn again into a small picture with the scene's solid shapes as a mask, blurred, and
  added before colour grading. The survey found no additive draws on six levels, so glowing things are found by picture
  name and combiner setting instead.
- **Thor cost (measured on 2026-12-23 at 1920x1080 with 4X and draw distance MAX):** 1.3 ms of GPU time a frame on level 5,
  the same for SOFT and STRONG. Nothing on level 3 while nothing glowed.
- **Left over:** glints on the REAL water do not glow, and nor does the sun.

#### 2. HDR scene and tonemapping

- **Player sees:** bright effects stay bright without clipping to flat white; highlights roll off smoothly.
- **Renderer fit:** the scene target is half-float (or R11G11B10F), emissive draws get an intensity boost, and the
  post pass tonemaps to the screen. The N64 combiner still runs as today (it clamps each cycle to 0..1); only the
  emissive boost and lit highlights, added after it, exceed 1.
- **Data:** none. An intensity per emissive tag, tuned by eye. **Game code changes:** none.
- **Thor cost:** about 0.2 ms extra bandwidth; the tonemap shares item 3's pass.
- **Risk:** low to medium. Float targets with MSAA need `EXT_color_buffer_half_float`; without it, fall back to an
  8-bit scene (bloom still works, no HDR). The Thor's screen is SDR here: this is internal HDR only. **Size:** S.

#### 3. Colour grading

- **Player sees:** each level gets a deliberate colour look: warmer desert, colder Hoth, deeper night levels, more
  contrast overall. Optional film grain and vignette as their own rows.
- **Renderer fit:** a 3D lookup table (32x32x32 stored as a 2D strip) applied in the post pass. The game holds the
  level in `gCurrentLevel`; the frame record needs a copy of it (`rs64_mission_level()` is only the `--mission`
  option).
- **Data:** one LUT per level (and one for menus and cutscenes), authored by hand from screenshots. Shipped as small
  PNGs in the repository: they are new art, not ROM data. **Game code changes:** none.
- **Thor cost:** under 0.2 ms (fused with tonemap). **Risk:** low technically; the risk is taste. The owner picks
  each look. **Size:** S for the code; the LUTs are an afternoon per level.

**First version: built (2026-12-24)** for every level (0 to 18 and 20), in flight and in cutscenes. Each look
is a few numbers in a shader formula, not a LUT. The formula, the numbers and the rulings are in
[`port/decisions.md`](port/decisions.md), "Colour grading". It replaces the text above and the foundation's steps 3 and 4
for this item. Left over:

- **The menus:** the owner picks the look from pictures. A new look is one row in `rs64_grade_for`
  (`port/src/gles/grade.c`).
- **Film grain and vignette,** as their own rows.

#### 4. Per-pixel fog and height fog

- **Player sees:** fog that is smooth across big terrain triangles instead of banded, thicker in valleys and thinner
  up high, with a gentle sun-coloured tint toward the sun.
- **Renderer fit:** move fog from the vertex to the pixel (the same formula, so the curve matches the N64 at every
  vertex), then add a height term from the view-space position. Fog **end** never moves closer: it must still hide
  where the game stops drawing. It follows the DRAW DISTANCE setting, never overrides it.
- **Data:** view-space position per vertex (new, from `geometry.c`) and the camera's up direction and height, to turn
  it into world height; a height fog density per level, tuned by eye. **Game code changes:** none.
- **Thor cost:** 0.1 to 0.3 ms. **Risk:** low. The one hard rule is fog end; a unit test pins it. **Size:** M.

#### 5. Per-pixel lighting and specular on models

- **Player sees:** craft, walkers and buildings shade smoothly instead of in flat facets, with a moving highlight on
  hulls and canopies as the craft banks. The same lights as the N64, evaluated per pixel.
- **Renderer fit:** lit meshes get normal and mesh-space position as extra vertex attributes and their mesh's light
  list as uniforms. These go in a second vertex stream, so other draws do not grow. The fragment shader runs the same
  maths as `lit_faces.c` (ambient, diffuse, the game's highlight curve, point light falloff), so at each vertex it
  gives the N64's colour and only the space between changes. A strength setting can push the specular further. A
  light list per mesh splits batches: measure the draw count.
- **The highlight slip:** the N64's own highlight only touches red. Matching the N64 at each vertex keeps that; a
  proper coloured highlight means leaving the slip out. The remaster look leaves it out and the N64 look keeps it
  (owner, 2026-12-21).
- **Data:** normals and lights, all in `lit_faces.c` already, reached through the frame light record. Material
  specular and shininess come with each face.
- **Game code changes:** none (`lit_faces.c` is port code). The game caches lighting by normal and shininess, so
  point lights act per normal, not per position; the per-pixel version can follow that or fix it as an option.
- **Thor cost:** 0.3 to 0.8 ms (models cover little of the screen).
- **Risk:** medium. Faces drawn without lighting (pre-coloured) must stay as they are. The results-screen medal is
  the test case for lighting being right first (an open guess, see [`ISSUES.md`](ISSUES.md)). **Size:** L.

#### 6. Terrain relief lighting

- **Player sees:** hills and canyon walls show their shape against the sun instead of flat painted shading.
- **Renderer fit:** normals from the tile height grid, computed in `geometry.c`. Terrain colour is baked lighting, so
  relighting it would light it twice. Instead apply only the difference between the smooth per-pixel normal (or a
  detail normal map) and the vertex's own shading: a gentle relief term around the baked colour.
- **Data:** the sun direction: the level's directional light. Levels without one get no relief.
- **Game code changes:** none. **Thor cost:** 0.2 to 0.4 ms.
- **Risk:** medium: easy to make the land look muddy. Tuned per level, off where it does not help. **Size:** M.

#### 7. Sky: sun, flare and smooth gradient

**Partly built (2026-12-24):** Barkhesh has a new sky with moving clouds and a sun, tuned by the owner (SKY on the LOOK
page), and since 2026-12-25 Mos Eisley, Nonnah and both Kessel levels have one. Other levels follow once the owner has tuned them ([`port/sky_tuner.md`](port/sky_tuner.md)). The lens flare is not
built.

- **Player sees:** a sun disc where the light comes from, a soft lens flare and glare when looking toward it, and sky
  gradients without bands.
- **Renderer fit:** project the directional light's direction to the screen; draw the disc into the scene (so it
  blooms) and the flare in post, hidden by depth. Smooth the sky mesh's gradient with dithering in the float target.
  HD sky textures already work through the pack.
- **Data:** sun direction (as above); sun size and colour per level, tuned by eye. **Game code changes:** none.
- **Thor cost:** 0.2 ms. **Risk:** low. A level whose light does not match its painted sky gets the sun turned off in
  its table. **Size:** S to M.

#### 8. Particle upgrades

- **Player sees:** smoke and explosions that blend into the ground instead of cutting hard lines through it, richer
  explosion art, and heat shimmer behind engines and over fires.
- **Renderer fit:** soft particles fade sprites by their depth distance to the scene. Heat haze is a small distortion
  pass driven by tagged sprites. Richer art comes from the pack (item 12). No extra particles: the game decides how
  many there are.
- **Data:** scene depth while drawing sprites (the scene target's depth texture adds it). **Game code changes:** none.
- **Thor cost:** 0.4 to 1.0 ms. On Adreno, reading depth mid-frame forces a tile resolve; framebuffer fetch
  extensions avoid it where present. Measure first. **Risk:** medium (that depth read). **Size:** M.

#### 9. Ambient occlusion

- **Player sees:** contact darkening where walkers meet the ground, in building corners and in canyon crevices, which
  makes objects sit in the world.
- **Renderer fit:** two options. **Baked model AO** (preferred): an offline tool works out per-vertex occlusion for
  every HOB model once; `lit_faces.c` multiplies it into ambient. Nearly free at run time. **SSAO** (optional):
  half-resolution from depth, blurred, applied before 2D.
- **Data:** baked AO tables (generated locally from the ROM's models, kept with the pack). SSAO needs only depth.
- **Game code changes:** none. **Thor cost:** baked: nil. SSAO: 1.0 to 1.8 ms.
- **Risk:** low for baked; medium for SSAO (halos around craft against the sky). **Size:** M each.
- **Notes from a mockup:** [`port/shadow_notes.md`](port/shadow_notes.md#ambient-occlusion). Live looked better than baked.

#### 10. Sun shadows

**Status: built on 2026-12-24; waits for the owner's check on the Thor** ([`port/decisions.md`](port/decisions.md), "Sun shadows").
A SUN SHADOWS row on the LOOK page: OFF, CRAFT or ALL. REMASTER uses ALL. Measured cost: 0.4 to 0.7 ms of GPU time and 1.2 to 2 ms of processor time a frame on the Thor. Left over: things off
screen cast no shadow, and hills cast none. The original plan:

- **Player sees:** craft, walkers, turrets and buildings cast shadows on the ground and on each other. The player's
  shadow racing over the terrain is the big one.
- **Renderer fit:** a depth pass from the sun before the main pass, then a shadow lookup in the lit-mesh and terrain
  shaders. Start with one cascade around the player's craft; extend to the scene later. The renderer has every draw
  of the frame and its matrices, so no geometry is invented.
- **Data:** sun direction; world positions for every draw (from `geometry.c`); which mesh is the player (one marker
  word from game code, for the first step).
- **Game code changes:** small (the player marker). The shadow pass draws only what the game already drew this frame,
  so things culled off screen cast no shadow into view: a known limit.
- **Thor cost:** 0.8 to 2.0 ms.
- **Risk:** high: shadow acne, shadows doubling the terrain's baked shading, alpha-cut trees, the N64 draw-order
  tricks for the sky and horizon. Since this was written the port draws the game's own ground shadows in missions
  (2026-12-23); the two must not double up. **Size:** L to XL.
- **Notes from a mockup:** [`port/shadow_notes.md`](port/shadow_notes.md).

#### 11. Sharper 2D and fonts

- **Player sees:** crisp HUD, menu text, subtitles and logos on both screens, instead of magnified pixels.
- **Renderer fit:** replacement art through the existing HD pack (fonts and HUD textures are ordinary textures by
  asset name). Where there is no replacement, an edge-aware pixel-art upscaling shader for 2D draws (beside today's
  `sharp_texture`, which already keeps point-filtered 2D crisp when enlarged).
- **Data:** redrawn or upscaled font and HUD sheets in the pack. **Game code changes:** none.
- **Thor cost:** nil to 0.1 ms. **Risk:** low. Glyph widths stay the N64's, so text layout never changes.
- **Size:** S for the shader; the art is M.

#### 12. Art upscaling pipeline

- **Player sees:** sharp, detailed textures on everything: craft, terrain, buildings, sky, the menus' photos.
- **Renderer fit:** already supported: the HD pack. Most of the tooling exists too: `tools/hd_upscale.py` (AI
  upscaling by kind of texture) and `tools/build_hd_pack.py` (ASTC packer with a binary index). They start from
  extracted textures in `assets/png/`, not from a dump of the running game. **What is missing:** a step for
  hand-fixed replacements that a re-run does not overwrite, a report of textures a level uses that the pack lacks,
  and normal maps.
- **Data:** the new art itself. The ROM's textures are tiny and often palette-based, so automatic upscaling needs
  hand cleanup on the textures that matter most (player craft, common enemies, terrain sets, HUD).
- **Game code changes:** none. **Thor cost:** memory, not time: ASTC keeps a full pack modest.
- **Risk:** low technically, high in effort and taste. The pack is built from the owner's ROM and stays local. How
  sky tiles are made to meet is in [`port/hd_pack.md`](port/hd_pack.md), "Sky tiles"; packs made without that step
  show seams (see [`ISSUES.md`](ISSUES.md)).
- **Size:** S for the missing tools; XL for the art.

**Levels done.** The base pack has a plain 4x picture for the textures of every level. Tatooine (level 0), Hoth
(level 18), Defection at Corellia (level 3), Rendezvous on Barkhesh (level 1) and The Search for the Nonnah (level 2) also have the bolder second pass. No next level is chosen. How to add one
is in [`port/hd_pack.md`](port/hd_pack.md), "Levels with the bolder pass". Show the owner before and after pictures of a
few textures before making the full set, then have them look at it on the Thor.

#### 13. Normal maps

- **Player sees:** panel lines, rivets and rock detail that catch the light and move with it.
- **Renderer fit:** a second texture per material in the pack (`<asset name>_n`), read by the per-pixel lighting
  shaders (items 5 and 6). Tangents come from screen derivatives in the shader, so meshes need no new data.
- **Data:** normal maps, generated from the upscaled art and hand tuned. **Game code changes:** none.
- **Thor cost:** 0.2 to 0.4 ms.
- **Risk:** medium: generated normal maps from painted art can look like embossed noise. Hand pick the textures.
- **Size:** M code (after items 5 and 12), L art.

#### 14. Water

**Status: built on 2026-12-23; waits for the owner's check on the Thor** (`port/decisions.md`, "Water"). They chose it from videos of a mock-up on Corellia.

- **Player sees:** the seas of levels 2, 3, 4 and 15 move smoothly, reflect the sky and catch the light.
- **Settings:** two rows on the LOOK page. WATER is N64, SMOOTH or REAL. WATER SHINE is LOW, MEDIUM or HIGH, works at
  REAL only, and goes once the owner has settled on a strength. Both change during play. REMASTER uses REAL (owner, 2026-12-28).
- **N64 stays as it is.** Only drawing changes; flight and crashes do not.
- **Today (measured 2026-12-23):** the wave heights are whole numbers, so the sea has only 5 to 9 heights and moves in
  steps, and its light jumps by up to 31 of 255. The waves repeat every two ground cells. The texture is a flipbook at
  8 pictures a second, and at most 4 of the 9 to 13 flipbooks change per frame (`src/main/grid_layer.c`).
- **SMOOTH:** heights in 1/16 steps, for near and far tiles alike so no gap opens between them; light from the exact
  wave; each picture fades into the next, and all flipbooks share one clock.
- **REAL:** SMOOTH's waves, and a shader in place of the painted water: drifting ripples, more sky reflected at low
  angles, glints of light. It follows the blue parts of the painted beach tiles, so there is no join at the shore. Each
  level has its own sky and light colours. Only a sky colour is reflected, not the sky's picture, cliffs or craft.
- **Thor cost (measured on 2026-12-23 at 1920x1080 with 4X):** REAL adds up to 2.2 ms of GPU time a frame on Corellia and
  2.7 ms over Calamari's open sea at Fill (4.1 ms in all, of 33). SMOOTH adds up to 0.3 ms.
- **Turned down:** freezing the flipbook and flattening the waves (lifeless); SMOOTH alone (too small a change).

#### 15. Light shafts

- **Player sees:** sun rays through cloud, smoke and canyon edges.
- **Renderer fit:** a screen-space radial blur from the sun's screen position, masked by depth, in the post chain.
- **Data:** sun direction. **Game code changes:** none.
- **Thor cost:** 0.5 to 1.0 ms. **Risk:** medium taste risk: overused, it dates the look badly. **Size:** S to M.

#### Considered and left out

- **More particles or new effects spawned by the game:** breaks the "never spawning" rule.
- **Motion blur:** fights the clarity 60 fps gives, and needs per-object motion the port does not have.
- **Screen-space reflections, ray tracing:** too costly or not available on OpenGL ES; little to reflect.
- **Real HDR output to the screen:** the Thor's panel is driven as SDR by the app today.
- **Depth of field in cutscenes:** possible later, but cutscene framing was made for a sharp picture.

### Ranking: value against effort

| Rank | Item | Value | Effort | Why here |
|---|---|---|---|---|
| 1 | Bloom (1) + HDR and tonemap (2) | High | M | The single biggest "modern" signal in a space-combat game, and almost no data needed. |
| 2 | Colour grading (3) | High | S | Cheapest big change; sets the remaster's mood. |
| 3 | Per-pixel fog and height fog (4) | Medium | M | Removes the most visible N64 artefact on big terrain; low risk. |
| 4 | Per-pixel lighting and specular (5) | High | L | All the data is already in port code; the craft is on screen all the time. |
| 5 | Sharper 2D and fonts (11) | Medium-high | S-M | Both screens; the HUD is always visible. |
| 6 | Sky: sun, flare, gradient (7) | Medium | S-M | Cheap, and gives bloom and grading something to work with. |
| 7 | Baked model AO (9) | Medium | M | Nearly free at run time; grounds the models. |
| 8 | Terrain relief lighting (6) | Medium | M | Shape for the large terrain areas; needs per-level tuning. |
| 9 | Particle upgrades (8) | Medium | M | Explosions are the game's payoff moments; depth read cost to confirm. |
| 10 | Water (14) | Low-medium | S-M | Few levels, but cheap. |
| 11 | Art upscaling (12) | Very high | XL | The biggest visual gain, but mostly art effort. Most tools exist; art over time. |
| 12 | Normal maps (13) | Medium | L | Only worth it after 5 and 12. |
| 13 | Sun shadows (10) | High | L-XL | Highest risk; do it when everything else is stable. |
| 14 | SSAO (9) and light shafts (15) | Low-medium | M | Optional extras; easy to overdo. |

### Milestones

Each milestone from R0 on ends with an owner check on the Thor (frame-time overlay on, REMASTER preset, a mission
flown by hand) and with its remaster goldens accepted by eye. Total GPU budget for the REMASTER preset: 6 ms over
today's drawing at 1920x1080, so 60 fps holds with room for Fill (2400x1080) and thermal throttling.

| Milestone | Contents | Owner sees | Status |
|---|---|---|---|
| W0 Full screen | Item 0 | No black bars on any screen at 16:9 and FILL, and a swipe that covers the display | Built; owner check of every screen at FILL still owed |
| R0 Foundation | The draw survey, remaster goldens, the 2D marker, scene target and post chain, material tags, frame light record, shader builder room, LOOK page, the texture memory cap | Nothing changes yet; the LOOK page exists. Proves the defaults are untouched | LOOK page built; a survey tool exists; the rest not started |
| R1 Glow and grade | Bloom, HDR and tonemap, colour grading, per-pixel and height fog, and the N64 / remaster toggle with the first of them | The first clearly "remastered" picture, cheaply | Colour grading for levels 0 to 18 and 20 and the toggle built; the rest not started |
| R2 Light | Per-pixel lighting and specular, sky sun and flare, terrain relief, baked model AO | Craft and terrain that read as lit 3D, not painted | Not started |
| R3 Art | The missing pack tools, sharper 2D and fonts, upscaled textures (player craft, common enemies, terrain, HUD first), normal maps | Sharp textures and detail; then art grows pack by pack | Not started as a milestone; the owner has a Tatooine pack |
| R4 Effects | Particle upgrades and heat haze, water, optional SSAO and light shafts | Explosions and seas worth looking at | Not started |
| R5 Shadows | Player craft shadow, then all sun shadows | The finishing touch, once everything under it is stable | Built |

R3's tools can start any time after R0 in parallel, since the art takes longest.

### N64 / remaster toggle

**Built (2026-12-23)** with colour grading: LOOK TOGGLE, on Y by default. How it works is in
[`port/decisions.md`](port/decisions.md), "Look toggle". Left over:

- **Each new effect must swap at once.** Its targets, shaders and textures stay loaded while the toggle is on N64.
- **Swapping pack textures live** is new work: today HD TEXTURES takes effect only at startup, and a frame's textures are
  chosen on the RCP thread. The toggle must pick one look per frame there, or a frame can mix both.
- **Later enhancement: toggle individual parts.** The player picks which effects the button swaps (for example only
  the art pack, or only lighting). A list of tick boxes on the LOOK page.
### Thor models: what could struggle

The Base, Pro and Max all have the Snapdragon 8 Gen 2 with the Adreno 740, the same screens, battery and active
cooling. They differ only in memory and storage: Base 8 GB with 128 GB, Pro 12 GB with 256 GB, Max 16 GB with 512 GB
or 1 TB. Units from Thor batch 6 on ship UFS 3.1 storage instead of UFS 4.0, on every model (about half the read
speed). So **GPU cost is the same on all three**; what differs is memory and loading. The remaster preset is the
same on all three; only the texture memory cap changes with RAM.

| Where | What | Why it struggles | What we do |
|---|---|---|---|
| All three | Shadows + SSAO + light shafts together, at Fill (2400x1080), 4x MSAA, 60 fps | The worst stack: about 5 ms over today's drawing, the whole 6 ms budget, before heat | The REMASTER preset leaves SSAO and light shafts off; Fill drops MSAA to 2x when shadows are on |
| All three | Long sessions with REMASTER on | Sustained GPU load heats the chip; Android lowers clocks after 15 to 30 minutes and 60 fps can dip | Test every milestone with a 30-minute flight, not a short run; the frame-time overlay logs throttling |
| All three | Soft particles and heat haze in big explosions | Reading depth mid-frame forces a tile resolve on Adreno; many overlapping sprites cost fill rate | Use framebuffer fetch where the driver has it; cap haze sprites per frame |
| All three | Half-float scene with 4x MSAA | Four times the bandwidth of the 8-bit scene | Fall back to R11G11B10F, or an 8-bit scene with emissive bloom, per driver support |
| All three | Battery | More GPU work drains faster | A note on the LOOK page; the N64 look stays the default |
| Base (8 GB) | A full 4x art pack with normal maps resident | Android uses roughly 3 to 4 GB; a full pack plus normal maps could take 1 to 2 GB of the shared memory | A texture memory cap, chosen by RAM at startup: Base keeps the most-used textures at 4x and the rest at 2x |
| Base | Suspend and resume (lid close) | With less free memory, Android is more likely to kill the paused app, and resuming would mean a fresh boot | Release remaster resources on suspend and reload on resume; test lid close with REMASTER on |
| Base | N64 / remaster toggle | Keeping both looks loaded costs memory | Pack textures stay loaded; render targets are small (about 150 MB at 1920x1080 with shadows) |
| Base | Storage for packs | 128 GB holds a pack of a few GB, but other games compete for space | Packs stay ASTC and compressed in the zip |
| Pro (12 GB) | A full 4x art pack plus normal maps | Fits; only a very large hand-made pack would press it | The same cap, set higher: everything at 4x |
| Max (16 GB) | Nothing model-specific | Memory and storage have room to spare | No cap needed; the Max is the reference for remaster goldens and owner checks |
| UFS 3.1 units | First sight of a new texture | Loading a large pack texture from slower storage on demand can hitch a frame | Load each level's pack textures during the level load, not during flight |
| UFS 3.1 units | Level load time | A larger pack reads more data at each load | Measure on a UFS 3.1 unit; keep per-level texture lists so only what the level needs is read |

## One light for each level

**Status: approved as the next step (owner, 2026-12-30). The owner has flown the new shadows and ship light on the Thor, and they look and run great.**

One module works out a level's light once a frame, and everything that needs light reads it. Today each part works it out
for itself from the same level data, so they drift apart and a change has to be made in several places.

### Where the light is worked out today

| Part | Takes from the level | Its own numbers |
|---|---|---|
| Original ground (`grid_cell_mesh.c`) | Base light, sun, lamps, explosions | None: this is the reference |
| Sun shadows (`sun.c`, `gles/sun.c`) | Direction, base light, sun colour | `LOWEST_SUN`, `LEAST_LIGHT`, `OBJECT_SHARE` |
| Terrain and sky (`gles/land.c`, `gles/sky.c`) | Direction, lifted when the sun is low (`lifted_light`) | A look for each level; the sky has a sun colour of its own |
| New ships (`new_ships.c`) | Base light, sun colour, `gWorldLightColor` | `COLOUR_SHARE`, `LEVEL_SHARE`, `DEEPER_SUN`, `MOST_GREEN` |
| New buildings (`new_buildings.c`, `gfx/geometry.c`) | Direction, never lifted; `gWorldLightColor` through the tint | A warm light made for Mos Eisley, a white one for painted models, `usual_light` |
| Sea (`gles/water.c`) | Nothing | A sun and colours for each look |

Two faults follow from it: when the sun is low or below the horizon, terrain and buildings are lit from different sides, and
the buildings without painted light have Mos Eisley's warm sun on every level.

### The design

- **`port/src/level_light.c`** holds one struct: the real direction of the sun, the direction to draw with (lifted when low), whether it casts
  shadows, the base light, the sun colour, the level's dimming, and the light on flat ground.
- **Game code** calls it once in `setupCameraMatrices`. One block of marker words replaces the shade, building light and ship light
  words. The sun's camera words stay, since shadows need them.
- **Each part keeps its own taste, not its own light.** How much colour a ship takes stays a number of the ships, in one table in the module.
- **The renderer** reads the struct from the frame, and the shaders get it as one block.
- **No new setting, and no change at N64:** the words are written only while a part that needs them is on.

### Steps

Each step is its own commit, and the game works after each.

1. **Pin today's picture.** Save pictures of all 19 levels at REMASTER with `--fixed-step`, and unit tests with the light of five levels that differ most: Mos
   Eisley, Jade Moon, Construction Yard (sun from below), Sullust and Calamari (sun on the horizon).
2. **Add the module, with tests first,** and move the shadows and the ships to it. Every picture must stay the same.
3. **Move terrain and sky to it.** Every picture must stay the same.
4. **Move the direction of the buildings to it.** This changes levels with a low sun on purpose; show before and after.
5. **Give buildings the level's colours, one level at a time.** Start with Mos Eisley, whose warm light must not change much. Painted and glowing
   buildings keep their light, because it is in their pictures. The owner approves each level.
6. **Sea, only if wanted.** Take its sun direction and colour from the level. Its looks were approved by eye, so this may not be worth it.

### Cost and risk

- **Thor:** next to nothing, since the same sums are done once. Time it anyway, at the longest draw distance.
- **Size:** steps 1 to 4 are M. Step 5 is S for each level.
- **Main risk:** approved looks change without anyone noticing. Steps 2 and 3 guard against it by allowing no difference; steps 4 and 5 need the
  owner's eye.
- **Do not repaint models here.** If a building is too bright or dark afterwards, change its own `BRIGHTNESS`, measured in the game.

### Later, not part of this

Each is a decision of its own, and easier once the light is in one place:

- **Hills cast shadows** (owner, 2026-12-30: not yet, first see how the new light works). Most useful in Kile II and Beggar's Canyon. Needs timing on
  the Thor.
- **Explosions and lamps light ships and buildings.** Today they light only the ground.
- **Taking the light out of the paint** is left out on purpose: every painted model would have to be made again, and the N64 look would suffer.

## Replacement ship models

**Status: all nine player ships, the TIE fighter, the TIE bomber, the AT-AT, the AT-ST and the probe droid are modelled
and in the game behind NEW SHIPS since 2026-12-29, the Imperial shuttle, the AT-PT, the Imperial gun and missile turrets and the shield generator
since 2026-12-30: see
[`port/architecture.md`](port/architecture.md), "New ships".** The
Buick (`rmobil`) is left out: it is a joke car, not a film ship.

**The first prototypes of 2026-12-21 are rejected (owner, 2026-12-28: "Don't use the prototypes, they're bad").** Nobody
reuses their shapes or paint.

**Ships follow the films (owner, 2026-12-28: "use the movies as a reference and don't make up random stuff").** Shapes
and markings are copied from photos of one film model per ship. The AT-AT, AT-ST and probe droid take their colours, and shapes the props do not
settle, from stills on starwars.com ([AT-AT](https://www.starwars.com/star-wars-frames-the-empire-strikes-back),
[AT-ST](https://www.starwars.com/databank/at-st-walker), [probe droid](https://www.starwars.com/databank/Imperial-Probe-Droid)), because
props are lit and edited differently (owner, 2026-12-29). Detail may be cut in a later pass.

| Ship | Copied from | Triangles |
|---|---|---|
| X-wing | ILM's 1977 [Red Two](https://www.ilm.com/how-to-build-an-x-wing-star-wars-model-50-ilm/); belly from [Blue 12](https://modelermagic.com/blue-12-x-wing-studio-model/) | 23,538 |
| A-wing | ILM's red-striped [Return of the Jedi model](https://starshipmodeler.com/starwars/md_A-wing_05.jpg) | 23,477 |
| Y-wing | ILM's 1977 Gold Leader (Heritage Auctions photos) | 23,981 |
| Snowspeeder | ILM's [orange-striped Empire model](https://modelermagic.com/rebel-snowspeeder-studio-model-redorange-striped/) | 23,676 |
| TIE fighter | ILM's [original film model](https://www.theforce.net/swtc/Pix/Xbradford/TIE_Fighter_wing.jpg) | 23,536 |
| TIE bomber | ILM's [Empire Strikes Back model](https://www.theforce.net/swtc/Pix/Xsydney/tieb/P1010072.JPG); its bomb chute sits where the game drops bombs, further forward than on the film model | 21,700 |
| TIE interceptor (`tieinter`) | ILM's [Return of the Jedi model](https://www.theforce.net/swtc/exhibit/tie.html) | 23,980 |
| Falcon | ILM's 1977 five-foot model; many seams from plans of a kit that copies it | 39,970 |
| Naboo starfighter (`koelsch`) | the full-size [Phantom Menace prop](https://www.starshipmodeler.com/starwars/smith_sw3.cfm) | 19,397 |
| T-16 | the [model Luke holds](https://modelermagic.com/t-16-skyhopper-studio-model/); engine bay and underside from a replica | 23,962 |
| AT-AT | ILM's [Empire Strikes Back model](https://starshipmodeler.com/starwars/smith_sw2.cfm) | 25,140 |
| AT-ST | a [studio-scale copy](https://modelermagic.com/studio-scale-at-st-by-code-3) of the Return of the Jedi model | 16,022 |
| Probe droid | ILM's [Empire Strikes Back model](https://starshipmodeler.com/starwars/smith_sw2.cfm) | 19,342 |
| Imperial shuttle | ILM's [Return of the Jedi model](https://www.theforce.net/swtc/Pix/books/taosw/lambda1.jpg) (photos and film stills); it fits the game's sizes, hinges and gun tips | 15,332, and 2,560 for the engine glow |
| AT-PT | not in the films: the game's own model and paint | 12,073 |
| Imperial gun turret and its wreck | the Death Star gun towers of [A New Hope](https://propstore.com/product/star-wars-a-new-hope-1977/lot-401-lorne-peterson-collection-lorne-peterson-autographed-death-star-gun-tower-model-miniature-with-attached-film-sticker) and [Return of the Jedi](https://propstore.com/product/star-wars-return-of-the-jedi-1983/lot-378-screen-matched-death-star-turbolaser-tower-model-miniature) (photos of the models), at the game's sizes; the wreck from the game's own | 4,278; wreck 1,128 |
| Imperial missile turret | not in the films: the game's own model and paint, on the gun turret's tower | 2,620 |
| Shield generator | the Echo Base generator of The Empire Strikes Back: [Veers' view of it](https://starwars.fandom.com/wiki/DSS-02_shield_generator) and [the wide shots](https://www.youtube.com/watch?v=I3nxTinOT5s); the slots on the rim are from the game's own picture | 6,714 |
| V-wing | not in the films: the game's own model and paint, plus [official guide art](https://starwars.fandom.com/wiki/V-wing_airspeeder) | 16,822 |

- **What makes them:** `tools/port/ships/`. `<ship>_paint.py` draws the paint (Python with numpy and Pillow), `<ship>.py`
  builds the model in Blender, `show.py` renders it, `today.py` renders the original and `facts.py` prints its size,
  parts and attach points. `compare_export.py` (Blender) then `compare_page.py` make a page with the original and the new
  ship side by side in 3D. The page's `BRIGHTNESS` numbers only suit the page's own light; the game's are in `game_pack.py`. `test_<ship>.py` runs inside Blender. Output goes to `build/ships/`, which git ignores,
  because the pictures of today show the original game's art.
- **What every ship keeps:** the original's size, moving parts, laser and engine points. The engine flames and glows
  (`eng_*`, `glw_*`) are not modelled: the game must go on drawing them.
- **Known gaps:** the moving parts sit right at rest in the game; the owner has not flown them yet. The Naboo starfighter's chrome is painted
  light and dark by the way it faces, with no true reflection. Nothing gets simpler with distance. The AT-ST's wreck is still the original's. The T-16's nose guns stand on small invented mounts, to reach the game's laser points.
- **Checks:** `show.py` with an output folder named `insides` paints inside-out faces magenta; check it before showing
  a ship. A few stray pixels are left on most ships, and thin slivers on the Falcon.
- **Triangles:** the original X-wing has 456. Nothing is timed on the Thor. No limit is known: a made-up mesh of
  20,000 triangles added about 7 ms of `interpret` by today's path and nothing measurable as a stored model
  ([`port/perf_baseline.md`](port/perf_baseline.md)). Lighting, moving parts and several ships at once were not in that test.
- **What is not planned yet:** the remaster plan above has no item for replacing models. It keeps the game's meshes
  and changes only how they are lit and textured. Loading new models would need its own design: where the files
  live (a local pack, like textures), how a model replaces a HOB mesh without changing collision or game logic, and
  a setting that goes back to the N64 models.

## Other assets to redraw

**Status: a list to work through (owner asked for it, 2026-12-30). Nothing is designed.** Things drawn in many places that still
use the original art, and the ones already redrawn. "Placed" is counted from the levels' `dat` files (levels 0-18 and 20), and includes what only appears during a
mission. Triangles come from the models. How close the player gets was not measured.

| # | What | Object | Levels | Placed | Original |
|---|---|---|---|---|---|
| 1 | Done 2026-12-30: Imperial gun turret and its wreck | `i_gtu_hi`, `i_gtu_hi_dst` | 12: 1, 4-9, 11, 13, 14, 17, 20 | 123 | 38 triangles, moves |
| 2 | Done 2026-12-30: Imperial missile turret | `i_mtu_hi` | 9: 4-9, 11, 13, 14 | 50 | 44, moves |
| 3 | Rubble of destroyed buildings; new buildings fall into it too | `bld_a_dst`, `bld_b_dst`, `bld_c_dst`, `fueltnk_dst` | 18: all but 2 and 17 | 739 can turn into it | 8 each, tank 20 |
| 4 | Ground people: stormtrooper, civilian, Rebel pilot | `gt_strun`, `gt_stsht`, `gt_civrun`, `gt_rprun` | 13 | 415 | flat cards, 10-picture run |
| 5 | Imperial bunker, the stretched copies NEW BUILDINGS leaves alone | `i_bun_hi` | 8: 1, 5, 6, 8, 9, 11, 13, 18 | 46 | 26 |
| 6 | Searchlight tower | `i_ltsrc_hi` | 6: 5, 6, 9, 11, 13, 14 | 58 | 44 |
| 7 | Lattice radio mast | `b_sc2_hi` | 7: 1, 6-9, 11, 18 | 74 | 16 |
| 8 | Power-up | `r_pow` | 9: 3, 5, 6, 9-14 | 9 | 120 |
| 9 | Done 2026-12-31: Shield dome | `shield`, `shield_h` | 5: 5, 9, 11, 13, 20 | 8 | 400, no picture |
| 10 | Done 2026-12-30: Rebel shield generator (four half-round drums on a pipe) | `r_pgn_hi` | 5: 5, 9, 11, 18, 20 | 5 | 80 |
| 11 | Mega turret | `megaturret` | 3: 1, 4, 17 | 21 | 90, moves |
| 12 | Cargo container | `b_co2_hi`, `container2` | 3: 1, 5, 13 | 18 | 10 |
| 13 | Radar dish | `b_lrsp` | 3: 6, 7, 20 | 12 | 108, moves |
| 14 | Rebel transport and Imperial cargo truck, near twins | `reb_transport`, `cargo_v01` | 3: 1, 8, 20 | 11 | 76 each |
| 15 | Rebel turret; Rebel combat vehicle | `r_tur_hi`; `r_combat` | 3: 3, 18, 20; 3: 1, 5, 20 | 9; 9 | 92; 95 |
| 16 | Landing platform | `i_lnd_hi` | 3: 6, 9, 13 | 7 | 260 |
| 17 | Heavy shuttle; Moff Seerdon's shuttle looks like a repaint | `v_hls_hi`; `mshuttle` | 3: 2, 3, 9; 14 | 6; 1 | 186 |
| 18 | Tank droid | `tankdroid` | 2: 2, 11 | 34 | 108, moves |

- **Only on one level, but many:** the Death Star trench blocks `i_mod5` and `i_mod6`, 497 on level 17, 12 triangles each.
- **Effects,** by the levels they were seen in during scripted flights of 19 levels (all but 16): glow halo 19, smoke and flame puffs 16,
  explosion frames 16, engine trails 16, sparks 14, shockwave ring 8. Most were matched by picture size, not by name. Open: the owner
  keeps the smoke, broken pieces and lava drops of explosions; whether that covers the puffs is not settled.

## Drawing models on the GPU

**Status: phases 1 to 3 are done (2026-12-24). Phase 4 is done for the Mos Eisley and Corellia buildings.** Written 2026-12-24 from a
reading of the code.

**Intent:** keep replacement models in GPU buffers and transform, light and fog them in the vertex shader, so the
CPU cost of a building does not grow with its triangle count. Buildings that do not move or deform come first.

### What the reading found

- **The GPU is idle; the cost is CPU work per draw, not per triangle.** A mission frame is about 3,900 vertices in
  about 370 draws. On the Thor in level 0 at 1920x1080 the GPU took 0.41 ms against 2.7 ms of `gl_submit` and 6.0 ms
  of `interpret` ([`port/perf_baseline.md`](port/perf_baseline.md)). The static path pays off only for models
  of thousands of triangles.
- **Two owner decisions cut against needing it.** The buildings rework keeps near-original triangle counts (10 to
  132 a building), and the ship models are not approved ([Replacement ship models](#replacement-ship-models)).
- **Lighting** is port code, `port/src/lit_faces.c`, in the mesh's own space. It handles ambient, direction and
  point lights only: spot lights (type 3) are prepared by the game and ignored, and there is no damage or flash
  effect in it. Quirks to copy: a light factor above 1 leaves the base colour unchanged; with a specular material
  red takes the blue highlight term; results are cached by normal index, so a point light's result depends on which
  corner came first.
- **Most level meshes may be unlit.** Loading ORs 0x100008 into the mesh flags, and 0x100000 makes the game copy
  face colours instead of lighting them. Not confirmed at run time.
- **Fog:** objects with a second distance level get the no-fog flag (0x10000) at load. The fog multiplier and offset
  live in the interpreter's state, not in a draw.
- **Culling:** `culled_clip` drops a triangle whose (x, y, w) determinant is positive. After the shader's y flip
  that is GL's default rule (cull back, counter-clockwise front). Confirmed by `test_gles_model` on the desktop.
- **Threads:** three (game, the SP worker that interprets, present). The whole `Rs64GfxFrame` struct is swapped into
  a present slot, so a record kept inside it is safe to read on the present thread.
- **Face colours are scaled per level at load.** A replacement model needs the same scale.
- **Destroyed buildings swap the whole instance by object name** (`bld_a_dst` and so on). A replacement keyed by
  object name and distance level falls back to the N64 model by itself when a name has none.
- **Instances share geometry.** A second instance of a mesh in a frame reuses the first one's display list.

### The gate's result

**10,000 extra triangles fit a 16.7 ms frame on the Thor:** 3.4 ms more `interpret`, 0.4 ms more `gl_submit`, 0.03 ms
more GPU time. The longest stage is then 9.4 ms, and the CPU stages add up to 14.0 ms. The made-up mesh leaves out the
game's own lighting and list-building cost, so a real model of that size costs more. 10,000 is for the whole frame, not
for each building. Numbers and commands: [`port/perf_baseline.md`](port/perf_baseline.md), "Extra triangles through
today's path".

The static model path was built anyway at the owner's request. It is off unless `RS64_STATIC_MODELS=1`; how it works is in
[`port/architecture.md`](port/architecture.md), "Static models", and its timings are in
[`port/perf_baseline.md`](port/perf_baseline.md), "Extra triangles as a stored model".

Left from phase 2: the bottom screen's saving and the app's start-up time are unconfirmed on the Thor (guesses 173 and
174 in [`ISSUES.md`](ISSUES.md)).

### Phase 4: replacement models

The ten Mos Eisley buildings, the eight of Corellia, the sixteen models of Taloraan, the eight buildings of Gerrard V, the twelve of Kile II, the five of Calamari and the four of Thyferra are in the game behind NEW BUILDINGS on the LOOK page: see
[`port/architecture.md`](port/architecture.md), "New buildings". Left:

- Chandrila's seven designs (`tools/port/new_buildings/chandrila.py`) are on hold: the owner sees too little gain over the
  plain originals, which stay in the game.
- The buildings of the other levels, each design approved by the owner first. `b_me2_hi` (level 20 only) has no design yet,
  so one original house stands among new ones there.

### Not in scope

The N64 models, terrain, sky, HUD, ships and anything animated stay on today's path. No change to collision, hit
tests or game logic. No Vulkan and no new renderer.

## Enhancement ideas

**Status: idea only, unless a row says otherwise.** A brainstorm of 2026-12-18 with later additions. ⚑ marks an idea
that the port design's "no enhancements beyond widescreen and 60 fps" rule still forbids: it needs the owner to
lift that rule for it, as they did for the polish roadmap's items.

### Picture

| Idea | Status | Notes |
|---|---|---|
| Always use the game's high-resolution mode | Idea only | The game has a 640x480 mode for the Expansion Pak; it needs no new art. |
| ⚑ CRT or scanline filter, as an option | Idea only | |
| Filter cut-out textures (grates, foliage) at SHARP | Idea only | Left unfiltered "at first" (owner, 2026-12-22). |

### Comfort

| Idea | Status | Notes |
|---|---|---|
| ⚑ Save states | Approved 2026-12-20, not started | See [Save states](#save-states). |
| Frame pacing for the Thor's 120 Hz panel | Gated | See [Even frame pacing](#even-frame-pacing). |

### Bottom screen

| Idea | Status | Notes |
|---|---|---|
| ⚑ A whole-level map beside the close-up radar | Idea only | |
| Objective counts per level ("2 of 5") | Idea only | Dropped from milestone 6 (owner, 2026-12-20): nothing in the game links a counter to an objective line. "A possible later enhancement." |
| Touch input on the bottom screen; wingman, pause or target buttons there | Idea only | Non-goals of milestone 6 and the port design. |

### Sound

| Idea | Status | Notes |
|---|---|---|
| Cleaner resampling at the Thor's native output rate | Idea only | |

### Development and safety

| Idea | Status | Notes |
|---|---|---|
| Input recorder | Idea only | Record a hand-flown run and replay it as a test. The input-script player already exists (`--input`). |
| Automatic builds on GitHub | Idea only | Run the tests that need no ROM. The repository has no workflow today. |
| Thor measurements of the results screen and the bottom screen | Idea only | The Android `rs64` has no `--input`, `--complete-mission` or `--screenshot-bottom`, so those were never measured there. Level 0 was, on 2026-12-24 ([`port/perf_baseline.md`](port/perf_baseline.md)). |
| Parallel drawing and sound mixing | Largely overtaken | Planned "only if the Thor proves too slow". Since then drawing has its own present thread and audio tasks run on their own worker (simplify task D3). Nothing more is planned unless the Thor shows a need. |

## Simplify and speed-up plan: what is left

**Status: approved by the owner on 2026-12-20; done but for the leftovers below.** The plan cut the port's per-frame
cost and its line count and moved the port to this repository.

Finished tasks (each has a commit named after it, merged 2026-12-20 to 2026-12-21): 0, A1, A2, A3 (first batch), A4,
A5, B1, B2, B3, B4, B5, C1, C2, C3, C4, D1, D2, D3, D4, D5, E1, E2, E3, E4, E5. The rulings each one made are in
[`port/decisions.md`](port/decisions.md) under "Simplify plan"; the baseline numbers are in
[`port/perf_baseline.md`](port/perf_baseline.md).

### Leftovers

- **A3, more typed fields.** The task said to "start with" `npc_wingman.c`, `menu_screens.c` and
  `npc_tank_droid.c`; only those were done. **Goal:** hand-made view macros and `offsetof` pad sums become real
  struct fields in the game's own headers. **Files:** 36 files under `src/` still use `offsetof` (most:
  `world_devastator.c`, `cutscene_player.c`, `display_list_builder.c`, `format_text_elements.c`, `npc_at_at.c`), and
  view macros remain (for example `PO()` in `npc_spawn_groups.c`, `HF()` in `heavy_mech_effects.c`). **Test:** the
  game objects disassemble the same before and after
  (`python3 tools/port/compare_game_objects.py <before> build/native/CMakeFiles/rs64_game.dir`). **Also:** list each
  renamed field in [`port/for_decomp.md`](port/for_decomp.md) as a new batch. Nobody has scheduled this.
- **A5, a merge with real conflicts.** The rehearsal merged a decomp `master` that had no new work: 0 conflicts, so
  conflict handling was not exercised. The first merge with real game changes may find problems in the routine in
  the root `CLAUDE.md` ("Merging from the decomp").
- **Task 0, the missing Thor numbers.** The results screen and the bottom screen were not measured on the Thor (see the ideas table above). No "after" table for the whole plan was written either: the gains are
  recorded task by task in [`port/decisions.md`](port/decisions.md). **Status unknown** whether the plan's targets
  (port overhead down 5 to 10 times; about 47,000 lines) were met; only the per-task records were checked.
- **Decomp-only files.** The matching tools, the `Makefile`, the splat files and the matching notes stay in the tree
  untouched so merges stay clean. "Removing them is a later, separate choice" (plan, 2026-12-20). Not decided.

### Constraints and owner decisions that still bind this work

- No feature, setting, command-line flag, test or check is removed. A test may move or change shape; what it checks
  may not. Every CTest keeps exactly one label, and test names do not change.
- Speed work is pinned by a counter test (decodes, uploads, GL calls, thread switches from `port/src/perf.h`), not a
  stopwatch. Size work is pinned by "same output as before": same objects, same golden images, same check counts
  (`tools/port/compare_check_counts.py`).
- Golden images compare equal before and after every renderer task. A task that changes a pixel stops and reports.
- Game code keeps `-O2 -ffp-contract=off -fno-delete-null-pointer-checks -ffreestanding`, because changing float
  behaviour there could change the game. Port code is at `-O3`; thin LTO and `-mcpu` were measured and turned down.
- "20x" means port overhead per frame, as the per-stage timers measure it (owner, 2026-12-20).
- The decomp takes back the typed fields, batch by batch, from [`port/for_decomp.md`](port/for_decomp.md), each
  checked against the ROM hash there (owner, 2026-12-20). That work is done in the decomp repository.
- Frame pacing from the display (D1) has no setting to fall back to the timer. Add one only if the Thor shows a
  problem (owner, 2026-12-20).
- Not recommended: replacing groups of unit checks with recorded-frame comparisons. It would cut more test lines but
  makes a failure much harder to place.

## Windows and macOS builds

One code base; each system gets its own small files behind `port/src/host_memory.h`. The Windows program plays in a
window with sound, keyboard and gamepad (`port/building.md`, "Windows build").

Left for Windows, in order:

1. **Ship ANGLE:** choose where `libEGL.dll` and `libGLESv2.dll` come from, and add their licence. With VS Code's copy
   (2026-12-25) the title matches the Linux reference with no bad pixels.
2. **Automatic build** on every push, without tests that need the ROM.
3. **Release zip**, tried on a PC without the build tools. It needs a default save folder, a way to pick the ROM, and no
   console window.
4. **Dragging or resizing the window** stops the picture until the mouse is let go, because Windows holds the thread that
   owns the window.

macOS comes after Windows. Apple Silicon does not reliably let a program use addresses below 4 GB, so the arena has to
move up and 32-bit addresses need a base added wherever game code turns them into pointers. macOS also wants window work
on the main thread; the port does it on the present thread.

## Thor app and release

**Status: idea only or undecided; nothing here is scheduled.** Leftovers from the port design (2026-12-13) and the
app's design (2026-12-17).

- **A licence.** The repository has no `LICENSE` file. The port design says the owner should pick one before others
  build the port; `port/` code follows it.
- **Prebuilt APKs.** Whether they are published "is decided later". They hold no game data, so nothing rules it out.
  An app-store release was a non-goal of milestone 5.
- **An HD pack picker in the app.** Today a pack is copied into the app's save folder with `adb`
  (`texture_packs/*.zip`); "a picker is not in scope" (settings design, 2026-12-19).
- **Switching HD TEXTURES without a restart.** A non-goal by owner choice (2026-12-19). The remaster toggle needs it
  ([N64 / remaster toggle](#n64--remaster-toggle)).
- **Other devices.** The Thor Lite is "expected to work; not checked". A single-screen Android device may work with
  the N64 HUD on the top screen, but nobody tests it. iOS, consoles and a Vulkan renderer are non-goals.
- **Touch controls and sound options.** Non-goals so far; nobody has asked for them.

## Game code: names and format converters

**Status: idea only in this repository.** Carried over from the decomp's roadmap, limited to what can be done here.

### Format converters

- **Goal:** convert the game's remaining formats to open ones, one format at a time: HOB and HMT models to glTF,
  sound to WAV, text to plain text. Also PNG back to the game's image formats, which the image converter left as "a
  later step".
- **What exists:** `tools/extract_assets.py` unpacks the data blob into `assets/blob/` (804 files);
  `tools/convert_images.py` converts every image format to PNG; `tools/hd_upscale.py` and `tools/build_hd_pack.py`
  build HD packs from those PNGs. The port's own run-time loaders are in `port/src/assets/`.
- **Where to start:** the format notes under [`game/`](game/) (`game/hob_files/`, `game/hmt_files/`,
  `game/snd_files/`, `game/text_files/`, `game/model_animations/`).
- **Rules:** output goes to `assets/` (generated, never committed); a converter is not part of the build.

### Names in game code

- **Where it stood** (decomp, after naming wave 9, 2026-12-13): 331 data symbols still named `D_*` (249 referenced
  from C), 5 functions named `func_*`, 109 `unkXX` fields in headers and 648 in `.c` files, 82 `argN` parameters.
  Most of what is left is padding, write-only globals and values nothing reads. `tools/naming_progress.py` measures
  it but needs the matching build's `build/tyler.elf.map`, which this repository does not build.
- **What can be done here:** struct fields, parameters and locals are plain C edits. Every changed line can conflict
  with a later decomp merge, so list each rename in [`port/for_decomp.md`](port/for_decomp.md) for the decomp to
  take back. The simplify plan's A3 leftover above is this kind of work.
- **What cannot:** renaming globals and functions needs `symbol_files/`, which this repository must not edit (CTest
  `decomp_renames` fails if it differs from the recorded merge). Do those in the decomp and merge them in.
- **Conventions**, so names made here match the decomp's: globals `gCamelCase`; functions `lowerCamelCase` starting
  with a verb; struct tags `PascalCase`; fields, parameters and locals `lowerCamelCase`; enum values and macros
  `UPPER_SNAKE_CASE`. Known libultra, zlib and MusyX names win. Name only what the code shows: when nothing is known,
  keep `unkXX`. A wrong name costs more than an unnamed one.

### Game notes

- The per-source-file notes in [`game/source_files/`](game/source_files/) and the format notes in the other
  [`game/`](game/) folders are corrected when port work shows them wrong. No plan beyond that.
- Which zlib release the game's copy came from is still unclear (root `README.md`).

## Owner checks and captures still owed

**Status: waiting for the owner.** Not plans in themselves, but several plans above wait for them. What a check is
meant to confirm, and anything that looks wrong, is in [`ISSUES.md`](ISSUES.md).

- **N64 captures for the golden images.** No golden image is accepted without the owner's real N64 capture of the
  same screen. Wanted: demo 0 at mission frame 300, level 0 flown by hand at mission frame 300, and the results
  screen. Until then `golden_demo`, `golden_mission` and `golden_results` skip. The remaster look's R0 waits for
  this.
- **Milestone 5's tabled checks** (tabled by the owner, 2026-12-20): the ROM picker with a wrong file, a save kept
  over a restart and over a reinstall, a photo of the frame-time display, and optionally a Bluetooth pad.
  [`port/thor_app.md`](port/thor_app.md), "Task 8 checks still to run".
- **The pacing measurement** at 60 and 120 Hz. [`port/thor_app.md`](port/thor_app.md), "Pacing log". Even frame
  pacing waits for it.
- **TEXTURE FILTER on the Thor:** GPU cost and the look of distant ground at SHARP.
  [`port/thor_app.md`](port/thor_app.md), "Texture filter".
- **Anti-aliasing, supersampling, the medal page and the LOOK page:** the step-by-step owner checks in
  [`port/thor_app.md`](port/thor_app.md) have not been reported one by one.
- **Full screen at FILL on the Thor:** every screen and cutscene (remaster item 0).
- **GPU time at full resolution on the Thor** (remaster look, "Before R0 starts", step 4).

## Work that belongs to the decomp

The matching decompilation is its own repository (`https://github.com/KramerJeff/rogue_squadron64`, the `decomp`
remote). This repository does not promise a matching ROM, so the work below is done there and arrives here by
`git merge`.

- **Matching and audit work:** the open code-audit items (emulator measurements, clang warnings, the matching tricks
  marked for another look), renaming globals and functions, and anything else that needs the ROM hash check. The
  decomp's own roadmap, history and worker briefs live there.
- **Taking back the port's field names:** [`port/for_decomp.md`](port/for_decomp.md) lists, batch by batch, the
  struct fields and types the port named or retyped (batch 1 from task A3, batch 2 from task A4, both 2026-12-21).
  The decomp applies each batch and checks it against the ROM hash (owner decision, 2026-12-20). Not started, as far
  as this repository records.
- **Fixes the port found in game code** that are also wrong on the N64 are noted in
  [`port/boot_fixes.md`](port/boot_fixes.md) and [`ISSUES.md`](ISSUES.md); whether the decomp records them is the
  decomp's call.
