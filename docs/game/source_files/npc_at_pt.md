# mission_overlay/npc_at_pt

## Port from build-check

Matched all four tier A functions; each matched on the first translation. Not attempted: `npcAtPtUpdate` (tier B)
and the two tier D functions.

- `playAtPtFootstepSounds` (96): switch on `animIdx` picks a time table and a sound-choice table.
- `fireAtPtCannon` (84): `arg0 + 4` points at the object record. The slot message struct needs two
  unused trailing words to keep the frame size.
- `aimAtPtGunAtTarget` (363): unused locals from their version dropped. The two branches each need
  their own block-scope arrays. Their 3-int copy type became a 3-float struct (`AimVec3`).
- `switchAtPtWalkAnim` (92): each `switch` case repeats the `dur` inversion; gcc cross-jumps them.

Local types: `AtPt` (object record, offsets in the source) and `AimVec3`. `__asm__` aliases from their version were
not carried over. Several externs are local to the file (anim slot, sound and progress-channel functions have no
header). No header changes are required.

## Legitimacy fixes

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Second pass (remaining three functions)

- `initAtPtObject` (12 insns) and `func_mission_overlay_800E9B10` (57 insns) are ONE function: the symbol
  file splits it at 0x800E9B10, right after the delay slot `lui $v0, 0x8013` of the first `blez`. They cannot
  match separately. A one-function C draft (`NON_MATCHING: score 58`) is under the first `INCLUDE_ASM`. It
  compiles to 69 insns against 69; what differs is scheduling: the target loads the 1.0f constant, the
  `gMissionDifficulty` index and `obj->rec` before the three zero stores and loads 10.0f after them, and keeps
  `rec` in `v0` (copied to `s0` in the delay slot of the jal). The 800E9B10 symbol would have to be dropped from
  `symbol_files/mission_overlay.txt` (and its `INCLUDE_ASM`) once this matches.
  Matching attempts: local `rec`, `ten`, `idx` variables, reload orders, assignment inside the address expression.
- `npcAtPtUpdate` (1257 insns): full draft of every case (1, 8, 2, 3, 4, 5, 7, 9) under the `INCLUDE_ASM`,
  `NON_MATCHING: score 457`, 1252 insns vs 1257, frame size 200 matches. Findings: `AtPt` was extended (offsets
  0x3C-0x50, 0x60, 0x6C, 0x7A-0x82, 0xA8-0xB4); `createAndInitObject` takes a 5th argument
  (`(arg1 & 0xFFFF) == 1 ? 0 : arg2`; the header prototype has it, m2c missed it); in the update case the
  `sp28` block is one 0x30-byte struct copy that is saved, mutated through `transformVec3ByMat34(mat, copy, live)` and
  restored, and the same stack words are reused as p/v38/v48 in the destruction and render cases, so they
  must be function-scope variables; `sp58` is a matrix in the update case and a 4-byte flag array copied from
  `D_mission_overlay_800A87B0` (`lwl/lwr`, bytes 9C 52 10 FF) in the destruction case. Remaining differences:
  register assignment of `arg0..arg2` (target: s4/s6/s0), save order, `sw zero` vs `mtc1`, rodata is still
  `INCLUDE_RODATA` (every float constant, 3 strings and the jump table would have to move to real literals and a
  real `switch` once the code matches). Header prototypes are used where the file includes the owner header;
  other callees are declared locally with loose types inside the draft.

## Drain pass 2 (2026-11-29)

The split at 0x800E9B10 was spimdisasm's, not the symbol file's (no symbol file named it). The fix is a size on the
existing entry: `initAtPtObject = 0x800E9AE0; // segment:mission_overlay size:0x114`. The `.s` now holds all
69 instructions, and `func_mission_overlay_800E9B10` is only an `alabel` inside it. Its `INCLUDE_ASM` line is gone.
splat still writes `func_mission_overlay_800E9B10 = 0x800E9B10;` to `undefined_funcs_auto.txt`, which is committed
so a split leaves the tree clean. The one-function draft is unchanged at score 58.

## Depth pass (2026-11-30): giant npcAtPtUpdate

**npcAtPtUpdate (1257 insns, jump table) MATCHED.** File ends `OBJECT MATCH`: 7 functions in C, only
`initAtPtObject` stays `INCLUDE_ASM` (draft improved, see below). All 46 `INCLUDE_RODATA` lines of the file
are gone: the `"-"` and anim/mesh strings, the `{0x9C, 0x52, 0x10, 0xFF}` colour initializer, the jump table and all
floats come from the compiler; the two garbage words after the last literal (`0xE4400000, 0x8FC20020`) are a `.word`
block at the end of the file. The old u8 * / byte-offset draft was replaced by a from-scratch typed version.

Score history (check_func): first compiling draft 165 (1259 insns, frame 0xD8 vs 0xC8) -> 416 (destruction as an
inline: frame right, but its colour initializer moved to the front of .rodata) -> 148 (destruction back in the
handler: 1277 insns) -> 56 (goto into the spawn block, 1258) -> 47 -> 5 (1257) -> 3 -> MATCH. No permuter.
Timings (wall clock): briefs, sibling reports and the .s about 25 minutes; whole typed handler in one go about 20 minutes
(compiled first time); 165 -> match in eight check runs, about 35 minutes.

### Structs (all local to the file; the five earlier functions were moved onto them and still match)
- `AtPt` (self->unk04, the AT-PT context): `AtPtFrame frame` at 0 (union of `Mat4x3`, `struct BankingBasis`,
  `struct AtPtVec3 row[4]`; rows position, forward, up, velocity), mesh 0x30 (`struct MeshInstance *`),
  `struct AtPtTemplate *tmpl` 0x34, `void *obj` 0x38, gun/barrel materials 0x3C/0x40 (`struct meshdef0_inner *` from
  `findMeshInstanceNodeByName`) and their part definitions 0x44/0x48 (`struct meshdef0 *`, written through the third
  argument), path context 0x4C (`struct CraftNpcCtx *`), radius 0x50, scale 0x54, turn speed 0x58, `fade` 0x5C, `recoil`
  0x60 (barrel kick, ramped by `fade`), aim yaw/pitch 0x64/0x68, `s16 state` 0x6C (0 start, 1 alive, 2 dying, 3 dead),
  step-sound phase/next time/index 0x70/0x74/0x78, slot ids 0x7A/0x7C/0x80/0x82, `s16 animIdx` 0x84 (0 walk, 1 start,
  2 stop), `void *anim[3]` 0x88, anim slot/channel 0x94/0x98, phase/duration/rate 0x9C-0xA4, the deferred
  setType1ActorParams arguments 0xA8-0xB2, `pendingState` 0xB3, out-of-range counter `s32` 0xB4.
- `AtPtTemplate` (level dat item): pos/rot/scale 0x10/0x1C/0x28, `u16 unk34[]`, health 0x6C, `struct UnkObjectiveArgs`
  0x70, out-of-range flag 0x88, name offset 0x8C, floats 0x90-0x9C, detail level 0xA0, fourth-slot flag 0xA8,
  0xAC/0xB0 (to updateActorTargetSelection), `f32 unkB4[9]` (read index-first as `(gMissionDifficulty + t->unkB4)[k]`
  for k = 0..4, plainly for 5..8), `f32 unkD8[3]` (per-difficulty cue range, index-first).
- `AtPtSlot` (the slot record the callbacks get: ctx at +4), `AtPtParent`, `AtPtDrawMsg`, `AtPtHitMsg`, `AtPtSetMsg`
  (same layouts as the sibling handlers), `AtPtCamera` (gPrimaryViewCamera: view matrix at 0x28, position in row 3).
- `gAtPtHitSpeechReadyTime` is an `f32` (next speech time); `resetAtPtHitSpeechCooldown` stores `0.0f` and still
  matches. `gAtPtLodDistances` is `f32[3]` (6, 12, 12); the mesh's unk04 points at [0] or [2] by
  gGameSettings.unk23.

### What decided the match
- **Stack frame (0xC8).** The aim/line-of-sight block (save the 0x30 frame, rotate forward/up by the aim angles,
  `validateActorTargetLOS`, restore) is `static inline atPtAimHasLos(ctx)`, the same code as
  tryGroundTroopFire in npc_ground_troops. Its two 0x30 locals form one freed chunk at 0x28. The destruction
  locals (at, dir, center, colour at 0x28/0x38/0x48/0x58) are carved from it. They must be freed again for message 4's
  three vectors (also 0x28/0x38/0x48). That happens when the destruction block itself ends in `destroy...; return 1;`.
  With the return after the block, message 4 got 0x60/0x70/0x88 and the frame grew by 16. This confirms the world_devastator
  observation that a block's slots are reused only when the block ends in a return.
- **The colour initializer must stay in the handler.** As a static inline defined before the handler, the inline's
  `u8 col[4] = {...}` is emitted to .rodata where the inline is defined, ahead of `"-"`; in the target it follows the
  handler's strings. So the destruction code is a plain block, not an inline.
- **Level test after the spawns.** The target tests gGameSettings.unk23, falls into the two spawnOrientedNpc calls, and
  puts the level decision tree (a `switch` on 3/6/9/13 with signed compares) after them, jumping back into the spawn
  code, which recomputes `&center` into s0. Writing the spawns twice (then-block and switch default) and relying on
  cross-jumping does not work: CSE keeps the earlier `&center` register in the first copy, so the copies differ and are
  not merged (1277 insns). `if (unk23) { spawnFire: spawns } else switch (...) { case 3..13: break; default: goto
  spawnFire; }` gives the target exactly; the label ends the CSE block, so `&center` is recomputed.
- `switch ((s32)gCurrentLevel)`: `enum Level` is unsigned in this compiler and gave `sltiu`.
- `step = dt * 4.0f` before the fade test (the target multiplies before the branch).
- Phase updates as `ctx->phase += dt / ctx->dur; if (ctx->phase >= 1.0f) ctx->phase -= 1.0f;` (a `t` local shared
  with the fade code put the sum in $f2). In animIdx 1, `phase -= 1.0f` must come before `pendingState = 3` (the other
  order adds a `mov.s`).
- `mesh = ctx->mesh = instantiateHobObjectByName("atpt_imp")` with an if/else into `f32 *pal` and one `mesh->unk04 = pal`
  (store from v0, copy in a0).
- Message 4: one `f32 (*m)[3]` for the camera view matrix and then for the gun and barrel matrices (the target keeps the
  view pointer in s2, the register of the part matrices).
- Message 5 speech clip: nested `if (level == 0xB) { if (rand() & 1) 0x1F0; else 0x217; } else 0x217;`. Both the `&&`
  if/else and the ternary put the 0x217 arm in the fall-through (branch sense reversed).
- Message 9: sub-kinds 1 and 3 `break` to the shared `return 1`, 2 and 8 `return 1`; in sub-kind 1 the unkA8 store is
  written before `pendingState = 1`.
- `isMeshSphereVisible` is called without the `andi 0xFF` a u8 return needs: its header prototype (u8) is
  renamed around `#include "main/mesh_objects.h"` and a local `s32` prototype is used.
- Everything else (message 1 init, teardown, hit/destroy, detail change, the debris loop with `fabsfAsm`, the
  out-of-range tail) compiled to the target's code from the sibling forms the first time.

### initAtPtObject - draft improved, 58 -> 3 differing instructions
Rewritten on `AtPt`/`AtPtTemplate` (index-first per-difficulty reads). It compiles to the target's 69 instructions in
the same order and registers, except that the target loads the second `ctx->tmpl` into v0 for the index `addu` and
copies it to s0 in the delay slot of `jal initActorTargeting`; mine loads it straight into s0 (3 words differ,
checked word by word against the .s). check_func prints `DIFF score=57` for it because build/ref still has the
function split at `func_mission_overlay_800E9B10` (12 + 57 insns): a C version can only reach `OBJECT MATCH` after
build/ref is re-snapshotted from a build without the split. Tried: `tmpl` assigned before the call, inside the first or
the last argument, a `f32 *p` row pointer (adds an addiu), an inline helper taking `tmpl` as a parameter. The cse dump
shows why: `tmpl = ctx->tmpl` either becomes the load itself or, when CSE sees a copy, `make_regs_eqv` keeps the
earlier pseudo canonical because `tmpl` is used only inside the current CSE block, and the copy disappears. One permuter run
(about 2200 iterations, base 210, stopped early) found nothing better.

### For the NPC handler family
- Same skeleton as npc_debris_field/npc_ground_troops/npc_water_craft/world_devastator. New here: a static inline's local array initializer is emitted to
  .rodata where the inline is *defined*, so string/initializer order also tells which blocks were not inlines.
- A `goto` into a then-block is the source form for "test A, fall into X, test B after X and jump back into X" when the
  duplicated-code cross-jump form leaves CSE differences in the first copy.
- A block-local array's slots are freed for later cases when the block ends in `return`.

## Depth pass (2026-12-03): initAtPtObject from the RTL dumps - still score 3

Worked from `cc1n64 -dsLtjflgcSR` dumps (cse, cse2, flow, lreg, greg, sched). The draft is unchanged (3 differing
words). What the target needs, and why every source form tried fails:

- Target: load `ctx->tmpl` into L (v0), `addu row = idx*4 + L`, copy C = L into s0 (delay slot of the first jal),
  C used after the call; ctx in s1. So C must be allocated by **local-alloc** (that is what puts it in s0 and pushes
  ctx to s1; as a global, ctx's priority 4*17/55 beats C's 2*5/~16 and ctx takes s0), and L must not end up in s0.
- **cse keeps the copy only if C is the canonical register** (make_regs_eqv: C used outside the cse block and dying
  later than L). A dead `tmpl = NULL;` in the `else { ctx->state = 3; }` arm does that: cse and cse2 keep the copy,
  flow deletes the dead store, and C is still block-local for local-alloc. But when C is canonical, cse also rewrites
  every later use of L into C and, when the copy comes before the addu, swaps the copy so the load goes into C.
- **local-alloc ties L into C's quantity** (combine_regs: L local and dying at the copy), and **global-alloc gives L
  C's hard reg** through the copy preference (set_preference from mark_reg_store; find_reg takes a preferred reg of
  related class whenever it is free). So L avoids s0 only if L is still live after the copy at allocation time, i.e.
  the copy must precede the addu after sched1. With the addu before the copy in the source, sched1 keeps it there
  (the copy sets a call-crossing pseudo, so it cannot become ready before the call is scheduled); with the copy
  first in the source, cse rewrites the addu to use C.
- Identical-arm if/else (the world_devastator trick): makes cse/flow keep the copy, but C then spans blocks and becomes a
  global (ctx gets s0, 22 words differ). With the copy after the join instead (arms hold `e = row->unkB4[4]` and the
  `obj` load), C is local and ctx is in s1, but L is global and takes s0 by preference (9 words differ). Arms that
  cse sees differently (one arm reached by follow-jumps, the other starting at a label) are not cross-jumped;
  reload_cse_regs also drops a reload in one arm when the earlier load's hard reg still holds the value. Constants
  used after the join (10.0f) are re-emitted to .rodata unless held in a variable.
- `do { } while (0)` before the copy: the copy becomes a sched1 barrier but cse2 ignores loop notes; no change.
- Index forms: `(idx + t->unkB4)[k]` gives `addu shift, t` (target order); a `(f32 *)t + idx` row pointer gives
  `addu t, shift`; an `f32 *p = idx + t->unkB4` row materialises `+0xB4` (extra addiu).

Not tried: anything that generates the copy after cse2 (e.g. a different SN pass), a variable reused for another
value between the copy and C's uses. Draft stays at score 3; no permuter run (as instructed).

## Depth pass, wave 16 (2026-12-03): initAtPtObject - instructions identical, waits on a re-snapshot

The build-check fork (`~/rs64_work/build-check-fork`, there named `func_mission_overlay_800E9AE0`) had the answer:
read `tmpl = ctx->tmpl` at the **top** of the then-block, before the four stores, and use `ctx->tmpl` directly (not
`tmpl`) in the `unk58` line and in the four `initActorTargeting` arguments; `tmpl` is used only for
`unkB4[5..8]` after the call. cse makes the early `tmpl` load and the first `ctx->tmpl` read one value (no store in
between), the stores force a reload of `ctx->tmpl` for the second row, and that reload is what ends up in v0 with the
`move s0,v0` in the jal delay slot: `tmpl`'s pseudo is now set before the stores, lives across the call and is
allocated s0, while the reload stays in v0. The fork's integer address arithmetic and its `one = 1.0f` local are not
needed: the typed `(gMissionDifficulty + ctx->tmpl->unkB4)[k]` form gives the same code.

Verified with `check_func.py --keep` + objdump against `build/ref`: all 69 instructions identical, `.rodata`
byte-identical, and the whole `.text` differs only in the two `%lo` addends of the 10.0f / 15.0f loads (ref:
`D_mission_overlay_800A86D4+0` / `..._800A86D8+0`, mine: `.rodata+4` / `.rodata+8`, the same address once linked).
check_func still prints `DIFF score=57` / `MISSING` because build/ref splits the function at
`func_mission_overlay_800E9B10`, so the draft stays under `INCLUDE_ASM` with `score 0`.

Orchestrator: enable the draft (delete the `INCLUDE_ASM` line and the `#if 0` wrapper), `make`, check the sha1, then
`check_func.py --snapshot`; after that the file should print `OBJECT MATCH` with it in C.

Lesson: when a value is loaded twice with stores in between and the target keeps the *second* load in a saved
register via a `move` in a delay slot, the named variable is likely the *first* load (set early, before the stores),
and the second load is the unnamed field read that cse could not merge.

## Wave 16 gate (orchestrator)

`initAtPtObject` enabled by hand: the ROM hash matched, and after the re-snapshot `build/ref` no longer has the
`func_mission_overlay_800E9B10` alabel split, so the file prints `OBJECT MATCH` with it in C. File all C.

## Vec3f cleanup, 2026-12-06

at and dir locals in the destruction burst became f32[3]; 2 of 3 warnings fixed. Kept: buildMat34FromFrame(mtx, npc->frame.m) 48 in 12 (line 254); the Mat4x3 parameter decays to f32 (*)[3], so this is the prototype in include/main/matrix_frame_math.h (orchestrator). All functions still match.

## Data and bss

Defined in C: `gAtPtLodDistances`, `gAtPtForwardAxis`, `gAtPtShotScale`, `gAtPtWalkStepTimes`, `gAtPtWalkStepSounds`,
`gAtPtStartStepTimes`, `gAtPtStartStepSounds`, `gAtPtStopStepTimes`, `gAtPtStopStepSounds` (u8[8]) and the bss
`gAtPtHitSpeechReadyTime`. All the file's own externs for them were deleted. No aliases, no INCLUDE_RODATA lines
removed. `OBJECT MATCH`.
