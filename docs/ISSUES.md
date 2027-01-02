# Issues

Every known bug, fault and unconfirmed guess, for the port and for the original game code. Nothing else in `docs/`
keeps such a list. Plans for new features are in [PLANS.md](PLANS.md). Fixes already made are in
[port/boot_fixes.md](port/boot_fixes.md); rulings are in [port/decisions.md](port/decisions.md).

## Contents

- [How to add and remove entries](#how-to-add-and-remove-entries)
- [Port: known faults](#port-known-faults): crashes and hangs, wrong picture, controls, speed, memory, tests, game
  code not converted yet
- [Port: open guesses](#port-open-guesses): rulings that nothing has confirmed, and the settled ones
- [Port: checks still to run](#port-checks-still-to-run): on the Thor, in the game, and measurements
- [Original game code](#original-game-code): the decomp's audit of the game's C

## How to add and remove entries

- **A port fault** goes in the table of its kind under "Port: known faults". "Seen" says how it is known: `game`
  (seen in a run or a screenshot), `code` (from reading the code or a struct layout, never seen in a run) or `test`
  (a test fails). "Found" is the date, and the source where the fault came from another document. Remove the row in
  the commit that fixes it, and list the fix in `port/boot_fixes.md`.
- **A guess** gets the next free number (209 is the next) and a row under "Port: open guesses". Add one whenever a
  ruling in `port/decisions.md` rests on something no test or screen has confirmed. Other documents cite the numbers
  ("guess 98"), so never reuse one. When a guess is confirmed, disproved or overtaken, move it to "Settled guesses"
  with one line on how.
- **A check** leaves "Port: checks still to run" when it has been run. Write its result in `port/thor_app.md` (Thor
  checks) or next to the fix it checks. If it finds a fault, add the fault above.
- **An original game bug** leaves "Original game code" when the port fixes it. List the fix in `port/boot_fixes.md`.
- A bug is something that is wrong today. Something to build goes in [PLANS.md](PLANS.md).

## Port: known faults

Known and not fixed. Line numbers drift; search by function name.

### Crashes and hangs

| Issue | Where | Seen | Found |
|---|---|---|---|
| Signal 11 between `hangar_launch` and `mission_start` at 16:9, on a thread Mesa started. Seen in a CTest run of a results-screen test on an unmerged branch; not seen again in 30 runs with and without that branch's change. Cause unknown. | results-screen test at 16:9 | test | 2026-12-22 |
| If a host mapping's address, cut to 32 bits, falls inside the game arena, `rs64` warns at start. A truncated host pointer there writes game memory instead of faulting, so odd arena corruption on a run that printed the warning may be such a pointer; a rerun gets a new layout. The command-line `rs64` on the Thor printed the warning for two heap mappings (2026-12-19). | `port/src/main.c`, the arena | game | `port/boot_fixes.md`, "Known gaps"; `port/thor_app.md`, "Cutscene speech" |

### Wrong picture

| Issue | Where | Seen | Found |
|---|---|---|---|
| A probe droid is drawn at its plain size outside the N64 view and steps up slightly in size when it enters it. Its drawn growth is also its hit size, kept on the N64 view so hits match. Visible at the sides of a wide picture, and mid-picture at the N64's far distance once Far or Max is used. A smooth version would need the drawn size split from the hit size. Accepted for now by the owner. | `src/main/mesh_objects.c`, `selectMeshLodAndSubmitForRender` | code | 2026-12-22 |
| **Fixed in the pack `a_rogue_hd_tatooine_wide_sky.zip` (2026-12-23), waiting for the owner's look on the Thor. Older packs still show it.** With the HD pack on, the edges of the sky's tiles show as seams and steps. The owner saw it on Rendezvous on Barkhesh (level 1). Mission frame 120 of each level, looking up, shows it on levels 1 to 4, 6 to 12, 14 and 18; 13 and 15 are too dark or too hazy there to tell. Clean: 0 and 16 (the Tatooine sky) and the star skies of 5 and 17. With the pack off, levels 1, 6, 8, 11 and 14 have no seams (the others were not checked), so the pack's pictures cause it: neighbouring tiles do not match at their shared edges. Level 14 also has a stray dark bar in one tile. | the HD pack's sky pictures, not the code | game | 2026-12-23 |
| Now and then, broad dark bars run across the whole picture on level 2 (2 of 14 equal runs, one of them of the build before this change; N64 draw distance, widescreen off, `port/tests/scripts/fire.txt`, mission frame 900, `--fixed-step`). The mission state is the same with and without them. Cause unknown. | level 2 | game | 2026-12-23 |
| With no HD pack, and widescreen off or on a display that is 4:3 or narrower, the menu wipe shows a line of the old picture one or two pixels wide behind the moving band when it moves from right to left. With widescreen on a wider display, or with a pack, it is fixed (`port/boot_fixes.md`, "Lines in the menu wipe"); this case was left because nothing may change there. | the wipe after START on the title, main menu page change | game | 2026-12-22 |
| CTest `model_viewer_in_game` fails now and then under load (about 1 run in 8 with five at once): in `test_it_stands_still_and_the_view_is_exact` the same view asked for twice differs in some pixels. It failed as often before the change that found it. Cause unknown. | `tools/port/model_viewer/test_in_game.py` | test | 2027-01-01 |
| With widescreen on and no HD pack, the menu wipe's moving band shows 63 of each tile's 64 texels, so a step of up to half a texel can show at tile edges while it moves. It is not the old picture. | the same wipe | code | 2026-12-22 |
| With anti-aliasing and widescreen on, the column at each edge of the 4:3 picture can keep some of the old picture until its tile changes, when the edge falls inside a pixel. Not at 1920x1080 or 2400x1080. | the same wipe, `scissor` in `port/src/gles/draw.c` | code | 2026-12-22 |
| Without an HD pack, the title, main menu, results, credits and Concert Hall stop one N64 column short at the right with widescreen on (2 to 3 pixels at 1200x540). | those screens | game | 2026-12-22 |
| A pack backdrop that is narrower than the original or of another height is ignored with no message. | `port/src/gfx/texture.c`, `hd_texture_for_tile` | code | 2026-12-22 |
| At the N64 setting, shore cells drawn past the map edge take their land heights from a wrong tile: `applyWaterTileHeights` indexes the map with the position outside it, as the N64 code does. Only level 4 has shore tiles on its edge (two). Kept so that the N64 setting changes nothing; Far and Max use the edge tile (`rs64_shore_tile`). | `src/main/grid_layer.c` | code | 2026-12-23 |
| A level loaded at the N64 draw distance has room for the N64's 2048 ground cells only, so Far and Max chosen in flight take effect at the next level load. Level 10 has no ground and changes at once; a level loaded at Far or Max changes at once too. The settings row is hidden, and should say this once it shows. | `port/src/draw_distance.c`, `step_ratio` | code | 2026-12-23 |
| At the N64 draw distance, with widescreen on, AT-ATs, AT-STs and AT-PTs vanish in the parts of the picture beside the N64 view. At Far and Max they are drawn there. Left because nothing may change at the N64 setting. | `src/mission_overlay/npc_at_at.c`, `npc_at_st.c`, `npc_at_pt.c`, message 4 | code | 2026-12-23 |
| At Far and Max, a walker outside the N64 view does not move its legs or guns: it keeps the pose it last had, and slides if it walks. | the same files | code | 2026-12-23 |
| At Far and Max, things that move, and the power generators and the debris field, still pop in at the N64 distance: they get no stand-in. | `port/src/far_props.c` | code | 2026-12-23 |
| At Far and Max, a far building or turret drawn by a stand-in has no blinking lights until the real one takes over: they need `rand()`. | `port/src/far_props.c` | code | 2026-12-23 |
| `releaseMeshInstance` does not free a model from the heap (made when the 96-entry pool is empty) if its detail level is odd: it reads `flags` and the bytes after it as one big-endian word. For the same reason tow cable segments, which are not heap blocks, are handed to `rs_free`; it finds no such block, so nothing happens. | `src/main/mesh_objects.c` | code | 2026-12-23 |
| Pausing is refused while under 15,000 bytes of display lists are free, and tried again each frame, so START could come late in a very full scene at Max. Never seen; not measured. | `src/mission_overlay/mission_flow.c`, `pauseMission` | code | 2026-12-23 |
| A few display lists differ by one command between two runs of the same build. Cause not found; pictures and mission state match. | display lists | game | 2026-12-23 |
| The picture placement takes the VI mode when the graphics task ends, not at the swap that shows the frame. A mode change between the two could misplace or blank one frame at a screen change. Nothing seen yet; look again when the owner sends captures of a screen change. | picture placement (`test_vi_place`) | code | `port/decisions.md`, "3c final review" |

One more wrong picture is listed as a guess because the cause is only half known: the title's TM mark (guess 25).

### Controls

| Issue | Where | Seen | Found |
|---|---|---|---|
| Android marks the Thor's built-in controls external, so a Bluetooth pad could take port 0. `last_run.log` showed `rs64: port 0 is Odin Controller (external, 1 pads)` and no `rs64: built-in pad` line. The owner deferred the fix: recognise the built-in pad another way (its name, or the pad present at boot). This is guess 98, proved wrong. | Android pad detection | game | 2026-12-19; owner's Thor |

### Speed

| Issue | Where | Seen | Found |
|---|---|---|---|
| On the Thor at full resolution, 3 of 198 logged seconds ran at 24 fps, each with one frame of about 240 ms. Drawing was not slow then and the owner felt no stutter. The cause (loading or sound) is open. | level 0, build 678bab4 | game | 2026-12-19; `port/thor_app.md`, "Full resolution" |
| The `bottom:` log line's average counts idle frames, so it reads low (0.0 ms average, 0.5 ms worst). Minor. | the bottom screen's timing line | game | 2026-12-20; `port/thor_app.md`, "Milestone 6: both screens" |

### Memory

| Issue | Where | Seen | Found |
|---|---|---|---|
| The coil name of the cutscene debris is allocated again after each reload of the cinematic overlay and never freed: 16 bytes of a 1 MB block each time, harmless. | `src/cinematic_overlay/cutscene_player.c` about line 2408 | code | 2026-12-22 |
| There is no overlay gap heap. Allocations that the menu and cinematic code would place in the gap come from wherever `rs_malloc` falls back to. | `rs_malloc` | code | `port/boot_fixes.md`, "Known gaps" |

### Tests

| Issue | Where | Seen | Found |
|---|---|---|---|
| `test_gfx_geometry` fails about once in 800 runs, alone and under load, on the code before full screen too. | `port/tests/test_gfx_geometry.c` | test | 2026-12-22 |
| `bottom_medals` can fail at "two presses give the flight page back" on a very busy machine: with ten copies at once, 4 of 5 runs failed on the code before the fast clock and 3 of 5 after it. The bottom screen shows the newest flight data when it is drawn, so two runs can show different frames. | `port/tests/bottom_medals.cmake` | test | 2026-12-23 |
| `mission_game_over` can wait for ever for `player_down` (line 25 of the script) on a busy machine, and fails at its 900 s limit. The second dive is held for 400 stick reads; how many reads fall in a game frame changes with the load, and in some runs the craft misses the ground and flies on. Seen once in a full `-j4` run; passed alone and in 30 runs under load. `--fixed-step` does not help: pinned to one core at `RS64_CLOCK_SPEED=16`, 4 of 4 runs with it stall, on the code before the new buildings too. A stick command that holds until a milestone would fix it. | `port/tests/scripts/game_over.txt` | test | 2026-12-25 |
| Hangar, briefing and main menu pictures vary from run to run, so an exact old-against-new comparison needs one job at a time. | `tools/port/compare_off.py` | test | 2026-12-22 |
| Under `--fixed-step`, the frame on which level 17 respawns the player follows real time (301 to 372 in the same script, on the code before draw distance too), so state files of a run with a respawn can differ between two equal builds. Not traced. | level 17 | test | 2026-12-22 |
| No ROM test of flight in low resolution with widescreen on. | `wide_bars_tests.cmake` | test | 2026-12-22 |
| Eleven tests of the HD pack tool are skipped in CTest here, because the system Python has no numpy. Run them with a Python that has it. | `build_hd_pack_tool` | test | 2026-12-22 |
| `golden_results` takes its picture 3 s of wall time after `results_screen`, and the results screen moves on retraces, which drop under load. Fix it by exiting on a frame-counted milestone before the owner accepts a `results` image. Not rechecked since it was written. | `golden_results` | code | `port/decisions.md`, "3c final review" |
| The Android command-line `rs64` has no `--input`, `--complete-mission` or `--screenshot-bottom` (desktop only in `main.c`), so the results screen and the bottom screen cannot be reached or timed from the command line on the Thor. | `port/src/main.c` | code | `port/perf_baseline.md`, "Thor" |
| At FRAME RATE 60 without `--fixed-step`, `mission_frame` milestones and `frame N pos` lines are skipped when an uneven step jumps over a multiple of 60, so `--exit-at mission_frame#<n>` stops late. Time a run by the frame numbers it prints, not by the count of milestones. | `runMissionLoop` in `src/mission_overlay/mission_flow.c` | game | 2026-12-25 |
| `wide_flight_fill` failed once in a full `-j4` run, after 1.5 s, so `rs64` stopped long before mission frame 5. The failure text was lost. 12 repeats under load and 68 runs six at a time all passed. Not traced. | `port/tests/wide_bars.cmake` | test | 2026-12-25 |
| `test_lifecycle` failed once in a full `-j4` run. The failure text was lost. 72 runs under load and 150 runs beside level and golden tests with 20 busy loops all passed. Not traced. The test compares wall time with fixed sleeps. | `port/tests/test_lifecycle.c` | test | 2027-01-01 |

### Game code not converted yet

Views in game code that still assume the N64's 4-byte pointers or byte order. Each was left because nothing on the
tested paths reaches it, or because it is harmless today.

| Issue | Where | Seen | Found |
|---|---|---|---|
| Cutscene event 15, cases 0 to 4 (named buildings): `CutsceneDebrisMsg` and `CutsceneDebrisObj` are views of a building NPC's message and context whose receiver was not found. Level 0's extro uses only cases 5, 6 and 7, which read neither. Another level's extro that uses cases 0 to 4 meets them. | `src/cinematic_overlay/cutscene_player.c` | code | `port/boot_fixes.md`, "Code first met when flying by hand (Task 3)"; `port/decisions.md`, 3c Task 6 |
| Raw `s + 0x1C` views of emitter templates. Templates keep the N64 layout with 32-bit addresses on purpose, and only the fields reached so far are converted (guess 12). | `src/main/npc_spawn_groups.c` | code | `port/boot_fixes.md`, "Views and assets first met on other levels (Task 4)" |
| `DebugChooserCameraSetup` is not converted. Only the debug level chooser uses it. | `src/menu_overlay/menu_init_and_unlocks.c` | code | `port/boot_fixes.md`, "Code first met when flying by hand (Task 3)" |
| `UnkPlayerMtx` strides `gPlayerCraftMatrices` by the N64 player size. Right for player 0, the only player. | `src/mission_overlay/player_craft_physics.c` | code | the same |
| Pointers cut to 32 bits that are harmless while the arena sits below 4 GiB: `(u32)gHangarBayDescriptorArrayPtr` in `updateHangarShadows` and `updateHangarBayScene` (still in the code, checked 2026-12-23), `(s32)group` in `snd_file_parsing.c`, the Naboo Starfighter's `s32` node slots, the hangar's `s32 modelInstance`. | `src/menu_overlay/hangar_scene.c` and the files named | code | `port/boot_fixes.md`, "The hangar and the letter wheel drawn (Task 7b)" and "The demo reaches a stable mission frame (Task 6)" |

`port/boot_fixes.md` also has older "found, not fixed" and "not yet checked" lists, written while the port was
brought up: under "Known gaps found on the way" (milestone 2c), "The title's frame rate (Task 1)", "The title to
account select (Task 4)", "The bridge and hangar to the launch (Task 7)", "The hangar and the letter wheel drawn
(Task 7b)", "Mission code views (Task 2)", "DAT item bodies by item type (Task 3)" and "The demo reaches a stable
mission frame (Task 6)". Later milestones fixed many of them: for example `getScreenWidth`, the three hand-written
routines, `sndEmitterVoiceID` and `SPEEDER_PLAYER_ADDR` are right in the code today, and the stall around
`gRetraceWaitActive` has a port fix ("The stall under load"). Those lists were not rechecked item by item. Check an
item against the code before you rely on it, and move anything still open into the table above.

## Port: open guesses

Rulings in `port/decisions.md` that no test or screen has confirmed yet. Each row says what was guessed, how to
confirm it and where a wrong guess would show. The task and milestone names in brackets are those of the port's
finished plans (milestones 2 to 6, the settings panel, the speed-up lanes A to E, full screen FS1 to FS9); the plans
are in git history. "Task 8" in the Thor rows is the owner's check on the device: see
[Port: checks still to run](#port-checks-still-to-run). The numbers have gaps: settled guesses are in the last
table.

### Renderer (milestone 2c)

The title screen cannot show most of these. Guess 25 (the TM mark) is carried by owner decision.

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 2 | Images the game builds on the CPU at run time are in N64 byte order, like loaded assets (Task 10). Task 15 disproved it on the title: the JPEG decoder (`jfifReadTile`), the 16-bit texel converter (`parseImageFile` case 2) and the palette packer (`packTlutEntriesRgba5551`) all write 16-bit values with plain stores, and patches now put them in N64 order. Other CPU-built textures (procedural textures, fonts, anything stored as u16 or u32) are unchecked | For each new screen, look for stray colours in palettes or 16-bit textures; find the code that built them and check its store width | Menus, hangar, missions |
| 3 | Triangle texture coordinates are the game's raw s16 values (uv times 4096) and must be scaled to texels by the G_TEXTURE scale and tile (Task 9); rectangles and sprites already give texels (Task 11). Task 14 found the scale: 0x0382 sets it to (size - 1) << 9, which maps uv 0..1 to texels 0..size-1 | Textured 3D models on screen line up with their textures | Title logo if it is a mesh; hangar and missions |
| 4 | Quads split as triangles 1-2-3 and 1-3-4 (Task 9) | A non-planar quad shows the same crease as the N64 | Terrain in missions |
| 5 | The display-list chunk layout: header slot first, 0xB5 continues, 0x07 branches (Task 9), derived from the game code because the reference microcode source could not be read | Every frame renders whole; no missing first command | Every screen; boot_title already fails on runaway lists |
| 6 | Lit geometry is reported once and drawn unlit (Task 9) | Lit models look as shaded as on the N64 | Hangar and missions; possibly the title |
| 7 | A tile with mask 0 clamps; format and size pairs outside the plan's list decode as intensity (Task 10) | No texture on screen shows wrong wrapping or grey where colour belongs | Any screen |
| 9 | A segment address is never itself a segment address (no chained segments) (Task 8) | No "segment" errors in RS64_GFX_STATS output across title, menus and a mission | Stats output |
| 16 | The combiner: noise is 0.5, both LOD fractions are the primitive LOD fraction, key and convert inputs are 0, and the second cycle's TEXEL0/TEXEL1 swap is not modelled (Task 12) | Compare surfaces that use 2-cycle combiners or noise (static, fades) with the N64 | Title fades; missions |
| 17 | The blender: only memory times 1-alpha (blend) and memory times 1 (additive) are told apart, from the second-cycle fields and FORCE_BL; fog mixes toward the fog colour by shade alpha (Task 12) | Translucent and additive effects and distance fog match the N64 | Title if it fades or glows; missions |
| 18 | Alpha compare: threshold discards alpha 0 and alpha below the blend alpha; dither discards below 0.5 (Task 12) | Cut-out textures (trees, text) have the N64's edges | Title text, missions |
| 19 | No face culling; screen-space draws never depth-test; decal depth uses a polygon offset of -1 (Task 12) | No back faces show through models; decals sit on surfaces | Hangar, missions |
| 20 | Every frame is drawn into the one screen target; no frame renders into an off-screen image the game later reads as a texture (Task 13) | Check whether any task's colour image is neither front nor back buffer (RS64_GFX_STATS could print it) | Title if it uses a render-to-texture effect; missions |
| 21 | Closing the window exits cleanly (Task 13); only opening it and running to the title was tried | Close the window by hand under WSLg | Desktop window |
| 22 | 0xBE ORs its new bits after the mask and does not mask them (Task 14) | Render modes of materials match the N64 (depth, translucency) | Title; missions |
| 23 | Commands that no boot so far reaches (0xB3, which no code in `src/` builds, and any other Factor 5 opcode) are unhandled and will show as `handled no`; 0x05, the terrain-tile generator, is drawn since 3b Task 4 | Run the demo mission and the menu path with RS64_GFX_STATS=1 and look for `handled no` | Hangar, missions |
| 24 | The screen keeps alpha 1 and draws never write alpha (Task 15), because the N64 screen shows no alpha and no blender mode seen so far reads memory alpha | A blender mode that reads memory alpha or coverage shows wrong edges | Missions |
| 25 | The title's TM mark shows only its left edge next to the right crest; the N64 shows the whole mark there (Task 15). Owner decision 2026-12-14: fix later, not in this milestone. Text width, the 0xBD sprite size (guess 1) or draw order may be off | Compare the trademark marks with a real N64 capture | Title |
| 26 | START is orange and OPTIONS yellow on the title; a real capture shows both yellow, taken as the selection highlight caught at another point of its pulse (Task 15) | Compare a few frames with a real capture, or read the menu highlight code | Title |
| 27 | Texture sampling at texel boundaries is left to the GPU; the RDP steps texture coordinates in fixed point, so stretched textures may pick the neighbouring texel in single columns on some GPUs (Task 16, seen as 1.2% streaks on the Thor) | Compare a stretched texture with a real N64 capture pixel by pixel | Title photo, any scaled image |

### Game data and boot (milestone 2c)

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 12 | Emitter templates keep the N64 layout with 32-bit addresses and function handles; only fields reached so far are converted (Task 7) | Missions spawn particles without faults | Missions |
| 13 | Audio stubs return "no sound" and the do-nothing helpers steer nothing (Task 2) | Boots still pass when sound lands | Sound milestone |
| 14 | Copy-mode HOB loads no longer share geometry with the original; nothing relies on writes to shared geometry (Task 6) | Copied objects (wingmen, debris) animate and break correctly | Missions |
| 15 | The 1 MiB low block (globals whose address the game keeps in 32 bits) is enough (Task 7) | No "low block full" abort across title, menus and a mission | Any long run |

### Audio (milestone 2b)

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 29 | The FPU stays in round-to-nearest while the synth runs, so `cvt.w.s` in the volume and pan maths rounds to nearest even (Task 4) | Search the game and libultra for writes to the FPU control register (`ctc1 $31`) | Voice volumes, one step at most |
| 30 | No caller passes a pan or span above 0x7FFFFF (other than 0x800000 for centre), a pitch-table index above 127 or a zero mix rate; the C clamps where the original would read outside its tables (Task 4) | Log the inputs while missions play | Panning, pitch slides |
| 31 | The song pattern table has one entry per pattern number the tracks use, and an ADSR curve is the only curve read as halfwords; neither is stated in the files (Task 5) | Play every song and every sound effect and compare with a real N64 | Music, sound effects |
| 32 | The echo settings the game passes to `setEchoConfig` hold only byte and halfword fields, so the native struct has the N64 offsets the setup reads (Task 6) | Play a level with echo and compare with a real N64 | Echo |
| 36 | The intro waits for its sounds, so a headless boot to the title of about 60 s matches the N64's timing (Task 7) | Time the boot to the title on a real N64 | Boot length, CTest run time |
| 37 | Real hardware keeps DMEM between tasks, but the replay and the C mixer start each task from zeros plus the 0x320-byte table; a voice whose read position runs past its data reads leftover DMEM on hardware and zeros (or this task's data) here (Task 9) | Play a sound at an extreme pitch with a short loop on a real N64 and compare | Only voices with broken loop data |
| 39 | Echo tap counts above 8 never happen (the setup caps them); the C mixer clamps to 8 and reports, where the original would take delays and levels from the DMEM after the 0x48-byte state (Task 9) | Log `setEchoConfig` tap counts while missions play | Echo |
| 130 | `SetFXParameters` never gets NaN, an infinity or a value outside `trunc.w.s` range on the N64: libultra sets the invalid-operation enable bit in `osInitialize` and every thread context and the game never writes the FPU control register, so such a value would raise a floating-point exception and stop the thread. The port gives 0x7F (0x3FFF for doppler) there instead of stopping (Sound float casts) | A crash or freeze report from hardware with a sound emitter at an extreme distance or speed; or a trace of `s3dHandle` inputs in long missions on the port | volume, pan or pitch of a 3D sound in a case the N64 would have crashed |

### Menus (milestone 3a)

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 41 | SDL's game-controller calls are safe from the SI thread while the window thread pumps events, and `SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)` on the main thread after the window thread started video is fine (3a Task 2) | Plug a pad in and out many times during a windowed run, on Linux and later the Thor | Crashes or a pad that stops reading |
| 43 | The title runs at 30 frames a second on the N64, as natively once `minRetraces` is 1 (the game takes two retraces a frame on its own); the menu table's `u18` byte is that `minRetraces` (3a Task 1) | Count title frames in a real N64 capture | Title animation speed, `title_rate` |
| 44 | The game leaves the FCSR in round-to-nearest with denormals not flushed while it lights faces, so `lrintf` and host IEEE arithmetic give the N64's colour bytes (3a Task 5b) | Compare a lit menu mesh (the name wheel, the medals) pixel by pixel with a real N64 capture | Colour bytes off by one on lit meshes |
| 45 | No one needs saves moved between a real cartridge and the port; the native EEPROM image keeps the game's words in host order (3a Task 5) | Ask the owner before adding save import or export | A cartridge save that will not load natively |
| 46 | The red channel of specular lit faces really is the blue specular term on the N64 (my reading of `192E0.s:114`, which N64Recomp agrees with) (3a Task 5b) | A real N64 capture of a specular lit mesh (the hangar craft or the bridge) | Red tint wrong on shiny faces |
| 47 | A point light whose distance equals its range exactly still lights the vertex (`<=`, as read from the assembly); the difftest never hits equality (3a Task 5b) | Read the branch again or add a difftest case with distance == range | One-pixel lighting edges |
| 48 | The name-entry letter ring sits above the account photo, the near letters lit blue and the far letters showing their black backs, as the native screenshot now draws it; whether the near letters read upright could not be told from the screenshot (3a Task 8) | A real N64 capture of name entry | Letter wheel |
| 49 | Culling on clip-space (x, y, w) without clipping first is safe for triangles that cross the camera plane (one or two vertices with w < 0); the microcode's own order of culling and clipping was not read (3a Task 8) | A real N64 capture of a scene where a culled mesh passes through the camera (the hangar fly-in, a cockpit view) | Triangles that vanish or appear near the camera |
| 50 | The hangar X-wing really is seen from below against the roof grid once the camera settles; natively it draws flat white with no texture, which is probably wrong (3a Task 8) | A real N64 capture of the hangar at the craft select | Hangar craft |
| 51 | No game thread writes the display lists, matrices, vertices or textures of a graphics task while the render thread is drawing it, because the game double-buffers them for the real RDP and waits for the DP event before reusing a buffer (3a Task 3c) | Run the menus and a mission under load and watch for flicker or torn geometry; a thread sanitizer run of `rs64` would name the racing stores | Flicker, torn or garbage geometry, rare crashes in `port/src/gfx/` |
| 52 | Everything the game changes in an overlay lives in that overlay's C files, so their data and bss sections are the whole overlay state; data still in `port/src/data_symbols.tsv` stand-ins (menu strings) and `const` data are never written, so they need no restore (3a Task 8) | A switch that misbehaves while its first run worked; scan the overlay's remaining `data_symbols.tsv` entries for writes | Results screen after the first mission (menu reused after the extro), and the next intro cutscene |
| 53 | No main code reads `gSceneViewSlots[0].camera` while the menu runs after a cutscene, so the stale pointer at `gCutsceneCamera` is harmless, as on the N64 where it pointed into the menu overlay (3a Task 8) | Watch the audio listener and `craft_npc_spawning.c:387` reads after a cutscene, before the hangar or mission sets the slot | Menu after the intro or extro |

### Missions (milestones 3b, 3c and 3d)

Guesses 71 and 72 are fixed and wait only for a comparison by eye.

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 55 | The triangle generator draws height times 16 (from the flat form's pre-scaled corners and the terrain matrix's `heightScale / 16`) and adds `posY` (always 0 in the game) (3b Task 4) | A mission capture: hills at the height the craft collides with | Terrain height |
| 56 | An edge coarser than the interior puts its in-between vertices on the straight line between its own vertices, and a blend moves each vertex the next coarser level drops toward its coarse height (middle of the coarse edge, or of the coarse A-C diagonal) by blend / 65536, interior vertices by blend 0 and edge vertices by their edge's blend (3b Task 4) | Fly over terrain on a real N64 and compare the popping and cracks between tiles of different detail; GLideN64's description of the same command | Cracks or popping between terrain tiles |
| 57 | Bit 8 of a 0x05 command (`unk4E & 1`, never set by the code read) changes nothing the renderer draws, and with a colour shift a vertex takes colour (`x >> sh`, `z >> sh`) (the game always sends shift 0) (3b Task 4) | Find a writer of `GridCellNode.unk4E` or `unk35` | Terrain colours |
| 58 | The microcode turns the fog factor into shade alpha as `(z / w * multiplier + offset) >> 8` clamped to 0..255 (so 1.0 saturates at 255), per vertex after the matrices, and gives a vertex behind the camera (w <= 0) no fog; the factor itself (0 at the fog's start, 1 at its end) is read from `setupCameraMatrices` (3b Task 5) | A real N64 capture of the demo mission: how far the fog colour reaches at the horizon and near the camera | Fog depth, triangles crossing the camera plane |
| 60 | Bytes 0x20-0x2F of a terrain grid cell are the `GridFace` view's two list links and its s16 position (plus 2 bytes of padding), as `terrain_grid_raster.c` and `display_list_builder.c` use them, and no other view of the cell reads them as anything else (3b Task 2) | Read every writer of `GridCellNode` 0x20-0x2F in the matching build | Terrain tiles placed or linked wrongly |
| 61 | The engine glow node `CraftGlowNode` is a `struct meshdef1` (flags at 0x0C, face group at 0x20, vertices at 0x24) and its mesh a `struct facegroup`, so the native views take their layout from those structs (3b Task 2) | Compare with `game/hob_files/hob_files.md` and the node `findModelChildNodeByName` returns | X-wing engine glows |
| 62 | The narrow DAT fields the sweep found (type 0 zone list at 0x34, the 0x46 variant at 0x8E, type 3 event and command tables, the four music-zone selectors and bytes, the trigger values) are all of them; every other body field is a 32-bit word or float (3b Task 3) | Read every view of a DAT item in the matching build for `u8`/`u16` fields, starting with the NPC handlers the demo level does not use | Wrong values in NPCs of other levels |
| 63 | Type 3 spline tokens (`UnkScriptToken`, 16 bytes from 0x54, up to 8) do hold string offsets: when a token's first word is non-zero, its word at +0xC is a string offset, kept byte for byte by `mark_spline_tokens` (3b Task 6, disproving the 3b Task 3 reading that they held none); the 0x1C/0x20/0x2C/0x40 words that sometimes point at printable bytes are tables, not strings; 0x13's word at 0xEC and 0x27's at 0x6C, which point at strings in some items only, are not string fields (3b Task 3) | Check `resolveScriptedNameTokenList`'s token types against the data, and the TIE bomber and wingman views at 0xEC and 0x6C | Scripted names in splines, bombers, wingmen |
| 65 | The two smoke ramps are the only game-owned (bss or data) tables the game stores in an emitter's 32-bit palette or sprite word; every other palette and sprite table there is an arena block (3b Task 6) | Read every store into an emitter template's palette and sprite words (`paletteFrames`, `palette`, `sprites`, `spriteFrames`) | A particle fault in `spawnEmitterParticle` |
| 66 | The 0x28 bytes `updateCameraLineOfSight`'s hit writer stores into the original's 4-float buffer land in locals the function no longer reads (3b Task 6) | Read the target's stack frame for `updateCameraLineOfSight` | Camera occlusion |
| 67 | A demo played a second time diverges from its first play from frame 44 because `rand()` carries on across missions; the N64 game is guessed not to reseed either, so its second play differs too (3b Task 6) | Find whether the game seeds its `rand` at mission start (the N64 libc `rand`'s state) | A repeated attract demo flies differently |
| 71 | Fixed in 3b Task 6d, to be compared by eye: the radar was drawn in the world list behind the camera, because the HUD's render payload view (`PauseRenderCtx`) had N64 pads and took the third camera list for the fourth; its faces also had 0x1000 culling, and its s/t pairs read crossways. Native demo 0 frame 300 now shows the grey map and the orange sweep | Compare a native frame (`rs64 --exit-at mission_frame#5 --screenshot`) with the captures at the same moment; 3b Task 6e: red, green and blue blips are drawn (demo 1 frame 420); a blip-by-blip comparison needs a capture at the same moment, since the native and N64 timings differ; 3b Task 7: the orange wedge is in the owner's `jade moon.png` capture too, so only the blips are open | Radar |
| 72 | Fixed in 3b Task 6d, to be compared by eye: the flat colour was the clear colour and a few near tiles. The far terrain list was garbage (a `GridNode + 0x14` view read `col`, not the mesh), and the A-C-B winding culled almost every tile. Demo 0 frame 300 now shows textured, shaded sand | Compare with `build/golden/mos eisley.png`, `talaran.png` and `hoth.png` at matching moments | All terrain |
| 75 | `G_CULL_FRONT` (0x1000) does not cull at all; only `G_CULL_BACK` does (3b Task 6d). The sky (0x3000), radar and horizon bands (0x1000) draw on the N64, so neither "cull front" nor "reverse the culled side" fits; what the bit does instead is unknown | A mesh with 0x1000 whose far side shows natively but not on the N64 (the save-slot logos, mesh flag 0x200000) | Sky, radar, save-slot logos |
| 76 | With bilinear filtering the RDP puts texel centres on whole texel coordinates, so 3D draws add half a texel before GL samples (3b Task 6e); screen-space draws (texture rectangles) add nothing, on the guess that the RDP samples them at the pixel's corner, which cancels the half texel at 1:1 scale. Without the shift the Taloraan sky showed bright seams where its tiles wrap | Compare a stretched texture rectangle (the title photo) with a real N64 capture | Texture filtering |
| 78 | A mission completed by `--complete-mission` reaches the same extro, results and save as one completed by its objectives: the hook calls only `requestMissionComplete()`, while level 0's own `lv0_checkComplexObjectives` first sets objective complete flags 3 and 4 (`activateObjectiveCompleteFlag`), so the results screen's objective lines or medal may differ (3c Task 1) | Task 7: compare the owner's hand-flown results screen with `mission_results`' (Task 6); if they differ, have the hook also set what the level's own completion sets | the results screen after `--complete-mission` |
| 80 | In live level 0 frames the rightmost picture column (x 319 of 320) is black from the top of the picture down to the horizon (rows 4-135 at mission frames 300 and 600, 4-144 at 1800 and 3600), while terrain and the HUD reach it; demo 0's frame 300 shows the same on rows 4-25. Explained 2026-12-23: the 3D view ends one column short (`setupCameraMatrices` sets the scissor to x 319, or 511 of 512), so the sky and the ground both miss the last column; the haze rectangles of `addSkyHorizonScreenRects` reach it, but only under the horizon. Not seen with widescreen on, where the view spans the picture (3c Task 4, `m3c_fly_<n>.png`) | An N64 capture of a level 0 frame with open sky at the right edge, or the sky's draw command checked against the framebuffer width | the sky at the right edge of every mission frame |
| 81 | While B is held, the X-wing's blaster bolts show only as a few red specks inside the crosshair just above the craft, and none near the wing cannons; the owner's Mos Eisley capture shows a short red streak right beside the craft. Bolt length, spawn point or speed may differ (3c Task 4, `m3c_fly_5.png`, `m3c_fly_10.png`) | An N64 capture or short video of level 0 in chase view with B held | blaster bolts in every mission |
| 82 | The N64 runs the boot, the attract loop and missions at the rates the port shows unloaded: power-on to the title fully faded in about 45.6 s, the title to the first demo about 22 s, the level cutscene before demo 2 (the Y-wing demo) about 20.7 s, missions held at 30 frames a second (2 retraces a frame), and demo 2 ending 29 s after its mission starts (mission frame 870). The port cannot run slower than the game's own cap, but a heavy N64 scene may drop below 30 frames a second where the port does not (3c side: stall and mission speed) | Owner timings on hardware with a stopwatch or a video: power-on to the title, title to the Y-wing demo starting, that demo's cutscene start to the first mission frame, and the demo's first mission frame to its return to the title | the pace of every timed sequence and mission |
| 83 | The results-screen gold medal is lit more darkly and more one-sidedly than on the N64: at 4 s after the screen starts the port shows a dark brown band across the top of the medal, and at 6 s its left third is dark, while the owner's video (`medal_screen.webm`) shows the whole face evenly gold at both times. The env-map shine and patches match (guess 79), so the difference is in the diffuse light (`gMedalLight`: ambient black, one yellow light turning with `animTime / 45`) or how the renderer applies it (3c Task 6, `t6_g_b1.png`, `t6_g_b3.png` from a probe build that forced a gold medal) | Compare a port capture of a gold-medal results screen with the video frame by frame (same times from the screen start); check the light direction and the microcode's light sum for this mesh in `port/src/gfx/` | the medal on the results and pause screens |
| 84 | With no medal, the results screen shows the Rogue Squadron emblem (`r_logo_ref`, its `wnd_a` window remapped to the gold env-map texture). In the port the emblem's red centre is solid while the MISSION COMPLETE banner shows, but once the results text is up (1.5 to 4 s after A) the centre between the ring and the crest is see-through to the background photo, with only the rim red. Which one the N64 shows is unknown (3c Task 6, `m3c_results.png`, `t6_n_b1.png`, `t6_n_t2.png`, `t6_n_t3.png`) | An N64 capture or short video of a mission-complete results screen with no medal awarded (complete level 0 quickly without kills) | the no-medal results screen |
| 85 | On the no-medal results screen the stat labels, MISSION COMPLETE and the NEEDED FOR header are drawn yellow to orange (about 190,160,0), while in the owner's gold-medal photo (`medal_results.jpg`) they look pale grey to white; the green needed-for column and the red or green values agree. The photo of a CRT over a gold medal may wash the colour out, or the port tints these lines wrongly (3c Task 8, `results.new.png`) | An N64 capture of a results screen with no medal (guess 84), or a frame of `medal_screen.webm` checked for the label colour; then the text colour path for these lines in `port/src/gfx/` | the results screen text |
| 86 | Running free, the first mission frames of level 0 are not all 1/30 s: the player's position at mission frame 60 is 23.0602 -6.5 17.962 running free and 23.0859 -6.5 17.9974 with `--fixed-step`, both the same on every unloaded run. The game rounds each frame's time to whole retraces, so some early frames natively take one retrace (1/60 s); whether the N64 also runs short frames at the start of a mission, or only 2-retrace frames, is unknown (3c Task 8) | Owner timing or a video of the first second of a mission on hardware; or count retraces per mission frame natively with `RS64_OS_TRACE` | where the player is a few seconds into every mission |
| 87 | The VR4300's DDIVU by zero leaves LO all ones, so the original `__udivdi3(a, 0)` returns `0xFFFFFFFFFFFFFFFF`; the native one returns that. N64Recomp cannot say: its translation is C division, which traps on x86_64 (3d Task 1) | The VR4300 manual's DDIVU entry, or a test ROM on hardware dividing by zero | nothing: the only caller, `computeElapsedMillis`, is never called |
| 88 | A level started with `--mission` from a fresh save loads and runs its first frames as one launched from the bridge, although no pilot is loaded (`pilotLoaded` 0, no name, `maxUnlockedLevel` 0) and no menu screen ran; level 0 matches the bridge launch at mission frame 60 (3d Task 2) | Run a level both ways with `--fixed-step` and compare the `frame N pos` lines; or read every mission-overlay read of `gMissionState` and `gGameSettings` fields the menus set | each `level_load_*` test |
| 89 | The Naboo Starfighter's textures and colours in flight match the N64: `level_load_naboo` draws it yellow with its engine pods in chase view over Mos Eisley, and nothing but the eye checks that against hardware (3d Task 3) | An owner N64 capture of the Naboo Starfighter in flight (chase view, level 0 or any level), compared with `build/golden/m3d_level_load_naboo.png` | `level_load_naboo`, the hangar's Naboo bay |
| 90 | The far horizon is drawn right: level 0x01 shows a flat cyan band along the horizon behind the hills. Either the N64 shows haze this way at that distance, or the fog colour is wrong natively (3d Task 5, `m3d_level_load_01.png`). The flat Calamari sea (level 0x0F) this guess also named was a bug, fixed 2026-12-22 (`port/boot_fixes.md`, "Water levels") | An owner N64 capture of the first seconds of level 0x01, compared with the screenshot | the horizon of other levels |
| 91 | The dark levels are lit right: the canyon walls of level 0x06 are almost black under a bright beige sky, and level 0x03 is dark blue to black apart from the shore. Either these are night or shadowed scenes on the N64 too, or the terrain's vertex colours or the light the renderer applies are too dark (3d Task 5, `m3d_level_load_06.png`, `m3d_level_load_03.png`) | Owner N64 captures of the first seconds of levels 0x06 and 0x03 | the terrain on those levels |
| 92 | The thin grey vertical bar that hangs below the X-wing at level 0x0C's mission frame 60 is in the game (a trail, a beam or a shadow) and not a stray polygon (3d Task 5, `m3d_level_load_0c.png`) | An owner N64 capture of level 0x0C's first seconds, or run the level a few more frames and see whether the bar moves with the craft | level 0x0C |
| 93 | The AT-ST level (0x14) draws no HUD at all (no lives icon, no radar) and its walker's legs stand one forward and one back at frame 60; the T-16 on level 0x10 shows its lives icon slanted. These are taken as the game's own choices for those vehicles (3d Task 5, `m3d_level_load_14.png`, `m3d_level_load_10.png`) | An owner N64 capture of the AT-ST level and of Beggar's Canyon in their first seconds | the AT-ST level, Beggar's Canyon |

### Thor app (milestone 5) and the settings panel

Guess 98 is wrong and is listed as a fault under "Controls". Guess 124 is a known fault, also listed under "Wrong
picture".

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 94 | Up to 0.2 s of sound queued in SDL when the game pauses (the sink queues while less than 0.2 s is waiting) plays after the resume, and the owner does not hear it as a glitch; the AI thread also finishes the two buffers the game had queued into the paused device. Clearing the queue on pause would drop that sound instead (5 Task 2) | Task 8's lid check: close the lid mid-mission with music playing, open it, and listen to the first moment after the unlock | the first moment of sound after every resume |
| 95 | SDL's own EGL context backup and restore on Android, which runs on the thread that pumps events (in the app, the `SDL_main` thread, which never has a context current), does nothing to the context current on the present thread, and the new window surface SDL makes after the lid opens can be bound from the present thread (Task 3) | Task 6: close and open the lid on the Thor with the game drawing; the picture comes back with no EGL error in `last_run.log` | the picture after a resume |
| 96 | A relaunched app reaches its image check within 10 s of the relaunch that started it (`AlarmManager` 500 ms, process start, library load), so `GameActivity.relaunch()`'s 10 s rule stops a second relaunch in a row (Task 3) | Task 8: the owner's relaunch check, or `adb logcat` timestamps from start to `rs64_main` | a second aliasing load relaunching instead of showing the memory message |
| 97 | SDL 2.30.12's own Android mapping for the Thor's built-in controls puts A, B, Start, LB and the d-pad on SDL's matching buttons and the two analog triggers on SDL's trigger axes (so Z and R work), with no `gamecontrollerdb.txt` line (Task 4) | Task 8: the owner presses each control on the title and in level 0; the `rs64: port 0 is ... mapping ...` line in `last_run.log` shows SDL's mapping | buttons that do the wrong thing |
| 98 | **Wrong (owner's Thor, 2026-12-19):** `last_run.log` showed `rs64: port 0 is Odin Controller (external, 1 pads)` and no `rs64: built-in pad` line, so Android marks the built-in controls external and a Bluetooth pad could take port 0. Fix deferred by the owner: recognise the built-in pad another way (its name, or the pad present at boot). Original guess: Android reports the Thor's built-in controls as one non-external `InputDevice` with gamepad or joystick sources, whose name or vendor and product match the joystick SDL makes, so port 0 stays the built-in controls with a Bluetooth pad connected (Task 4) | Task 8: launch with a Bluetooth pad connected; `last_run.log` shows `rs64: built-in pad ...` and `port 0 is ... (built-in`; the pad does nothing in the game | a Bluetooth pad taking over port 0 |
| 99 | The built-in controller has no vibrator of its own, so `SDL_GameControllerRumble` returns -1 and `GameActivity.vibrate` drives the Thor's motor; if SDL returns 0 for a device that does not move, the game is silent to the touch (Task 4) | Task 8: take a hit in level 0 and feel the motor | no rumble |
| 100 | The game's rumble pulses (the motor turned on and off at its pattern's on and off times, tens of milliseconds) feel like rumble through Android's vibrator, not like a stutter (Task 4) | Task 8: the owner's feel in level 0 | rumble that buzzes or stutters |
| 101 | The built-in B button reaches SDL as a pad button and does not also act as Android's Back, which would close SDL's activity (Task 4) | Task 8: press B on the title and in the menus; the app stays open | the app closing on B |
| 102 | The 320×240 picture stretched to 1440×1080 with nearest-neighbour filtering (pixels alternately 4 and 5 screen pixels wide) looks even enough on the Thor's 6-inch screen (Task 4) | Task 8: the owner looks at the title and level 0 | uneven pixel columns |
| 103 | A game save, which now waits on the game thread for `fsync` of the file and its directory (5 Task 2 review, 5 Task 4 fix), is quick enough on the Thor's storage that saving shows no visible hitch | Task 8: the owner watches for a pause in the picture or sound when the game saves (after the intro crawl, at mission end) | a stall of a frame or more at each save |
| 104 | A relaunch through `RelaunchActivity`, a no-display activity in its own `:relaunch` process that kills the game's process and starts `GameActivity` with a new task, brings the game back in a fresh process with no "app keeps stopping" dialog and no block on starting an activity from the background (5 Task 5) | Task 8: the owner's relaunch check (rare: about 1 load in 100), or a test build that always asks for a relaunch; `adb logcat` shows `relaunching so the library loads at another address` then a new process id for `rs64.app` | the app closing instead of coming back after a relaunch |
| 105 | `librs64.so` and `libSDL2.so` load straight from the APK (stored, 16 KiB-aligned, `extractNativeLibs="false"`), and SDL's `dlopen` of the bare name `librs64.so` finds the copy Java already loaded (5 Task 5) | Task 5's first install: the title screen appears | an "SDL Error" dialog or a black screen on the first launch |
| 106 | Closing the app (Back or the recent-apps list) ends the process cleanly: SDL's quit reaches `rs64_exit(0)` on the event thread while the main thread joins it, and `GameActivity.onDestroy` ends the process if it is still there, with no crash report in `adb logcat -b crash` (5 Task 5) | Task 5's first session: close with Back, then `adb logcat -d -b crash` prints nothing for `rs64.app` | a crash dialog or tombstone at every close |
| 107 | A 10 s one-shot vibration per `vibrate(true)`, cancelled by `vibrate(false)`, is long enough for every rumble the game holds on, since the game's own on and off pulses are far shorter (5 Task 5) | Task 8: rumble in level 0 does not stop mid-hit | rumble that cuts out after 10 s |
| 108 | Level 0's opening cutscene shows what the N64 shows: three X-wings over the dunes, the camera starting on the dunes with the X-wings far off; the owner remembers TIE bombers, which its file does not name (Thor cutscene fix) | An N64 capture of level 0's opening cutscene from the menus, compared with `--mission 0 --cutscene` screenshots at the same times | a cutscene that shows sand where the N64 shows craft |
| 109 | Cutscene and mission speech sounds as on the N64: GSM frames decoded on the CPU at the clip's rate flag (16 or 8 kHz) and played through a MusyX stream voice (Thor cutscene fix) | The owner listens to level 0's opening cutscene and extro on the Thor (`port/thor_app.md`, "Cutscene speech") and compares with an N64 | speech too fast, too slow, crackling or cut short |
| 110 | Every terrain tile from the 0x05 triangle generator takes t against z, as the LucasArts logo's tiles need; only the logo and the Hoth canyon's rock bands have been checked (Thor render fix) | A real N64 close-up of level 0's dunes or a canyon wall with a sharp texture feature (a rock band, a road edge), compared with the native frame at the same spot | terrain textures upside down within each tile, seams at every tile edge |
| 111 | Level 0's X-wing engine glows look as on the N64: a pink disc with a white core, drawn with the glow quads' rest shape plus the speed scaling (Thor render fix) | A real N64 close-up of the player's X-wing from behind in level 0 at cruise speed and while boosting, compared with `--demo 0` frames | glows too large, too small or the wrong colour |
| 112 | A tap of Select always lasts across at least one pad read, since the game reads the pad once a game frame (about 33 ms at 30 fps) (5 Task 7) | Task 8: ten quick taps of Select toggle the display ten times | a tap that does nothing |
| 113 | `SDL_AndroidGetInternalStoragePath` works before `SDL_Init` and gives the app's `files` directory, so the log is `files/logs/last_run.log` (5 Task 7) | Task 8: `adb shell run-as rs64.app cat files/logs/last_run.log` prints the run | no log, or a log somewhere else |
| 114 | The panel at scale 5 (325×200 screen pixels, each font pixel 5 screen pixels) is readable on the Thor's 6-inch screen and fits the bar (5 Task 7) | Task 8: the owner reads the numbers and sends a screenshot | text too small or too big for the bar |
| 115 | The first frame after a resume counts the whole pause as one frame, so `MAX` reads up to 999.9 for the second after a resume, and that is acceptable (5 Task 7) | Task 8: close and open the lid with the display on | a misleading `MAX` after every resume |
| 116 | Bionic's `backtrace_symbols_fd` writes frames that name `librs64.so` with offsets the owner can resolve, besides the `pc` and `image base` lines (5 Task 7) | the first crash on the Thor | a backtrace with bare addresses only |
| 117 | The `mission_fixed_repeat` aborts after `save_loaded` were a game thread held in the kernel for over 5 s (a page fault or file call on `/mnt/c` under the full run's IO), not a spin: no abort was reproduced (102 loaded runs to the title passed before the fix), and the evidence is the missing backtrace and the `D` waits seen in loaded runs (Watchdog fix) | Full `ctest -j4` runs with no watchdog abort at `save_loaded`; if one comes back, its dump now shows a thread that stayed in state `R` | a watchdog abort right after `save_loaded` |
| 118 | Even sharp 2D (`port/decisions.md`, "Full resolution") looks right on the Thor: text and HUD icons sharp with no visible softening, no lines between tiles of a 2D picture made of several rectangles | The owner's Thor recording of level 0, the pause menu and the results screen | the look of every 2D element at full resolution |
| 119 | With HD textures on, every HMT texture the pack names is drawn from the pack at the right place, the right way up and with the right wrap; level ground tiles are drawn from the pack too (HD ground); the flight HUD comes from the pack too (see "HUD" in `port/hd_pack.md`); other textures loaded outside an HMT (level pictures, portraits) stay the N64 ones, but the full-screen backdrops come from the pack (FS6) (Settings Task 5) | Side by side screenshots of level 0 with HD off and on, on the desktop and the Thor: crafts sharper, nothing moved, flipped or missing | a craft texture stretched, mirrored or shifted, or a wrong texture on a model |
| 120 | Anti-aliasing at 2x or 4x multisamples the whole game frame, 2D included, and the 2D still looks right: pixel-aligned rectangles are fully covered and unchanged, while edges of 2D drawn at fractional positions (scaled text, the radar) may get one softer pixel (`port/decisions.md`, "Anti-aliasing") | open the pause menu and the HUD at 4x on the Thor and compare with AA off | text and HUD with AA on |
| 121 | Flying at 60 plays the same as at 30 in every level, not only level 0: the per-frame code that remains (`port/decisions.md`, "60 fps") is cosmetic or streaming, and the level 0 hand runs matched in flight path, enemy shots and kills. Levels with other enemy types (AT-ATs, probe droids, turrets on rails) were not measured (Settings Task 9) | Fly a level with walkers and turrets (Hoth, level 0x0B) at 30 and at 60 with the same input; the outcome and the results screen match, and the owner notices no change in how hard the enemies are | enemies firing or turning faster at 60, a timer that runs out early |
| 123 | The in-flight HUD items moved out to the new edges (the lives count, health ship, weapon count, symbol and ring on the left; the radar, its outline and the player id on the right) sit where a widescreen N64 HUD would put them: each moves by the whole extra width shown on its side, `round((240 x aspect / zoom - 320) / 2)` N64 pixels, where zoom is flight's enlargement: 1.048 in high and 1.086 in low resolution (Task 8, FS9) | N64 captures of the in-flight HUD, compared with a 16:9 and a Fill screenshot | HUD items too far out, touching the edge, or a left/right item missed |
| 125 | A fill rectangle drawn under the mission camera that touches a screen edge is a clear and should reach the new edge (the frame and depth clears, the horizon clear rectangles from `addSkyHorizonScreenRects`); no in-flight fill that touches an edge is meant to stop there (Task 8) | the owner flies levels with fades, letterboxing and the pause dim at 16:9 and Fill | a coloured or dimmed area spilling into the sides when it should not |
| 126 | At 16:9 and Fill, an AT-ST, AT-AT or AT-PT that is only in the new side areas, or past the N64's far plane, looks right enough at Far and Max (at the N64 draw distance it is not drawn there) with the pose it had when it left the N64 view, and a ground shadow there may vanish; both now test the N64 cone (`isMeshSphereVisible`, `updateCraftShadow`) because their visible branch runs gun logic or calls `rand()` (Task 8). Shield ripples now cull at the N64 edge too, so a ripple in the side areas is not drawn | the owner flies a walker level at 16:9 and watches walkers at the side edges | a walker frozen mid-stride or missing its shadow at the sides, or a shield hit at the sides with no ripple |

### Both screens (milestone 6)

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 131 | The radar's texture coordinates count 64 units per texel (4096 across the 64-texel map, as `updateRadarMapTexCoords`' 0.45 x 4096 radius suggests) and s sits in the high half of each face's coordinate word (as guess 79), so `map_u`, `map_v` = (s & 0xFFF) / 64, (t & 0xFFF) / 64 put the craft where the top radar's centre is (6 Task 3) | Task 5: the bottom radar drawn from `map_u`, `map_v` and `heading_*` beside the top radar (placement both) in level 0 show the same terrain under the centre while flying | a bottom radar map offset or scrolling the wrong way |
| 132 | The HUD's `texIds` and `fontTexIds` are material ids (indexes into `gMaterialSlots`), so `rs64_bottom_game_image` reaches the right `TextureDataSlot` through `gMaterialSlots[id].textureSlot` (6 Task 4) | Task 5: the bottom screen's weapon icon and lives digits drawn with `rs64_bottom_game_image` match the top HUD's in level 0 | a wrong or missing picture on the bottom screen |
| 134 | One GL context drives both desktop windows on every SDL video backend, and swap interval 0 set while the bottom window is current applies only to that window (as with X11 EGL under WSLg) (6 Task 6) | Run the desktop build with two windows on a native X11 and a Wayland session; both windows draw, and the top keeps 30 fps in level 0 | a black or frozen bottom window, or a top that drops to the display rate |

### Speed-up work (lanes A to E)

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 136 | The `game` stage, timed from a game thread's `wait_turn` return to its next `wait_turn` entry, is the game's own CPU time plus `audio`; a game thread does not hold the turn while blocked in a long host wait (RCP idle, PI DMA), which would add port waiting to it (Task 0) | Run `RS64_OS_TRACE=1` with `RS64_PERF=1` in level 0 and check that no host wait longer than a millisecond happens while a thread holds the turn | `game` in `port/perf_baseline.md` |
| 137 | The top screen's `GL_TIME_ELAPSED_EXT` query measures only the top screen's draw. On the desktop's headless bottom run it read 14 ms against 0.6 ms without the bottom, so Mesa may count bottom-screen work queued before the query began (Task 0) | Put a `glFinish` before the query in a probe build, or time the bottom target with its own query, and see whether the top's GPU time drops back to about 0.6 ms | `gpu` in `port/perf_baseline.md` |
| 138 | The present thread never draws a frame built more than 8 textured frames ago (2 present slots plus the frame being built), so the persistent texture cache may free decoded texels not used for 8 textured frames without freeing memory a queued frame still uploads from (Task C1) | Run level 0 under AddressSanitizer with the cache's memory budget cut to a few hundred KB, so it evicts every frame, and see no use-after-free | a crash or garbage texture on the first upload after an eviction |
| 139 | 64 MB of decoded texels, 1,024 GL textures per target and copies of 4,096 texture loads hold everything a level uses, so steady-state frames do not evict and refill (Task C1) | Run `RS64_PERF=1` through each level and check that `tex_decodes` and `tex_uploads` fall to about 0 once the camera stops showing new things | `texture` time in `perf:` lines |
| 140 | A game test never compares the address of a function it only calls with null: generated stubs give every call-only missing function a real address, where it used to be 0. Symbols with any other reference are data and stay at 0 unless the test lists them with `RS64_ZERO_STUB` (Task B2) | Search the game files the tests include for function addresses compared with null or stored | a game test whose result changes with no stub call reported |
| 141 | Generated stubs return a struct of a `long` and a `double`, which the x86-64 SysV ABI returns in `rax` and `xmm0`, so a caller expecting an integer, a pointer or a float reads 0. Game tests build only on desktop; on another ABI (arm64 returns it in `x0` and `x1`) a float caller would read garbage (Task B2) | Build the game tests on an arm64 Linux host and run them | a float read from an allowed stub that is not 0 |
| 142 | Keeping the per-draw constants in the same GL buffer as the frame's vertices, bound as `GL_ARRAY_BUFFER` for the upload and as `GL_UNIFORM_BUFFER` ranges for the draws, costs the Adreno driver nothing extra; GLES 3.0 allows one buffer on both targets (Task C2) | Time `gl_submit` on the Thor with the constants in a buffer of their own | `gl_submit` on the Thor higher than with a separate uniform buffer |
| 143 | A ring of three vertex-and-constant buffers per target is enough: by the time a buffer comes round again, the frame that read it as uniforms has finished on the GPU. With one buffer, llvmpipe waited for the previous frame's rasterising on every `glBufferData` (the bottom stage went from 1.2 to 3.3 ms and the top screen's timer from 0.6 to 2-35 ms); with three, both came back to their old values (Task C2) | Time `gl_submit` and `bottom` on the Thor with the ring at 1 and at 3 | a `gl_submit` or `bottom` jump with a heavier frame queue |
| 144 | On the Thor, `AChoreographer_postFrameCallback64` on a native thread with its own looper calls back once per vsync of the top screen (60 or 120 Hz) with `frameTimeNanos` on `CLOCK_MONOTONIC`, and stops or keeps calling in the background without harm, since the VI fallback and the pause cover both (D1) | Install a D1 build of the app on the Thor, play level 0 with `RS64_PERF=1` in `last_run.log`: mission frames 33 ms apart, no `rs64: no Choreographer` line; close and reopen the lid: the game resumes with no burst | the game too fast or slow on the Thor, or a stutter every few seconds |
| 145 | On a real desktop display with vsync, an idle swap started 0.6 frame after the previous one blocks until the next vsync (at least a quarter frame at 60 or 120 Hz), so swap completion paces the game; WSLg, which never blocks, stays on the timer (D1) | Run `rs64 --window --demo 0` with `RS64_PERF=1` on a native Linux desktop at 60 Hz: present-thread swaps about 16.7 ms apart and mission frames 33.3 ms apart | the game paced by the timer on a real display (no harm), or judder if a non-vsync driver blocks over 4 ms per swap |
| 146 | libultra puts a thread whose priority changes at the back of its new priority group, and orders a message queue's waiters by when they blocked; the port, before and after D2, orders both by when the thread last became ready, and the game never depends on the difference (D2) | Run boot, the menus and level 0 with `RS64_OS_TRACE=1` and log every `osSetThreadPri` on a ready thread and every queue with two waiters of equal priority | Two threads of equal priority run in the other order after a priority change or a message |
| 147 | On the Thor the background wakeups at about 72 Hz were the Choreographer thread's frame callbacks, and `ALooper_wake` from the pause thread makes its `ALooper_pollOnce` return so it posts again on resume (D2) | Install a D2 build of the app, press Home, and read the Choreographer thread's `voluntary_ctxt_switches` in `/proc/<pid>/task/*/status` twice 10 s apart; then return and check `RS64_PERF=1` frame pacing | The count still grows by about 720 in 10 s, or the game paces from the VI fallback after a resume |
| 148 | `rs64_hd_pack_close` and `rs64_hd_pack_open` never run while a frame is being interpreted or uploaded, so freeing the snapshots and closing the descriptors cannot race a lookup or a load: `main.c` mounts the pack once before the game starts and never closes it, and only tests close (C4) | Search for new callers of `rs64_hd_pack_close`/`_open` before adding a runtime pack switch; a thread sanitizer run with a pack switch would name the race | A crash or garbage texture in `hd_pack.c` right after a pack is closed or reopened |
| 149 | The window's alpha channel is never shown: on desktop the SDL window's alpha does not reach the compositor and on the Thor the window surface has no alpha or is shown opaque. Since E2 the frame-times box no longer writes alpha 255 into the window (its colour is unchanged); `glBlitFramebuffer` used to write it even with alpha writes masked (E2) | Run `rs64 --window` with frame times on, on the Thor and on a desktop compositor, and look for any see-through or tinted box behind the frame times | the frame-times box shows the desktop or launcher through it |
| 150 | The game handles the N64's yield order (audio-done before graphics-done when an audio task arrives during a graphics task) as on hardware, and no game timing depends on the old port order where both came after the audio task (D3) | Run boot, the menus, demo 0 and level 0 with `RS64_OS_TRACE=1`, log every `osSpTaskYield`, and check the graphics thread and the synth frame each get one done message per task | A frame is drawn twice or skipped after a yield, or the synth frame waits for a second audio-done |

### Full screen (FS1 to FS9)

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 152 | The menu fade and the cutscene fade darken the sides as evenly as the picture. Only the boot logo's fade has been seen, at FILL: its sides and middle darken together. Level cutscenes, the hangar, the briefing and the crawl fill the sides now, so their fades can show it; the title, main menu, results, credits and Concert Hall keep black sides unless an HD pack has wider pictures (FS1) | Take a 16:9 screenshot half way through a level cutscene's fade and through the menu fade out of the hangar or briefing | sides that stay bright, or a visible seam at the 4:3 edges, while a menu or cutscene fades out |
| 153 | Fit is the right stopping point for the crawl, the credits and the Concert Hall: at 16:9 they keep black bands above and below (about 10% of the height each) because their text spans nearly the whole width (FS2) | the owner watches a crawl and the credits at 16:9 and says whether to trim the sides instead | bands above and below the crawl at 16:9 |
| 154 | Zooming by the lines the VI really shows (167 of 240 for a cutscene, not the 170 the game asks for) is right: it leaves no black line, and trims 3.6% a side at 16:9 instead of 2.8% (FS2) | the owner watches cutscenes, the hangar and the briefing at 16:9 | something meant to be seen cut off at the left or right edge |
| 156 | Missing ground shadows under craft at the far sides of a cutscene are not noticed (FS4) | the owner watches cutscenes at FILL | a craft near the side with no shadow that gains one as it moves inward |
| 157 | Nothing the black bars hid shows badly once an in-mission cutscene fills the height (extra 6.5 degrees above and below); levels 0 and 9 were seen as the game starts them, and levels 3, 8, 11, 14 and 18 with the camera started early by `RS64_MISSION_EVENT`, with no fault at the top or bottom. In level 2, also started early, the sky stopped 3 of 540 pixels short of the top in both corners at FILL, fixed 2026-12-23 (`port/boot_fixes.md`, "Black triangles beside the horizon"); walkers that stand wholly in the old bar area keep a stale pose, as their pose test keeps the N64 view (FS4) | watch the mid-level cutscenes of levels 2, 3, 5, 7 and 14 with widescreen on | an edge of the sky or ground, or an actor appearing, near the top or bottom |
| 158 | No real view reaches more than 62 terrain cells from the camera along x or z, so `rs64FitTerrainTables` never shortens one: the widest met spanned 62.6 cells in all (level 7 flight), over the openings and closings of levels 0 to 15, the no-medal ending and 1,200 frames of flight without input on each of those levels. Free flight was not measured. By sums, a flat view needs a distance above 30 with a field of view of 75 degrees at FILL to get there (FS4) | log the farthest corner while the owner flies freely at FILL, high up and turning | ground that ends before the fog at FILL |

### Picture, draw distance, bottom logo and medal page

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 159 | On the Thor, `EGL_ANDROID_get_frame_timestamps` is there and its display times are true, and the compositor interval or the Choreographer period gives the panel's real rate (Picture B1) | Run the pacing log app at 60 and at 120 Hz (`port/thor_app.md`, "Pacing log"): lines end in `(display times)`, and `panel` or `callbacks` follows the setting | Lines end in `(swap times)`, neither rate follows the setting, or `never shown` is large (Android forgets a frame's times after a few swaps) |
| 160 | On the Thor, `GL_EXT_texture_filter_anisotropic` gives 8x, sharper textures cost under 1 ms of GPU time a frame, and distant ground shimmers less with no grid between tiles (Picture A3). Only a software renderer has run it | Task A5: fly levels 0 and 12 and the opening of level 3 (models fill the picture, so the filter reads most there) with TEXTURE FILTER at N64 and at SHARP, and compare the GPU time in `RS64_PERF=1`, or AVG in FRAME TIMES, and the distant ground in motion | Frames run late with it on, above all in level 3's opening, lines show between ground tiles, or the ground turns blurry at a shallow angle |
| 161 | On the N64 the cut along the skyline lasts only for about the last unit before the far plane, because the RDP obeys the sky's fixed depth; the port has not cut at all since 2026-12-23, by the owner's ruling, so at the N64 setting it shows a little more than the N64 did | An N64 capture of level 0 flying at Jabba's palace: note how large it is on screen when its top appears | Levels with tall objects against the sky, N64 draw distance |
| 162 | On the Thor the bottom screen's logo reads well at full width and normal brightness, its half-second fades look even, its first upload is not noticed, and the still picture does not wear the OLED panel (Bottom screen logo) | Look at the bottom in the menus with and without the HD pack, at a mission start, in a cutscene and at a mission exit; read the `bottom:` worst time after a boot; look for a ghost of the logo in flight after weeks of use | The logo is too bright or jagged, a fade jumps, a frame stalls when the logo appears, or its shape stays visible over the radar |
| 163 | The still things that stand-ins show at Far and Max (`far_props.c`) look the same as the real ones when they change places, and a far walker's head or gun sits right with the model's rest pose and one turn | Fly levels 0, 3, 10 and 17 at Max towards buildings and turrets, and levels 5 and 11 towards walkers, and watch the hand-over | A building, turret or head jumps, turns, doubles or vanishes on the way in |
| 164 | A friendly that is lost stays lost, so a medal crossed out for too few friendlies can never come back: no level data in the ROM and no game code lowers a counter used for friendlies (Medal page; found by a scan, not a test) | Watch SAVED on the medal page while flying levels 0, 9 and 14 | SAVED rises during a mission, or a crossed-out medal becomes whole |
| 165 | On the Thor the medal page reads well at a glance: number size, the ticks and crosses, the 0.3 s page fade, and a whole flight without the radar (Medal page) | Press RB in flight on level 0, read the page, press RB again; do the same in the pause menu | Numbers are too small or too coarse, the fade feels slow, or the player misses the shields |
| 166 | On the Thor, colour grading costs well under 1 ms of GPU time a frame, also at Fill with 4X anti-aliasing, although it copies the picture in the middle of the frame (Colour grading). Measured on 2026-12-23 at 16:9 with 4X on level 3: 0.3 ms. Fill has not been measured | Fly levels 0 to 18 and 20 and compare the GPU time in `RS64_PERF=1`, or AVG in FRAME TIMES, at N64 and at REMASTER (press Y) | Frames run late at REMASTER on levels 0 to 18 and 20 |
| 168 | On the Thor's Adreno, smooth cut-outs look even at 2X and 4X: the driver chooses which samples a part-covered pixel gets, and only Mesa's choice has been seen (Anti-aliasing) | Fly level 18 at 4X past the lattice towers, then level 10 | A dotted or crawling pattern along the edges of cut-outs |
| 169 | On the Thor, SUPERSAMPLING is quick enough to be worth choosing in flight, at 1920x1080 and at FILL. It shades four times the pixels; only a software renderer has run it (Supersampling) | Fly levels 0, 10 and 18 with it OFF and ON, at ANTI-ALIASING OFF, 2X and 4X, and compare the GPU time in `RS64_PERF=1`, or AVG in FRAME TIMES | AVG over 33 ms (16.7 ms at 60 fps), or the device gets hot |
| 170 | The HUD, menus and text look right when they are drawn at twice the size and averaged down: softer at most, never blurred (Supersampling) | Compare the title, the menus, the flight HUD and the pause menu with SUPERSAMPLING OFF and ON | Text or the radar looks blurred |
| 171 | The REAL sea's sky, light and depth colours suit Nonnah, Gerrard V and Calamari as well as Corellia (Water). The owner has only seen a mock-up of Corellia | Fly low over the sea on levels 2, 3, 4 and 15 at REAL | A sea's colours clash with its sky |
| 172 | GLOW marks the right things on every level, and thin far bolts do not flicker (Glow). Checked on still pictures of 14 levels and a mock-up video | Fight on several levels at SOFT and STRONG | Something glows that should not, a bolt or engine does not, or small lights flicker |
| 173 | Dropping the bottom screen's depth after each picture saves the Thor's GPU a write to memory (Drawing models on the GPU, phase 2). The pixels are the same; the gain is unmeasured, because the GPU timer covers only the top screen | Watch the GPU load with a system profiler while flying level 0 with the bottom screen on, with and without `drop_depth` in `port/src/gles/draw.c` | No difference: the call can go |
| 174 | Building 16 shaders before the first picture does not make the app start visibly slower on the Thor: about 0.2 s, worked out from the time a link takes, not timed (Drawing models on the GPU, phase 2) | Start the app on the Thor before and after the change and compare the time to the first logo | The app starts visibly slower |
| 175 | Only Hoth's transports have a shadow painted on the ground, and no object that should cast is left out (Sun shadows). Checked on still pictures of all 19 levels, one or two moments each | Fly every level at ALL | An object with two shadows, or none; a name to add or remove in `never_casts`, `port/src/sun.c` |
| 176 | The sun shadows hold still in flight and do not pop in badly at the screen's edges (Sun shadows). Only still pictures were looked at | Fly low past buildings at ALL | Edges crawl or flicker, or shadows appear suddenly |
| 177 | Building 10 more shaders for sun shadows does not make the app start visibly slower on the Thor: about 0.05 to 0.25 s, worked out from the time a link takes, not timed (Sun shadows) | Start the app on the Thor at REMASTER and at N64 and compare the time to the first logo | The app starts visibly slower at REMASTER |
| 180 | A point light on a flat face looks right when each corner is lit on its own (Drawing models on the GPU, phase 3). The original gives all corners that share a normal the light of the first one it met, and the models do not copy that. No scene seen so far shows it | Fly a level with point lights on lit meshes with `RS64_STATIC_MODELS=1` and without | Buildings near explosions or lamps look clearly different by the two paths |
| 181 | Eight lights are enough for a model (Drawing models on the GPU, phase 3). A mesh with more direction and point lights is drawn the old way | Count the meshes left to the faces in a night level with many lights | Replacement buildings fall back to the N64 model when many lights are on |
| 182 | A cut in a cutscene that paints the whole cloud map at once is not noticed (New sky). The first paint takes 0.13 s of GPU time on level 1 and about 0.25 on levels 8 and 9, measured on the Thor on 2026-12-25. The Kessel levels paint it only as they start, or when SKY is turned on | Watch the openings of levels 1, 8 and 9 on the Thor with FRAME TIMES on | A stutter at a camera cut or as a level starts |
| 183 | The ground looks right in flight on every level, and the Thor can draw it in time (Terrain). Each level's look was picked from three still pictures; on the Thor only the first seconds of each level were timed, from the command line. Level 8 was the dearest at 15.1 ms of GPU time a frame with supersampling, and 17 is at the 60 fps limit with or without it (16.1). With rounder hills the game still collides with the N64's shape | Fly every level at DETAIL with FRAME TIMES on, low over hills and past buildings and walkers | Objects that float or sink, shimmer, sparkle that flickers, or AVG over 16.7 ms at 60 fps |
| 184 | A real gamepad works on Windows, with rumble, and the sound is clean (Windows build). Only a virtual pad was read, and the sound was counted, not listened to | Play a mission on a Windows PC with a pad and speakers | Buttons on the wrong action, no rumble, crackling |
| 185 | The new Mos Eisley buildings (from Blender, 2026-12-31) look right in flight and keep the frame rate at the longest draw distance (New buildings). Only still pictures of level 0 were looked at, on the desktop. Their pictures are 1024x1024 and 2048x2048 | Fly over Mos Eisley at REMASTER with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, buildings too bright or dark beside the sand, or wear that shimmers far away |
| 186 | Corellia's painted night light looks right in flight (New buildings). Only still pictures were looked at, on the desktop | Fly over the city in level 3 at REMASTER | Walls or windows look too bright or too dark beside the ground, or windows shimmer far away |
| 187 | Taloraan's new models look right in flight and keep the frame rate at the longest draw distance (New buildings). The level grows from about 14,600 triangles to 93,900, and only still pictures were looked at, on the desktop | Fly level 10 at REMASTER with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, models too bright or dark beside the ships, or a turret's gun that does not follow its aim |
| 188 | Gerrard V's new buildings look right in flight and keep the frame rate at the longest draw distance (New buildings). The buildings grow from about 1,500 triangles to 92,000, and only still pictures were looked at, on the desktop | Fly level 4 at REMASTER with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, buildings too bright or dark beside the ground, or gun turrets that float above or sink into a roof |
| 189 | In the settings drawer the smallest text reads well on the Thor, the preview after a change does not disturb a flight, and pausing and resuming that fast makes no sound (Settings drawer and profiles). Seen on the desktop only | The owner's check in `port/thor_app.md`, "Settings drawer and profiles" | text too small; a craft that has moved too far; a click or a stutter at each change |
| 190 | Remaster keeps the frame rate on every level of the Thor with 4x anti-aliasing, REAL water and the longest draw distance (Settings drawer and profiles). Not measured, by the owner's choice | Frame times while flying at Remaster, above all levels 2, 3, 4 and 15 | a flight below 60 |
| 191 | The new ships look right in flight and keep the frame rate at the longest draw distance (New ships). Still pictures were looked at, on the desktop and the Thor, but no TIE from close by, and four levels timed from the command line (`port/decisions.md`, "New ships") | The owner's check in `port/thor_app.md`, "new ships" | Under 60 FPS in a fight, a part that floats or does not turn, a ship too bright or dark, shimmer far away |
| 192 | Kile II's new buildings look right in flight and keep the frame rate at the longest draw distance (New buildings). The buildings grow from 938 triangles to about 42,000, and only still pictures were looked at, on the desktop. The bunker's light strips stay bright but light nothing around them | Fly level 7 at REMASTER with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, buildings too bright or dark beside the ground, or light strips that look pasted on |
| 193 | Calamari's new buildings look right in flight and keep the frame rate at the longest draw distance (New buildings). The buildings grow from about 2,300 triangles to 25,300, and only still pictures were looked at, on the desktop. The light does not follow how far a copy is stretched | Fly level 15 at REMASTER with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, or buildings too bright or dark beside the ground |
| 194 | Thyferra's new buildings look right in flight and keep the frame rate at the longest draw distance (New buildings). The buildings grow from about 1,900 triangles to 31,000, and only still pictures were looked at, on the desktop | Fly level 14 at REMASTER with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, or buildings too bright or dark beside the ground |
| 207 | Jabba's palace looks right in flight and keeps the frame rate at the longest draw distance (New buildings). It grows from 290 triangles to about 12,000, and only still pictures were looked at, on the desktop | Fly round the palace in level 0 at REMASTER with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, or a palace too bright, dark or grey beside the sand |
| 209 | The Imperial bunkers and searchlight towers look right in flight and keep the frame rate at the longest draw distance (New buildings). Only still pictures were looked at, on the desktop | The owner's check in `port/thor_app.md`, "new buildings", step 4 | A bunker that changes shape in view, beams that blink or cover smoke, light strips too bright in the dark level 13, or under 60 FPS |
| 195 | The new AT-AT, AT-ST and probe droid keep the frame rate, and look right when tripped and in cutscenes (New ships). The owner played with them on the Thor and they look good (2026-12-30); no frame times were noted | The owner's check in `port/thor_app.md`, "new ships", steps 7 and 9 | A joint that comes apart, a piece missing far away, under 60 FPS on level 11 |
| 204 | The new Imperial shuttle and AT-PT look right in flight and keep the frame rate (New ships). They were only seen in still pictures on the desktop, not on the Thor | The owner's check in `port/thor_app.md`, "new ships", step 8 | Wings that turn off their hinges, a joint that comes apart, under 60 FPS near a group of them |
| 205 | The new Imperial gun turret, missile turret and wreck look right in flight and keep the frame rate (New ships). They were only seen in still pictures on the desktop | The owner's check in `port/thor_app.md`, "new ships", step 10 | Guns that cut into the head as they tilt, shots that start beside the barrels, under 60 FPS over a group of turrets |
| 206 | The new shield generator looks right on every level (New ships). Seen in still pictures on the desktop on levels 11 and 20 only. Levels 5, 9 and 18 do not have it near the start, so the two shortened versions for 5 and 18 were seen on level 20 and their sizes checked by test. The low machinery between the drums and the plates on top are a reading of blurred film frames | The owner's check in `port/thor_app.md`, "new ships", step 11 | One that is too big, too small, floating or sunk |
| 203 | The new shield dome looks right in flight and keeps the frame rate (REMASTER, `port/src/gfx/dome.c`). Its shader works out moving noise for each pixel, twice where both sides show, and it was only seen in still pictures on the desktop on levels 13 and 20. No film shows such a dome up close, so its look comes from the game and the mock-up the owner chose | The owner's check in `port/thor_app.md`, "Look" | Levels 5, 9, 11, 13 and 20 |
| 196 | The Falcon's engine halo and its low model keep the frame rate (New ships). The halo is 28 see-through layers (14 on low), and the low hull has 11,100 triangles. The owner saw it on the Thor (2026-12-30); no frame times were noted | Fly the Falcon at SHIP DETAIL HIGH and LOW with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS with the Falcon filling the screen |
| 199 | Shadows as dark as each level's own light look right in flight (Sun shadows). The owner flew the Jade Moon on the Thor and it looks great (2026-12-30); the other levels were only seen in still pictures, and no shadow on water was | Fly Kessel, the Trench Run, Beggar's Canyon and low over water at ALL | Shadows look too black, or too faint to see |
| 198 | The level's light on new ships looks right in flight (New ships). The owner flew the Jade Moon on the Thor and it looks great (2026-12-30); the other levels were only seen in still pictures. COLOUR GRADING may need a change later to go with it | Fly Sullust, the Trench Run and level 6 (Imperial shuttle, orange on the desktop) at REMASTER | Hulls look tinted like paint, or too dark to see |
| 200 | LAMP LIGHT keeps the frame rate and looks right in flight (Lamp light). Only seen on the desktop. Every pixel of an object adds up to 16 lamps | Fly levels 5 and 17 at OFF and ON with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS in a big fight, or buildings that flash too brightly |
| 201 | HILL SHADOWS keeps the frame rate, does not slow the start of a level, and Kile II is not too gloomy with it (Hill shadows). Only seen on the desktop | Fly levels 1, 7 and 14 at OFF and ON with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, a stutter as a level starts, or a canyon too dark to fly |
| 202 | FILM TRENCH keeps the frame rate, does not slow the start of the level, and its blocks can be seen in time (Film trench). The owner flew it on the Thor and it runs really well (2026-12-30), but small details popped and the walls flickered in the Falcon cutscene. With those fixed, the tiny wall lights still blinked there (2026-12-31); that is fixed on the desktop and not yet seen on the Thor. No frame times were noted. Up to about 188,000 triangles are in view, and the panels take about 0.2 s to build on the desktop | Fly level 17 at OFF and ON with DRAW DISTANCE at MAX and read AVG in FRAME TIMES | Under 60 FPS, a long pause as the level starts, details that pop, walls that blink when the Falcon arrives, or hitting blocks you did not see |

### Tables

| # | Guess (task) | How to confirm | Shows on |
|---|---|---|---|
| 167 | An explosion ring drawn with its life under about 0.00000003 reads one picture past `gIonExplosionTextures` (`src/main/debris_npcs.c`, index 6 of 6; the N64 reads the first smoke picture there). Left alone: no run met it, and it would last one frame (reads past tables) | A bounds-checked run that reports `debris_npcs.c` | One frame at the end of an ion explosion |

### Settled guesses

Kept as a record, because other documents cite the numbers. One line each; the full story is in
`port/boot_fixes.md` and `port/decisions.md` under the task named.

| # | Guess | Outcome |
|---|---|---|
| 1 | The 0xBD sprite's width and height are full sizes; the mode bits are ignored | Settled 2026-12-23 from the microcode's own sprite routine (`port/f5_microcode.md`): full sizes, right. The mode bits turn and mirror the picture, and are now followed |
| 8 | A fill rectangle outside fill mode, and every texture rectangle, get white vertex colour and rely on the combiner for colour | Confirmed (2c Task 15): START and OPTIONS on the title show their real colours |
| 10 | The six full-header image readers can keep the game's in-place relocation | Settled (3d Task 4): all six go through the image converter since 3b |
| 11 | The HOB named entry tables, attach points and collision shapes can stay a raw copy | Settled (3d Task 4): every reader takes each field at the width the converter swaps |
| 28 | The frame height is the last scissor's | Settled (3c Task 1b): frames are placed from the VI mode the game sets (`test_vi_place`, `test_game_video`). The title differs from the owner's capture by 2.7 levels a channel, down from 24.1 |
| 33 | The 0x298-byte render state the RSP side keeps between tasks is all halfwords | Confirmed (2b Task 9): the microcode reads it only as halfwords, and the C mixer matches the replay byte for byte |
| 34 | A render record's word at 0x40 is a `u32` address when byte 0x3C is non-zero (ADPCM), else two `u16` lengths (PCM) | Confirmed (2b Task 9): the microcode picks `lw` or `lhu` the same way |
| 35 | The echo buffer holds 16-bit samples | Confirmed (2b Task 9) |
| 38 | Voices with a source at 0x0 or 0x1FFF8 come from `fillSampleStreamRange` finding three pieces | Disproved (2b Task 11): five voice views in `musyx_synth.c` read the wrong byte of the `id` word, so those voices never got a sample. Fixed; a fresh boot sends no record from low memory |
| 40 | The title music sounds as on the N64 | Confirmed by the owner by ear against a real N64 recording, 2026-12-14 |
| 42 | A press held 3 SI polls is long enough for every menu | Replaced (3a Task 3b): a press now lasts until the game has read it N times (`test_input_script`) |
| 54 | Terrain quads are drawn A-C-B | Disproved (3b Task 6d): the world is y down. The renderer draws A-B-C and A-C-D (`test_gfx_geometry`) |
| 59 | Terrain and models that ask for fog through `G_BL_A_FOG` (`0xC4000000`) are drawn in solid fog colour | Disproved 2026-12-23: only sprites use those modes, and the microcode writes each sprite's own fog into the fog colour's alpha. The 0xFF left there drew every explosion as a flat fog-coloured cloud |
| 64 | Demo 0 really fails at frame 298 | Settled (3b Task 6c): `weapon_info` was read big-endian, so every shot did 256 times its damage. Fixed; demo 0 plays all 840 steps. Not confirmed: whether the native flight matches the N64 step for step (needs a capture of the same moments) |
| 68 | Demos 2 and 4 really end early | Settled (3b Task 6c): the same damage fault. Every demo, 0 to 5, plays its 840 steps. Not confirmed: whether every demo flies all 840 steps on the N64 (time each real demo's flying part) |
| 69 | The near-white mission frames come from fog or the combiner | Settled (3b Task 6b): two game views were wrong natively (the view matrix and the depth image address). Fixed. A real N64 capture of the same demo frames would still judge colours, fog and craft textures |
| 70 | clang on arm64 may fuse multiplies and adds in game code | Fixed (3c, optimised build): every game and port file is built with `-ffp-contract=off`. A per-frame trace on the Thor is still worth doing |
| 73 | The Mos Eisley sky is tan | Settled (3b Task 7): the owner confirmed it is blue on the N64. The wrong sky was a material and culling fault, fixed in 3b Task 6d |
| 74 | Demo 2 shows the wrong camera | Settled (3b Task 6e): frame 180 shows the same chase view as the owner's capture; the cockpit at frame 660 is the demo's own switch |
| 77 | The 3% height difference from the capture is the capture device | Settled (3c Task 1b): it was the port stretching rows over all 240 lines. Left: a capture of the low-resolution setting (320x224, LPN1) |
| 79 | Env-mapped surfaces and the crawl glyphs take u from the high half of each texture-coordinate word | Confirmed for the medal (3c Task 6) against the owner's video. No canopy close-up has been compared yet |
| 122 | Widening only the mission camera covers everything flown | No longer applies: since FS4 the hangar, briefing, crawl and all cutscenes are wide too. The title, main menu, results, credits and Concert Hall keep black sides on purpose |
| 124 | The factor 4/3 x `gDisplayFullHeight` / `gScreenHeight` centres the radar map in its ring at 16:9 and FILL | Confirmed (HUD placement, 2026-12-30): `rs64WidenHud` uses it, and pictures of level 0 at 16:9, FILL and 2400x1080 show the map centred in both of the game's resolutions |
| 127 | SDL's audio pause on the Thor does not stop the app's own threads, and the motor stops within half a second of the lid closing | Confirmed by the owner on the Thor, 2026-12-20, build 10eaa6d |
| 128 | Android keeps the app's EGL context across a lid close or Home | Confirmed the same day: three background trips, no context lost. So the rebuild path has still run only on Mesa (`test_gles_rebuild`) |
| 129 | The present thread lets go of the window surface inside the half second SDL waits | Confirmed the same day: no handshake line and no EGL error |
| 135 | Android hides the `Presentation` when the activity stops | Disproved by the owner (2026-12-20): the bottom stayed lit over the lock screen. 6 Task 8 dismisses it in `onStop` and shows it again in `onStart` |
| 151 | The NEON resampler and mixer give the same samples as the scalar ones | Confirmed (D5) on the Thor: `test_audio_resample` passes and `audio_mixer_replay` writes the same bytes as the desktop for all 32 captures |
| 155 | The picture growing 5 to 9% when flight takes over from a cutscene is not noticed | No longer applies: since FS4 such a cutscene gets flight's zoom (`port/decisions.md`, "FS4 with FS9") |
| 178 | On the Thor's Adreno the static model shader compiles, and culling drops the same faces as on the CPU | Confirmed on the Thor 2026-12-24: `test_gles_model` passes (at most 3 pixels of 65,536 differ, by 1 step), and levels 0, 5 and 18 match with the N64, REMASTER, sun and glow looks |
| 179 | A replacement building can be split by the original's materials, so the original's state and texture commands are enough to draw it | Overtaken 2026-12-24 (New buildings): the first ones needed pictures of their own, so each group names its picture and the renderer sets the state |
| 197 | With RADAR at TOP the large objectives, and the N64-size radar, shields and weapon on the top screen, read well on the Thor (HUD placement) | Confirmed by the owner on the Thor (2026-12-30): "Looks great" |
| 208 | The on-screen keyboard opens when a profile is renamed, leaves the name in view and its keys reach the drawer (Typing profile names) | Confirmed 2027-01-01: the owner renamed a profile with it on the Thor |

## Port: checks still to run

### On the Thor: Task 8 (tabled by the owner, 2026-12-20)

Covered by earlier runs: install, the title with sound, the controls through level 0, rumble, the lid and Home, the
frame-time display and both run logs. Still to run, in this order (the first wipes the app's data):

1. Clear the app's storage, pick a wrong file (the message and **Pick again**), then the ROM.
2. Make a save, close with Back, open again: no picker, save kept.
3. `build.ps1 -SkipNative -Install` again: no picker, save kept.
4. A photo of the frame-time display on the title and in flight (guess 114).
5. Optional: a Bluetooth pad beside the built-in controls (expected to fail until guess 98's fix).

Source: `port/thor_app.md`, "Task 8 checks still to run".

### On the Thor: owner checks with no result written down

The steps of each are in `port/thor_app.md` under the heading named. No result is written down for them.

| Check | Heading in `port/thor_app.md` | Guess |
|---|---|---|
| Anti-aliasing at 2X and 4X: smooth edges, also inside cut-outs, AVG under 33 ms, OFF as before. The command-line timings of 2026-12-20 do not settle the 33 ms target. | "Anti-aliasing" | 120, 168 |
| SUPERSAMPLING off and on with ANTI-ALIASING at OFF, 2X and 4X: thin struts, the HUD, and frame times | "Supersampling" | 169, 170 |
| TEXTURE FILTER at N64 and SHARP on levels 0, 12 and 3's opening | "Texture filter" | 160 |
| The medal page: RB in flight and in the pause menu, the fade to the logo, MEDAL PAGE off and on | "Medal page" | 165 |
| The settings drawer on the Thor: text size, profiles, the two ENHANCEMENTS rows and the preview | "Settings drawer and profiles" | 189 |
| The LOOK page's steps. The owner saw the page on 2026-12-22 (build aa5a8022); the steps were not reported one by one. | "Look" | |
| Colour grading and LOOK TOGGLE (Y) on levels 0 to 18 and 20, in flight, the pause menu and a cutscene | "Look" | 166 |
| WATER at N64, SMOOTH and REAL, and WATER SHINE, on levels 2, 3, 4 and 15 | "Look" | 171 |
| GLOW at OFF, SOFT and STRONG, on levels 5, 11 and 13 | "Look" | 172 |
| SKY at N64 and REAL on levels 0, 1, 2, 8 and 9, in flight, the pause menu and the opening | "Look" | 182 |
| SUN SHADOWS at OFF, CRAFT and ALL, on levels 11, 12 and 18 | "Look" | 175, 176 |
| TERRAIN at N64 and DETAIL, on levels 2, 4, 11 and 18, with frame times | "Look" | 183 |
| NEW BUILDINGS at OFF and ON, over Mos Eisley and round Jabba's palace in level 0, Corellia in level 3, Taloraan in level 10, Gerrard V in level 4, Kile II in level 7, Thyferra in level 14 and Calamari in level 15, and the rubble on levels 3, 7, 9, 14 and 15 with frame times | "Look" | 185, 186, 187, 188, 192, 193, 194, 207 |
| LAMP LIGHT at OFF and ON, on levels 5 and 17, with frame times | "Look" | 200 |
| HILL SHADOWS at OFF and ON, on levels 1, 7, 14 and 16, with frame times | "Look" | 201 |
| FILM TRENCH at OFF and ON, on level 17, with frame times | "Look" | 202 |
| NEW SHIPS at OFF and ON, on levels 2, 12 and 15, with frame times | "New ships" | 191 |
| The AT-AT, AT-ST and probe droid on levels 0, 11, 13, 14 and 20, with frame times | "New ships" | 195 |
| The Imperial shuttle on levels 3 and 7 and the AT-PT on levels 2, 4, 5 and 11, with frame times | "New ships" | 204 |
| The Imperial gun and missile turrets on levels 5, 6 and 13, near, far, firing and destroyed, with frame times | "New ships" | 205 |
| The shield generator on levels 5, 9, 11, 18 and 20 | "New ships" | 206 |
| The shield dome on levels 5, 9, 11, 13 and 20: from outside, from inside, shot at and shut down, with frame times | "Look" | 203 |
| BOTTOM LOGO off and on with the panel open | "Bottom logo" | 162 |
| The pacing log at 60 and at 120 Hz. Its `refreshes per frame` list decides whether the pacing fix is needed. | "Pacing log" | 159 |
| A per-frame trace of a demo on the Thor against the desktop | settled guess 70 | |
| The names of the next and previous bottom page are easy to read, LB and RB open them, and X does what LB did in flight | "Owner check (page names)" | |

### Not yet seen in the game

| What | Why it matters | Found |
|---|---|---|
| Subtitles in a mid-level cutscene with widescreen on. | Their line is unit-tested only. | 2026-12-22 |
| Mid-level cutscenes of levels 4, 5, 12, 13, 16 and 17. | They use the fixed camera code but were never captured. | 2026-12-22 |
| The snowspeeder's tow-cable cameras and the World Devastator's debris after their fixes. | Unit-tested only. | 2026-12-22 |
| A World Devastator falling after a player shoots its parts off (level 15), and the tilt before it falls. | Seen only with three parts marked dead by a debug edit; the tilt and the win were not seen. | 2026-12-22 |
| A World Devastator's turrets on screen (level 15). | Their spawning, aiming and firing were seen only as log lines of a run; no picture shows them, and no player has shot one. | 2026-12-22 |
| Level 13's closing cutscene after a real win. | It plays through when started directly. | 2026-12-22 |
| The full-screen changes on the Thor itself, other than the menu wipe and the wide pack backdrops, which the owner saw there on 2026-12-22. | Only seen in desktop screenshots. | 2026-12-22 |
| The fill behind the sky on the Thor: no black triangle on level 2 while the ship keeps rolling, and no drop in the frame rate. | Tested on the desktop only; what the extra full-screen rectangle costs on the Thor was not measured (`port/boot_fixes.md`, "Black triangles beside the horizon"). | 2026-12-23 |
| The joined sky tiles of `a_rogue_hd_tatooine_wide_sky.zip` on the Thor: no seams looking up on level 1. | Seen only in desktop pictures; the owner has not looked yet (`port/hd_pack.md`, "Sky tiles"). | 2026-12-23 |
| The Hoth textures of `a_rogue_hd_hoth.zip`: the AT-ATs, AT-STs, Falcon, turrets and soldiers in the game, and the whole level on the Thor. | Only the ground, the snowspeeder, the transport and the hangar area were seen, in desktop pictures (`port/hd_pack.md`, "Levels with the bolder pass"). | 2026-12-23 |
| The Corellia textures of `a_rogue_hd_corellia.zip`: the two shuttles, the assault boat and the power-ups in the game, the city walls in motion, and the whole level on the Thor. | Only the ground, the city and the landing pads were seen, in desktop pictures (`port/hd_pack.md`, "Levels with the bolder pass"). | 2026-12-23 |
| The Barkhesh textures of `a_rogue_hd_barkhesh.zip`: the two gun turrets and the Imperial buildings in the game, and the whole level on the Thor. | Only the ground, the temple, the convoy and the radar towers were seen, in desktop pictures (`port/hd_pack.md`, "Levels with the bolder pass"). | 2026-12-24 |
| The Nonnah textures of `a_rogue_hd_nonnah.zip`: the tank droids, the AT-PTs and the A-wing cockpit in the game, the sea and shore in motion, and the whole level on the Thor. | Only the canyon, the shore, the crashed ship and the A-wing from behind were seen, in desktop pictures (`port/hd_pack.md`, "Levels with the bolder pass"). | 2026-12-24 |
| Home with the settings panel open in flight, back to the app, then close the panel: straight back to flight, with no pause menu. | Unit-tested only (`port/decisions.md`, "Settings panel and the pause menu"). | 2026-12-23 |
| MENU ART changed in the open panel during a run. | The switch between two frames is unit-tested, and each value is tested in the game from its start; input scripts cannot open the panel. The owner has not yet said whether this was tried on the Thor. | 2026-12-22 |
| Input after a touch on the Thor's bottom screen, since its window takes no input focus (`FLAG_NOT_FOCUSABLE`). | Without the flag, Android's public source says a touch there can move the focus to the bottom screen and take the controls from the game; neither was seen on the Thor. Only the Thor can confirm the fix. Owner check: touch the bottom screen in flight, then steer; the ship should answer. Then swipe up from the bottom edge: the navigation bar should not stay over the picture (a window that cannot take focus may lose control of it). | 2026-12-23 |
| How long a large pack backdrop holds up the picture when it is first drawn. | It loads on the render thread, so a short hitch is possible; not measured. | 2026-12-22 |
| The desktop's second window on screen. Its picture has only been seen in screenshots (guess 134). | Only the Thor's bottom screen has been watched live. | 2026-12-20; `port/thor_app.md`, "Milestone 6: both screens" |
| The scorch marks of destroyed walkers, tanks and transports, the marks of the player's shots on the ground, and the pause menu of the hidden AT-ST level after their fixes. | Unit-tested only (`port/boot_fixes.md`, "Reads past the end of game tables"). | 2026-12-23 |
| Bomb blasts hurting things nearby, the sound of the player's and wingmen's bombs, and lock-on points on AT-ATs and the power generator's coils after their fixes. | Unit-tested only (`port/boot_fixes.md`, "Spawn messages read at N64 places"). | 2026-12-23 |

### Measurements and reference pictures

| What | Why it matters | Source |
|---|---|---|
| The results screen and the bottom screen were not timed on the Thor (see the missing flags under "Tests"). | The Thor's numbers in `port/perf_baseline.md` cover fewer points than the desktop's. | `port/perf_baseline.md`, "Thor" |
| The `mission`, `results` and `demo` golden pictures wait for the owner's N64 captures; `golden_bottom` skips until the owner accepts a reference. Recorded 2026-12-19 and 2026-12-20; `build/golden/` is not in git, so check what is there now. | A golden test without a reference exits 77 and skips. | the decomp-era roadmap (git history); `port/thor_app.md`, "Milestone 6: both screens" |
| Real N64 captures and timings that many guesses wait for: sprites, lit meshes, fog, the hangar craft, name entry, the no-medal results screen, level openings, boot and demo timings. | Each row under "Port: open guesses" names the capture it needs. | guesses 1, 6, 25, 26, 43, 46, 48 to 50, 58, 80 to 86, 89 to 93, 108 to 111 |

## Original game code

Bugs and rule-breaking C in the game's own code, as the decompilation found them. **This section reflects the
decomp's audit of 2026-12-06** (with additions up to 2026-12-13). It was written for the matching build, where the C
had to compile to the original ROM, so "kept to match" means the bug was reproduced on purpose. Nothing in it was
observed in the running game unless a row says so.

What differs in this repository:

- The port edits game code in place. Every fix it made is in `port/boot_fixes.md`. A row below says **fixed in the
  port** only where that was checked against `port/boot_fixes.md` and the code on 2026-12-23. Every other row stands
  as the audit wrote it and was not rechecked against the port.
- The port builds game code with `-DAVOID_UB` (`port/CMakeLists.txt`), so each local marked `UB_INIT(...)` (49 uses
  in `src/`) starts at 0 or NULL instead of unset. Rows below note where that applies. It makes the read defined; it
  does not make the original logic right.
- The audit's working reports (one per sweep, with instruction addresses) are not in this repository. They are in
  the decomp repository (https://github.com/KramerJeff/rogue_squadron64) under `docs/code_audit/phase4/`. Per-file
  notes are in [game/source_files/](game/source_files/), one file per source file.
- The audit scripts are in `tools/audit/` (`audit.py`, `check_drafts.py`, `host/`). They belong to the decomp and are
  not maintained here.

The subsections keep the audit's own numbers, 1 to 11, because the rows refer to each other by them ("section 4").
Line numbers drift; search by function name. Addresses such as `0x800C0658` are in the original ROM's code.

| Word | Meaning |
|---|---|
| **Confirmed** | The rule break is visible in the code. This does not say the game ever triggers it. |
| **Possible** | A tool reported it, or it depends on data or callers that were not traced. Investigate first. |

### 1 to 3. Unset values, out-of-object access, undefined calls: all fixed in the decomp

Every item was fixed before the port branched. Listed so they are not reported again.

| ID | Where | What was wrong, and the fix |
|---|---|---|
| U8 | `createEmblemShadowSprites`, `src/menu_overlay/menu_screens.c` | An unset variable was passed as both size arguments. The C passes the constant 64, as the original does. |
| B6 | `FACE_VTXBUF`, `src/main/display_list_builder.c` | A symbol alias plus `[-1]` reached the variable before `D_main_bss_8011A450`. Now one `struct FaceVtxLoad` at `gVtxLoad`. |
| B8 | `src/main/video_scheduler.c` | Pointer arithmetic from one global into its neighbours. Now real structs (`FbArbiter`, `SpSchedFlags`, `PostSwapFlags`, a `ViModeCopy` union). Left: `display_list_builder.c` still declares the per-byte symbols (`8011A8C8` is `u8` there). |
| B9 | `struct inner_player_struct`, `include/player.h` | `posZ` was reached through `&posX`, and `&p->posX` was passed as a 4x3 frame. Now `union PlayerFrame frame` at 0x004 to 0x033. |
| B10 | `bridgeLoadShipBlueprints`, `src/menu_overlay/bridge_level_select.c` | `bridgeShipBlueprintTextureIds` was `[8]` and the loop writes 9 entries. Now `[9]`. |
| B11 | The first float of an x, y, z triple passed or indexed as a `Vec3f` | 205 GCC sites and 5 analyzer sites in 22 files. Fixed 2026-12-07 with `f32 v[3]` members, frame unions and real struct types. GCC bounds warnings went from 26 to 11: ten are false positives where a real `Mat4x3` member is passed, and one is `speech_playback.c` (section 8, `initSpeechSubsystem`). |
| B12 | Globals declared smaller than their object, then cast | The song, cue and music-bank symbols in `song_slots_cues.c` and `gBridgeScenes` in `bridge_level_select.c`. Now real struct types; 88 warnings to 0. |
| B13 | One global's address computed from another | `display_list_builder.c` and `musyx_synth.c`. Now `struct FrameRenderState` (0x4C, `include/main/bss_801128E0.h`) over `8011A870`. |
| B14 | Thread stack tops formed from unrelated small symbols | `preNmiThreadStack` (0x800) and `viRetraceThreadStack` (0x2000) are real arrays. |
| B15 | `(&self->unk1C)[i]`, `src/main/resource_tracking.c` | Neighbouring scalars indexed as an array. Now `unk14[2]` and `unk1C[2]`. |
| C15 | `preloadSceneReferencedSongs`, `src/mission_overlay/song_slots_cues.c` | `pushSndGroup` was called through a cast. It now takes `s32 gid`. |
| C16 | `processSceneNode` calling `renderLitTexturedMeshFaces`, `src/main/display_list_builder.c` | Called with 3 arguments where the definition takes 4; the original got `ctx` by register coincidence. Now passed explicitly. |
| C17 | `checkComplexObjectives`, `src/mission_overlay/objective_tracking.c` | Level handlers that take `f32 dt` were called through `s32 (*)(void)`. The table type is now `s32 (*)(f32 dt)`. |
| C18 | `gHudOpacity`, `src/mission_overlay/mission_flow.c` | An `f32` declared `s32`. Now `f32`. |
| C19 | Library prototypes that differed from the C library on purpose | `memcpy`, `bzero` and `strlen` local copies. Every file now includes the real header. |
| C20 | Prototypes that differed from the definition | `getGlyphTextureIdA(u16 fontId, s32 charCode)` narrows the character itself. `load_hmt_and_hob` has one prototype (`s16 flags`); the hangar's one Naboo Starfighter call passes `0x8000` unextended through a cast function pointer, because the original files disagreed. Same behaviour. |

### 4. Original game bugs

The C reproduces each of these, with an `// original game bug, kept to match` comment where one is noted. The first
table is the set found while porting to C. "Draft score" is a measure from the matching work and means nothing here.
**A draft that picked a replacement value or behaviour was a choice, not a proven fix.** `attachedShieldNpcHandler`
was still a draft when the audit was written.

| Function | File | Draft score | Original problem and reach |
|---|---|---:|---|
| `freeTextureDataSlot` | `src/main/texture_loader.c` | 87 | Reads the palette format one entry past a table. **Normal path.** |
| `countTowCableLaps` | `src/mission_overlay/tow_cable.c` | 8 | Unset index. The only caller passes values that avoid it. Port: the index starts at 0 (`UB_INIT`). |
| `startIntroCrawlAudio` | `src/menu_overlay/intro_crawl.c` | 3 | NULL read if a craft count is 0. The counts are 3, 4, 4, 4. |
| `downscaleImageHalfResBoxFilter` | `src/main/image_downscale.c` | 1 | Stores unset width and height if `fmt & 0x8000`. 43 ROM textures have that format, but the only caller that downscales (the sky loader) loads only 0x0303 textures (phase 4 host run), so not reached. Port: both start at 0 (`UB_INIT`). |
| `spawnInheritedNpcVariantA` | `src/main/npc_slots.c` | 3 | Sends unset message fields that the receiver reads. |
| `spawnInheritedNpcVariantB` | `src/main/npc_slots.c` | 4 | Same. |
| `spawnInheritedNpcVariantC` | `src/main/npc_slots.c` | 17 | Ignores a failed attach point lookup. **Not reached** (section 5 run, 2026-12-06): its callers ask the AT-AT models for "sb"/"sh" and the one power generator model (`pwrgen_HOB`) for "cb1".."cb8", and every one is present. |
| `attachedShieldNpcHandler` | `src/main/shield_ripple_npcs.c` | 99 | Passes three unset matrix values on. The draft uses zeros; intent unknown. |
| `npcTieVariantTickEffects` | `src/mission_overlay/npc_wingman.c` | - | Found 2026-12-13 (naming wave 9 leftovers), already in C: the message 0xA it sends a homing shot leaves `steerPeriod`, `lifetime` and `avoidTerrain` unset, and `guidedEffectNpcHandler` reads all three (stack values). Reach not measured. |
| `computeNamedAttachPointTransform` | `src/main/mesh_objects.c` | 2 | Was U3: `i` unset on the `name == NULL` path; only its parity is used, so the draft's `i = 0` gives the same result. **Normal path** (`spawnChildNpcWithTransform`). Port: `i` starts at 0 (`UB_INIT`), the draft's value. |
| `loadTextureTile` | `src/main/texture_loader.c` | - | Matched directly with the bug kept (2026-12-03). Format 6 with flag 0xC000 (IA16): the mip-level loop never does `lod++`, so every level after the first gets the first level's shift values in its `SetTile`. Every other format increments it. Reach depends on whether any multi-level HMT texture uses that format; asset data not checked. |
| `runMainMenu` | `src/menu_overlay/menu_screens.c` | - | Matched directly with the bugs kept (2026-12-03, wave 16). `resetEliteRoguesState` returns nothing, but its `v0` is read as the elite state (two sites). `drawSaveSlotLogos` is called with an extra argument, so its `f32` parameter is always 1.0f. **Fixed in the port** for the elite state: `resetEliteRoguesState` returns `&gEliteRoguesState` natively (`port/boot_fixes.md`, "The pause menu, quitting and game over (Task 5)"). The extra argument is unchanged. |
| `thread3_video_handle` | `src/main/boot_threads.c` | - | Matched with the bug kept (2026-12-03, wave 16 gate). When `cfg->unk00 != 0`, the framebuffer width, height, depth and the two offsets (`s1`..`s5`) are used without being set. Reach depends on the game config; the shipped default was not checked. Port: the five locals start at 0 (`UB_INIT`). |
| `getSpeechPlaybackElapsedTime` | `src/main/speech_playback.c` | 3 | Was U7: `total` unset if `serviceVoicePoolFrame` frees the voice slot between two unlocked calls. The draft uses 0. |

Found in the audit's phase 4. All are in C with the comment:

| Function | File | Original problem and reach |
|---|---|---|
| `updatePlayerHudFrame` | `src/mission_overlay/hud_targeting.c` | Camera mode 3: if vehicle slot 0 is inactive, `m[9..11]` is read unset (`s5` at `0x800FD5A8`, again at `0x800FDC74`). Probably unreachable (slot 0 is the player's). Port: `camMtx` starts as NULL (`UB_INIT`). |
| `updateTowCable` | `src/mission_overlay/tow_cable.c` | If all four tracked frames are 1000 or more away, the unset or stale `best` vector moves the trail point (`sp+32` read at `0x800AD9C0`). Rare. Same pattern as `countTowCableLaps`. |
| `writePakSaveRecord`, `readPakSaveRecord` | `src/main/save_eeprom_pak.c` | Controller Pak codes 6, 10, 11 leave `result` unset (owner-accepted, 2026-11-30). Unreachable: every caller passes mode 1 (EEPROM). Port: `result` starts at 0 (`UB_INIT`). |
| `writeSaveRecord`, `readSaveRecord` | `src/main/save_eeprom_pak.c` | A mode other than 1 or 2 returns `result` unset (`move v0,s1` at `0x80006900`, `0x80006A74`). Unreachable: the mode is only ever 1 or 2. Port: `result` starts at 0 (`UB_INIT`). |
| `npcTurretUpdate` | `src/mission_overlay/npc_turret.c` | `case 9` has no `break` and falls into `case 7`: `dispatchSlotAction5IfActive` reads the message-9 payload as a 12-byte hit message (unset `+4`, `+8..11`) and may send message 5 (`0x800CA128`). No current sender delivers message 9 to a turret (P8-D2-1). |
| `updateDestructionDebrisNpc` | `src/main/craft_npc_spawning.c` | `case 9` falls into `case 11` and overwrites bytes 2-7 of the sender's message (inside its object). Not reached by current senders (P8-D2-2). |
| `findNpcHitAlongVelocity`, `findNpcHitAlongVelocityExcluding` and the inline copies in the audio cue and spray handlers | `src/main/npc_cues_emitters.c` | Every candidate writes its hit into the caller's buffer, so the nearest NPC is sent a farther NPC's hit and part (P8-D1-2). Effects: the AT-AT reads the wrong part name; the coil handler (`npcPowerGeneratorUpdate`) computes `name[7] - '1'` as an index with no range check (always 0-7 in the shipped game: the only "cb_" parts in any model are the one power generator's "cb_trns1".."cb_trns8"); the Word Devastator looks up the wrong part's health. **Likely in normal play** whenever two NPCs on list 14 lie on the segment. |
| `npcProbeDroid` | `src/mission_overlay/npc_probe_droid.c` | Its message-6 reply writes a byte at `+2` (`sb v0,2(s3)` at `0x800CB8D0`) of senders that pass a 2-byte slot id: stack padding in every sender checked, C-level out-of-object write (P8-D1-1). |
| `tickSpeechSubsystem` | `src/main/speech_playback.c` | Was P5c. **Reached in normal play:** when a level script stops a playing objective line (`requestMissionFailed`/`8`) and queues a zero-delay one in the same tick, the single stream slot is still stopping (5 retraces), so `enqueueSpeechClip` fails. The clip is dropped, not retried, and the subtitle is timed against `gSpeechVoiceHandles[-1]` (an unwritten padding word, 0); no crash. Sites: `lv_3.c`, `lv_4.c`, `lv_6.c`, `lv_c.c`, `lv_f.c`, `lv_g.c`. The crash and death lines in `player_craft_physics.c` are dropped the same way when they cut off a voice (`0x80067424`, `0x80067490`). The menu scenario first suspected cannot happen: this runs only in missions and cutscenes. |
| `freeTerrainTextureCache` | `src/main/grid_cell_cache.c` | Was P2a. Unregisters the HUD texture worker without waiting for an in-flight `setupAssetDma` reply; a late reply would fault in the event-queue worker (`osSendMesg` to 0x1D0) and hang the main thread. Not reached as far as timing shows: both teardown paths first wait in `bufferArbiterProducerScanWait` (at least one retrace), and the worker's backlog of at most 32 uncompressed 0x820-byte reads takes about 13-15 ms. |
| `allocObjectPoolNode` | `src/mission_overlay/object_context_pool.c` | (a) **Reached, harmless:** the slot search is `i < 4 - n` (`0x800EC238`), so slot 3 of each 0x6C0-byte block is never used (0x1AC bytes lost per block) and the full-block list `gObjectPoolFullBlocks` is never used. (b) The block-growth `rs_malloc` (`0x800EC258`) is not checked; reach depends on running out of heap mid-level (section 5, A1-pool). |
| `findProbeNpcHit` (in `deflectCraftFromCollisions`) | `src/mission_overlay/object_orientation_steering.c` | Was P8-D2-3. **Reached, harmless:** debris NPCs do join list 14 (`craft_npc_spawning.c`, `0x8006CE3C`), so every frame the player craft moves, each type-20 building in range (955 records in 18 levels) answers the 4-byte type query with an s32 at +4, one word past `q` (sp+0x474), which nothing reads. **Fixed in the port**: natively that word was the probe's chain iterator, so the craft collision loop never ended near such a building. Both queries now have a `health` field, so the answer lands inside them (`port/boot_fixes.md`, "Live flight to a stable mission frame (Task 4)"). |
| `applyQueuedLevelSong` | `src/mission_overlay/song_slots_cues.c` | Found 2026-12-07. The loop that should replace the old level song in the music zone stack assigns instead of comparing (`sh` then `beqz` at `0x800EDE28`), so all 8 entries, used or not, take the new level song, including one saved for an outer music zone; if the old level song's group were 0, every entry's group would be cleared instead. **Reached** when a level script switches to stage music (`triggerStageMusicForNamedDatItem`); audible only if the player is inside nested music zones at that moment (leaving the inner zone then plays the new level song, not the outer zone's). |
| `freeNpcDataBlock` | `src/main/npc_slots.c` | Clears only bits 0-1 of the context flags (`0x8003ED60`), so bit 8 (deferred destroy) survives the free; a stale send to the context would destroy it again and push it onto the pool twice. Needs a stale send, i.e. eviction (section 5, P10). Also: with no evictable context `spawnNpcOfType` reads `gNpcContextArrayPtrs[-1]` (`0x80040088`); that needs all 192 contexts mid-dispatch, not reached. |

Found by the host sanitizer run: the portable C built for x86 under ASan and UBSan and run on the ROM's own data
(report: `docs/code_audit/phase4/host_sanitizers.md` in the decomp repository). The first three are commented in the
code. The rest are not reached by any caller or by the shipped data.

| ID | Function | File | Original problem and reach |
|---|---|---|---|
| J1 | the chroma smoothing loops of the JFIF decoder | `src/menu_overlay/jfif_handling.c` | The edge test compares the absolute column with the tile width (`tileWidth - 1`), not the image width, so at the right edge the smoothing reads 1 byte past the chroma buffer. **Every colour backdrop**; on the N64 one pixel's colour is slightly off. |
| J2 | `freeJfifDecodeState` | `src/menu_overlay/jfif_handling.c` | Never frees `rangeLimit5`: 1,408 bytes leaked per backdrop decode. **Normal path.** |
| H1 | `applyCheatCodeFromInput` | `src/main/cheat_codes_crc.c` | The HALIFAX path returns without freeing the 1 KiB CRC table. Whenever that code is entered. |
| Z1 | `processAssetLoadStep` | `src/main/asset_dma_manifest.c` | A ranged read of a compressed asset that ends before the stream's end never finishes (inflate keeps returning `Z_OK` with no output space); for odd sizes the `chunk--` fix-up wraps `avail_in` and `srcOff`. The partial reads in the code are all of uncompressed assets. |
| L1 | `find_manifest_entry` | `src/main/asset_dma_manifest.c` | A directory name makes `strchr` return NULL and `rs_strncpy` copy a huge count. No caller asks for one. |
| L2 | `find_manifest_entry` and its path building | `src/main/asset_dma_manifest.c` | A path component of 24 or more characters, or a path of 255 or more, overflows the stack buffers. Manifest names are at most 16 characters. |
| H3 | `rs_strncat` | `src/main/asset_dma_manifest.c` | Ignores its size argument. No callers. |
| D2 | `downscaleImageHalfResBoxFilter` | `src/main/image_downscale.c` | Writes past a 1x3 or 3x1 image and divides by zero for heights 4 and 5. No ROM texture has those sizes. |
| T1 | `loadTextureToMemory` | `src/main/texture_loader.c` | Reuses a loaded texture whose name matches. All six building textures of The Battle of Calamari (`lv_f/opkg_HMT`) are named `f_calamaribuild`, so every building there shows the first one and the other five are never seen. The same happens to one repeated name each in `hangar`, `wrld_dvstr`, `lv_1/opkg`, `atpt_i` and `atpt_i_hi`; whether it shows there is not checked. **Normal path.** |

Also original behaviour, judged not a problem for the shipped game: the old zlib's leaks and window overrun on
corrupt streams (Z2, Z3; every shipped stream is valid), `slerpQuaternions(q, -q)` leaving `w` uninterpolated (H2),
`floatModulo(x, 0)` and the unused `floatMatrixToFixed` converting out-of-range floats (M1), and a JFIF tile width
that does not divide the image width (J3; the game always uses dividing widths).

### 5. Needs investigation

All **Possible**. Every item open on 2026-12-06 was investigated that day with the shipped data extracted from the
ROM (report: `docs/code_audit/phase4/section5.md` in the decomp repository). What that settled is in section 4 or
section 8. What is left needs a run-time measurement: a breakpoint or memory watch in an emulator, or the same
measurement in the port.

| ID | Where | What to find out |
|---|---|---|
| P10 | NPC context eviction, `spawnNpcOfType` (`src/main/npc_slots.c`) | Slot ids have no generation counter and a freed id is reused LIFO, but every holder of a long-lived id (`trail`, `owner`, `unkE8`, `unkF0`, `vortex[]`, `fx[]`, `unkAC`, `link`) is told before its target dies, except when the 192-context pool is full and `spawnNpcOfType` evicts the lowest-priority context (0x80040024-0x80040068). Does the pool ever fill in a shipped level? Measure the low-water mark of `gNpcNextOpenSlot` (0x80130BC8) per level, or break on the eviction `jal` at 0x80040068. If it never fires, P10, P8-D2-1's stale route, A3 and the `freeNpcDataBlock` bug (section 4) all close. (`docs/code_audit/phase4/section5.md` in the decomp repository) |
| A3 | `allocateNpcSlot` / `spawnNpcOfType`, `src/main/npc_slots.c` | With all 2048 slot nodes in use `allocateNpcSlot` returns 0xFFFF and `spawnNpcOfType` writes `gNpcSlotList[0xFFFF]`, far outside the array. 192 contexts x 16 nodes plus anchors does not rule it out; same measurement as P10. |
| A4 | World Devastator children, `src/main/world_devastator.c` | A killed emitter (dies in about 4 frames) and a shrinking vortex in `deadVortex[]` read the World Devastator through `obj->link` / `s->unk4C` every frame. If the World Devastator is freed inside that window (state 4, or 21 frames out of range), the read goes through a NULL `unk08`. Not traced whether it can. |
| AF2 | `runMainMenu`, `src/menu_overlay/menu_screens.c` | The backdrop decode worker (`runBackdropDecodeWorker`) does a synchronous JFIF `setupAssetDma` and can be unregistered while it waits for the reply (the P2a race, section 4). Four of its five shutdowns follow `bufferArbiterProducerScanWait`, which gives the reply time to arrive; in `runMainMenu` the shutdown comes before the wait. Needs the main menu JFIF sizes against the menu's last-frame timing, or an emulator trace. |
| A1-pool | `allocObjectPoolNode`, `src/mission_overlay/object_context_pool.c` | The block-growth `rs_malloc` is not checked (section 4). Does the heap ever run out during a level? Measure free heap per level. |
| U-bits | `setUnlockBitAndPersist` / `isUnlockBitSet`, `src/main/game_settings_save.c`; callers in `src/cinematic_overlay/cutscene_player.c` | `SaveDataBody.unlockBits` (0xA3) is a bit array, but byte 5 (0xA8) also stores the language and byte 6 the Expansion Pak flag. Intro cutscenes set bit `level + 6` and extros bit `level + 0x16`, so an extro for level 0x12 or higher would set bit 40+ and change the saved language. Is an extro (type 1) ever played for a level that high? Read the cutscene table, or watch byte 0x8013A668 after each extro. Found 2026-12-12. |

The message-struct sweep (P8) covered 104 spawn sites and all 144 `slotDispatcherIter` sends, by message kind, with
a contract per kind (`docs/code_audit/phase4/p8_messages.md` in the decomp repository). Its Confirmed items are in
section 4. P8-D2-3 and P8-D2-5 were settled (sections 4 and 8). P10 above is the one that depends on run time. Reads
past a DAT record at difficulty above 0 (P8-S1-1) are unreachable: the difficulty index is always 0 in the shipped
game.

#### Left from the decomp's data and bss wave

Small open items. The per-file reports are in `game/source_files/`.

- `hangar_scene`: `gHangarLaunchSongCmd` fade times sit in its pad bytes; the `SndListener` byte struct is duplicated
  in `hangar_scene` and `intro_crawl`.
- `npc_at_st`: `gAtStCameraDefs` is `u32[90]` holding float bits.
- `npc_train_car`, `npc_ground_transport`, `npc_water_craft`: the struct field notes lost in the data move belong in
  their reports (`game/source_files/<name>.md`).
- `hud_and_pause_menu`: a detached comment; its report says `missionObjectiveSpeechIds[88]` while the code has `[84]`.
- Raw word tables worth typing later: `craftShadowQuadTemplate` (`u32[40]`), `gMaterialCombineModes` (raw `Gfx`
  words).
- `sng.h` `SeqInstance` lacks fields at +0xEC8, +0xEF0 and +0xEF4 (`song_sequencer` uses a union tail view).
- `player_struct_init`'s bss range 0xD10-0x1E90 is the softest owner call (same bytes either way).
- `381C0` stays assembly in the decomp: unreferenced, and its owner is undecidable between `boot_threads`,
  `main_heap` and `fatal_error_halt`.
- Decomp tools only: `check_func`'s field-alias span for unsized candidate globals runs to the next symbol, and there
  is no test for the old `undefined_names.txt` format. Stale untracked `asm/nonmatchings` `str*.s` files from
  converted strings are harmless.

#### Left from the decomp's naming wave 9

- `D_main_bss_80138926` keeps its `D_` name: nothing writes it in C or assembly, so it is always 0 in the retail
  game. When set it would freeze the player cameras like `gPauseRequested`, keep `gMissionFlags` bit 1 clear under
  the debug free camera (the world keeps running) and skip player hit damage: a debug flag whose writer was
  compiled out.
- `func_mission_overlay_800EFD64` and `800EFD6C` (the last two functions of `song_slots_cues.c`) keep their names:
  empty stubs called from hit handlers (500), weapon cue spawns (250) and the player-craft hit handler (0, 0).
  Likely compiled-out music combat-intensity hooks; only their place and callers say so.
- About 40 `u32` data tables defined in C hold MIPS instruction words between functions' rodata; they stay as
  padding.
- `D_main_bss_80137D08`, `craftCockpitLookLimits` and `synthTrackVolume` still have a second declaration of a
  different type in another file.

### 6. Declarations that disagree with definitions

Calling a function through a declaration that does not match its definition is undefined, even when it happens to
work. The audit compared every declaration with its definition (`python3 tools/audit/audit.py decls`, clang 18): at
first 27 high, 29 medium and 88 low function symbols, and 21 high and 27 low globals. **All were fixed by
2026-12-07; the generated list had no entries.** Each symbol has one declaration, in the header of the file that
defines it or, for bss, in the `include/main/bss_<start>.h` that covers its address.

What was kept on purpose, each a cast or a different type at one call. They compile to the same code on the N64.
Nothing records a check of them on the port's targets.

- `load_hmt_and_hob`: the hangar's one `0x8000` call goes through a cast function pointer (C20 above).
- `loadControllerModel` (`menu_screens.c`): its one call of `instantiateHobObjectByName` goes through a cast function
  pointer, because of the struct-pointer return.
- `sndStreamAlloc`'s callback is typed `u8 (*)(u16 *, u32, u16 *, u32, s32)`; `voice_pool.c` passes
  `updateSpeechStreamCallback`, an `s32 (s32 x5)`, through a cast. The callee masks the `u8` it reads.
- `initServiceRegistry` returns `s32`; `boot_threads.c` casts the result to `u8`, which the original tests.
- NPC update handlers cast to `npc_update` where they are registered, because they keep their own parameter types:
  `npcWingmanUpdate` and `npcTieVariantUpdate` (the message as `s32`), `npcTankDroidUpdate`, `npcPhasedCraftUpdate`,
  `worldDevastatorTurretNpcHandler` and `npcShieldGeneratorUpdate`. 11 such casts remained on 2026-12-12. A function
  called through a pointer of another type: harmless on the N64 (same registers).
- `cutscene_player.c` calls `findActiveNpcInSlotChain` and `revalidateNpcSlotIterator` through `s32`-returning
  function-pointer casts; the target uses the `u16` result unmasked.
- `game_settings_save.c` compares `(u32)getUsableRdramSize()`; `menu_screens.c` passes `(u8)` to
  `createAccountProfile`.
- `gCurrentLevel` is `enum Level` everywhere; three switches read `switch ((s32)gCurrentLevel)`.
- `gLevelDat` is a `struct LevelDat` (`bss_80136FD0.h`); files that viewed it as their own pointer type cast its
  field `file`.

### 7. Portability to current compilers

The audit counted clang 18 diagnostics over every game file (`tools/audit/audit.py warnings`): 1,976 on 2026-12-06,
among them 350 `-Wint-conversion` errors once the error limit was lifted. By 2026-12-12 the count was **0**, with the
tree preprocessed with `-DAVOID_UB`. Parameters that hold pointers have pointer types, names are `char *`, every call
has a declaration in scope, and unused parameters are marked `UNUSED` (`include/common.h`).

Still true of the code, and relevant to the port:

- `UB_INIT(value)` (`include/common.h`) is empty unless `AVOID_UB` is defined. Each of the 53 maybe-unset locals the
  audit found has one; some are original game bugs from section 4. With `AVOID_UB` the clang analyzer no longer
  reports those unset reads.
- One `sprintf` in `menu_screens.c` passes game text as the format; under `AVOID_UB` it uses `"%s"`.
- Raw offset access through `u8 *` casts, type punning between struct views, and assumptions of 32-bit pointers and
  big-endian layout are used throughout. **They were not audited and are outside this list.** The port fixes them as
  it meets them (`port/boot_fixes.md`).
- `updateBridgeBlueLightHobs` (`src/menu_overlay/bridge_level_select.c`, was B4) keeps the address of `positions[-4]`
  as a `u32` so that no out-of-range pointer is formed; it assumes 32-bit pointers.
- Casts kept on purpose, where the value really is a word: `loadSpeechFile((s32)asset)` (the callee tests the address
  bits), `checkGunLineOfFire(..., (s32)state->unkB4, ...)` in `npc_train_car.c`, the forwarded words of
  `advanceVideoFrame` and `initVideoBootWrapper`, `spawnDirectionalDebrisBurstAnchored`'s `arg2` and `arg5`, and
  `load_hmt_and_hob(path, (f32 *)nabooStarfighterCheatHash, ...)` in `mission_flow.c`: the original passes the cheat
  hash word in the `animColors` slot.
- Placeholder types that still need a cast at calls: `updatePlayerHudFrame` (a `void *` message),
  `queueMeshGlowsForDraw`, `allocFaceRefChunk` (returns a display-list buffer that callers use as `Gfx **`),
  `struct ui_element_mk2.prev/next` (`struct ui_element *`), `renderTowCable` (takes `s32 *`; `struct NpcRenderMsg *`
  would be its real type), `TextureDescriptor`, `SndListener` and the song command structs (private or incomplete),
  `meshdef1.vertex_pointers` (holds `Vec3f *` in the bridge hob), `resolveNpcAttachmentPos`'s second parameter (a
  position, not a `Mat4x3`), and `ActorObject.health` (a value or an `s32 *` table by `status.b.hasSpawnData`).
- `rs_strncat` keeps `u8 *` and ignores its size argument (H3 in section 4).
- `macHandleActive` (`musyx_synth.c`) uses a GNU constructor expression (section 11).
- The clang analyzer stopped on `asset_dma_manifest.c` and `world_devastator.c`, so those two were not analysed.

### 8. Checked and judged not a problem

Recorded so they are not reported again. A tool warns, but the code is safe as written (judged by reading it).

| Where | Why |
|---|---|
| `src/main/display_list_builder.c:1552`, `:1567` (`lut`) | `last` starts at `0xFFFF`, so the first flagged material sets `lut`. It would stay unset only for `matIdx == 0xFFFF`. |
| `src/main/mesh_objects.c:201` (`slash`) and `:339` (`orig`) | Each is used only under the same condition that set it. |
| `src/main/math_vec_trig.c:157` (`p`) | The loop that sets it always runs 3 times. |
| `src/main/math_vec_trig.c:55` (`x`) | Judged a false positive in the first audit; not rechecked. |
| `src/mission_overlay/radar_display.c:566` (`bestDist`) | `best < 0 \|\|` short-circuits until it is set. |
| `src/menu_overlay/jfif_handling.c:544`, `:595` | `ncomps` is limited to 1 or 3, the array size. |
| `src/main/terrain_grid_raster.c:607` | The index is guarded by `lod > 0`. |
| `src/main/sky.c:286`, `src/main/guided_effect_npcs.c:202`, `menu_screens.c` `sp10` | Judged false positives in the first audit; not rechecked. |
| `spawnTrailNpc`, `src/main/debris_npcs.c` (was U1) | `tmpl.unk04` is unset in the original too, but `trailNpcHandler` reads its copy (`data+0xB`, at `0x80070590`) only when `data+0xC >= 0`, and the wrapper sets `tmpl.unk08` (copied to `data+0xC`) to -1. |
| `spawnWorldDevastatorVortices` / `npcVortexUpdate`, `src/main/world_devastator.c` (was U2) | `unk9C` is read only in message 3, under the same cinematic flag `gCinematicActive` that guards setting `v.src`; the flag changes only outside the NPC lifetime (`cinematicLoopBody`, `runIdleFramesAndLoadSaveData`). |
| `heavyRandomBurstNpcHandler`, `src/main/explosion_effects.c` (was C10) | `if (vis == NULL) vis = NULL;` emits no code; the original also dereferences the message pointer unconditionally for message 4, so the C behaves as the original for every input. It stays as a recorded codegen trick (it blocks `-fcse-skip-blocks`) for the phase 4 inventory. |
| `s3dHandle`, `src/main/streamed_voices_3d_audio.c` (was U4) | Nodes join the list only through `sndAddEmitter` / `sndAddEmitterEx`, whose callers all pass flags 7 or 0xF, and bit 0 is never cleared while listed, so `mix[]` is always filled. |
| `textureFormatToImageType` / `imageTypeToTextureFormat`, `src/main/texture_loader.c` (was U6) | The original also leaves `ret` unset for unlisted values, but the only input is an HMT `flags_type` type nibble of 0 to 5, all listed, and its output is the format decoder's only input. |
| `handlePlayerCraftHit`, `src/mission_overlay/player_craft_physics.c` (was U5) | `unk0B4` is the craft id; every craft init stores a constant 0 to 8 and the switch covers all of them. The original has no default either. |
| `dispatchSlotAction5IfActive`, `src/mission_overlay/slot_action_dispatch.c` (was P1) | No code sends message 7 (every `slotDispatcherIter` call site passes a constant, none is 7). **Corrected in phase 4:** `npcTurretUpdate` also reaches it by falling through from `case 9` (section 4), so "unreachable" holds only while no sender delivers message 9 to a turret. The original leaves offset 2 unset as well; `padC` is stack padding past the real 12-byte message `{src, owner, kind, amount, hit}`. |
| `layoutNextCreditsPage`, `src/menu_overlay/menu_screens.c` | Writes `buf[-1]` if a page begins with plain text; every page start in the shipped credits text (`gCreditsTextPtr`) begins with a `#` directive, so it is never reached. |
| `color` in `src/mission_overlay/cockpit_model.c` | Every hangar item name is `ckpg?r/g/w`, so a colour letter is always found (checked in phase 4; the C comment still says "not yet checked"). |
| The P8 contracts | Kind 2 (destroy, NULL), 3 (`f32 *dt`), 8 (`DatSpawnParams`), 10 (per-handler parameter block), 12 (NULL), 0xE, 0xF: every sender and receiver that can meet agree. Details in `docs/code_audit/phase4/p8_messages.md` in the decomp repository. |
| Thread lookups in `src/main/service_workers.c` (was P2) | The original has no NULL checks either. Ids are `++gServiceWorkerNextId`, never reused; the main, event-queue and PI DMA workers are never unregistered, the save and song workers are guarded by `-1`, and the HUD texture worker is created, used and torn down under the same `gCurrentLevel != 10` test. The P2a race is in section 4 (`freeTerrainTextureCache`). |
| `applyMeshDLPatches`, `src/main/display_list_builder.c` (was P3) | Each tag-k ref is recorded immediately before exactly one push onto list k (`openVtxLoad` / `openColLoad`), and all three lists are walked oldest first, so the named list is never NULL when its tag comes up. The opposite case (was P3b) is below. |
| `drawTextGlyphRect`, `src/main/display_list_builder.c` (was P4) | `allocateDisplayListBuffer` returns the chunk + 8 after writing through it, so it never returns NULL; exhaustion would fault inside `reclaimDisplayListChunk`, unchecked in the original too. |
| `initSpeechSubsystem` and `tickSpeechSubsystem`, `src/main/speech_playback.c` (was P5a, P5b) | All 6 callers of `initSpeechSubsystem` pass mode 0. `slot->clip` is below 0x2F4 (the table size): `playSpeechClip` checks it and the only `queueSpeechClipWithPriority` caller passes at most 0x2EA. The failed-enqueue case (was P5c) is in section 4 (`tickSpeechSubsystem`). |
| `cutsceneNodeAddChild` and `buildCutsceneSceneGraph`, `src/cinematic_overlay/cutscene_player.c` (was P6) | `par` is always `&gCutsceneEntries[k].unk004`; the `unk050` behind `HOB_NODE` is set and dereferenced for every 0x80 entry by the loader. The `.x` vector read is the right address (a 16-byte `struct CinematicVec3`); only the expression is untidy. |
| `binPolygonIntoTerrainGrid`, `src/main/terrain_grid_raster.c` (was P7) | `gTerrainViewFrustum` is 0x3C bytes, `Vec3f[5]` (map), a centre and four corners; the walk only compares against one past the end. |
| `buildCutsceneSceneGraph`, `src/cinematic_overlay/cutscene_player.c` (was P6b) | All 34 loadable cutscene files (495 records) checked: 312 name a parent, none a 0x80 (hob) entry; all 195 hob entries are leaves. Nothing changes the flags at run time, so every node that gets a child is cleared by the per-frame reset. |
| `applyMeshDLPatches`, `src/main/display_list_builder.c` (was P3b) | The commit list holds only HOB mesh instances; bit 30 of `unk0C` (which sends a mesh to `renderLitMeshFaceGroup`) is 0 in all 867 meshdef1 records of the 149 non-empty HOB files and nothing sets it later. The four meshes `renderLitMeshFaceGroup` does draw are sprites never in that list. No 0x40 setter exists. |
| `spawnChildNpcWithTransform`, `src/main/npc_slots.c` (was P14) | Reached only through the three `spawnInheritedNpcVariant*` wrappers (AT-ST, World Devastator at `world_devastator.c:710`, AT-AT, power generator). Every parent stores `unk08` before spawning and never clears it; destroying the parent unlinks the child, whose parent check then fails before `par` is read. |
| `updatePauseMenu`, `src/mission_overlay/hud_and_pause_menu.c` (was P9) | `gCurrentLevel` comes from the level select (0-18), the demo table (0, 5, 7, 10, 11, 17) or the AT-ST cheat (20); index at most 83, the table's last byte. |
| `attached3DSoundEmitterNpcHandler`, `src/mission_overlay/attached_sound_emitter.c` (was P12) | The 139 wingman records in the 24 DAT files use types 0-5 and 7, so `kind` is at most 16 of 18. |
| `updateActorTargetSelection`, `src/mission_overlay/npc_actor_helpers.c` (was P13) | Every DAT record and type-7 command 0x20 that can reach it gives a mode in 0-10. |
| `getDatItemHealth` and the `objective_tracking.c` type query (was P15) | `allocObjectPoolNode` returns NULL only with no live pooled object and a failed `rs_malloc`; the turret or wingman then faults in its own first update or spawn (`0x800EFE2C`, `initActorGun`), before any health query. |
| Unchecked HOB lookups (was P11) | Every name looked up without a check ("sb", "sh", "a", "b", "sf1".."sf4", the AT-AT leg names, "shld", "01".."04", "vacu0", "cb1".."cb8", "03") is present in every model the lookup can run against (all 347 objects of the 172 HOB files and the NPC records of all 21 levels checked). |
| `shutdownBackdropDecodeWorker` (menu overlay, was half of P2a) | Its 4 inits and 5 shutdowns pair up inside single `menuOverlayInit` cases with no early return, so the `-1` initial id never reaches `unregisterServiceWorker`. The in-flight reply race is section 5, AF2. |
| P8-D2-5 (two message 0x1000 payloads) | All five senders of the 4-byte payload take the id from a burst spawned in the same call or from the cutscene's anchor, re-checked every frame; `resolveNpcContextByIndex` has no callers. The reverse direction needs eviction (section 5, P10) and is harmless. |
| `initSpeechSubsystem`, `src/main/speech_playback.c` (GCC: subscript above the bounds of `char *[1]`, checked 2026-12-07) | `speechAssetNames` has one entry (`size:0x4`), and the `mode != 0` branch would index it with `mode`. All six callers pass 0, so that branch is unused code. |
| `requestCableCam`, `src/main/effect_objects.c` (checked 2026-12-07) | It tests the camera's `slotIndex` (0x08, the player's view camera 0-4) against 3, not the view mode at 0x04. That is intended: camera 3 is tested the same way at five other sites in the file, and line 2106 tests the inverse condition (`(flags & 0x10) && slotIndex != 3`). |

The first audit also dismissed the unset `mm[9..11]` values in `attachedShieldNpcHandler`. **That was wrong**; see
section 4.

### 9. Fixed since the first audit

Do not reopen these: results used from `dealDamageToNpc` and `isNpcWithinActiveReferenceRange` while declared
`void`; `setEchoConfigIfSynthActive` argument forwarding; the `float`/`int` prototype group, including the swapped
arguments of `tickActorGun`; indexing before `D_main_bss_80137DBC` (now `gPlayers`); `TrailAimQuery.hits` sized for
32; the `normalize_vector` return type; duplicated include guards in five headers; and the missing declarations
named in that audit.

Fixed in phase 4 (2026-12-06): C16 to C18, B10, the `char` comparison with `0xFF` in `layoutFontText`
(`include/font.h` field is `u8 *`), the analyzer blockers in `display_list_builder.c`, `font_and_player_anim.c`,
`game_settings_save.c`, `grid_cell_cache.c` and `hangar_scene.c`, `attached3DSoundEmitterNpcHandler` declared as data
in `npc_wingman.c`, the end of rspboot read through the unrelated `findModelAnimKeyframeByPhase` (now
`rspbootTextEnd`), and the missing declarations in `infblock.c`, `inflate.c`, `infcodes.c`,
`lookup_tables_asset_load.c`, `texture_loader.c`, `mission_flow.c` and `math_vec_trig.c`.

### 10. What the audit covered

**Covered:** every active C file (157) by four static passes (clang warnings, the clang analyzer, GCC
`-Wmaybe-uninitialized`, the declaration comparison); every `spawnNpcOfType` and `slotDispatcherIter` site (P8);
every matching trick (section 11); and a host ASan and UBSan run of the code that runs without the hardware: zlib
inflate and the asset loader on all 665 compressed ROM streams plus fuzzing, the manifest lookup, the JFIF decoder on
the 61 ROM JPEGs, the string, CRC, RNG and math helpers, and the image downscaler on 319 ROM textures.

**Not covered:**

- The hand-written assembly.
- General aliasing, NULL dereferences that cross files, and array bounds with run-time indices beyond what the tools
  reported and the triage read.
- Reads of unset memory in the host run (MemorySanitizer has no 32-bit runtime), threads and timing. The JFIF decoder
  and the manifest parser were not fuzzed.
- The owner's emulator run (2026-12-06, no problems) was a smoke test, not a check of these items.

### 11. Matching tricks

Constructs in `src/` that exist only to steer the old compiler. The audit listed 486 and removed the 71 it judged
replaceable: all 26 `__asm__("symbol")` alias declarations, every `__asm__` block that defined a named symbol or
constant, the deep `do {} while (0)` nests in `musyx_synth.c` and `world_devastator.c`, the volatile matching
devices, the meaningless `(s32)p > 0` tests and the "Permuter magic" barriers. They do no harm to the port, but they
are not what the original programmers wrote, and the port may remove them.

Kept, marked `// TODO(revisit)` above a `// Matching trick, no legitimate form found yet:` comment:

| Where | Trick | Why it stayed |
|---|---|---|
| `rebuildMeshInstanceNodesInline`, `src/main/mesh_objects.c` | four `do {} while (0)` nests, 10 levels, used as loop weights | Register allocation only: `count` needed about 21 weighted references to take `v1` first, and plain code gives it 7. |
| `submitSceneNodeRender`, `src/main/display_list_builder.c` | an empty `do {} while (0);` | It changes the old compiler's scheduling of the 256.0f constant. |
| `macHandleActive`, `src/main/musyx_synth.c` | the local `word` is a one-member union (`MacroWord`), and the switch's default case ends with `word = (MacroWord){ 0 };` | It emits no code but stops the old compiler merging the cases. The constructor is a GNU extension. |
| `destroyCutsceneEntryEmitter`, `src/cinematic_overlay/cutscene_player.c` | (1) the `0xFFFF` constant is held in a one-member union `none` that is assigned a constructor twice at the end; (2) an always-false `if (base == NULL) emitter = 0;`; (3) `u32 i = entry;` | Register allocation and instruction order only. |

Also kept, 227 rows judged justified: single `do {} while (0)` scheduling barriers; `volatile` on data really shared
with an interrupt handler or another thread (the six scheduler fields, `dmaSlotMutex`, the voice slot table,
`synthIdleWaitActive`); and rodata padding (15 files end in an unnamed `__asm__(".section .rodata\n.word ...")`
block). The `void *volatile` at `D_main_bss_8013AF14` in `musyx_synth.c` (no writer found) and the remaining
identical-arms branches are marked `TODO(revisit)`; 23 `TODO(revisit)` tricks were open in all.

### Open question: which zlib

The game holds the inflate half of zlib only (`src/zlib/`). Which release it came from is unclear: parts of the code
point to different versions between 0.93 and 0.99, and the version string in the ROM is `"f5"`. The evidence is in
the repository's `README.md`, "Notes on zlib".
