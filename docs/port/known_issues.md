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
| A World Devastator may never fall, so level 15 may not be winnable: six partial views of `struct WdCtx` (`WdTiltCtx`, `WdFallCtx`, `WdSettleCtx`, `WdTurretSpawnCtx`, `WdInitCtx`, `WdVacuumCtx`) keep N64 padding and read or write the wrong fields with 8-byte pointers. Older than the full screen work; not confirmed in a run. Static asserts of each view against `struct WdCtx` would confirm it. | `src/main/world_devastator.c` | code | 2026-12-22 |
| Glow flags are written into a model's child pointer; glow lights on models are probably wrong or missing. | `src/main/debris_npcs.c` about line 1168 | code | 2026-12-22 |
| Attach points of models are read from the wrong field. | `src/main/mesh_objects.c` about line 1425 | code | 2026-12-22 |
| A probe droid is drawn at its plain size outside the N64 view and steps up slightly in size when it enters it. Its drawn growth is also its hit size, kept on the N64 view so hits match. Visible at the sides of a wide picture, and mid-picture at the N64's far distance once Far or Max is used. A smooth version would need the drawn size split from the hit size. Accepted for now by the owner. | `src/main/mesh_objects.c`, `selectMeshLodAndSubmitForRender` | code | 2026-12-22 |
| The radar map sits left of its ring with widescreen on (3.4 N64 columns at FILL in high resolution, 6.2 in low). One-screen mode only; the Thor draws the radar on the bottom screen. | `src/mission_overlay/hud_and_pause_menu.c` about line 662 | game | 2026-12-22 |
| Level 2's cutscene has a sky gap 3 pixels high in both top corners at FILL (guess 157). | level 2 opening | game | 2026-12-22 |
| Level 2's near water is missing in some runs, with widescreen off too. | level 2 | game | 2026-12-22 |
| Corellia (level 3) shows dark square gaps in the sea, and later in land that reuses the same ground cells; Far and Max show more of them. Cause: `struct SelCell` has no room for the two 8-byte face links, so `applyWaterTileHeights` writes the water heights 8 bytes too early, over the cell's side and spacing (`unk40`, `unk42`), and the renderer drops the tile (about 38 a frame, at N64 too). Trying the layout of `LblCell` in a scratch copy removed every error and gap and left the mission state the same; not applied yet. Level 2's missing water below may have the same cause (a guess). | `src/main/grid_layer.c`, `struct SelCell` | game | 2026-12-22 |
| The menu wipe shows a one-pixel line of the old picture behind the moving band, in either direction, with or without a pack. | main menu page change | game | 2026-12-22 |
| With a wide HD pack, the side art changes in one step during the menu wipe, when the first or last column changes: the wipe covers only the 4:3 picture. | main menu page change | game | 2026-12-22 |
| Several vertical lines show during the transition animation after START is chosen on the menu. Reported by the owner; cause not yet looked into. Several lines, so probably not the one-pixel line of the menu wipe above; a guess is gaps between the backdrop's tile columns, which the wipe draws as triangles. | START on the menu | owner | 2026-12-22 |
| Without an HD pack, the title, main menu, results, credits and Concert Hall stop one N64 column short at the right with widescreen on (2 to 3 pixels at 1200x540). | those screens | game | 2026-12-22 |
| A pack backdrop that is narrower than the original or of another height is ignored with no message. | `port/src/gfx/texture.c`, `hd_texture_for_tile` | code | 2026-12-22 |
| Raw N64 offsets in the terrain debug view; only with the WOISTHAN cheat on. | `src/main/terrain_grid_raster.c` about lines 588-613 | code | 2026-12-22 |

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
| Level 13's closing cutscene after a real win. | It plays through when started directly. | 2026-12-22 |
| Every full-screen change on the Thor itself. | Only seen in desktop screenshots. | 2026-12-22 |
| How long a large pack backdrop holds up the picture when it is first drawn. | It loads on the render thread, so a short hitch is possible; not measured. | 2026-12-22 |
