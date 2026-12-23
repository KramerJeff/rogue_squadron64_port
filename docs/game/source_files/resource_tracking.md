## Port from build-check

Source: `MikeSemicolonD/rogue_squadron64`, branch `build-check`, commit b470215. gcc 2.8.1 -O2 (unchanged).

Matched (all four tier A):

- `computeEnvMapUvs`: matched on translation. Local structs `OverlayFaceMesh`, `OverlayMeshModel`.
- `attachedMeshOverlayNpcHandler`: their `SQRTF` macro became `sqrtfAsm` on one expression, with no `sq` temporary.
- `load_full_header_image`: uses our `struct material_entry` and `struct full_image_header` instead of their local
  material struct. `0.2f` and `1.0f` are now literals (this file owns that rodata).
- `jitterEngineNodeDepths`: needs the copies `modulus = range`, `p = src`, `dst = entries` in that order; the order
  sets the order of the register saves. Defined behaviour. Local struct `ListSpacingEntry`.

Not attempted (tier B): `setupCraftEnvMapAndEngineNodes`, `updateCraftEnvMapAndEngineFlicker`.

Local prototypes: `rotateVec3ByMat3x3`, `transformVec3ByMat34`, `normalize_vector` (returns `f32`, as defined in
`main/math_vec_trig.c`), `registerHmtTextureInTable`, `rand`.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Worker pass (tier B)

- `updateCraftEnvMapAndEngineFlicker`: MATCH. Local `struct AnimTexState` (0x34 bytes; the per-NPC data of
  `attachedMeshOverlayNpcHandler`). The wanted `move s2,v1` needs the frame count held in a `u16` local and used
  directly as the `%` operand (the `andi` then lands at the use). The `else` copy of `eye` is a `struct Struct3f`
  assignment (gives the `lw t0..t2` / `sw` triple). Same loop shape as `jitterEngineNodeDepths`.
- `setupCraftEnvMapAndEngineNodes`: draft, score 7 (`#if 0` block). Only the register choice differs: the
  target keeps the loop counter in s2 and the 2*i walker (for `sh zero,0x24(..)`) in s1; mine is the reverse.
  Tried: `i` as s16/u8/u32, `do/while`, `for(;;)`, pointer walker for the shorts, moving the store, struct array field.
  Types: name compare ladder must be nested `!= 0` ifs with the last (t16) as `== 0`; `type` is `s16`; koelsch (8)
  falls through into t16 (7) after looking up `crm_a`/`crm_b`.

## Permuter pass (2026-11-29)

- `setupCraftEnvMapAndEngineNodes`: the permuter reached 0 only by adding `else if (i || self) type = 8;
  else type = 8;` at the koelsch rung, which reads `i` before it is set (undefined behaviour, so not accepted). The
  read makes `i` live from the function entry, which flips the s1/s2 choice. Legal versions all stay at 7: `i`
  initialised to 0 or to `model` with the same test, the test on `self`, `unused`, `model`, `name` or `type` alone,
  and `type = 8 + i` with `i = 0`. Still a draft.

## Depth pass (2026-12-03)

- `setupCraftEnvMapAndEngineNodes`: draft, score 7 -> 2. Worked from the RTL dumps (cpp, then cc1n64
  `-O2 -G0 -mips3 -mhard-float -dsLtjflgcSR`; strip the CRLFs). `.lreg`/`.greg` for the old draft: i (pseudo 84)
  9 refs over 37 insns (priority 3*9/37 = 0.73), the 2*i short walker (loop.c giv 232) 7 refs over 34 (0.41),
  `self` 28/378 (0.30), word walker 233 13/33 (1.18). Allocation order 233 s0, i s1, name s0, walker s2, self s3.
  The target needs the walker allocated before i and both before `self`.
  - Moving `i = 0;` earlier only lengthens i's range up to 59 insns after the ladder join (0.46, still above the
    walker); setting it at function entry or in one ladder arm makes it 124 insns and drops it below `self` (score
    9/46). The window (L 67-91) is only reachable by i being live from entry to mid-ladder, which is what the
    rejected permuter UB read did.
  - `do { self->unk24[i] = 0; } while (0);` puts the walker's only use at loop depth 3: 8 refs, 0.706. With i set
    in the preheader (0.73) it still loses (score 7); with `i = 0;` written before the `if (self->unk08 != NULL)`
    (i over 51 insns, 0.53) the register map is exact and only `move s2,zero` sits in the wrong block (score 2).
  - Alternative, also score 2: a user pointer `s16 *sp = (s16 *)self;` with `do { sp[0x24 / 2] = 0; sp++; } while
    (0);` gets the registers right with i in the preheader, but its `move s1,s3` is scheduled before the two hoisted
    loop invariants (`lui s6`, `li s5,-9`): loop.c inserts hoisted insns at the end of the preheader, so a user init
    always precedes them, while the target's walker init (a loop.c giv) follows them. sched1 there is pure luid order.
  - Ruled out: reordering the `unk0C`/`unk10` stores and `i = 0` (sched1 always puts the stores last: "greater
    potential hazard"); `i = 0` in both arms of the wnd_a `if` (loop.c then loses the constant start, +5 insns); a
    no-op identical-arms `if (i > 5)` after the loop to extend i's life (not cross-jumped, +2 insns, i gets 10 refs);
    `do { ... i++; } while (0)` (raises i as much as the walker).
  - What would finish it: either the walker at 9 refs (a second do-while level, not approved) or i over 39+ insns
    with its set still in the preheader block. Not permuted again.

## Depth pass, wave 16 (2026-12-03)

- `setupCraftEnvMapAndEngineNodes`: MATCH (score 2 -> 0), ported from the build-check fork's body
  (`~/rs64_work/build-check-fork/src/main/resource_tracking.c`, `dispatchOverlaySetupV`) on the first compile, with our
  `struct AnimTexState` / `OverlayMeshModel` types and real prototypes instead of its `__asm__` name alias. No
  do-while, no dead code. The shape that decides it:
  - one local `n` for every `findModelChildNodeByName` result (`n = find(...); self->unkXX = n; if (n != NULL)
    (*n)->flags &= ~8;`), in the wnd_a block, the eng loop and the crm_a/crm_b case;
  - a plain `for (i = 0; i < 2; i++)` loop;
  - `self->unk24[i] = 0;` written in **both** arms of `if (n != NULL) { ... } else { ... }`. With one store after
    the `if` the score is 7 (the old s1/s2 swap of i and the short walker): the second store gives the walker the
    extra refs the earlier draft got from a `do { } while (0)` weight. Commented in the source.
  - Lesson (for the orchestrator to fold into the worker brief): the earlier depth worker's analysis ("walker needs 9
    refs") was right, and the legal way to add them was a store per arm, which reads like ordinary code. Another
    stuck old draft that the fork's shape matched at once; check the fork first.

## Data and bss in C (2026-12-12)

Owns `9EAE0.data.s` 0xCF0-0xD30: `D_main_8009EBD0` (`f32[4]` 1000, 2, 3, 200), `D_main_8009EBE0` (`f32 *[9]`, all pointing at `D_main_8009EBD0`) and the pad `D_main_8009EC04` (`u32[3]`). The file-local `extern char D_main_8009EBD0[]` was deleted; the one use now casts to `(char *)`. OBJECT MATCH.

## Data and bss (80136FD0 0xAE0-0xCB0)

- Defined `gEnvMapNormalCacheIds`, `gEnvMapViewDirCacheIds`, `gEnvMapNormalCache`, `gEnvMapViewDirCache`, `gEnvMapTextureId` where the externs were; removed the two later `extern u16 gEnvMapTextureId;` lines. No fillers.
