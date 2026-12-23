# src/mission_overlay/radar_display.c (radar)

Final: `check_func.py src/mission_overlay/radar_display.c` -> 12 matched in C, 3 still asm (2 real + fake_func), OBJECT MATCH. Default compiler (gcc 2.8.1 -O2).

## Matched (7 new)
- rasterizeRadarTerrainColumn (107), rasterizeRadarTerrainRow (93): the CI4 radar is drawn from HMP tile heights, `(h[0]+0x80)*16/22 & ~0xF | (u8)(h[2]-0x80)/22`.
  - The asm reaches `gLevelTerrain` (struct hmp_context) and also the separate symbols `gLevelTerrainWidth` (= .width) and `gLevelTerrainTiles` (= .tiles). I declared them as separate externs (`u16`, `struct hmp_tile *`) because relocs are compared by name.
  - Column: compute `col = &colorIndexes[x & 0x1F]` early, and load `tiles = D.tiles` before the loop. Row: `tiles = gLevelTerrainTiles`. Use `if (x >= width)` for the clamp branch order.
- recenterRadarOnPlayerCraft (43): the old `#if 0` draft ("matches but return type of getPlayerPosition is wrong") matches as written with the header's `f32 *getPlayerPosition(s32)`, so I enabled it.
- renderRadarMinimap (207): for the dot-restore loop, index `radar->dotBackups[i].field` directly. A temp pointer moved the 0xC38 offset into the pointer. The matrix copy is a struct copy through `struct RadarMat43 { f32 m[4][3]; }`. Bare `sqrt.s` uses `sqrtfAsm`.
- placeRadarDots (235): `pix` must be `u16`, which fixes the CSE of the backup indices. Write `count = i = 0;` for the init order. Write each bound as the full expression `2.0f * (craft[0] * 0.5f) - 28.8f` rather than through x/z temps; that fixes the float regalloc. Use a separate pointer `q` for the last nibble write so it does not cross-jump with the 0xE single-pixel path.
- findClosestRadarContactAndSetSweep (238): reuse one `dist` variable for the final lerp factor. Split `dist = ...; dist *= 1.5625f;`. A `goto sweep` into the final `if (DC8 >= 0)` body is needed for the target's DC8 reload layout.
- updateRadarMapTexCoords (299): a float-to-u32 conversion pattern (the `2^31` compare). Needed: `f = 2.0f * (f - (s32)f);` as its own statement; the angle built step by step (`a = i + 1; a *= M_PI_F; a *= 2.0f; a /= 8.0f; a -= M_PI_F / 8.0f;`); the previous point `pu`/`pv` declared `s16`; and `face->tc[2][0] = pu = (u32)(...)` written as a chain.

## Drafts
- renderRadarSweep (441), score 33. Everything is right except the loop head. The target computes `x = start + 0.5f`, copies it to a second freg and truncs both (one gives seg, one gives frac). gcc CSEs mine into one trunc. Also the 3 hoisted loop constants (0.5, 4096, 1.0) are permuted across f14/f16/f18. Tried: an `x` temp, `frac = x; frac -= (s32)frac`, a `radarFracf` inline, and computing seg from the expression separately. Must-keep tricks: `t` reused for the asinfApprox base; the do-while inside `if (start < end)`; the `v[(i0 + 1) % 8]` inline index in the end block.
- initializeRadar (568), score 37 (32 when both drafts are enabled). It returns `struct Radar *` (the final stores go through v0 = radar). The args are `struct meshdef0_inner **, Mat4x3 **`. The name copy is `strcpy(material_name, "radar_disp")`, which gcc expands to an 11-byte block move. The remaining diff is in the 16-face init loop: the target's address giv for the face fields is based at face+0x23 (color.a), and mine at face+0x08. There is also a small branch-order difference in the color if/else. Tried: array indexing, recomputing the face pointer per iteration, and a `tex` temp. None of them fixed it.

## Local types and externs added (all in the .c)
- `struct RadarVec3`, `struct RadarTargetSource` (u16 npcIdx @6, pos @0x10), and an extended `struct UnkRegisteredObject` (pos @0x10, unk2C, objective requirement fields @0x30-0x44). I moved it to the top of the file; registerRadarObjectiveMarker still matches.
- `struct RadarFaceView` (radar_face with s16 vi/tc and rgba color), `struct RadarMat43`, `struct RadarCamRef` (u16 @4 of gPrimaryViewCamera).
- Externs: gLevelTerrain/DC4/DF8, gPlayer0FlagWord (u16), gHudOpacity (f32), gObjectiveCounts/Booleans, gMissionFlags, `gCurrentLevel` (as s32).
- New includes: hmp.h, game_settings.h, main/npc_slots.h, main/bss_80139020.h, rs_math.h.

## Header issues noticed
- `include/mission_overlay/hud_targeting.h` declares `isBombSightActive` as returning s32, but the callers mask the result with 0xFF, so it really returns u8. I declared it locally as u8 (I did not include that header).
- `reloadMaterialSlot` is declared void in texture_loader.h but returns u16 (already known). That was harmless here.
- renderRadarSweep and initializeRadar use `struct facegroup.face_offset` as `struct face *`. I cast where needed.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass

Both drafts match; the file is `OBJECT MATCH` with all 14 real functions in C (only `fake_func_800C64A4` stays asm).
No permuter. Both fixes came from the `.cse` / `.lreg` / `.loop` dumps and the build-check fork's shape.

- **renderRadarSweep (414), 33 -> MATCH.**
  - Loop head (the double trunc): `frac = x` written as a no-op if/else with identical arms
    (`if (n > 0) frac = x; else frac = x;`), then `seg = (s32)x; frac -= (s32)frac;` after the join. The join
    flushes cse's knowledge that frac == x, so the second `trunc.w.s` stays. jump2 merges the arms, so no code is
    left. A single copy arm was NOT hoisted by jump1 here.
  - Forms that failed: `do { } while (0)` around `frac -= (s32)frac` (cse1 still merges), a `do`/`while (0)` inside a
    `static inline` frac helper, and putting the copy and the trunc together in each arm. With `frac = x; seg = (s32)x;`
    in the arms, cse makes `frac` the canonical register (it lives longer) and the trunc reads the copy; with
    `seg = (s32)x; frac = x;` the trunc schedules before the `mov.s`.
  - Hoisted constants (0.5 / 4096 / 1.0 in f14 / f18 / f16): `do { x = end + 0.5f; } while (0);` in the end block. Its
    loop-depth weight lifts the hoisted 0.5f pseudo's global-alloc priority (in `.lreg` all three had 5 refs, so
    live length decided the order). One level used as a block boundary, not stacked.
  - The end block needs its own `frac2` (reusing `frac` gives 411 insns), and `next = i0 + 1;` right after that
    do-while with `v[next % 8]` at the uses, which puts the `addiu`/`move` before the trunc.
  - Main loop: `next = i0 + 1; next %= 8;` (one pseudo, which fixes a0/v1), and `face--; n++;` in that order. Both
    come from the fork.
- **initializeRadar (559), 37 -> MATCH.**
  - In each colour arm, `face->unk08 = texId << 16;` comes first, before the colour bytes; jump2 then shares the
    `sll`/`sw` tail, as in the target.
  - `face = (struct RadarFaceView *)radar->faces;` is its own statement between the `face_offset` and `face_count`
    stores. This gives the target's `addiu v0` / `move a1,v0` and the giv based at s2+0x0A1B. Writing
    `face_offset = (face = ...)` drops the `move` (score 4).
  - The loop increment is `face++, n++` (`n++, face++` scores 2). The fork had the arm order and the increment order.

Nothing is needed outside the file.

## Data and bss

Data: `gRadarNearbyNpcRadius`, `radarBlipCategoryColors[20]`, the three palettes (`u8[0x30]`), pad `D_mission_overlay_8010A088`. Bss: `gRadar`, `gRadarNearbyNpcCounts[8]`, `gRadarObjectiveMarkers[32]`, `gRadarObjectiveMarkerCount`. To put the counts at +0x10 two unlabelled pads are needed after `gRadar` (a 4-byte `D_mission_overlay_8010BFE4` then `u32 D_mission_overlay_8010BFE8[2]`); one 12-byte pad lands at +8 under the 8-byte rule. No aliases. `check_func`: OBJECT MATCH.
