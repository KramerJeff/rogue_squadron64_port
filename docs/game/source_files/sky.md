# main/sky

## Port from build-check

- Matched: `linkVisibleSkySectors` (93), `skyNpcHandler` (579).
- `linkVisibleSkySectors`: `seg` must be built as `(i & 7) * 0x5C + (s32)segments` (member indexing swaps two `addu` operands). `fabsfAsm` used.
- Handler: `sqrtfAsm` (volatile form) matches. `light->dir.x/z` must be read as `*(f32 *)((u8 *)light + 0x10/0x18)` and the two `bodyMesh[0] = instantiateHobObjectByName(...)` stores before reading `gLevelTerrainLight0` through a `u8 *` cast, or the loads/stores reschedule. Case 4 needs a local copy of `arg2`.
- Their `zero`/`k` locals and their `buildScaleMat34` s32 alias were not needed (float literals and the real f32 prototype match).
- `D_main_8003AE10` ("sky") keeps its INCLUDE_RODATA because `loadSkyHorizonHob` (asm) uses it.
- Not attempted: tier B and D functions.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass

Matched `loadTopCloudsAsset` (229) and `updateCloudLayers` (416). New drafts for
`addSkyHorizonScreenRects` (score 4) and `loadSkyHorizonHob` (score 343). Object match.

File-level changes: the `SkyWalker` / `TrailSegment` / camera structs and the local prototypes moved to the
top of the file (the new functions come before the handler). `SkyWalker` now has `unk10`/`unk14` (since renamed `meshMaxY`/`meshMaxX`; horizon
half-extents in 1/256 units, written by `loadSkyHorizonHob`, read by the sprite quad), `groups[16]` (0x5DC),
`hfaces[30]` (0x6DC, `struct HorizonFace`, 0x24 each) and `hverts[30][4]` (0xB14). New local structs:
`WalkerParticles` (the 0x2C90 cloud block at `walker->particles`: 50 `meshdef0_inner` nodes, 50 + 14
`meshdef1`, 14 facegroups, 14 `CloudFace`, the material table at 0x2B44, two 50-byte tables, 4 `CloudLayer`s
at 0x2BB0), `CloudLayer` (height, parallax, x/z scroll, previous x/z, 4x4 tile grid as a union of rows/cells),
`SkyCam`/`SkyRect`/`SkyRectList`/`SkyDrawCtx` (ctx[0] camera, ctx[5] clip-rect list). Includes added:
`main/display_list_builder.h`, `main/asset_subchunk_loading.h`, `main/level_config.h`, `main/192E0.h`, `main/random_numbers.h`; the local `rotateVec3ByMat3x3`
prototype was deleted (conflicted with 192E0.h, call now casts).

### loadTopCloudsAsset - MATCH
- The 14 cloud `meshdef1`s must be their own array (`cloudMeshes[14]` after `meshes[50]`), not `meshes[i + 50]`:
  the target shares one `p + i*0x5C` register for both.
- The loop really clears `p->meshes[i].prev` (not `cloudMeshes[i]`); kept with a `sic` comment.
- Face init needs three address forms, as in the target: `p->faces[i].flags = 0xC`, `(&p->faces[i])->stuffed/
  material`, then a walking `f` (`for (i = 0, f = p->faces; ...; i++, f++)`) for the rest. UV stores in vertex
  order 0, 3, 2, 1.
- Layer loop: nested `if (k != 0) { if (k != 1) { if (k == 2) ... } }` gives the target branch chain and the
  literal order 15, -15, -5, 5; the parallax test is `(u32)k < 2` (sltiu). Zeros via a chained assignment
  `prevX = prevZ = x = z = 0.0f` (swc1 of one f0). The 16-byte fill is an up-counting `for` that gcc reverses.

### updateCloudLayers - MATCH
- `30.0f` must be a literal everywhere (loop-hoisted into fs3; a `size` variable schedules differently).
- Shift loops use `i`/`j` (s2/s0), and the cell loop reuses them (`j` = cell, `i` = column). The cell
  loop is `for (zoff = -30.0f, j = 0; j < 16; zoff += 30.0f)` with `if (count >= 50) break;` first, and the
  inner loop increments `j++, i++, xoff += 30.0f` in its header (the not-visible branch then becomes the
  target's `beqzl` to the continue point).
- Two unreferenced locals (`f32[12]` after `rot`, `f32[4]` before `quat`) are required for the 0x120 frame.
- z-shift fill: `grid.cells[12 + j]` (flat index) keeps it from being reversed; `grid.rows[0][j]` above is
  reversed like the target. Tile index: `&clouds[layer >= 3 ? cell + 7 : cell]` as one expression.

### addSkyHorizonScreenRects - NEW DRAFT, score 4
- Shared float variables: f1 = radius then half-fov, f2 = horizontal length then cot (both callee-saved in
  the target); `marginY` is also reused as the `bottom - h/10` limit. Both margins are `(u16)(x / n)` into s32.
- The vertical branch and the horizontal branch need different variables for the two edge values
  (`a`/`b` vs `xa`/`xb`), and the two maxima in the second vertical sub-branch need their own temporaries
  (`d`, `c`), or gcc stores them conditionally.
- Store order per branch copied from the target (see the draft).
- Left: `a` and `x` trade a3/t0 unless `a` has one more reference; the draft has `r[1].y0 = (a = y + 1)` in the
  last branch for that, which moves the y + 1 temp from v1 to a3 (score 4; 52 without it). Also `li s8,2`
  (the hoisted `i == 2` constant) is one slot early. Tried: declaration orders, a/b/x splits and sharing
  between branches, statement orders, `do`/`for` and angle-select forms. Permuter: two 15-minute runs; the
  second one found the extra `a` reference (the rest of its candidates were noise). A natural source for that
  reference was not found.

### loadSkyHorizonHob - NEW DRAFT, score 343
- Complete and compiling, 540 vs 541 instructions; nearly all of the score is a register-pressure cascade.
- What moved the score: `ABS()` as a macro on the expression (target computes both differences);
  phase 2 as a `for` with the face advance in the increment and `if (!(flags & 8)) continue;` (gives the
  target's `beqzl`); the face's index offset read as `(stuffed >> 16) & 0xFC` in phase 2 (lhu) but
  `(stuffed & 0xFC0000) >> 16` in phase 1 (lw/and/srl); the sector stored in `j` and the inner loop in `k`;
  a separate quad counter for phase 3; `hv` computed once before the phase-3 loop and advanced by 4.
- Left: the target spills the quad counter (sp94, the same slot in phases 2 and 3, so probably one variable)
  and keeps the bufs base (fp), the segment giv (s4) and the wall height (fp) in s registers; ours spills
  those instead. Merging the counters, merging `maxX` with the height, `s16 maxX` and two-pointer forms for
  the face flags (`walker->hfaces[q].flags = 0x18; hf->flags |= 0x80`, which brings back the target's two
  stores) all made it worse overall.
- Needs `getLevelSkySectorMeshFlags/B`, `copyLevelHorizonColor`, `getLevelHorizonBandHeight` and
  `findTextureByName` prototypes (local; `main/level_config.h` lacks the first four).
- `D_main_8003AE10` keeps its INCLUDE_RODATA and `extern` (also used by the handler).

### Header notes for the orchestrator
- `include/main/level_config.h` lacks `getLevelSkySectorMeshFlags`, `getLevelHorizonMeshFlags`, `copyLevelHorizonColor`,
  `getLevelHorizonBandHeight` (defined in src/main/level_config.c).
- `rand()` is declared `u16` in `main/random_numbers.h`; this file uses `(s16)rand() % 7`, which matches the target's
  sign extension.

## Permuter pass (2026-11-29)

- `addSkyHorizonScreenRects`: draft improved from score 4 to 2. The permuter's `f32 (*mp)[3] = m` temp, set at the
  top of the loop and passed to `buildRotationMatrixY`, fixes the early `li s8,2`. Still different: the `y + 1`
  temp lands in a3, not v1. A seeded 20-minute run found nothing better.

## Depth pass (2026-11-30)

- `addSkyHorizonScreenRects`: unchanged at score 2. Measured the cause with the `-dg`/`-dl` dumps: without the
  `(a = y + 1)` hack, `a` (21 refs over 122 insns, priority 4*21/122 = 0.689) loses to `x` (34 refs over 245,
  5*34/245 = 0.694) in global-alloc order, so they trade a3/t0. Anything that gives `a` one more reference, takes one
  from `x`, shortens `a` by one insn or lengthens `x` by two would do it, but no natural source change found: moving
  the `r`/`x`/`y`/`top`/`bottom` statements (sched1 recomputes the same live lengths), `a = y; a -= ...` (folded
  away), `min` inline helpers (no ref change), a float temp for the slope, and a separate `xc` for the last `x &=`
  (drops `x` by 4 refs, too many: x falls below `bottom`/`r`). Computing `b` before `a` does put `a` in a3 and `x`
  in t0, but then `b`/`top` swap a1/a2 and the c.lt.s moves (score 68). Not permuted again (structure unchanged).
- `loadSkyHorizonHob`: not attempted this pass (time went to terrain_sampling). Note for whoever takes it: the draft's
  `HSEG(i)` macro views a `TrailSegment` as a `struct meshdef1`, which the current rules count as a type pun; the
  clean fix is a union (or a `struct meshdef1` view) for `SkyWalker.segments`.

## Depth pass (2026-12-03)

- **addSkyHorizonScreenRects: MATCHED** (was score 2). The last difference was a3/t0 swapped between `a` and `x`.
  Their global-alloc priorities were within 1% (x 34/245, a 21/122). Live lengths are taken after sched1, so the
  order of the rect stores inside the vertical sub-branches decides the tie, even though the final code is the
  same. Enumerating the orders gave 10 that match; the file uses the consistent `x0, x1, y0, y1` order per rect.
  The `(a = y + 1)` hack is gone. The `mp` cast of `m` is still needed (without it the hoisted `li s8,2` moves one
  slot). Things that did not work: a `centerY` local set twice (register birth) fixes a/x but swaps other
  registers (score 14); ternary forms for `c` flip the copy order.
- **loadSkyHorizonHob: draft improved 343 -> 132** (still `INCLUDE_ASM`). Structural changes that the target's
  register and stack-slot map required:
  - `SkyWalker.segments` is `struct meshdef1[16]` (two rings of 8). The `HSEG` macro is gone, and the handler now
    writes `.some_float`; every matched function compiles the same.
  - `q` is merged into `nquads` (one spill slot in the target), reset before the phase-3 `zmemcpy`.
  - `dst` is gone: `f` walks the destination faces. In the horizon loop, `f` is reassigned to the source face,
    then to `&hfaces[nquads]`. That reassignment stops combine from folding `idx` into a copy, so `idx` stays in
    s2 and `f`/`hf` in s1, as in the target.
  - `height` is gone: `maxX` is reused, set from `getLevelHorizonBandHeight` cast to an int-returning function. The
    target adds the result unextended in fp.
  - Remaining: `i = 0` is CSE'd as `move s3,s4` (a copy of `offset`). Reordering the `offset`/`nquads`/`i` inits
    does not change it. `beql` where the target has `beq` on `nquads < 30` and on `gCurrentLevel == 10`. `sllv` in
    the `nquads * 36` giv init. One extra spill. Two-store `flags = 0x18; |= 0x80` forms cost +6 insns.

## Depth pass 16 (2026-12-03)

- **loadSkyHorizonHob: draft improved 132 -> 1** (still `INCLUDE_ASM`, no tricks). The changes, in the order they
  were found, each read from the target rather than guessed:
  - **Phase-3 quad loop: `for (j = 0; j < counts[i]; j++, nquads++)` with `hv += 4` at the end of the body**
    (132 -> 101). The latch increments in the target (hv givs, then j givs and j, then the nquads givs and nquads)
    give the insn order of the three bivs. loop.c builds its biv list by prepending, so the biv found last is
    reduced first: with `nquads++` after `j++`, the `nquads * 36 + 0x6DC` giv init is emitted before the j-giv
    constants 1/2/3, and cse2 no longer turns its shifts into `sllv` by those registers.
  - **The flag stores: `hf->flags = 0x18; ... hf->material = 0; hf->flags |= 0x80;`** (101 -> 34 -> 23 -> 1). The
    target's `li t5,24; move v0,t5; sw t5,0(s1); ori v0,v0,0x80; sw v0,0(s1)` is a load of `flags` that reload_cse
    replaced with the register just stored (`move v0,t5`), and `li t5,24` is the 0x18 constant that loop.c hoisted
    and reload rematerialised. With `|= 0x80` directly after `= 0x18`, cse1 forwards the store and folds to 0x98,
    and flow deletes the first store as dead (gcc 2.8.1 flow has `mem_set_list` dead-store removal). With a store
    to another field of `hf` in between, cse keeps the load, flow keeps both stores, and reload_cse turns the load
    into the move. Final order (store-order sweep): `flags = 0x18; stuffed_data; material = 0; flags |= 0x80;`
    then the colours.
  - **`k = 0;` before `if (nquads < 30)`** (`for (; k < 4; k++)` inside). The target's `beqz` + `move a2,zero` in
    the delay slot is fill_simple taking `k = 0` from before the branch. With `k = 0` in the `for`, it is after the
    branch, reorg's mostly_true_jump sees the branch go to the outer loop's continue label (followed by
    `NOTE_INSN_LOOP_VTOP`, so "likely taken") and emits `beqzl` stealing `i++`. General point: a `beq` where yours
    has `beql`, with a delay-slot insn from the fall-through, can be that insn written before the `if`.
  - **The level-10 else arm: `face_offset = &hfaces[nquads]; face_count = 0; hv = walker->hverts[nquads];
    vertex_pointers[0] = hv;`** (reusing `hv`, statement order from a 24-order sweep). This gives the target's
    three loads first and `beq` + `nop` instead of `beql` stealing the `face_count = 0` store.
- **Left: one register.** The phase-2 `i = 0` is `move s3,s4` (a copy of `offset`, which is also 0) where the target
  has `move s3,zero`. The dumps show how: combine merges `i = 0` into the copied loop test (`0 < face_count`
  becomes `face_count != 0`) and re-emits `i = 0` just before the branch, after `offset = 0`; it is still a
  constant in `.greg`, and reload_cse (between `.greg` and `.sched2`) replaces it with s4, which it knows holds 0.
  So in the target, reload_cse did not know s4 = 0 at that point (a label in between, or the two sets in the other
  order with something else different). Not fixed by: every order of the `unk10`/`unk14`/`offset`/`nquads` inits
  (24), `i = offset = 0` / `offset = i = 0` / `offset = 0` in the for-init, `i = 0` as its own statement, an explicit
  `if (face_count != 0)` guard (adds a test), `f = ...; for (i = 0; ...)`, `offset = 0` at the top of the function
  (then phase 1's `i = 0` is copied from s4 instead). Permuter: one 15-minute run on this version (-j 2), 6300 iterations, nothing better than the base.
- Working notes: `-dS`/`-dR` dumps of the whole file with the Makefile flags (`~/rs64_work/depth16_5AD20/dump.sh`)
  answered every step here in one or two compiles; the variant and statement-order sweep scripts are in the same
  folder (`perm.py`, `variant.py`).

## Depth pass 17 (2026-12-03)

- **loadSkyHorizonHob: MATCHED** (was score 1). The last difference was `move s3,s4` (copy of `offset`) for the
  phase-2 `i = 0` where the target has `move s3,zero`. Cause, read from `.greg`/`.sched2`: reload_cse remembers
  `s4 = 0` from `offset = 0` and rewrites the later constant set `i = 0` as a register copy. It forgets register
  values only at a CODE_LABEL (not at a jump), so the target had a label between the two sets that was gone by
  final. Fix: a dead clamp after `nquads = 0`, `if (maxX < 10) { maxX = 10; }` (maxX is reassigned from
  `getLevelHorizonBandHeight` before its next use, so flow deletes the set and jump2 deletes the empty branch and its
  compare). It is commented with the `TODO(revisit)` owner-approved dead-code line.
  - The test matters for sched2, which runs **before** jump2 and still sees the block end at the branch:
    `maxX < 0`, `<= 0`, `> 0`, `>= 0`, `== 0`, `!= 0` (branch on the register, no compare insn) all leave
    `move s4,zero` one slot late (score 2); `maxX < 10`, `> 10`, `< -20000` (an `slti` compare in the block) match.
    The 24 orders of the `unk10`/`unk14`/`offset`/`nquads` statements with the `< 0` test all scored 2.
  - Identical-arms forms were worse: the two float stores in both arms are not cross-jumped (each arm gets its own
    `.rodata` constant, score 33); `offset = 0; nquads = 0;` in both arms of `if (maxY > maxX)` fixes `i = 0` but
    leaves the maxY reload for the compare and moves the stores into a later sched2 block (score 12).
- No permuter run. Scratch: `~/rs64_work/depth17_5AD20/` (`var.py` variant sweep, `perm.py`, `dump.sh`).

Orchestrator (wave 17): with `loadSkyHorizonHob` in C, the `"sky"` string is a literal at both uses; the
`INCLUDE_RODATA` line and the `D_main_8003AE10` extern are gone. File all C apart from the `fake_func` padding.

## Vec3f cleanup, 2026-12-06

SkyWalker bodyOffset[2] became Vec3f bodyOffset[2] (was Struct3f); 1 region warning fixed. All functions still match.
