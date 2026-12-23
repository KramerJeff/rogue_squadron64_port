# src/mission_overlay/npc_actor_helpers.c

Final state: `41 matched in C, 8 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2, no override).

## Matched (13)
- isSphereVisibleInSceneView (36): matched once `i = 0;` came before the base-pointer init and `&local` went through a separate `f32 *out` local assigned between them. The local is `f32[2]`, because the frame has room for only 8 bytes.
- initGunFireCycle (55): `unk0C = 0.0f` has to be written after `unk18 = arg5` (store order). `unk2A` is `s8`; a `u8` field adds the unsigned-conversion sequence.
- initActorGun (61): only matched as a call to a `static inline animSubInit(sub, ...)` helper that holds the same body as initGunFireCycle. Writing the body inline left the `arg3` trunc and the 0x24 stack load scheduled differently. The `if (arg6 == 0)` order matters too (0x138 first).
- triggerCueWithSlotEffect (56): straightforward. The message struct `UnkCueMsg` has `unk00` (s16), `unk18` (f32) and `unk1C` (s8).
- initActorTargeting (67): the `rand` product has to go into a temporary before the three byte stores.
- copyRandomPipeDelimitedField (69): this is copyPipeDelimitedField inlined. Making copyPipeDelimitedField non-static `inline` breaks function order (gcc defers it to the end of the file), so I used a duplicated `static inline` with the `char c` loop variable. The key fix was `s32 n = (s16)rand() % *arg0;` as its own statement before the inline call.
- generatePerpEmitDirectionWithJitter (84): `scale = unk162 * k;` then `((rand() & 0x7F) - 64.0f) / (64.0f / scale)` written in both statements. CSE then loads 64.0f after the first `rand`.
- quicksortFloatKeysWithValues (94): the K&R quicksort with a `static inline swapFloatKeyWithValue` helper. Matched on the first try.
- initActorRenderDescriptorIfUninit (94): bytes 0x1A4..0x1A7 are a union of `s32 word` and `u8 b[4]` (word & 0xFF00FF00, b[1], b[3]). The final call passes six fields from a struct pointer.
- validateActorTargetLOS (128): isPendingChildNpcActive's body plus isVectorWithinConeAndRange inlined (a `static inline` copy, because the original is defined later in the file). Two things had to change: the `idx == none || flag` cleanup path goes first, and the cone inline's tail is rewritten as `if (d2 < 1 && dot >= 0) return 1; if (dot < cone) return 0; return 1;`.
- computeActorAnchorDeltaAfterLOS (128): the same as above with (range = `pending->unk04`, cone = `arg0->pending.unk00`). Accessing the cone through `arg0->pending.` instead of `pending->` is what produces `lwc1 0x114(s3)`.
- evaluateTargetTrackingVisibility (139): the same, with `arg1 * 0.25f` as the range and `cosf(arg2 * DTOR)` as the cone.
- acquireNpcTargetsInAimCone (177): **the target has an unchecked `sqrt.s`, and this file is not built with -ffast-math.** It matched with `static inline f32 sqrtfAsm(f32 x) { f32 r; __asm__ volatile("sqrt.s %0,%1" : "=f"(r) : "f"(x)); return r; }`, placed after the `c->ids[n] = idx` store. `volatile` is what pins the scheduling. With `--cflags=-ffast-math` and a plain `sqrtf`, the other 40 functions still match but this one stays at score 17. The volatile inline asm gives an exact match under default flags. **Reusable trick:** src/main/explosion_effects.c getNpcModelExtentAndCenter has the same "sqrt.s scheduled oddly" note.

## Drafts (7), all in the standard `INCLUDE_ASM` / `#if 0` / `// NON_MATCHING` shape and checked to compile when enabled
- tickGunFireCycle, score 2: the `lwc1` of unk0C gets hoisted above `abs.s` in the final `unk0C = fabsf(jitter) + unk0C`. I tried `+=`, temporaries, reusing arg2 and an inline jitter helper. `fabsf` (declared `f32 fabsf(f32)`) gives `abs.s`.
- resolveNpcAttachmentPos, score 8: the structure is getObjectMeshTransformOrLocal inlined into a local `Mat4x3 m`, then predictTargetLeadPosition, then the anchor struct copied into `m[0]`, then computeTurnVectorTowardTarget inlined with `m[0]` as the target. The only remaining diff is that the 0.1f literal load is hoisted above the axis struct copy, so `mov.s` misses the `bc1t` delay slot.
- gatherAndSortNearbyNpcViewPoints, score 3: the first search is a `static inline` helper returning s32. The second search (inside the loop) is explicit code with a `u16 j` loop variable, `idx = j; goto next;`, `idx` declared s32, and the 2-element swap written with explicit temporaries. Remaining: the `lhu` of `count` carried across the loop head lands in a1 instead of v1. I changed the return type to s32 so the checkGunLineOfFire caller gets `move a1,v0` without sign extension.
- checkGunLineOfFire, score 28: `arg2` is 0 (substruct at +0x138), 1 (+0x164), or else a substruct pointer, written as a `switch` at each access. The three result loops need `break` (falling through to `return 0`) instead of `return cond`, otherwise gcc turns them into scc. Remaining: `r = 0` is copied into the first switch's `j` delay slots. In the target those slots are nops, and s0 is set after the `div.s`.
- raycastTerrainAndNpcs, score 18: regalloc. In the target, `flags` goes through v0 and is copied to s1, which is later reused for the group-table pointer. The group pointer setup is ordered differently, and the first inner loop's bottom test is inverted (`beql exit; j top` instead of `bnel top`).
- computeTurnVectorTowardTarget and computeTurnVectorAndDistanceToTarget, score 6 each: earlier drafts in a nonstandard `#if 0 ... #else INCLUDE_ASM #endif` shape with no NON_MATCHING tag. I converted them to the standard shape so the permuter will see them. The struct copy never uses v0 (the target uses v0/v1/a3 or v0/v1/t0). Things I tried without effect: an inline copy helper, field-wise copies, int copies, a pointer temporary, a Vec3f local with a struct cast, and casting normalize_vector to a non-void return. The old comment pointed to https://decomp.me/scratch/D6Lx1.

## Not attempted
- updateActorTargetSelection (581 insns, jump table, 37 calls): out of time. It starts with the same pending-child logic (+0x114 block, getLevelDatItemByName, linkNpcIntoChain) and then switches on `unk18` / `unk19` (values 0..10, jtbl_mission_overlay_800A8978).

## Local types and declarations added (all in npc_actor_helpers.c)
- Structs: UnkTriggerVolume, UnkAnimSubFull, UnkAnimTick (+0x138 / +0x164 anim substruct, `unk20` is f32), UnkAnimTickOwner, UnkCueMsg, UnkActorMotion, UnkEmitter, UnkLosPending, UnkLosActor, UnkARVec3 (moved up so earlier functions can use it), UnkActorRenderOwner, UnkActorRenderDesc, UnkObjectiveArgs, UnkViewPointSet (set filled by gatherAndSort: `count`, `ids[8]`, `unk14`, `done`, `curDist`, `dists[8]`, `iter`, `dir`, `origin`), UnkViewHit, UnkAimCone (same layout as AtStAimCone in npc_at_st.c, with `ids[32]` at 0x2C), UnkProgressOwner, UnkDetailObj, UnkRayHit, UnkNpcGroupSel.
- Externs: gSceneViewSlots (as `struct UnkTriggerVolume[]`), gEmitJitterPitch and gEmitJitterYaw (this file's bss), D_main_bss_80138058, gNpcCategoryHeads, gNpcCategoryHeadCollidables, gRaycastNpcCategoryList.
- Prototypes: isSphereInViewFrustum, dispatchCueByCategory, `s16 rand(void)` (the header random_numbers.h says u16, but the target sign-extends), cosf, fabsf, insertDatItemIntoGrid, datItemSetObjectiveBooleanCount, raycastTerrain, findSegmentObjectSphereHit, revalidateNpcSlotIterator, sampleTerrainSurfaceAtWorldXz, getSegmentSphereEntryT, predictTargetLeadPosition.
- Changed the file-local prototypes of tickGunFireCycle and checkGunLineOfFire to struct-pointer parameters, and added the matching casts in tickActorGun and checkGunLineOfFireAhead (same codegen, still OBJECT MATCH).

## Reusable tricks
- Unchecked `sqrt.s` in a file without -ffast-math: a `volatile` inline asm helper, placed at the right point in the source.
- Static inline copies of helpers defined later in the file (cone check, getNpcDetailLevelByIndex, getObjectMeshTransformOrLocal, computeTurnVectorTowardTarget) reproduce inlined bodies exactly. Locals in inline functions share stack slots after the inline ends; plain block scopes did not share slots here.
- The pending-child/LOS family (four functions) is one base function with one inlined tail each.

## Depth pass

Final state: `46 matched in C, 3 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2).

### Matched (5)
- computeTurnVectorTowardTarget (66) and computeTurnVectorAndDistanceToTarget (70): the struct copy's scratch
  registers were not the problem in the C at all. `vec3Cross` had no prototype in this file, so gcc treated it as
  returning int and emitted `call_value` into v0. v0 then counted as an explicitly used register and reload ranked
  it last for the movstrsi scratches (v1/a3/t0 instead of v0/v1/a3). Adding `void vec3Cross(Vec3f, Vec3f, Vec3f);`
  next to the other prototypes fixed both functions. Everything else in the file still matches with it.
  **Reusable trick:** a struct copy whose scratch registers skip v0 can mean an implicitly declared (int) callee
  somewhere in the function.
- resolveNpcAttachmentPos (129): an empty `do {} while (0);` right before `if (fabsf(angle) > 0.1f)` keeps the
  0.1f literal load below the axis struct copy, so the `mov.s` lands in the bc1t delay slot. It also needed the
  vec3Cross prototype above.
- gatherAndSortNearbyNpcViewPoints (170): the result of the first search goes through a `void *` temporary
  (`void *t = (void *)findNextViewPointHit(...); idx = (s32)t;`). Why: in the greg dump the loop-carried `lhu` of
  `count` (an HImode pseudo) was allocated before `idx`, and `idx` carried a v1 preference that it inherited
  through the inline's u16 parameter, its zero-extend and the copy into `idx`. global.c keeps v1 out of `count`'s
  first-choice set whenever a lower-priority conflicting pseudo prefers it. The extra pseudo from the void *
  copy breaks that preference chain. A `(u16)` cast on the call scored 1. The inline taking s32/u32, the inline
  returning u16/s16, explicit code for the first search and other loop shapes were all worse.
- raycastTerrainAndNpcs (207): three changes. (1) `flags` is a `u8` parameter with no `f` copy, which gives the
  `lw v0` / `move s1,v0` pair. (2) The group table is `struct UnkNpcGroupEnt { u8 grp; u8 kind; }` walked by an
  index `i` (`gRaycastNpcCategoryList[i].grp != 0xFF`). Loop strength reduction then sets up the pointer in the
  preheader after the rotated first test, as in the target. (3) The first inner loop has the self check in the
  `for` condition (`idx != 0xFFFF && idx != self`) instead of an `if (idx == self) break;`, which gives the
  `beql exit; j top` bottom test. The second inner loop keeps the `break` form, as the target does.

### Still a draft (1)
- tickGunFireCycle, score 2 (116). The permuter's `do { t = fabsf(...); } while (0);` (from the earlier run)
  fixes the scheduling: lwc1 unk0C now comes after abs.s. What is left is register allocation: the target has
  `abs.s $f2,$f0; lwc1 $f0; add.s $f0,$f0,$f2`, which means (a) the source is `unk0C + t` (or `+=`; with `t + unk0C`
  gcc keeps the operand order and the sum ties to t), and (b) the abs result is NOT tied to the division result.
  Breaking the tie works when the abs result is a pseudo that local-alloc will not tie. Reusing the unused `arg3`
  (`arg3 = fabsf(...); do {} while (0); sub->unk0C += arg3;`) does it, and the whole tail then matches. But the
  {rand-float, sub, div} chain then loses the local-alloc priority contest to the {64.0f, 64/unk08} chain (f2/f0
  swapped for those 7 instructions, score 7). In the target the first chain wins.
  Tried without success: `+=` / `unk0C + t` / `t + unk0C` with and without the do-while, reusing arg2/arg3 for the
  abs or for the quotient, making `t` global by reusing it for `unk0C - arg2` at the top, `f32 k = 64.0f`, s32/f32
  temporaries for the rand value, computing `64/unk08` first (with and without a barrier between), inline jitter
  helpers (value, pointer and struct parameters), an inline abs wrapper, `__builtin_fabsf`, double `fabs` (narrowed
  only with an explicit `(f32)` cast, score 4), and a ternary abs (branches).
  Permuter: run 2 (from the do-while base) found nothing better in 15 minutes. Run 3 used the arg3 + empty-barrier
  base: see the line below.
  Run 3 (arg3 + empty-barrier base, permuter base score 65) found nothing better in 15 minutes. That makes three
  permuter runs on this function today; one remains under the four-run limit. Next idea to try: get sched1 to
  emit the 64.0f and unk08 loads before the int-to-float conversion, which would lengthen the {64.0f, quotient}
  live range so the rand chain wins f0. The `+=` sum and an untied abs result are both already understood.
- Needs nothing outside the file.

## Depth pass, wave 3

Final state: `47 matched in C, 2 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2).

- tickGunFireCycle (116): MATCH, on the first try with the `fabsfAsm` helper (worker brief), written
  directly as `sub->unk0C += fabsfAsm(((rand() & 0x7F) - 64.0f) / (64.0f / sub->unk08));`. No do-while and no
  temporary are needed. The unused `t` local is gone. So the "untied abs result" in the earlier notes was the
  volatile asm output pseudo.
- checkGunLineOfFire: IMPROVED, score 28 -> 9. `range = v; range /= 100.0f;` (two statements) instead of
  `range = v / 100.0f;`. That fixes the `r = 0` delay-slot problem: `move s0,zero` now sits after the division,
  and the first switch's `j` delay slots are nops as in the target. What is left is the
  conversion block: the target loads the 100.0f literal first into $f2, converts v into $f0 and divides into
  $f20. Here the conversion goes straight into `range` ($f20) and the literal is loaded later into $f0.
  From the `.lreg` dump: in the single-statement form `range` is block-local, so local-alloc ties the
  conversion temporary to it. Making `range` live into another block unties it (for example
  `else if (arg3) { range = 0.0f; *arg3 = range; }`), but then the literal and the conversion swap
  $f0/$f2 and the `r = 0` problem comes back (score 28). Also tried: a `k = 100.0f` local (before the switch or the
  division), `range = 100.0f; range = v / range` (literal first, but in $f20), an f32 temporary for v, `r` as
  s32/u32/s8, `r = 0` before the switch (reshuffles the s registers), and do-while(0) around the call block
  (the permuter's idea; same instruction count, but the arguments land in other s registers).
  Permuter: two 15-minute runs. Run 1 started from the score-28 base and found nothing usable; its best
  candidate (`range = range / range`) is wrong. Run 2 started from the score-9 base. Its best candidate wraps the
  whole rest of the function after `set.unk14 = range;` in `do { ... } while (0)`, which check_func scores 8:
  the extra loop depth moves the `set.unk14` store, and the conversion block is unchanged. Not kept, as it is not
  natural code. That leaves two runs under the four-run limit for this function.
- Needs nothing outside the file.

## Legitimacy fixes

`dealDamageToNpc` returns the new health on both paths; `setEffectIntensity` takes `f32` (no type pun); the animation callback is `void *`. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass, wave 4

Final state: `49 matched in C, 0 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2). The file is
complete.

- checkGunLineOfFire (180): MATCH, score 9 -> 0. The division goes in each arm of the first switch:
  `case 0: range = arg0->sub0.unk24 / 100.0f; break;` (three times). `range` is then set in three blocks, so it
  is a global pseudo and local-alloc cannot tie the conversion to it (conversion in $f0, literal in $f2, quotient
  in $f20 as in the target). sched1 orders each arm's literal load before the conversion, and jump2 then
  cross-jumps the three identical tails (literal, mtc1/cvt, div) into one copy that starts right at the join, so
  the `j` delay slots stay nops (the literal load is a two-insn macro and cannot fill them) and `move s0,zero`
  stays after the div. **Reusable trick:** when a value computed right after a switch join has the wrong
  local-alloc tie, or the wrong order at the join, write the computation in every arm and let cross-jumping
  merge it; the variable becomes global and each arm is scheduled on its own.
- updateActorTargetSelection (567): MATCH, ported from the build-check fork in four steps (score 77 -> 9 -> 0).
  - Types: `UnkLosPending` / `UnkLosActor` moved to the top of the file and completed (`unk10` retarget timer,
    `unk14` item name, `unk18`/`unk19` mode overrides with 6 = none, `unk22`, `unk23`; `UnkLosActor.unk19A`).
    The layout is unchanged for the three LOS functions. New `UnkTargetDatItem` (u16 at +6). Externs
    `gNpcCategoryHeadPlayers` (its own symbol in the target, not `gNpcCategoryHeads[1]`), `gTargetPlayerChanceByDifficulty`
    and `..B330` (s32 tables indexed by `gMissionDifficulty`, whose extern moved up from further down the file);
    local prototype `u16 getPlayerNpcSlot(s32)` (same as craft_npc_spawning.h).
  - Three static inlines: release the pending child (the isPendingChildNpcActive cleanup), attach a child
    (linkNpcIntoChain, returns 0/1) and the range-then-cone check that writes the distance.
  - The loop over slot types is `k = 0; if (n != 0) do { for (...) } while (++k < n);` and `n = 1` sits in
    `do { } while (0);` (commented): without it obj takes s7 and n is spilled (score 87).
  - The two NPC iterations keep `findActiveNpcInSlotChain` / `revalidateNpcSlotIterator` results unmasked (`move
    s1,v0`, then `andi` at each use), so this function's original saw them returning s32. Two commented `#define`
    casts (`findActiveNpcInSlotChainS32`, `revalidateNpcSlotIteratorS32`) call them through an s32-returning
    function-pointer type; the header's u16 gave an extra `andi` and a rotated loop test.
  - The object is a `struct UnkLosActor *` parameter. With the header's `s32` and a local cast copy it stayed in s7;
    as the parameter itself it is spilled to its home slot `0x90(sp)` as in the target. The header declaration is
    renamed away with `#define updateActorTargetSelection func_mission_overlay_800EFDE0_hdr` around the
    `npc_actor_helpers.h` include.
  - The tail is `if (best != 0xFFFF) return attach(...); return 0;` so the shared `return 0` block ends the
    function (score 9 -> 0).
  - `ids` must be `u16 ids[8]` (4 used) for the frame layout; `ids[4]` breaks it (commented).
- For the orchestrator: `include/mission_overlay/npc_actor_helpers.h` still says `/* still asm */` for
  updateActorTargetSelection and declares the first parameter `s32`. Every caller passes an object pointer cast
  to s32, so changing it means touching about 15 callers; the local rename works as it is.

## Phase 4 trick cleanup, 2026-12-06

- `resolveNpcAttachmentPos`: the empty `do {} while (0);` is **gone**; `fabsfAsm(angle)` (the file's approved
  helper) in place of `fabsf(angle)` keeps the 0.1f literal load after the abs.s, as in the target.
- `updateActorTargetSelection`: comment on cases 7-10 (they set flags and fall through into 0-3; not duplicates).
- Final: `49 matched in C, 0 still asm, 0 not matching` / `OBJECT MATCH`.

## B11 fix, 2026-12-07

computeTurnAxisTowardTarget, computeTurnVectorTowardTarget, computeTurnVectorAndDistanceToTarget: local axis is now union { Vec3f v; struct Struct3f s; } passed as axis.v; copy out via axis.s. Object still matches.

## Data and bss

Defined in C: `gTargetPlayerChanceByDifficulty`, `gTargetPlayerAltConeChanceByDifficulty` (s32[4]),
`gRaycastNpcCategoryList` (UnkNpcGroupEnt[8], struct moved up), bss `gEmitJitterPitch`, `gEmitJitterYaw`.
No aliases, no INCLUDE_RODATA lines removed. `OBJECT MATCH`.
