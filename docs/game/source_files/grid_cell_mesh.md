# src/main/grid_cell_mesh.c report

Compiler: Makefile default (gcc 2.8.1 -O2). `--try-compilers` on reclaimGridNormalBlocks and
updateEdgeCellColors: only gcc281 -O2/-O3 matched. No pin needed. sqrt.s with no NaN check is produced with
a local `static inline f32 sqrtf_inline(f32)` that wraps `__asm__("sqrt.s %0, %1")`. This matches without
-ffast-math, and the asm keeps reorg from moving sqrt into a delay slot, which -ffast-math's builtin did.

## Main blocker: rodata
Every float function in this file is rodata-blocked. Its float literals live in the asm rodata segment
`main/3B420` (yaml `[0x3B420, rodata, "main/3B420"]`, 0x3B420-0x3B4C0, all this file's constants).
`extern const f32` does not work: gcc loads externs with `lui v0` and `lwc1 x(v0)`, but the target uses `$at`,
which only the compiler's own `$LC` literals give. If `main/3B420` becomes `.rodata` of `main/grid_cell_mesh` (and its
INCLUDE_RODATA lines are handled), the score-2 drafts below should match as written. The literal order in the
drafts follows instruction order.

## Matched
- reclaimGridNormalBlocks (69): the key was the tile loop
  `for (i = 0; cell->tiles[i] != 0; i++) { if (i >= 5) break; ... }`. It gives the unrotated `i<5` test plus biv
  elimination with a signed `slt` on the pointer.
- updateEdgeCellColors (63).

## Drafts (all `#if 0`, all compile when enabled; checked by flipping them all on)
- computeGridCellCornerNormals score 2: .text identical, rodata only (256.0f = D_main_8003A820). The neighbour tiles
  needed if/else statements, not ternaries, so cross-jumping merges the tails.
- computeGridCellHalfNormals score 2: .text identical, rodata only (D_main_8003A824).
- terrainPointLightNpcHandler score 2: .text identical, rodata only (0.5f = D_main_8003A8B4). Tricks:
  `s32 msg = arg1 & 0xFFFF`; the release loop written out twice in place (not an inline) using the function's
  locals and `gDoublyLinkedNodePool12` directly; `next = pool[idx].next = gDoublyLinkedNodePool12FreeHead;` (u16
  assignment value gives the andi); `data->rate = arg->rate` before `data->frame = data->frameStart`;
  `data->frame = (frame - i) + start; i = data->frame;`.
- addPointLightsToVertexColor score 18: .text identical, rodata only. Tricks: accumulate form
  `distSq = x - L0; dot = n0*distSq; distSq *= distSq; d = y - L1; dot += ...`; `dot *= 1/sqrt - 1/r`;
  `(u32)` float conversion for the u8 clamps.
- computeTerrainVertexColor score 23: rodata plus one regalloc difference (area-light `radius` gets f0, not
  f2). The area-light path reuses `distSq`/`dot` for |dx|/|dz| and jumps (`goto accum`) into the point-light
  accumulate.
- linkLightToGridCells score 32: rodata plus regalloc (z1 and the constant 2 swap s0/a1; the target copies
  the node pointer for the prev half of the free-list unlink; `addu` operand order). Note that the original
  skips the tilep/idx advance when `link == 0` (a `continue` before the increments).
- linkPointLightToGridCells score 35: rodata plus scheduling (the `mult` for idx lands after `r*r`, adding one
  nop; width ends up in v1, not a2). Tricks: reuse `r` (`r *= r`), loop directly on `z0`, `x1 -= x0` for the
  count, reuse `x0` for the row skip, and `node = &pool[FC0]` before `*out++ = FC0`.
- computeGridCellQuarterNormals score 79: rodata plus the loop-counter `li 1`, which sched1 hoists and
  reload_cse then turns into `sllv`, and the loop's `h*h` getting its own register. Normal geometry is correct.

## Not attempted
- lightGridCellVertices (468): stopped for time after the rest were drafted.
- updateGridCellColors (617): over 600.

## Local declarations added (file only)
- `GridCell` struct (0xB8): next@2, unk6, unk8, tiles[5]@0xA, flags@0x14, unk16, x/z s16 @0x18/0x1A,
  unk30 u8, unk48 ptr, unk54 mesh.
- `DebrisData` (npc data: color[3], pos[3]@0x10, radius@0x1C, cells[64]@0x20, flags@0xA0, frames@0xA4, ...).
- `DebrisMsg`.
- Externs: gGridNormalBlockStack (u16*), 80137A58 (u16), 80137A54 (Vec3f*), 80137A5C (GridCell*), 80136DC0,
  80136FC0, 80139596, gDoublyLinkedNodePool12.
- Includes hmp.h, main/npc_slots.h, main/terrain_grid_raster.h.
- light_object field 0x0E (`intesity_boost`) is used as an "area light" flag. The header name is probably
  wrong.
- npc_cues_emitters.c/explosion_effects.c declare terrainPointLightNpcHandler with a `u16` second parameter. The draft uses `s32`
  (needed for the match), which does not conflict in this file.

## Depth pass

The yaml now gives this file its own `.rodata`, so nothing here is rodata-blocked any more: every draft's
literals are real literals and the rodata layout checks out (no `INCLUDE_RODATA` lines were left to remove).
The file now ends in `OBJECT MATCH` with 10 functions in C and 2 drafts.

Tools used for diagnosis (scratch only): cc1 with `-dc -dS -dl -dg` to see combine/sched1/local/global
dumps. The `;; N preferences:` lines in the `.greg` dump and the sched1 order in `.sched` explained every
register and scheduling fix below.

### Matched
- **computeTerrainVertexColor** (245). The area-light `radius` must be the same variable as the point-light
  `radius = light->size_scale` (one pseudo across both paths), and the area path must compute
  `t = 1.0f - distSq / radius;` / `t = 1.0f - dot / radius;` in each arm and then `dot = sqrtf_inline(t)`.
  With `t = x / radius` the radius pseudo dies in the insn that sets `t`, `expand_preferences` gives it t's
  preferences (f0, f6), and it lands in f0 (separate variable) or f6 (shared). With the subtraction in each
  arm the div result is block-local, radius gets no preference, and the shared pseudo gets f2. A ternary
  `(dot < distSq ? distSq : dot) / r` also produces the two divs but does not fix the register.
  Permuter (900 s on the old form) found nothing.
- **linkLightToGridCells** (280). Use `gDoublyLinkedNodePool12` directly everywhere instead of a `pool`
  local. gcc 2.8 alias analysis lets loop.c hoist the load (all stores in the loop are in-struct or to other
  scalars), and the different movable set changes loop.c's threshold so the constant 2 stays in the outer
  loop. That fixes z1 s0/a1, the hoisted `li 2`, the `addu` operand order and the node-pointer copy at once.
- **lightGridCellVertices** (468, new). It collects up to 9 lights from the cell's node list into
  `lights[10]`, then calls computeTerrainVertexColor for the 25 vertices of a 5x5 grid: out
  `&cell->unk54[k*4]`, normal `*nrm++` from `&gGridCellNormals[cell->tiles[t]]` (tiles[0] corners,
  tiles[1] the 5 mid points, tiles[2]/[3] rows 1/3, tiles[4] the rest, and `nrm[4]` of tiles[0] last),
  x/z `fx + 0.0f/0.25f/0.5f/0.75f/1.0f`, and y `h[k] * hs` with `hs = gLevelTerrainHeightScale * 0.00390625f * 0.5f`.
  Two things were needed: an empty `do { } while (0);` right after `lights[count] = NULL;` (a loop-note
  scheduling barrier that keeps the store ahead of the following loads), and the statement order
  `hs, nrm, h, fx, fz` (which gives h s1 and lights s2).
- **updateGridCellColors** (617, new). The first part is updateEdgeCellColors written out for
  `flags & 0x20`, then the same tile-strip sequence for the cell itself when `unk30 < (flags & 3)`
  (sets `unk54[3] = 1`). Then `base = cell->unk54` or `getWaterCellColors(cell)` when `flags & 0xC0`, a
  node check on `cell->unk1E`, mesh slot `gGridLitColorBufsFrame[--gGridLitColorBufsLeft]` (100-byte entries),
  lights loop `do { ... } while (n != 0xFFFF && pool[n].unk04 == 1 && count < 8);` (with `break`s the layout
  differs), then the same 25 calls as above to `addPointLightsToVertexColor(&mesh[k*4], *nrm++, lights, &base[k*4],
  ...)`. Here there is no barrier, and the order is `fx, hs, h, fz, nrm`.

### Drafts
- **linkPointLightToGridCells** score 35 -> 7. Fixes: `listp = &unk08[idx]` before `x0 = width - x1 - 1`
  (moves the unk08 load early, so width gets a2), `r *= r` moved to just before the z loop, and the tile pointer
  written as `(struct hmp_tile *)((*tilep & 0x1FFF) * sizeof(struct hmp_tile) + (u32)gLevelTerrain.tiles)`
  (index-first `addu`; `&tiles[i]`, `i + tiles` and a char-pointer form all give base-first). cc1's output is
  now instruction-for-instruction the target (`mult t7,a2` directly followed by `mul.s`). The only difference
  is a nop that `tools/modern-asn64.py` inserts between `mult` and the following `mul.s` (its `prev_mul` rule
  treats any multiply pair as the mulmul hazard). A scan of every target `.s` in `asm/` finds 288
  `mul.s/mul.d; nop; mul.s/mul.d`, this one `mult; mul.s` with no nop, and no `mult; nop; mul.s`. A scratch
  copy of the assembler emulation that adds the nop only when the previous multiply was a float one
  assembles this function identically to the target (only the local `.rodata` relocation names differ, which
  check_func treats as equal). See NEEDS ORCHESTRATOR.
- **computeGridCellQuarterNormals** score 79 -> 16. An empty `do { } while (0);` before each of the two `for`
  loops stops sched1 from hoisting the loop counter's `li 1` above the `tiles[n] * 12` shift (reload_cse then
  turned `sll 1` into `sllv` by the register holding 1). That also fixed the loop's h*h copy and the a1/a2/a3
  allocation. What is left is scheduling only: the target has `li a1,1; addiu a2,a3,12` between sqrt and the
  first div of the preceding group (ours: after the stores, because of the barrier), and keeps `i++; slti`
  after the three stores in the loop body (ours: between the two add.s). Ruled out: `i = 1` before the stores,
  `n = ...` moved to the top of the group, a barrier before the `n[0]` stores (28), one at the end of the loop
  body (no effect), `do { } while (++i < 4)`, a `hSq` variable (426), and reusing `i` for the tile index (37).

### Header / struct notes
- GridCell in this file now has `unk1C`/`unk1E` (u16, 0x1C/0x1E) and `s8 *heights` at 0x44.
- `gLevelTerrainHeightScale` (= `gLevelTerrain.heightScale`) must be used through its own symbol in
  lightGridCellVertices and updateGridCellColors, because the target relocates against it. Also added:
  `extern u8 (*gGridLitColorBufsFrame)[100]` and `extern s32 gGridLitColorBufsLeft`. terrain_grid_raster.c declares both as `s32`
  and updateGridCellColors as taking `struct GridMesh *`. Those declarations are local to terrain_grid_raster.c and do not
  conflict here.
- Permuter on computeGridCellQuarterNormals (the score-16 form, 900 s, -j 1): nothing better than the base.
  It has had one pass on this structure.

### Orchestrator follow-up (2026-11-28)
`tools/modern-asn64.py` now inserts the mulmul nop before a mul.s/mul.d only when the previous instruction was
also a cop1 multiply, not after mult/multu. With that, the linkPointLightToGridCells draft is switched on and MATCHES.

## Depth pass 2 (2026-12-03)

- **computeGridCellQuarterNormals** (450) MATCHED, from score 16. The file's sqrt was a non-volatile
  `__asm__("sqrt.s")` (`sqrtf_inline`), which sched1 moves freely. The target's shape (loop `li 1` / `n + 12`
  right after each `sqrt.s`, the loop's `i++; slti` after the three stores) is exactly what a *volatile* sqrt
  produces: nothing written after the sqrt can be scheduled above it. So: the approved `sqrtfAsm` (volatile),
  the two `do { } while (0);` barriers removed, and each `n = &gGridCellNormals[cell->tiles[k]];` moved to
  the top of its group, before `dx` (the target interleaves the `lhu`/`sll`/`lw` of `n` with the float math
  before the sqrt; that is the fork's `o = ...; ES_VEC(o, ...)` order). Matched on the first compile; no dumps
  or permuter needed. Found by comparing with `~/rs64_work/build-check-fork/src/main/grid_cell_mesh.c`, whose
  `SQRTF` macro is volatile.
- The whole file also matches with `sqrtfAsm` in every function, so the non-standard `sqrtf_inline` helper
  is gone; the file now uses only the brief's `sqrtfAsm`.
- File: 12 functions in C, `fake_func_8004CCF8` alignment padding in asm, OBJECT MATCH.
