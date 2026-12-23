# Thor port: known issues

Faults that are known and not fixed yet. Remove an entry in the commit that fixes it, and list the fix in
`boot_fixes.md`. Guesses that no screen has confirmed go in `open_guesses.md`, not here.

"Seen" says how the fault is known: `game` (seen in a run or a screenshot), `code` (from reading the code or the
struct layout, never seen in a run), `test` (a test fails).

## Crashes

| Issue | Where | Seen | Found |
|---|---|---|---|
| Signal 11 between `hangar_launch` and `mission_start` at 16:9, on a thread Mesa started. Seen in a CTest run of a results-screen test on an unmerged branch; not seen again in 30 runs with and without that branch's change. Cause unknown. | results-screen test at 16:9 | test | 2026-12-22 |

## Wrong picture

| Issue | Where | Seen | Found |
|---|---|---|---|
| Glow flags are written into a model's child pointer; glow lights on models are probably wrong or missing. | `src/main/debris_npcs.c` about line 1168 | code | 2026-12-22 |
| Attach points of models are read from the wrong field. | `src/main/mesh_objects.c` about line 1425 | code | 2026-12-22 |
| A probe droid is drawn at its plain size outside the N64 view and steps up slightly in size when it enters it. Its drawn growth is also its hit size, kept on the N64 view so hits match. Visible at the sides of a wide picture, and mid-picture at the N64's far distance once Far or Max is used. A smooth version would need the drawn size split from the hit size. Accepted for now by the owner. | `src/main/mesh_objects.c`, `selectMeshLodAndSubmitForRender` | code | 2026-12-22 |
| The radar map sits left of its ring with widescreen on (3.4 N64 columns at FILL in high resolution, 6.2 in low). One-screen mode only; the Thor draws the radar on the bottom screen. | `src/mission_overlay/hud_and_pause_menu.c` about line 662 | game | 2026-12-22 |
| **To fix (owner, 2026-12-23).** At the N64 draw distance, a far object that stands against the sky is cut off along the skyline, and its top shows only as you come closer. The game asks for the sky at the far plane, but the renderer puts it at the dome's own depth, 18 units, so on level 0 Jabba's palace is still cut at 22 units with a far plane of 38. Far and Max already show objects whole. The fix: put the sky at the far plane at the N64 setting too. The owner saw a cut in the original game as well, and ruled that fixing it does not make the setting any less the N64 version (guess 161). | `port/src/gles/draw.c`, `at_far_plane`; `src/main/display_list_builder.c`, `setupCameraMatrices` | game | 2026-12-23 |
| **To fix (owner, 2026-12-23).** In cockpit view, the torpedo icon, its number and the ship picture on the cockpit's screens lie on their side. Seen in the X-wing and the Y-wing; the code is shared by every ship, so one fix covers all. Cause: `initCockpitPartFace` stores each corner's two texture coordinates as separate 16-bit values, in N64 order, and the renderer reads them as one 32-bit word, so natively the two are swapped and the picture is flipped across its diagonal. The radar is drawn another way and is right. | `src/mission_overlay/hud_and_pause_menu.c`, `initCockpitPartFace` | game | 2026-12-23 |
| **To fix (owner, 2026-12-23).** Opening the settings panel in flight brings up the game's own pause menu once the panel is closed. Either show the pause menu behind the panel straight away, or do not show it at all. Cause, from the code: the panel stops the game with `rs64_game_request_pause(1)`, which also asks for the game's pause menu, as closing the lid or leaving the app does; the game only acts on that once it runs again. | `port/src/lifecycle.c`, `rs64_game_request_pause`; `port/src/panel.c`, `run_after` | game | 2026-12-23 |
| **To fix (owner, 2026-12-23), on every level that has it.** With the HD pack on, the edges of the sky's tiles show as seams and steps. The owner saw it on Rendezvous on Barkhesh (level 1). Mission frame 120 of each level, looking up, shows it on levels 1 to 4, 6 to 12, 14 and 18; 13 and 15 are too dark or too hazy there to tell. Clean: 0 and 16 (the Tatooine sky) and the star skies of 5 and 17. With the pack off, levels 1, 6, 8, 11 and 14 have no seams (the others were not checked), so the pack's pictures cause it: neighbouring tiles do not match at their shared edges. Level 14 also has a stray dark bar in one tile. | the HD pack's sky pictures, not the code | game | 2026-12-23 |
| With widescreen on, small black wedges can show at both sides of the horizon, at every draw distance (level 3, mission frame 600 of `port/tests/scripts/turn.txt`). Likely cause, from the code: `addSkyHorizonScreenRects` fills the band under the sky with two flat-topped rectangles, whose tops come from three points of the sky's edge 25 degrees apart. The wide picture goes further out, where that edge curves up more. | `src/main/sky.c` | game | 2026-12-23 |
| Now and then, broad dark bars run across the whole picture on level 2 (2 of 14 equal runs, one of them of the build before this change; N64 draw distance, widescreen off, `port/tests/scripts/fire.txt`, mission frame 900, `--fixed-step`). The mission state is the same with and without them. Cause unknown. | level 2 | game | 2026-12-23 |
| Level 2's cutscene has a sky gap 3 pixels high in both top corners at FILL (guess 157). | level 2 opening | game | 2026-12-22 |
| With no HD pack, and widescreen off or on a display that is 4:3 or narrower, the menu wipe shows a line of the old picture one or two pixels wide behind the moving band when it moves from right to left. With widescreen on a wider display, or with a pack, it is fixed (`boot_fixes.md`, "Lines in the menu wipe"); this case was left because nothing may change there. | the wipe after START on the title, main menu page change | game | 2026-12-22 |
| With a wide HD pack, the side art changes in one step during the menu wipe, when the first or last column changes: the wipe covers only the 4:3 picture. With MENU ART at ORIGINAL there is no side art, so no step. | the wipe after START on the title, main menu page change | game | 2026-12-22 |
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

## Memory

| Issue | Where | Seen | Found |
|---|---|---|---|
| The coil name of the cutscene debris is allocated again after each reload of the cinematic overlay and never freed: 16 bytes of a 1 MB block each time, harmless. | `src/cinematic_overlay/cutscene_player.c` about line 2408 | code | 2026-12-22 |

## Tests

| Issue | Where | Seen | Found |
|---|---|---|---|
| `test_gfx_geometry` fails about once in 800 runs, alone and under load, on the code before full screen too. | `port/tests/test_gfx_geometry.c` | test | 2026-12-22 |
| Hangar, briefing and main menu pictures vary from run to run, so an exact old-against-new comparison needs one job at a time. | `tools/port/compare_off.py` | test | 2026-12-22 |
| Under `--fixed-step`, the frame on which level 17 respawns the player follows real time (301 to 372 in the same script, on the code before draw distance too), so state files of a run with a respawn can differ between two equal builds. Not traced. | level 17 | test | 2026-12-22 |
| No ROM test of flight in low resolution with widescreen on. | `wide_bars_tests.cmake` | test | 2026-12-22 |
| Eleven tests of the HD pack tool are skipped in CTest here, because the system Python has no numpy. Run them with a Python that has it. | `build_hd_pack_tool` | test | 2026-12-22 |

## Not yet seen in the game

| What | Why it matters | Found |
|---|---|---|
| Subtitles in a mid-level cutscene with widescreen on. | Their line is unit-tested only. | 2026-12-22 |
| Mid-level cutscenes of levels 4, 5, 12, 13, 16 and 17. | They use the fixed camera code but were never captured. | 2026-12-22 |
| The snowspeeder's tow-cable cameras and the World Devastator's debris after their fixes. | Unit-tested only. | 2026-12-22 |
| A World Devastator falling after a player shoots its parts off (level 15), and the tilt before it falls. | Seen only with three parts marked dead by a debug edit; the tilt and the win were not seen. | 2026-12-22 |
| A World Devastator's turrets on screen (level 15). | Their spawning, aiming and firing were seen only as log lines of a run; no picture shows them, and no player has shot one. | 2026-12-22 |
| Level 13's closing cutscene after a real win. | It plays through when started directly. | 2026-12-22 |
| The full-screen changes on the Thor itself, other than the menu wipe and the wide pack backdrops, which the owner saw there on 2026-12-22. | Only seen in desktop screenshots. | 2026-12-22 |
| MENU ART changed in the open panel during a run. | The switch between two frames is unit-tested, and each value is tested in the game from its start; input scripts cannot open the panel. The owner has not yet said whether this was tried on the Thor. | 2026-12-22 |
| Input after a touch on the Thor's bottom screen, since its window takes no input focus (`FLAG_NOT_FOCUSABLE`). | Without the flag, Android's public source says a touch there can move the focus to the bottom screen and take the controls from the game; neither was seen on the Thor. Only the Thor can confirm the fix. Owner check: touch the bottom screen in flight, then steer; the ship should answer. Then swipe up from the bottom edge: the navigation bar should not stay over the picture (a window that cannot take focus may lose control of it). | 2026-12-23 |
| How long a large pack backdrop holds up the picture when it is first drawn. | It loads on the render thread, so a short hitch is possible; not measured. | 2026-12-22 |
