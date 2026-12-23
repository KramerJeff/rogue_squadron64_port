# src/main/shield_ripple_npcs.c

## Port from build-check

Source: `MikeSemicolonD/rogue_squadron64`, branch `build-check` (b470215). `OBJECT MATCH`.

Matched:
- `allocateNpcMeshVertexBuffer` (86): ported as is.
- `npcDeformingMeshUpdate` (114): their `SQRTF` became `sqrtfAsm`; the local matrix became `Mat4x3`.
- `attachedShieldNpcHandler` (404): `gNpcCategoryHeads` uses our `u16[]` header (entries 6 and 14);
  `rand()` needs an `(s16)` cast (header returns `u16`). The `do { } while (0)` around the case 4 list insert is
  needed for load order. Their comma expression in case 5 was replaced by a nested `if`.
- `loadShieldPalette` (12): their version does not match. What does is a `static inline` helper that takes the
  destination address and the name as arguments, so the address is computed before the call and kept in `s0`.
  The string is a `const char strShieldPal[12]` because the target has a garbage `'0'` in its padding byte.

Odd but defined, kept as in the target: case 5 writes `s->v[0]` three times from `m168`, discards a `rand()` result,
and stores `unk14` twice; all of it is overwritten.

Not attempted: `transformMeshVerticesForNpc` (their version uses a register pin and an alias), `npcShieldUpdate`
(no C there).

Local declarations (no header declares them): `instantiateHobObjectByName`, `sndAddEmitter`,
`spawnRandomScaleColoredEffectFromCaller`, `isMeshSphereVisible`, `transformMeshVerticesForNpc`,
`shieldHitRippleThreshold/84/88`, `gShieldPalette`. Local types: `HaSlot`, `HaBlk48`, `HaV3`, `HaMesh`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

### attachedShieldNpcHandler: back to assembly

The original passes `mm[9..11]` (sp+0xBC..0xC7) to `buildMat34FromFrame` without ever writing them, and that
function copies them into the position row of the matrix at `d+0x148`. Valid C cannot reproduce this. The draft zeroes
the three values (score 99); the intended value is not known, and what later reads that row was not traced.

### transformMeshVerticesForNpc: draft, score 98
Wrote a full struct-based draft (NpcMeshState/NpcMeshLight/NpcMeshDef; light slot is 0x3C bytes at arg0+8, c[0] is read
through a separate pointer so the loop gets two induction pointers like the target). Loop shape, offsets, branch-likely
delay slots and the hoisted 0/255/256 constants match. Still differs: the compiler also hoists 65536.0f into a register
(target loads it inside the loop), and the target copies arg0 into t5, so register numbers shift (score 98 -> not close
to 0). Tried `t /= ...`, `t > 0.0f`, vy/ly locals; none changed the hoist. Draft kept under `#if 0`.

## Depth pass (giants wave, 2026-11-30)

Final: `OBJECT MATCH`, 5 functions in C. Compiler unchanged (gcc 2.8.1 -O2).

### npcShieldUpdate (840) - MATCHED
NPC handler: 1 init, 2 free, 3 update (four phases in `phase` at 0x17C), 4 draw, 5 hit. Same 0x180-byte state as
attachedShieldNpcHandler, now typed for both: `ShieldState` (mesh, item, `Mat4x3 frame` = position, two
axes, velocity; `HaMeshState ms` at 0x38 = the block allocateNpcMeshVertexBuffer / npcDeformingMeshUpdate /
transformMeshVerticesForNpc use, with four 0x3C-byte `HaSlot` ripples; timer, radius, scale, local matrix, ctx,
outOfRange, phase). Also `ShieldItem` (the level.dat item: pos, scale, range check, objective boolean/count
triggers), `ShieldHit` (message 5), two inlines `findFreeRipple` and `initRipple` (colour pair + default
animation; the four ripple spawns share it and then override fields).

What decided the match (wrong first, then fixed):
- Every case but 4 and 5 ends with `return 1` (the target has `li v0,1` in each jump's delay slot); the destroy
  paths `break` so they merge with message 5's `destroyNpcSlotByIndex` tail.
- One variable for the loop counter and the message-5 palette index (`i`), and one for the item in messages 1 and 3
  (`item`): the target keeps each in s2.
- `(s16)rand() % n` with `n = 3` in a local: the target divides with a real `div` (and the break checks), so the
  divisor was not a constant at expansion time.
- `fabsfAsm` for the ripple angle wrap: keeps the `ry` store before `abs.s` and the bc1f delay slot empty.
- Phase 3 loop is `for (i = 0; i < 4 && slot[i].active == 0; i++) {}` (gives the rotated loop with slot 0 tested
  on its own).
- Message 5 palette pointer: `(struct UnkColor4b *)(i * 4 + (s32)gShieldPalette)`, in a block-local
  variable. Every pointer form puts the base first in the `addu`; the block-local is needed so local-alloc ties the
  `sll` result to s0. Integer address arithmetic, with a comment (same form heavy's case 5 matched with).
- Case 4: `mesh = d->mesh;` before the `do { list insert } while (0)` (load order).
- The order of the common ripple fields in `initRipple` (..., rx, ry, rz, t, speed, amp) and of the overrides in
  case 1 and phase 1 decide the whole schedule of those blocks (sched1 + sched2, which also decides which of
  1.0/0.5 and 0.5/50000 local-alloc puts in f4/f6 or f0/f2, and whether CSE keeps `active == 1` so the `lhu`
  before `|= 4` disappears). Found the last two orders by compiling the permutations of the override statements
  (720 + a handful, one at a time, scratch copy in my work folder); case 1 matched with
  `unk14, v[0], v[1]=v[2], rz, speed=rx=ry=0, t, active |= 4, timer`, phase 1 with
  `v[0]=v[2], v[1], amp, active |= 4, unk14, t, speed`.
- RTL dumps (`-dS -dR -dL -dl -dg`, scripts in `~/rs64_work/giant_shield/`) were what made the scheduling
  understandable: sched1 + sched2 schedule bottom-up; ties keep source order; a constant load is placed by the
  position of its first use, which changes its life and so its register.
- The 900 s permuter run (no PERM macros, whole function) only found semantics-changing candidates (best 785 from
  1580); not used.

Odd but kept as in the target: each spawn writes `v[0]` three times from the rotation matrix; the second `rand()`
result is discarded except in phase 0; phase 2 does not check that it found a slot (comment: phase 1 left that
ripple with speed 0, so it never expires and `i` stays below 4).

### attachedShieldNpcHandler (404) - MATCHED
The earlier note was wrong: `buildMat34FromFrame` reads rows 0-2 of its second argument only (position from
row 0, see its definition in main/matrix_frame_math.c), so the unset row 3 of `mm` is never read. No uninitialised read; the
draft matches without the three zero stores. Retyped onto the shared structs (no byte offsets): `ShieldState`,
`HeavySpawn` (the spawn block, `HeavyEmitterSpawn_7CEA0` in world_devastator), `HaFrame`/`HaV3` for the two block copies,
`findFreeRipple`/`initRipple` in case 5. The parameter types are now the handler signature
`(struct D_80130BB8_type *, u16, void *)`.

### transformMeshVerticesForNpc - draft, score 98 -> 77
- `65536.0f - k` through a local (`div = 65536.0f; div -= k;`) keeps the constant load inside the light loop:
  loop.c moves a movable only if `threshold * savings * lifetime >= insn_count`, and the extra RTL insn tips the
  inner loop over the threshold (the `-dL` dump shows "life 1, savings 1, moved" before).
- The clamps write back into r/g/b (`r = cr;` ...) with one temp, as the target does.
- Left: the target copies arg0 into t5. In ours the arg0 pseudo prefers a0 (`;; 81 preferences: 4` in the greg dump),
  so global alloc keeps the loop temps out of a0 and arg0 stays in a0. A typed parameter instead of the `void *`
  copy changed nothing. Also the clamp branch layout and a b/a register swap.

### For the orchestrator
- Header: `attachedShieldNpcHandler` is declared K&R `s32 ...();` in main/world_devastator.c and cast at its use;
  it can now get a real prototype with the handler signature. `instantiateHobObjectByName` is declared locally here as
  `struct MeshInstance *instantiateHobObjectByName(u8 *)` (matches its definition in mesh_objects.c; not in mesh_objects.h).
- Note for the owner: no UB left in the two new matches (the heavy "unset matrix row" was a misreading).

## Depth pass (2026-12-03)

### transformMeshVerticesForNpc (218) - MATCHED (draft score 77 -> 0)
Ported the build-check fork's shape (its `tmImpl`, without the `__asm__` alias and the `register ... asm("$f12")`
pin on `a`), onto this file's `NpcMeshState`/`NpcMeshLight`/`NpcMeshDef`. Steps, each from a minimal scratch copy and
the `.lreg`/`.greg` dumps:
- Fork shape as is: 77 -> 19. What it fixed: `if (L->flags == 0) continue;` and `if (d <= 0.0f) continue;` (the
  `beqzl` with `l++` in the delay slot), `if (y < k) t = k - y; else t = y - k;` with `s32` locals (load order and
  `v0` result), and the nested-ternary clamps `c = (r < 0) ? 0 : ((255 < r) ? 255 : r); r = c;`, which put each
  `r = c` copy in the next clamp's `bc1f` delay slot. Its two dead `u8` counters (`checked++` at the top of the light
  loop, `lit++` after the accumulation) are required: without either one the score is 29 (block layout changes).
  Kept with a comment; flow deletes them.
- b/a swap ($f12/$f18): `a = 0.0f; b = a; g = a; r = a;` is all one cse equivalence class, and cse makes the register
  with the latest last use canonical (it receives the `mtc1 zero` and gets the most refs). With `(s32)c` in the colour
  word, `b` lived longest. Writing `a = c;` after the last clamp and `(s32)a` in the colour makes `a` canonical:
  19 -> 11. (This is what the fork's register pin was standing in for.)
- arg0 in t5 / n in t4: with `void *state` copied into a typed local, the copy pseudo has 9 refs over 161 insns
  (priority 0.168) against n's 8 over 154 (0.156), so the copy is allocated first and takes t4. With the typed
  parameter itself (`struct NpcMeshState *o`) the parameter pseudo's live length counts 322 insns, its priority drops
  to 0.084, n is allocated first: 11 -> 0. The earlier note said a typed parameter changed nothing; that was before
  the other fixes. The file's later prototype `void transformMeshVerticesForNpc(void *);` was removed (the definition
  now comes first) and the two callers pass `(struct NpcMeshState *)&d->ms` (same layout as `HaMeshState`).

No permuter. No original-game bug involved.

## Data and bss

Defined `shieldHitRippleThreshold` (60000.0f), `shieldHitColorRed`, `shieldHitColorGreen` (u8[4]) and the pad word `D_main_800A0D8C` (0x00001021). OBJECT MATCH.

## Data and bss

Defined (80139990 0xFE0-0xFF0): `void *gShieldPalette`. check_func: OBJECT MATCH.

## Naming wave 9 (2026-12-13)

`HeavyEmitterSpawn_7CEA0` (world_devastator.c) is now `WdShieldPartSpawn`.
