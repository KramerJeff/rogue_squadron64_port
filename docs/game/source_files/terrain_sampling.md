# terrain_sampling report

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- isTerrainCellBlockedAtWorldXz (126): MATCH on the first try. Local struct TerrainGridInfo for
  gLevelTerrain. INCLUDE_RODATA D_main_8003C8C4 removed; its two padding words are
  `const u32 D_main_8003C8C8[2]`. The `fx = ix / 4; tx = fx; fx = ix - tx * 4; ix = tx;` sequence is kept as they
  wrote it (odd but defined).
- Their versions of sampleTerrainHeightAtWorldXz and intersectRayWithHmpTile are tier C (barriers, register pin) and
  were not ported.

## Depth pass

Local types added: `TerrainGridInfo` gained `heightScale` (+0x10), `baseHeight` (+0x18) and `rows` (+0x3A);
`HmpTile` (the 0x1E-byte HMP tile, `s8 h[5][5]` at +5, see `docs/game/hmp_files/hmp.md`); `TerrainNormal` (3 floats).
Externs `gLevelTerrainBaseHeight` (= grid +0x18, used by name in the asm), `gLevelTerrainWidth` / `..DFA`
(= stride / rows, used by name in raycastTerrain). `sqrtfAsm` helper (bare `sqrt.s`). A prototype for
intersectRayWithHmpTile so the NPC draft compiles on its own.

- sampleTerrainHeightAtWorldXz (252, really "terrain height + normal at x,z"): MATCH. Needed: 2D `h[fz][fx]` indexing
  (flat pointer arithmetic folds the offsets), the s32 `ix`/`iz` locals reused for the two height deltas, and
  the height built in three statements (`h = a; h += b; h += c;`, then `h *= scale; h += base;`).
- sampleTerrainSurfaceAtWorldXz (580, smooth-normal version of the above, gathers a 4x4 `s8` neighbourhood
  including the neighbouring tiles): draft score 5. What moved it: the three vertex normals have to be one
  `TerrainNormal nrm[3]` array (separate arrays get 8-byte aligned and the frame grows), `s * s` written inline
  (a named `s2` swaps fs regs), `if (ix > 0) nb = ...; else nb = cell;` for the left neighbour (the
  `nb = cell; if (...)` form lets CSE carry `fz*5` across and shifts every int register), and using
  `n[1][2]` / `n[2][1]` directly instead of an `h0` copy. Left: the reload of `z` from its arg slot is placed
  just before its store instead of ahead of the other stores (out-of-range block and final out[0..2]). Tried
  ~25 store orders and one permuter run (900 s, no gain beyond reordering the final stores).
- intersectRayWithHmpTile (179, ray vs. the 32 triangles of one tile, returns the hit fraction): draft score
  130. The target strength-reduces four separate index givs (5j, 5j+1, 5j+5, 5j+6); flat indexing folds them into
  one base + constant offsets (130, 14 insns short), 2D indexing gives three givs (143, right size). The fp
  allocation then needs one more register than the target and spills `(j + 1) - z0`. Tried: e1/e2 as s32,
  den before num, swapped e1/e2 statements.
- raycastTerrain (742, a DDA walk over the terrain grid calling the tile ray test per cell, then
  sampleTerrainHeightAtWorldXz at the hit): new complete draft, score 393, 5 insns short. Moved it: py/dx/dy declared
  first (spill slot order), one result and one fx/fz variable per branch (a shared one occupied ft1 and pushed
  `sx` to the stack), `&grid[k - 1]` index form, `!(r >= 1.0f)` in the first branch. Left: t/zero constant in
  swapped fp regs, the hit-tail blocks laid out differently, and one instruction below that cannot match
  without a reloc fix.

Needs outside the file (orchestrator):
- `reloc_addrs.txt`: `rom:0x69AD4 reloc:MIPS_LO16 symbol:gLevelTerrain` (the `lw $v1, 0x6DC0($v1)` in
  raycastTerrain uses the `%hi` set at 0x69968 but splat left it unrelocated), then re-split.

## Drain pass 2 (2026-11-29)

`rom:0x69AD4 reloc:MIPS_LO16 symbol:gLevelTerrain` is in; `raycastTerrain` goes from 393 to 392.
The rest of its difference is code (fp register allocation and the layout of the hit tails), so it stays a draft.

## Depth pass (2026-11-30)

Matched `sampleTerrainSurfaceAtWorldXz` (580) and `intersectRayWithHmpTile` (179);
`raycastTerrain` improved from 392 to 55.

### sampleTerrainSurfaceAtWorldXz - MATCH
- The fix is `const f32 z` in the signature. `z` is spilled to its arg home (0x7C). After reload the store
  `out[2] = z` carries a `REG_DEAD (mem sp+0x7C)` note, and post-reload sched (`sched_analyze_insn` scans REG_DEAD
  notes when `reload_completed`) treats that as a read of the stack slot, so every later `out[]` store got an
  anti-dependence on it and the reload could not move above the earlier stores. A const parameter's stack home is
  RTX_UNCHANGING, which `true_dependence` / `anti_dependence` ignore, so the reloads hoist as in the target.
  Worth trying whenever a spilled parameter's reload sits one or two slots late before stores through a pointer.
- Making `out` a struct pointer (MEM_IN_STRUCT) and ~30 store orders changed nothing; the const did it alone.

### intersectRayWithHmpTile - MATCH
- 2D indexing `tile->h[row][col]` (not the flat `(s8 *)` cast, which folds all four indices into one base plus
  displacements) gives the target's per-row index givs.
- The two slopes keep their roles across both triangles: `e2` is the x slope (multiplied by the x term and `dx`), `e1`
  the z slope. The old draft swapped the names in the second triangle, which made the fp allocation need one more
  register (the `(j+1) - z0` spill). That alone took 130 to 66.
- `s8 c` (from a permuter candidate's `short c`): 66 -> 21.
- `e2` before `e1` in the first triangle (permuter): 21 -> 11.
- Last step: the target hoists `(j + 1) * 5 + 1` out of the inner loop into its own outer giv (t2 = 6, += 5). loop.c
  only moves that `+ 1` if it is "forced" by the `(j+1)*5` movable, i.e. if the `(j+1)*5` register's last use is the
  `+ 1` insn (life 1, savings 1 is "not desirable" at 119 loop insns; the threshold is between 108 and 116). Loading
  `c` inside `e2`'s expression, `e2 = tile->h[j + 1][i] - (c = tile->h[j + 1][i + 1]);`, puts e2's use of the row
  first, and it matches.

### raycastTerrain - draft, score 55
- Variable reuse is the key in this function: the three ray-test results go into the other t variable
  (`tx = sample(...)` in the first and third branch, `tz = sample(...)` in the tx < tz branch). That puts them in
  f20/f22 as in the target and fixes the cross-jumped hit tails: 392 -> 141.
- First branch as `if (tx >= 1.0f) t = 1.0f; else t += tx - tx * t;` with `else t = 1.0f` on the min-height test,
  then one `break` (the `!(tx >= 1.0f)` early-break form makes jump.c move the tail): -> 76.
- A separate `m` for the two `outside` stride checks (`k` only for the sx/sz steps): -> 70.
- `py` computed before `dy`: -> 63.
- `out[7] = sqrt(...) * t;` before `out[6] = t;` puts the t reload after the sqrt as in the target.
- Permuter (one 15-minute run on the 63 version): `a = tx;` before the tx-branch hit tail (`t += a * tz * (1.0f - t)`)
  swaps the later a/b products into the target's f2/f4: 63 -> 55. Kept with a comment; it is a register-priority nudge.
- Left (3 insns short): in the `pz >= 0` step the target stores `sz` (spilled to sp+0x40) and reloads it into f6 for
  the `sz == 0.0f` test; ours compares the computed value in f0 and stores in the delay slot (reload's
  find_equiv_reg finds f0). The rest of the score is the f6/f28 reload-register rotation that follows from that one
  missing reload, and the a/b products swapping f2/f4. Tried: `volatile f32 sz` (263), `sz = k; sz -= pz` (330),
  if/else form of the zero test, declaration orders, merging fx1..3/fz1..3 (445).

## Depth pass (2026-12-03)

### raycastTerrain - MATCH (742), from the score-55 draft, no permuter
- The missing reload (target `swc1 f0,0x40(sp)` then `lwc1 f6,0x40(sp)` / `c.eq.s f6` for `sz == 0.0f`, ours
  compared f0 directly): reload inheritance (and find_equiv_reg) stops at a CODE_LABEL. Writing the value in each
  arm, `if (dz < 0) sz = (f32)(s32)pz - pz; else sz = (f32)((s32)pz + 1) - pz;`, instead of an int `k` chosen per
  arm and one shared `sz = (f32)k - pz;`, puts a join label between the store and the test at reload time; jump2
  cross-jumps the identical arm tails afterwards, so the final code shows no label. Rule: a spilled value stored
  and immediately reloaded for a test means the store and the test were in different blocks before jump2.
- Doing that for `sz` only flipped which of sx/sz was spilled (sz gained a set and outranked sx); writing `sx` the
  same way restored it: 55 -> 19, and 741 of 742 instructions.
- The rest was the f6/f28 reload-register rotation in the two non-hit step blocks. Reload picks spill registers
  round-robin in insn order, so the target's order (1.0 constant before `dy` in one block, before `dx` in the
  other) showed that sched1 put the `1.0f - t` subtract first in both blocks. The `.sched` trace (`-dS`) showed why
  ours did not: the `t` product was a register birth (`7f000001`) and the step products `a`/`b` were not, because
  `a`/`b` were shared by both branches (set more than once). One step pair per branch (`a2`/`b2`, `a3`/`b3`, each
  set once) plus the `t += ...` statement written before the products: 19 -> 6. The last f2/f4 swap went with
  the branch-2 update order `pz += a2; dz -= a2; py += b2; dy -= b2;` (the order branch 3 already used): MATCH.
- The old permuter nudge (`a = tx;` in the hit tail) and the shared `a`, `b`, `k` locals are gone.
