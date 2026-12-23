# grid_cell_cache

## Port from build-check

Source: fork MikeSemicolonD/rogue_squadron64, branch build-check (b470215). File ends in OBJECT MATCH.

- Matched: terrainTextureLoaderWorker (62), recycleGridCellToFreeList (150).
- Local types: `struct GridCellNode` (0xB8, `gGridCells`), `struct GridLayerNode` (0xC, `gTerrainTexCache`),
  `struct HudTextureRef`, `struct HudTextureRequest`. The two globals are now typed instead of `void *`.
- recycleGridCellToFreeList: the head node address must be written as
  `(struct X *)(idx * sizeof(struct X) + (s32)base)` to get `addu (offset, base)`; `&base[idx]` and `idx + base` give
  the reverse operand order. `u16 cur` plus `s32 idx` copy is needed for the `andi 0xFFFF`.
- terrainTextureLoaderWorker: `size = 0x820;` is set inside the loop (the target keeps it in a saved register).
- Header fix needed: `include/main/texture_loader.h` declares `returnOne_80023334(void)` / `returnOne_8002335C(void)`, but
  they are called with `(u16, void *)`. This file does not include that header and declares them locally.

## Second pass

- Matched `resetTerrainTextureCacheLists` (53). Needed three separate pointer locals (`layers` in the chain loop, `node` for
  the 3-entry reset loop, `tail` for the final stores); with one or two locals the saved/arg registers swap
  (priority depends on use counts per pseudo). `i` is shared by both loops.
- `struct GridCellNode` is now fully typed (prev/next, unk04..unk12, flags, index, col, row, unk1E, unk35, unk40/42,
  unk48, unk4E and `unk54[25]` of 4-byte entries whose byte 3 is set to 0xFF). Size stays 0xB8. It sits at the top of the
  file together with the externs for the globals the new functions touch. `gGridLitColorBufs` is now
  `void *[2]` (it is a {buffer, buffer + 100*n} pair written by `allocAndInitGridCellArray`); `freeGridCellBuffers`
  frees `[0]`, same object.
- `clampGridCellLookup` (153): DRAFT, score 43. Findings:
  - It is a tail-recursive function (`return clampGridCellLookup(col, row)` after creating a missing cell); gcc turns
    that into the `j` back to the label after the prologue. A `while (1)` loop gives a different frame and hoists
    constants.
  - The clamp is NOT a plain clamp: for an in-range `col` and `row >= 0` the original sets `y = height - 1` (via
    `gLevelTerrainHeight`), for `col < 0` / `col >= width` it clamps `row` against `gLevelTerrainHeight` and
    `hmp_context.height` respectively. The draft reproduces this with `goto clampY` / `goto zeroY` and matches the
    clamp section's instruction layout.
  - Permuter gave a no-op `if (row) { cell = &cells[idx]; } else { cell = &cells[idx]; }` around the chain walk, which
    fixes the `col`/`row` register order (s4/s3). Left in the draft (legal C, scheduling trick).
  - Still differing: `x`/`y` in the wrong saved registers (target x=s2, y=s1), the chain-walk `idx` temp in v1 instead of
    v0, and the new cell's `move v0,a1` being scheduled early.
  - Uses `hmp_context` from `hmp.h` (`unk08` is the `u16 *` cell table, `width` 0x38, `height` 0x3A) and
    `hmp_related_linked_list` (`payload` at 8) from `main/terrain_grid_raster.h`. `gLevelTerrainHeight` (= `gLevelTerrain + 0x3A`)
    has to stay a separate extern, the asm names it.
- `allocAndInitGridCellArray` (173): DRAFT, score 44, size 173 = target. Loop structure and every store match; what
  differs is register choice: target keeps the malloc result and the later 3-cell pointer in a0 and counters in a1
  (mine a2/a0), and uses a bound copy in a2 for the `gGridNormalBlockStack` table loop. Tricks that mattered:
  `count * 8 + count * 2 + 1` (shares `count * 2` with the `gGridNormalBlockCount` store), a separate counter `k` for the
  first loop, three separate pointer locals, `n = gGridNormalBlockCount` before the table loop. `rs_malloc` comes from
  `main/main_heap.h` (now included).
- Header notes: none needed. `main/grid_cell_cache.h` still declares `allocAndInitGridCellArray(s32)` and has no entry for
  `clampGridCellLookup`; its return type is `struct GridCellNode *` (local type) and args are `(s32, s32)`.

## Depth pass 2 (2026-11-29)

Matched `allocAndInitGridCellArray` (173), `clampGridCellLookup` (153) and `getGridCellValueAt` (272). New drafts:
`loadLevelTextureCache` (204, score 1) and `touchGridCell` (470, score 66). The file ends in OBJECT MATCH.

Struct changes (local to the file; offsets unchanged, every matched function still matches):
- `struct GridCellNode`: `unk0A..unk12` became a union `u`: `slot[6]` at 0x0A overlapping `s.flags` at 0x14.
  `getGridCellValueAt` reads `slot[5]` (the flags word) at the end of its slot loop, as the original does; the union
  keeps that read defined. Also named: `unk1C` (texture map entry), `unk30[5]`, `unk36[5]`, `s8 *unk44` (the tile's
  height values), `unk4C`, and `unk50` is an f32.
- `struct GridLayerNode`: `materialId` (4), `tlutId` (6), `unk08` (8), `isLoaded` (0xA). It is the same record as
  `struct HudTextureRef` (the entries of `gTerrainTexCache`); the two were not merged.
- New `struct LevelTexCache` (0x136C: `texture_entry`, `material_entry`, 0x1000 pixel bytes, palette), built from
  `textures.h`. `HudTextureRef` / `HudTextureRequest` moved up next to the other structs.

`allocAndInitGridCellArray`: MATCHED (draft was 44).
- Every loop writes through the globals (`gGridCells[i].index = i`, `gGridNormalBlockStack[i] = i * 5 + 1`,
  bound `i < gGridNormalBlockCount`) instead of through locals. gcc hoists the global loads out of the loops and cse2
  replaces them with the stored values, which produces the target's copies (`move a2,a0` for the bound, `move a0,v0`
  for the table pointer). The table value is a giv (`i * 5 + 1`), not a running `val += 5`.
- `head[i].field` in the 3-cell loop (one giv) instead of `head++` (two givs), and the first loop uses `i`, not `k`.
- `cell = &gGridCells[3];` written before `gGridNormalBlockCount = count * 2;` (order of the `%hi` loads).

`clampGridCellLookup`: MATCHED (draft was 43).
- Separate `y = 0` statements in the col < 0 and col >= width paths instead of `goto zeroY`. That gives y more
  references than x (y s1, x s2); jump2 cross-jumps the copies back into one block.
- The chain walk as `while (cur != 0xFFFF) { cell = &gGridCells[(u16)cur]; ... }`; this replaces the
  permuter's `if (row) A else A` from the earlier draft.
- A `do { } while (0)` around the col < 0 block (from a permuter run on the score-21 version): flow weights the
  references inside it as loop references, which raises row from 10 to 12 references (checked with `-dl` dumps) and
  gives row s3, col s4.
- A `do { } while (0)` around the last three stores keeps sched1 from moving the return copy `move v0,a1` above them.

`getGridCellValueAt`: MATCHED (not drafted before).
- `i = unk08[idx]; entryIdx = i;` (u16 plus s32, the same pattern as in clampGridCellLookup) for the entry tests.
- A separate `s32 link` for the unk04/unk06 relinking, the list walk through `gGridCells[cell->next]`, and
  the pool node written as `gDoublyLinkedNodePool12[i].field` expressions instead of through a `node` pointer.
- The slot-copy loop is `for (;;)` with a block-scoped local (`u16 slot`), so gcc does not rotate it (probably
  because the block's BLOCK_BEG note stops the exit-test scan in expand_end_loop; not checked in the gcc source), and its second exit is `goto done` so that the back jump is not
  inverted by jump.c. `i = 0` sits before the `if (slot[0] != 0)` guard.
- The always-false `(tile_indices[idx] & 0x1FFF) == 0xFFFF` test is in the original and kept.

`loadLevelTextureCache`: NEW DRAFT, score 1.
- It contains the body of `resetTerrainTextureCacheLists`, written out with the function's own `i`: the target keeps
  that counter in s1 for the whole function. A `static inline` copy gave score 78.
- `(u32)(getTextureArenaFreeBytes() - arg0) / 0x840` (the target divides unsigned), the palette as one chained
  assignment `pal[i*3] = pal[i*3+1] = pal[i*3+2] = i << 4` (store order +2, +1, +0), `material_type = 1` before the
  two byte stores (one `li v0,1` reused through a lowpart), and `getMaterialTlutSlot(...[i].materialId)` instead of
  a local.
- Left: the pixel loop `for (i = 0xFFF; i >= 0; i--) cache->pixels[i] = i;`. The target strength-reduces the address
  (pointer decremented in the `bgez` delay slot); here loop.c prints "giv of insn ... not worth while, 0 vs 4"
  (benefit 2 minus add cost 2) and recomputes `cache + i`. Tried: do-while, `while (i--)`, `i > -1`, `(u8)` casts,
  byte-pointer and index-first forms, a pointer local, an up-counting loop, a permuter run (nothing better than base).

`touchGridCell`: NEW DRAFT, score 66 (target 470, draft 469).
- Structure, every branch and the call sequence match. Tricks already in it: `slot` is reused for the texture-map
  index (the target keeps both in t1), `entry`/`e` (u16 plus s32) for the second map lookup, the map base read into
  a local `map` before indexing (from a permuter run), and two `do { } while (0)` wraps (tile index load, pool
  `unk06 = i` store) that raise `i`'s weighted reference count so that `i` gets s0 and `cell` s1.
- Left: one instruction (the target computes `unk1C << 1` into a1 and copies it to t1; every form tried here shifts
  straight into t1: `* 2`, `+`, an s32 temporary, a u16 temporary), and register choice of short temps (the 0xFFFF
  constant in a2 and the A5C pointer in a1 in the first branch, the pool node pointers in the free-node pop).
- To enable it, replace `INCLUDE_RODATA("asm/nonmatchings/main/grid_cell_cache", D_main_8003A810);` (0.5f, which the C emits)
  with the three padding words that follow it in the original:
  `__asm__(".section .rodata\n.word 0xAFB005A8\n.word 0xAFA70564\n.word 0xAFA00010\n.section .text\n");`
  With that check_func reports no rodata problem. `gLevelTerrainTexMap` (= `gLevelTerrain.tex_pointer`) and
  `gTerrainTexLoadCount` (s32 counter) are declared as externs because the asm names them separately.

Nothing outside the file is needed.

## Depth pass

- **loadLevelTextureCache: MATCHED (204 insns).** The pixel loop now counts up (`for (i = 0; i < 0x1000; i++)`).
  loop.c reverses the loop, and the giv of a reversed biv must be strength-reduced, which gives the target's
  pointer decrement in the delay slot. A count-down loop leaves the address giv "not worth while, 0 vs 4".
- **touchGridCell: score 66 -> 6**, draft only. It is the right size (470 insns). Steps, in order:
  - Region A: a separate `pool` pointer for the else branch, instead of reusing `cells`.
  - Region B (unlink): `nx` and `pv` are s32 locals, each checked against 0xFFFF before its store (52 -> 30).
  - `layer->prev = 0;` comes before `gTerrainTexCache[0].next = entry;` in both places, which fixes the
    scheduling of the sh zero store.
  - Region C: entry is a separate `s32 ent`.
  - The missing insn: `tex = (u16 *)(cell->unk1C << 1);` before the `== 0xFFFF` return, then `slot = (s32)tex;`
    after it. Combine cannot merge across the branch, which gives the target's `move t1,a1`. Holding the shift in
    `tex` shares tex's pseudo, so it gets a1.
  - `do { } while (0)` around the second tex_pointer reload, and val read into `nx` (live in region B).
  - What still differs is regalloc in the tex-map block: base a2 (target t2), first tex load a1 (target v1) and
    `&tex[slot]` v1 (target a2).
  - Tried without success:
    - An inline helper for region C (55).
    - A `node` split for region B (30).
    - A `ctx` pointer to gLevelTerrain (22/29).
    - Declaration reorders.
    - Routing `&tex[slot]` through map/tex/link/cells/pool/tile/layer (6-27).
    - Variant s11b, which reads tex_pointer through a cast instead of via `tex`: 11, with val/tex1 right but the
      base, constant and address wrong.
  - Two permute_func runs found nothing better (base 75, about 5 min; base 55, about 15 min).
  - Enabling it still needs the INCLUDE_RODATA -> padding-words swap above.

## Depth pass (wave 16)

`touchGridCell`: UNCHANGED at score 6. The draft is back under its `INCLUDE_ASM` with the same body.

What the remaining diff is, from `-dl -dg` dumps (pseudo numbers from the draft as it stands):
- Global-alloc order in the block: nx (87) a0, tex (96, the shift and both tex_pointer loads) a1, the `&tex[slot]`
  address A (447) v1, the base B (442) a2, `slot << 1` (446) a3, the 0xFFFF constant (441) t0, slot (83) t1.
  Target: A a2, B t2, first load v1, `slot << 1` a3, constant t0. So in the target both A and B skip v1 and a1 even
  though, in the final code, nothing else is live in a1 during B's life (B's last use is the load into a1) and only
  the first load is in v1 before A is born. That points at conflicts in the sched1 order or at pass-0
  `regs_someone_prefers` exclusions, not at anything visible in the final schedule. B also has to skip t0, which is
  allocated after it (priority 3 refs / 50 insns): B's own priority is 4 refs / 22 insns with the `do { } while (0)`
  (3 / 22 without it), so it cannot simply be ordered after the constant.
- With a separate variable for the first load (score 11) the first load is v1 and the shift a1 as in the target,
  but B then takes a1 and A v1: sched1 always puts the `slot = shift` copy first in the block, so the shift never
  conflicts with B.
- Putting the shift after the `== 0xFFFF` return (so dbr could steal it into the delay slot) reloads `unk1C`
  after the branch and shifts straight into t1 (13-14).

Scripted sweeps (scratch generators in `~/rs64_work/depth16_48A50/`, about 0.6 s per compile), none below 6:
- Role assignment in the block (about 1600 combinations): which variable holds the shift, the first tex_pointer load,
  the address, the loaded value and the second load (tex, map, link, tile, pool, nx, pv, ent, e, entry, tileIdx, i
  and fresh locals), cast-expression forms, store through the expression or through the address, slot copy before
  or after the first load, with and without the `do { } while (0)`. Best 6 (the current form and an equivalent
  `pv` address variant); next 7-8.
- `do { } while (0)` on every subset of the eight statements of the block (256): best 6.
- A separate u16 for the slot of this block and the tail instead of the function-wide `slot`: 28.
- One permute_func run on the current draft (-j 2, 900 s, about 6900 iterations, base 40 in permuter units):
  nothing better than base. With the two earlier runs that makes three; do not permute this draft again without a
  restructure.
- Not tried: reading gcc 2.8.1's `global.c` (`find_reg` pass 0, `prune_preferences`) to work the exclusions out
  exactly; the tarball is on ftp.gnu.org and would settle which pseudo the target makes prefer v1/a1.

## Depth pass 17

`touchGridCell`: UNCHANGED at score 6. The draft is back under its `INCLUDE_ASM` with the same body and
note; the file is `OBJECT MATCH`. Scripts and variants are in `~/rs64_work/depth17_48A50/` (`gen*.py`, `xc48.py`).

New observations (pseudo roles: S = the `unk1C << 1` shift, F = first `tex_pointer` load, B = the
`&gLevelTerrain` base, I = `slot << 1`, A = `&tex[slot]`, K = the 0xFFFF constant, T = second load):
- The target's B is `t2` in both the tex-map block and the tail. A single `struct hmp_context *ctx` set in both
  places (one pseudo, union of both conflict sets) gives the right picture in principle, but its priority
  (8 refs / 70 insns) puts it ahead of K and the tail's `%hi(gTerrainTexCache)` pseudo, so it takes `t0`
  (score 20, with or without a separate F). 64 combinations of where ctx is set and which regions use it: none
  below 6.
- One permute_func run on that ctx form (-j 2, about 15 min, base 105 permuter units): it only undid the tail ctx
  (60 = the old draft). Do not permute the ctx form again.
- **A long-lived pointer for A** (`cells = (void *)(slot * 2 + (s32)tex0);` with a separate `u16 *tex0` for F, store
  through `cells`, the `do { } while (0)` on the second load) gets F = v1, I = a3 and K = t0 right for the first
  time (still score 6): A no longer takes v1 because `cells` also lives in region A. What is left there: A a1
  (target a2), B a2 (target t2), i.e. both still need a1 blocked. In the target `cells` itself is a1 in region A, so
  A is not `cells` in the original. Sweeps over A in {cells, pool, link, layer, tile, map, e, pv, ent}, B in a named
  local (same set plus fresh `p`/`q`), the second-load variable (tex, map, link, pool, tile, cells, layer), `&x[slot]`
  versus integer forms: about 450 compiles, best 6.
- `do { } while (0)` on the two K compares (raises K above B): K is allocated before B, but B still takes a1 (S is
  dead before B is born and T is born when B dies), so 11.
- Holding the region-A 0xFFFF constant in the same s32 variable as A (one-variable-several-roles guess, since the
  target uses a2 for that constant): 467-468 insns, 42+. Not it.
- Indexing the first load with S directly (`tex0[(s32)tex & 0xFFFF]`, `(u16)(s32)tex`, slot copied after the load,
  on the theory that the target's `andi v0,t1` was `andi v0,a1` before reload_cse and S lived until the andi, which
  would block a1 for B): the `move t1,a1` disappears and the block grows (472-473 insns, 27-33).
- Reasoning that remains open: in the final schedule nothing in a1 or v1 overlaps A, and nothing in a1 overlaps B, so
  the target's conflicts must come from a pre-sched2 order (or pass-0 `regs_someone_prefers` exclusions) that the
  C forms tried here do not reproduce. Reading gcc 2.8.1 `global.c` (`find_reg`, `prune_preferences`,
  `expand_preferences`) and `reload1.c` (`reload_cse_simplify_operands`) would settle which; no source is on this
  machine.

## Depth pass 20

- **touchGridCell: MATCHED** (470 insns). The file is now `OBJECT MATCH` with every function in C; the
  `INCLUDE_RODATA` for `D_main_8003A810` is replaced by the three padding words, as the earlier passes described.
- Mechanism (worked out from the `.greg`/`.sched` dumps and a global-alloc simulator that reproduced the compiler's
  choices with no mismatches). Target registers in the tex-map block: shift a1, slot t1, 0xFFFF t0,
  `&gLevelTerrain` base t2, first tex_pointer load v1, slot<<1 a3, entry address a2, value a0. Three changes,
  each needed (removing any one gives score 3, 6 or 74):
  1. **Role-merge for a preference.** The address `&tex[slot]` could only get a2 through a hard-register
     preference. An integer address variable `ofs` that also holds the tile offset `i * 2` earlier (where its
     pseudo is copied to an a2 call argument) carries that preference, and writing `ofs = slot * 2 + tex_pointer`
     also fixes the `addu` operand order. `ofs = i * 2` has to sit inside the existing tile do-while, or the
     tile block's schedule changes (score 74).
  2. **NULL-check dead store to extend a life.** `if (tex == NULL) { nx = 0; }` after `ctx = &gLevelTerrain`
     keeps the shift (held in `tex`) live past ctx's birth, so ctx conflicts with a1 and is pushed to t2. flow
     deletes the store and jump2 the empty branch; no code is left. A store of `tex` itself (`tex = NULL`) scores 3.
  3. **do-while to raise priority.** `do { if (ent != 0xFFFF) ... } while (0);` doubles the 0xFFFF constant's
     refs so it outranks ctx and takes t0 first. A do-while around the `unk1C == 0xFFFF` return instead works too.
- A named `ctx` pointer is needed (spelling `gLevelTerrain.tex_pointer` directly scores 3); a separate
  temporary for the first tex_pointer load is not.
- Tried and rejected: merging ctx with the tail's base (ctx and the constant swap t0/t2, since ctx's priority beats
  both), merging the address with the tail's request pointer (changes the tail schedule), and many shift/temporary
  forms of the first load (score 6-11).
- Lessons for the brief: a variable that plays two roles inherits the earlier role's hard-register preference; a
  dead store behind a NULL check can extend a value's life across another pseudo's birth without emitting code.

## Data and bss in C (2026-12-12)

Owns `9EAD0.data.s`: `gTerrainTexLoadCount` (s32 0) and the non-zero pad `D_main_8009DED4` (u32[3]). The `extern` for `gTerrainTexLoadCount` was deleted. OBJECT MATCH.

## Data and bss (80136FD0 0x640-0xAB0)

Converted in Task 8: all 17 symbols defined before the includes in target order (`grid_cell_cache.h` declares four of
them out of order), with filler `D_main_bss_80137618` (u8[8]) after `gTerrainTexCache`; the structs
`TerrainTexCacheEntry`, `TerrainTexCacheRef`, `TerrainTexLoadRequest` moved above the includes, plus `PR/os_thread.h`.
`OBJECT MATCH`.

- `gTerrainTexCacheSizeLow` is the low halfword of `gTerrainTexCacheSize` (+0x2) and `gGridNormalBlockCountLow` that
  of `gGridNormalBlockCount` (+0x2). The original code reached each halfword as a separate symbol, so gcc did not see
  it alias the word. As a union (word + `{u16 hi, lo}`) gcc reloads the word after stores (DIFF 31/116/32 in
  `allocAndInitGridCellArray`, `loadLevelTextureCache`, `resetTerrainTextureCacheLists`); as
  `((u16 *)&gTerrainTexCacheSize)[1]` the scheduling differs (DIFF 18 and 10).
- So both stay `extern u16 ...Low;`, resolved by `provisional.ld` (`gTerrainTexCacheSizeLow = gTerrainTexCacheSize +
  2;`, same for `gGridNormalBlockCountLow`) and kept in the symbol files (Ruling 18).
- `gLevelTerrainHeight` and `gLevelTerrainTexMap` (aliases into terrain_grid_raster's `gLevelTerrain`) are now
  `gLevelTerrain.height` and `(u16 *)gLevelTerrain.tex_pointer`.
