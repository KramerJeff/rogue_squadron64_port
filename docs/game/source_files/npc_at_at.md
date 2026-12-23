# src/mission_overlay/npc_at_at.c (AT-AT NPC) - report

npc_at_at was a pilot file and had no report before this pass. It uses the default compiler (gcc 2.8.1 -O2).

## Depth pass

File ends at `OBJECT MATCH`: 8 matched in C; spawnAtAtFootstepDustBurst (draft), npcAtAtUpdate (1536 insns) and
fake_func padding are still asm.

### Matched
- **npcAtAtHandleDestruction (445)**: modelled on the npcAtStHandleDestruction draft in npc_at_st.c. It is
  `switch (mode) { case 0: ... case 1: ... }`, with:
  - The level check `if (B63 != 0) { n = 80; spawn: ...3 spawnOrientedNpc... } else switch (level) { case 3,6,9,13:
    n = 15; break; default: n = 40; goto spawn; }`.
  - Case 1 does `i = 0;` before `pos.y -= 0.5f` (the target reuses s2 = 0 for the NULL arguments).
  - The rand spreads use `fabsfAsm`, and the abs result and the sum share one variable:
    `a = fabsfAsm(...); a += 15.0f;`. With `a = fabsfAsm(...) + 15.0f` it was score 8, with abs.s into a temp.
  - The 4-byte colour initializer `atAtExplosionColor` and the "sh" string `strAtAtHeadAttach`
    stay INCLUDE_RODATA plus extern (their rodata sits before crushGroundTroopsUnderAtAtFoot's floats). The floats are
    literals.
- **tickAtAtBodyTransform (451)**: modelled on aimAtStHeadAtTarget (npc_at_st.c). The then-branch vectors are the
  16-byte padded `AtAtVec3P` (the same stack-slot reuse fix; with 12-byte ones the frame is 0x10 too big). Copies
  into them use `*(struct AtAtVec3 *)&x`. `r2` must be `s32`; as a `u8` it gets an extra `move` and the wrong
  register in the `sb` / stack argument. AT-AT specifics:
  - `predictTargetLeadPosition(a, p, 10.0f, rel)`, then the three `from += unk54 * k` offsets.
  - The sound block is `if (ang > 5) { if (unk93 == 0) {...} } else if (unk93 == r2) {...}`, in both branches.
  - `lim = unkF8 * dt`.
  - Clamps of ±22 (unk58) and ±30 (unk5C), in the then-branch only.

### Draft
- **spawnAtAtFootstepDustBurst, score 35 (now prints 33, draft unchanged)**. This pass tried one change, as asked:
  a chained `unk28 = unk2C = 1.0f`. No change. fabsfAsm is not relevant (no abs.s). It has been through two
  permuter passes already.

### Local types changed/added
- `struct AtAtActor` gains unk50, unk58, unk5C, unk93, unk94 (a list node, passed by address) and unkF8.
- `struct AtAtVec3` and the AT-AT structs moved above tickAtAtBodyTransform.
- Added `AtAtColor`, `AtAtTmplFlags` (unk34->unk4C) and `AtAtVec3P`, the `AAV` macro, the `fabsfAsm` helper,
  `extern atAtForwardAxis`, and prototypes for the spawn/vector/sound helpers.

### Left for later
- npcAtAtUpdate (1536 insns) is out of scope.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Breadth pass (2026-11-29)

No new matches; file still ends at `OBJECT MATCH` (8 in C). spawnAtAtFootstepDustBurst draft stays at score 33-35.
Tried this pass, all no better:
- local `one = 1.0f` shared by unk28 / unk2C / unk58: same score 33, 1.0f still lands last in rodata.
- `params.unk00 = 5.0f` moved after the unk64 store: score 53, rodata order breaks (1.5f first).
- `five` local assigned first and stored after unk64: rodata order right, but the scheduler hoists all zero stores
  and the 7 constant loads past the pos copy: score 66.
The target holds 5.0f in f2 until its (late) store at +0x54 while all seven constants are loaded up front; ours frees
f0 after the early 5.0f store and reuses it for 1.0f. No source ordering found that keeps both rodata order and the
register assignment.

npcAtAtUpdate (1592 insns, jump table): m2c output is ~800 lines with ~25 untyped (`?`) externs and many untyped
locals; not turned into a draft this pass.

## Depth pass (2026-11-30): giant npcAtAtUpdate

**npcAtAtUpdate (1536 insns per check_func, 1592 in the queue; two jump tables) is a complete draft whose only
difference is one `andi v0,v0,0xff` after `isMeshSphereVisible` (score 25: the extra word shifts every later
branch offset).** `main/mesh_objects.h` declares that function `u8`; the target uses the full return register. With the
declaration returning `s32` (tested only with a temporary local `#define ..._hdr`, which is not in the file) the
function is `MATCH` and the file `OBJECT MATCH` with the draft enabled. So once the header says `s32`, the draft can be
switched on as it is (`try_enable_drafts.py` should do it: the draft reaches `"-"` through `extern char
strAtAtNoItemName[]`, whose `INCLUDE_RODATA` line stays). After enabling, that extern and its
`INCLUDE_RODATA` line can become the literal `"-"` (also checked: OBJECT MATCH). All other strings, both jump tables
and all floats of the giant come from the compiler; no padding words are needed. File ends at `OBJECT MATCH` (8
functions in C; the dust-burst and giant drafts and the padding stay asm). No permuter.

Score history (check_func; the first three with the u8 header, the rest with the temporary s32 declaration): first
compiling draft 555 (1539 insns, frame 0x160 vs 0x120) -> 531 (step-sound inline, `ht` in an else block) -> 86 (1536,
frame right: block structure of messages 3 and 4, `v` inside its if) -> 30 (separate `hp` in message 3: fixed the
whole s4/s5/s6 rotation) -> 33/36 (cross-jump experiments; `goto remove` gave the target's layout) -> 8
(`atAtStepSoundTimes[0]` directly) -> 6 (unkF4 before unkE7 in message 1) -> MATCH (`gNpcCategoryHeadTowableAtAts` as
an array element). Timings (wall clock): briefs, six sibling reports, the AT-ST C, the .s and m2c about 35 minutes;
typed structs and the whole handler in one go about 25 minutes (compiled first time); 555 -> 86 about 40 minutes
(mostly working out the stack-slot rule below with small test files under `cc1n64`); 86 -> match about 30 minutes.

### Structs (all local to the file; the eight matched functions were moved onto them and still match)
- `struct AtAtActor` now has the whole AT-AT context: `union AtAtFrame frame` (Mat4x3 / `struct AtAtVec3 row[4]`;
  rows position, forward, up, velocity; the old `unk24` is `frame.m[3]`), mesh 0x30 (`struct AtAtModel`: header
  with scale 0x34 / radius 0x44, LOD pointer 0x04, flags `u16` 0x08, anim tree 0x18, matrix 0x28), `struct
  AtAtTemplate *` 0x34, `void *` object 0x38 (spawnAtAtCollapseDust reads the object's `unk198` through `struct
  AtAtObject *`), joint_4/head part nodes 0x3C/0x40 (`struct AtAtHmtNode`, matrix at 0x1C) and their part definitions
  0x44/0x48 (`struct AtAtMaterial`, the AT-ST player material layout), path 0x4C (`struct CraftNpcCtx`),
  radius/scale/head yaw/pitch 0x50-0x5C, slot ids `u16` 0x60-0x6A (0x64 unused), linked flag 0x6C, `s8` death
  footstep index 0x6D, foot index 0x6E, anim index 0x6F (0 walk, 1 die), anims `s32[2]` 0x70, slot/channel 0x78/0x7C,
  time/duration/rate 0x80-0x88, flags 0x90-0x93 (switch to die anim, dying, destroyed, audio active), audio node 0x94,
  0xD8, saved anim ramp value 0xDC, inherited "sb"/"sh" NPCs 0xE0/0xE2, `s16` out-of-range counter 0xE4, state 0xE6
  (0 start, 1 walk, 2 falling, 3 down, 4 head shot off, 5 burning), `s8` step-sound index 0xE7, linked AT-AT
  slot/value 0xE8/0xEC, step-sound phase/next time 0xF0/0xF4, 0xF8 (head turn speed, then the burn timer), LOD
  override timer 0xFC.
- `struct AtAtTemplate` (dat item): pos/rot/scale, `u16 unk34[0xC]` (checkDatTriggerZoneCrossings), flags `s32` 0x4C
  (0x40000000 head gone, 0x80000000 linked; the old `AtAtTmplFlags` cast is gone), health 0x6C (read index-first),
  objective 0x70, 0x88, name offset 0x8C, 0x90-0x9C, detail 0xA0, 0xA4, 0xA8/0xAC (updateActorTargetSelection),
  `f32 unkDC` (health fraction kept when the legs give way; 0 = explode at once).
- `AtAtParent`, `AtAtDrawMsg`, `AtAtHitMsg` (+ `AtAtHitPart`, part name at 0x24), `AtAtSetMsg` (union `s32`/`u16` at
  0: detail level or sender slot, 0x04, sub-kind 0x18; also the message sent to the linked AT-AT), `AtAtHeavyMechTmpl`
  (as in world_devastator/npc_at_st).
- `extern u16 gNpcCategoryHeadTowableAtAts[]` (was a scalar): it is slot-table entry `gNpcCategoryHeads[16]` under its own
  splat name, read as `[0]` (findNearestNpcWithinRange still matches).

### What decided it
- **Stack slots, the rule.** Tested with small files compiled by cc1n64 (`~/rs64_work/giant_atat/t/`): a block-local
  whose address has been taken moves out one block level after every *expression statement* at its current level
  (gcc's `preserve_temp_slots` after each statement), and its slot is freed when the block at its current level ends.
  So `{ T x; f(&x); return 1; }` directly in a case keeps `x` for the whole function (`f(&x);` moves it to the switch
  body), while a local used only by statements of a nested block, with no expression statement of its own level
  after that, is freed at its block's end. `if (c) stmt;` without braces puts `stmt` at the enclosing level, so braces
  matter. A struct-copy local (`saved`, address never taken) is always freed at its block end. Freed neighbouring
  slots are combined; a new local takes the best-fitting free slot or goes on top.
- Applied: message 1's `v[3]` is declared inside `if (!(unk4C & 0x40000000))` and `ht` in the else block of the last
  if, so both are free again for message 3. Message 3's `ev` (sp+0x28) must stay allocated until the inner switch
  ends: it gets out to that level through `if (unk90 != 0) tick...;` and `if (unk6F == 0) atAtStepSound(...);` without
  braces and through `los = 0;`, and the inner cases are braced blocks so nothing at the switch level moves it further.
  The frame copy then does not fit in the remaining 0x20 bytes of message 1's freed slots and goes to sp+0x68, as in
  the target. Message 4's matrices and vectors are carved from the freed 0x70 (matrices declared first), its `tex` is
  new at sp+0xB8 and freed (its block ends in `return 1`); `if (unk93 != 0) sndUpdateEmitter(...);` without
  braces moves the matrices out to the switch level, so message 5's `ht` goes on top of them at sp+0xB8.
- **The LOS test is not an inline here**: the target clears the flag in the delay slot of the seek call, two calls
  before isPendingChildNpcActive, so `los = 0;` comes before the seek and the frame save / lookup("a") / restore is a
  plain block (unlike atStHeadHasLos in npc_at_st, where the clear sits in isPendingChildNpcActive's delay slot).
- **Separate `hp` in message 3** (block-local `s32`): reusing message 1's `health` put it in a saved register and
  rotated self/name/health through s4/s5/s6 (86 -> 30).
- **Step sounds = static inline `atAtStepSound(ctx, dt, times, kinds)`** (the playAtStFootstepSounds body): its
  pointer parameters give the hoisted `addiu s0,..D_8010A630` / `addiu a0,..D_8010A654`. The reset branch reads
  `atAtStepSoundTimes[0]` directly, like startAtAtDeathAnimation: an array element is MEM_IN_STRUCT, so
  the load may alias the `unkF0` store and stays after it (`times[0]` was hoisted above it). Same effect in message 1:
  `ctx->unkF4 = D_...[0]` before `ctx->unkE7 = 0` keeps the `sb` below the load, and `gNpcCategoryHeadTowableAtAts[0]` (an array
  element) keeps the `unk80` store above the slot-id load.
- **`goto remove`**: state 3 (health gone) and the out-of-range test jump into state 5's `destroyNpcSlotByIndex(self
  ->unk16); return 1;`. Written out three times, cross-jumping keeps state 3's copy instead (the target keeps the one in
  state 5); `if (!(F8 <= 0)) return 1;` forms changed nothing.
- Everything else came from the sibling idioms first time: `case 0: unkE6 = 1;` falling into case 1; the `== 1 ? :`
  slot tables (the base address CSE'd into s0 and the constant 1 into s3); `ctx->unk30 = instantiateHobObjectByName(..)` then
  `ctx->unk30->unk04 = ..` (store from v0, no `mesh` variable needed here); chained `m[3][0..2] = 0.0f`; `fabsfAsm` for
  the random start time; one `f32 (*m)[3]` for the camera and both part matrices; the integer-add name pointer; the
  template reloads for initActorAsType1; `datItemSetObjectiveBooleanCount` through a block-local `t`; the `unk88 == 0
  || isNpcWithinActiveReferenceRange(..) != 0` tail (`s16` counter); `u8 weak` / `s32 tier` locals and the hit-zone
  `goto body` in message 5; message 9 cases written in the order 12, 13, 14, 8.

### For the orchestrator
- `isMeshSphereVisible` (main/mesh_objects.h, u8) should return `s32`; then enable this draft (npc_at_st and npc_at_pt can
  drop their `#define ..._hdr` workaround at the same time).
- `spawnInheritedNpcVariantC` has no header prototype; its definition (main/npc_slots.c, still a draft) is `u16 (s16, s32,
  s32)`, but the caller loads `self->unk16` with `lhu` and passes a name and a vector: local prototype `u16 (u16, char
  *, f32 *)`. `setRandomPartLaunch`, `spawnHeavyMechSubEffect`, `instantiateHobObjectByName`, `findMeshInstanceNodeByName`,
  `raycastTerrain`, `setFrameFromEulerAngles`, `applyModelAnimSlotToNodes`, `mat3x4Multiply`, `zmemcpy`,
  `rs_free` and `seekAllModelAnimChannelsInSlotToTime` use local prototypes as in npc_at_st.c.
- Added includes: main/bss_80139020.h, mission_overlay/object_context_pool.h, main/dat_file_loading.h, mission_overlay/dat_event_triggers.h,
  mission_overlay/scripted_actor_effects.h, main/dat_npc_setup.h, mission_overlay/slot_action_dispatch.h, main/string_utils.h.

### For the NPC handler family
- The stack-slot rule above explains the earlier observations ("block locals are permanent", "a block ending in
  return frees its slots"): what counts is an expression statement at the local's own block level after its address
  is taken, and braces. When a frame is too big, look for an address-taken local whose block has a later expression
  statement (or an unbraced `if` body) at its level; when a slot is reused too early, look for the opposite.
- A load that the target keeps below a store to the context, where yours is hoisted above it: read the global as an
  array element (`D[0]`, MEM_IN_STRUCT) rather than through a pointer or as a scalar.
- A shared `destroy; return 1;` tail that the target keeps in a *later* case: a label there and `goto` from the others.

### spawnAtAtFootstepDustBurst - unchanged, score 33
Five more variants, each exactly score 33 with the same diff: `unk58 = 1.0f` instead of `= unk28`; `sx = 1.5f`
before the `unk00` store; a `one` local assigned at the very top for the three 1.0 stores; the first two together;
`unk2C` stored before `unk28`. The 1.0 load lands after the 5.0 store whatever the source order, so f0 is reused; the
target's trunc temporary in $f16 (ours $f10) suggests a different register-allocation picture, not only scheduling.
Not pursued further (it has been through two permuter passes).

Orchestrator follow-up (2026-11-30): `isMeshSphereVisible` is no longer declared in `main/mesh_objects.h`; its callers
declare it returning `s32` with a comment (the u8 definition still matches). `npcAtAtUpdate` is enabled.

## Depth pass (2026-12-03): spawnAtAtFootstepDustBurst matched

**spawnAtAtFootstepDustBurst (115 insns per check_func) MATCH**, first compile, ported from the build-check fork
(`~/rs64_work/build-check-fork/src/mission_overlay/npc_at_at.c`, same name there) onto this file's `struct
AtAtDustEmitterTmpl`. File ends at `OBJECT MATCH` (10 matched in C; only `fake_func_800CEF1C` padding is asm). No permuter,
no RTL dumps needed.

What decided it: **the `unk64` store belongs in field order**, after `unk5C`, not right after the position copy.
Tested one change at a time against the fork form:
- fork form with `params.unk64 = ...` moved back to just after `params.pos = ...`: score 29 (the old FPU picture: 5.0f
  and 1.0f sharing f0, 1.0f last in rodata).
- fork form with `sx`/`sy` assigned where the old draft had them (not as initialisers): still MATCH, so the
  initialisers do not matter.
- The other fork differences (`unk58 = 1.0f` instead of `= unk28`, the ternary for `unk68`) were carried along; the
  earlier passes had already shown the `unk58` form alone is neutral.
The old draft's single out-of-order integer store early in a long constant-store block was enough to change sched1's
order of the seven float constant loads and with it the FPR assignment; two permuter passes and ~10 hand variants
(all on the FP constants) never touched it.

## Data and bss

Defined in C (address order): atAtLodDistances, atAtLodDistancesAlt, atAtForwardAxis, atAtShotScale, atAtStepSoundTimes, atAtStepSoundKinds, atAtLegAttachPointNames. The leg strings are owned by npc_probe_droid (its INCLUDE_RODATA), so the table uses `extern char strAtAtLeg*[]`. `struct AtAtVec3` moved above the data block. No INCLUDE_RODATA removed, no aliases. check_func: OBJECT MATCH.
