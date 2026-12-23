# src/main/terrain_grid_raster.c report

Final state: `OBJECT MATCH` (11 matched in C, 8 still asm, 0 not matching). Compiler is the default as built (gcc 2.8.1 SN, -O2).

## Matched (5 new)
- updateTerrainViewDistance (80): matched on the first try. Uses local externs for gTerrainViewDistance/DEB4, gTerrainViewDistUpperY/C60/80136FBC, and `u8 *gPrimaryViewCamera` (+0x50 read).
- rasterizeEdgeXSpansAscending (93) and rasterizeEdgeXSpansDescending (96): the old hand-work drafts were blocked on FPU regalloc. The fix was to load `z1 = arg1[2]; z0 = arg0[2];` into locals first, then compare with `if (z1 > z0)`, compute the slope as `(arg1[0]-arg0[0])/(z1-z0)`, and reuse one loop var `var_a3 = z0` for both loops (`for (; ...)` and `for (var_a3++; ...)`). Descending also needed `arg0[0] > D_..[arg2]` instead of `<`.
- loadLevelAssets (128): the argument is `s32`, not u16 (no andi). The level-char test needs a `(s32)` cast on gCurrentLevel (`slti`). load_level_hmp is called with THREE args, (0, path, path). The header `include/main/terrain_grid_raster.h` declares `s32 load_level_hmp(s32, char*)`, so I called it through a function-pointer cast. **The header prototype is wrong (it has 3 args).**
- binPolygonIntoTerrainGrid (185): what fixed it:
  - a do-while with a signed pointer compare `(s32)p < (s32)arg0[5]`;
  - floor/ceil as `t = minX < 0.0f; x0 = (s32)minX - t; D_.. = x0;` with separate temp variables;
  - separate loop variables for the 5-point copy loop (j) and the inner clear loop (k);
  - the chained store `D_80130DB0[i][k] = D_80131DB0[i][k] = -0x80;`, which gives the target's hoist and store order.

## Drafts (INCLUDE_ASM + `#if 0 // NON_MATCHING`; all compile when enabled, checked together)
- **terrainRenderNpcHandler, score 4.** Scheduling only: `sw cell, 0x6C(s)` lands after `addiu s0,s2,0x1C` instead of first in the branch.
  - Getting to 4 needed an explicit `case 2: break;`, `u8 cond`, and arg2 taken as `void *argp`, copied to a typed local in case 4 (this fixes the s1/s3 swap).
  - The B4 store really is `s->unkB4 = (s->unk58 & 0xCFFFFFFF) | 0x30000000` (it reads unk58).
  - Adds local structs CutsceneActor (0x118), CutsceneActorArg and CameraHolder (gSceneViewSlots: {?, cam*}).
- **buildVisibleTerrainGridAroundCamera, score 6.** The `fov*pi` product gets tied into $f20 (target uses $f8 as a temp, then divides into $f20), which also shifts the trunc scratch from $f10 to $f8. What already matches:
  - the literal (rodata) order;
  - the statement order (idx first; `x = C50*-4` held in a temp and stored as `v[0]` just before `v[1] = -3`);
  - the struct copy of the camera matrix via `struct Mat4x3Box`;
  - an early `return 0` when cell == NULL.
  Tried without luck: an inline tan helper (degrees or radians argument), separate product variables, and expression reordering.
- **buildGridCellMeshForFace, score 21.** Returns s32 cost (m2c missed the s2 accumulator). Loop 2 hoists `lui` for gTerrainViewCellCountZ/DB4 (the target re-materializes them), and that shifts the arg0 spill-reload register t1->t3.
  - Key fixes: reuse the `lod` variable as `col` in loops 2 and 3; use a separate `m` variable for the colour byte stores; prototype applyWaterTileHeights with s32 params (no andi); put the `face.prev = NULL` before the break inside the loop.
  - Adds local structs GridFace (mesh+0x20), GridMesh and GridNode (0x18, the gTerrainGridNodePool array), plus `extern struct GridNode *gTerrainViewCellNodes[][0x40]`.
- **scanConvertTriangleToSpanTable, score 68.** I replaced the old hand-work draft (score 258) with a rewrite.
  - Key changes: a `while (b.z < a.z || c.z < a.z)` rotate; `arg1[2] > arg2[2]`; span loops walking s16 pointers into C70/D10 with a hoisted per-row limit; `start = arg0[2]` assigned in each branch; the clamp as `if (v > 127) r = 127; else { r = v; if (r < -128) r = -128; }`.
  - Remaining: FPU regalloc in the span loops (v in $f2, not $f4; the target reloads n[1] after the n[2] ternary join).
- **streamTerrainGridCellsByDistance, score 241.** First full draft: the structure, gotos and sorted doubly-linked insert are right. The caller-saved t-register allocation (first/last/count/clip) and the tile-pointer recompute blocks differ. Its return type is `struct GridNode *`.

## Not attempted
- computeGridTileEdgeAdjacencyMasks (505): the old WIP `#if 0 ... #else INCLUDE_ASM #endif` block is left untouched (old shape, incomplete). The second half reads tiles through the separate symbol gLevelTerrainTiles (= gLevelTerrain+4), so it needs `extern struct hmp_tile *gLevelTerrainTiles;`. The ÷3 magic (0x55555556) needs `/ 3` on s32.
- load_level_hmp (620): over 600 instructions.

## Local declarations added (all in terrain_grid_raster.c)
Prototypes for: sinf, cosf, recycleGridCellToFreeList, resetMeshFrameStamp(void*), getLevelMeshFlagsPrimary/Secondary, isTowCableDetached, requestViFlagsSet, requestViFlagsClear, setFogParams, slotDispatcherIter, spawnNpcOfType, skyNpcHandler, getGridCellValueAt, touchGridCell, applyWaterTileHeights, updateGridCellColors, allocAndInitGridCellArray, copyLevelClearColor, initWaterFromLevelData, loadDatFile, load_full_header_image, setClearColor, setFogEnabled, sprintf.

They are declared with local types to avoid pulling in more headers. gGameSettings is declared locally as `struct { u8 pad[0xC]; u32 flags; }`, because game_settings.h is not included.

## Reusable tricks
- An FPU regalloc mismatch on compare-then-subtract code was fixed by loading both compared floats into locals before the `if`.
- A chained assignment `a = b = v` stores the inner target first; use it to steer the order of loop-invariant hoisting and stores.
- When one callee-saved register holds two values in different phases, the original source reused one variable for both.

## Depth pass

Five of the six assigned functions now match. The sixth (streamTerrainGridCellsByDistance) is identical except
for one relocation that has to be fixed outside the file. The file is `OBJECT MATCH`: 16 matched in C, 3 still
asm (load_level_hmp, streamTerrainGridCellsByDistance, fake_func).

- **terrainRenderNpcHandler (304): MATCHED.** The last scheduling difference was `s->unk6C = cell` landing after the
  `gLevelTerrainHeightScale` load. A struct-field store and a scalar global at a fixed address cannot alias (gcc's
  MEM_IN_STRUCT rule), so the scheduler moved it down. Writing the store as `*(void **) ((u8 *) s + 0x6C) = cell`
  (not in a struct) keeps it first. The line has a comment.
- **buildVisibleTerrainGridAroundCamera (207): MATCHED.** The fix was to reuse `a` for the tangent:
  `a = sinf(a) / cosf(a); v[2] = 3.0f / a;`. With `3.0f / (sinf(a) / cosf(a))`, `a` died once and was local, so
  local-alloc tied the `fov*pi` product to it in `$f20`. Once `a` has several sets it is a global pseudo and the
  product gets a scratch register (`$f8`). The trunc scratch `$f10` then follows by itself, because reload prefers
  registers that are never live.
- **buildGridCellMeshForFace (397): MATCHED.** In loop 2, the four-way `||` condition was rewritten as an
  `if / else if` chain, each branch with its own copy of the two store lines. At loop-opt time the copies make the
  loop longer, so loop.c no longer hoists the `lui` of `gTerrainViewCellCountZ/DB4` (the hoist threshold depends on
  insn_count). After reload, jump2's cross-jumping merges the identical copies again. The t1->t3 spill-reload
  difference disappeared with it.
- **scanConvertTriangleToSpanTable (373): MATCHED.** Three changes:
  1. The span loops index `gTerrainSpanMinX[i]` / `gTerrainSpanMaxX[i]` with their own counter `i`, and the
     limit is hoisted as `lim = gTerrainSpanMaxX[i]`, instead of walking s16 pointers. This gives the target's
     "test, then hoist the bases" order.
  2. The rotate condition is `arg0[2] > arg1[2] || arg0[2] > arg2[2]`.
  3. The `?:` inside the products is gone: `v -= n[0] > 0.0f ? (n[0] * (x + 1)) / n[1] : (n[0] * x) / n[1];`, and
     the same for the y term. With `n[0] * (c ? a : b) / n[1]`, fold distributes the conditional and wraps `n[1]`
     in a SAVE_EXPR, which loads it before the branch.

  The clamp is `if (v > 127) r = 127; else if (v < -128) r = -128; else r = v;`. A permuter run on an intermediate
  version (score 16) was stopped early: the hand fixes above got there first.
- **computeGridTileEdgeAdjacencyMasks (505): MATCHED** (the old non-standard WIP block was replaced). What
  mattered:
  - The first loop walks `p = gLevelTerrain.tile_indices` with `p++`, and reads the neighbours through
    `tile_indices[y * width + x +- 1]` / `[x + (y +- 1) * width]`.
  - The second loop is `for (i = 0, t = gLevelTerrainTiles; ...; i++, t++)` with a pointer biv. loop.c then gives
    the target's +0x10 bias on the pointer. `&tiles[i]` / `tiles[i].x` always produced bias 0.
  - The flag-1 tail needs `d` temporaries (`d = b - a; hv7 = a + d / 3; hv8 = a + (d * 2) / 3;`) and this order:
    X, hv7, hv8, then hv13 recomputing `(hv24 - hv4) / 2 + hv4`, then `c = hv18;`, then Z, then `d = c - Z`.
    Without the stores in between, CSE reuses `hv24 - hv4` and the `bltzl` form is lost.
  - Adds `extern struct hmp_tile *gLevelTerrainTiles;` and a `void rs_free(void *);` prototype placed before the
    function.
- **streamTerrainGridCellsByDistance (395): draft, score 241 -> 1, BLOCKED on reloc_addrs.** Instructions and
  registers are identical. Only the relocation of one unpaired `%lo` differs (see "Needs orchestrator" below), so
  the function is back under `INCLUDE_ASM` with the draft beneath it. Enable the draft once the reloc entry has
  been added and the asm re-split.

  What got it there:
  - `getGridCellValueAt` takes **3** arguments. The target's `a3` is `count`, kept in a caller-saved register by
    caller-save, not a 4th argument. The local prototype is now 3 args.
  - `idx = x + row * 64` indexes the hi/lo arrays (`[0][idx]`).
  - In the two failure paths, `gTerrainViewCellNodes[row][x] = NULL` is written explicitly before `goto next`. The
    `-0x80` path keeps `goto empty`. With this, loop.c hoists `&gTerrainViewCellNodes` and reduces the row<<8 + x*4
    giv into s6.
  - The `else if (DB0 >= wd) tile = base + (wd - 1)` orientation, in both places.
  - `while (last->next != NULL) { if (d <= last->next->dist) break; last = last->next; }`, and the same for prev.
  - The prologue order `w, h, dz, wd, base`.
  - Face stores in the order posX, posZ, posY, lod.
  - `if ((node->mesh = getGridCellValueAt(...)) != NULL)`, so the NULL path is not jump-threaded past the
    `node->mesh` reload.
  - The last register rotation (tile/lo/x were s4/s2/s3, target s2/s3/s4) went away once `tile = base;` was
    written in each branch of the first `if`, followed by `tile += ...`. Each branch then refers to `tile` one
    more time, which raises its allocation priority. The idea came from a permuter candidate that split
    `tile = base + DB0`. Declaration order did nothing.
  - Permuter: one run of about 8 minutes (stopped early once the manual fix landed).

## Needs orchestrator (from the depth pass)
- `reloc_addrs.txt`: add `rom:0x43AC8 reloc:MIPS_LO16 symbol:gTerrainViewMinCellX`, re-split, then enable the
  streamTerrainGridCellsByDistance draft. It should then be a full match. In
  streamTerrainGridCellsByDistance, `lw $v1, 0x2DB0($t4)` at 80042EC8 is an unpaired `%lo` (the `%hi` is hoisted
  out of the loop). The C object emits a LO16 relocation there, so this one instruction differs even once the
  registers match.
- The header prototype of `getGridCellValueAt` (if one is added to a shared header) should have 3 arguments.

### Orchestrator follow-up (2026-11-28)
`rom:0x43AC8 reloc:MIPS_LO16 symbol:gTerrainViewMinCellX` added to `reloc_addrs.txt` and the ROM re-split; the
streamTerrainGridCellsByDistance draft is switched on and MATCHES. getGridCellValueAt has no shared header
prototype, so the 3-argument fix lives only in this file's local declaration.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass 16 (load_level_hmp)

- **load_level_hmp (620): MATCHED**, with no permuter and no fork lead (the build-check fork has it only as asm). The
  score went 153 -> 129 -> 52 -> 9 -> 5 -> 0. What decided it:
  - Structure: the tile roughness pass is `for i (tiles) for n = 1..3 for c = 1..3` summing four
    `|h[centre] - h[neighbour]|` terms, each written `d = a - b; if (d >= 0) sum += d; else sum += b - a;`.
    The left/right neighbours are `[(c - 1) + n * 5]` / `[(c + 1) + n * 5]` and up/down `[c + (n -+ 1) * 5]`:
    with `n * 5 + c - 1`, fold puts the -1 into the `lb` offset and loop.c makes 3 outer givs instead of 5. The
    `c`-first operand order fixes the `addu` operand order.
  - The tile count is copied into an `s32` (no `andi` in the loop test); the light loop compares against
    `(s32) light_object_count` (`blez`, not `beqz`).
  - The `_TEX` table fill is `((u16 *) tex)[i * 2 + 1] = 0xFFFF` (target `sll; ori 2; addu; sh 0`); a 4-byte struct
    field folds the 2 into the `sh` offset.
  - **One variable, several roles** (153 -> 9): the target's s2 holds the asset size and the tile sum, s3 the asset
    handle and every loop index, s4 the tile row and the light count. Merging `sum` into `size`, `asset` into `i`
    and the row counter into `n` gave the target's whole s-register map at once.
  - **The last 5 points: `const s32 arg0`.** arg0 is spilled to its home slot `0x88(sp)` and reloaded into `t8`
    before `if (arg0 == 0)`. In the target sched2 hoists that `lw t8` above the last `gWorldLightColor` store
    (which then fills the `bnez` delay slot). Without `const`, the `.sched2` dump shows the reload with true
    dependences on every preceding store (sp counts as a varying address, so the stack slot conflicts with any
    store). A `const` parameter makes its stack home `RTX_UNCHANGING_P`, and `true_dependence` never makes a read of
    unchanging memory depend on a store. Declaring the struct as a struct instead of `Vec3f` changed nothing.
  - The lighting block is read through a local view, `struct LightingView` (count, two `rgba`, then
    `struct light_object lights[]` from 0x0C, so the global light is light 0), and the 4-entry light list at
    `gLevelLights` is a local `struct LevelLight` (0x58: next, prev, active byte at 8, pos at 0x18, dir at
    0x24). `gPrimaryViewLights` points at its head.
  - The local `gGameSettings` view in this file grew a `u8 unk23` at 0x23 (the light loop skips lights with
    `unk0F` set unless `gGameSettings.unk23`).
  - Local prototypes added before the function: `sprintf`, `get_asset_size_extra`, `findAssetAcrossSegments`,
    `setupAssetDma`, `teardownAssetDma` (with `void *` instead of `struct ServiceMessage *`, to avoid including
    `main/asset_dma_manifest.h`), `linkLightToGridCells(void *, s32)` (the definition in grid_cell_mesh takes `DebrisData *`),
    `getLevelTimeLimit`, and externs for `gDataManifestSlot` / `gMainLoopWorkerId`.
  - The header prototype `s32 load_level_hmp(s32, char *)` is kept; loadLevelAssets still calls it through a
    3-argument cast (the third argument is unused).

### Lesson for the worker brief (orchestrator)
- A reload of a spilled **parameter** that the target schedules above a preceding store (where yours stays after it,
  often leaving a `nop` before the branch): declare the parameter `const`. Its stack home becomes
  `RTX_UNCHANGING_P` and sched2 drops the store->load dependences. Check the `.sched2` dump for
  `insn_list` dependences from the reload insn on the stores first (`load_level_hmp`, main/terrain_grid_raster: 5 -> 0).

## Data and bss in C (2026-12-12)

Owns `9E9D0.data.s` 0xC0-0xF0 (0x30 bytes): filler `D_main_8009DE90` (u32 zero word at 0x9EA90), `gTerrainLodDistSq[6]`, `gTerrainViewDistance` 14.5f, `gTerrainFrustumEdgeLength` 16.0f, `gTerrainNearListDistSq` 0.0f, and the pad `D_main_8009DEB8` (u32[2] = 0, 0x00001021). The file-local `extern` lines for these were deleted. OBJECT MATCH.

Filler invented: `D_main_8009DE90`.

## Data and bss (80130C10 0x0-0x63C0)

- Defined 27 globals in target order, before the includes (`gLevelTerrain` and `gLevelClearColor` are declared extern in `terrain_grid_raster.h`, which otherwise puts them first). `struct LevelLight` moved above them; `PR/ultratypes.h`, `common_types.h` and `hmp.h` are included first for the types. Forward `struct GridNode` and `struct hmp_related_linked_list` for the pointer types.
- Fillers: `D_main_bss_80130C64` (u32) and `D_main_bss_80130C68` (u8[8]) after `gTerrainViewDistLowerY`: the next object (`gTerrainSpanMinX`, 0xA0 bytes) sits at +0x60 in the target, the tool would put it at +0x58.
- Removed the file's own `extern` lines for everything it now defines.
- The file's `gWaterWaveAmplitudeWorld`, `D_main_bss_80136FAC`, `gWorldLightColor`, `gFogStartFraction`, `hmpFile`, `D_main_bss_80136FC8`, `gDoublyLinkedNodePool12(FreeHead)` are defined here and stay extern in their other users.

## Aliases

- `gLevelTerrainTiles` = `gLevelTerrain.tiles` (+0x4)
- `gLevelTerrainTexMap` = `gLevelTerrain.tex_pointer` (+0xC)
- `gLevelTerrainHeightScale` = `gLevelTerrain.heightScale` (+0x10)
- `gLevelTerrainBaseHeight` = `gLevelTerrain.origin[1]` (+0x18)
- `gLevelTerrainWidth` = `gLevelTerrain.width` (+0x38)
- `gLevelTerrainHeight` = `gLevelTerrain.height` (+0x3A)
- `gLevelTerrainLight0` = `gLevelTerrain.lights[0]` (+0x48)
- The file's uses of `gLevelTerrainHeightScale` and `gLevelTerrainTiles` now read the fields.

At the Task 8 flip the users in other files (craft_npc_spawning, grid_cell_cache, grid_cell_mesh, sky, terrain_sampling,
radar_display) were rewritten to these fields, the `terrain_grid_raster.h` extern of `gLevelTerrainLight0` was deleted
and the names left the symbol files.
