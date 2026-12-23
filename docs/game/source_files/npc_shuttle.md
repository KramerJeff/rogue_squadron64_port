# mission_overlay/npc_shuttle

## Port from build-check

All 5 tier A functions matched (gcc 2.8.1 -O2, as built). `npcShuttleUpdate` (tier C) was not attempted and is
still asm; it uses `D_mission_overlay_800A747C`, so that `INCLUDE_RODATA` line stays. The last `INCLUDE_RODATA`
(`800A75E4`, with its padding words) also stays, so their file-level `.word` asm is not needed.

Local types: `ShuttleNpc`, `ShuttleActorRef`, `ShuttleSlotEvent`. Local prototypes (no header covers them).

- `npcShuttleResetState`: needs `(u8 *)(difficulty * 4) + (s32)dat`; `dat + difficulty * 4` scores 3.
- `fireShuttleSecondary`: the `checkGunLineOfFire` result must be held in an `s32` with a `u8`
  return type. In ChannelA and ChannelB a `u8` local matches.
- `npcShuttleHandleDestruction`: their version relied on dead assignments (`t = r;` and two `r = 0;`). They are
  removed: one variable `i` for both the switch value and the loop counter matches. Their `FABSF_VAL` is
  `fabsfAsm`. `spawnDirectionalDebrisBurst` takes `f32` for the fifth argument, as in its definition.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass (2026-11-30): giant npcShuttleUpdate

**npcShuttleUpdate (1420 insns per check_func, 1491 in the queue; three jump tables) MATCHED.** The file is now fully C
(only the `fake_func_800D4EC4` padding stays `INCLUDE_ASM`) and ends in `OBJECT MATCH`. Both `INCLUDE_RODATA` lines
are gone: `"-"` (D_800A747C), the mesh/material strings, the three jump tables and all floats come from the compiler,
and the two garbage words after the last literal (`0x8FC30020, 0x30624000`, formerly part of D_800A75E4) are a
`.word` block at the end of the file. The 4 bytes `""` that splat shows at 800A74C4 are only the `.align 3` padding
before the first jump table. No permuter result was used (two runs were tried and killed; neither helped).

Score history: first compiling draft 259 (1426 insns) -> 175 (frame) -> 128 -> 96 (1420 insns) -> 91 -> 38 (register
assignment) -> 13 -> 4 -> MATCH.

### Structs (local to the file)
- `ShuttleCtx` (0x100, `self->unk04`, already allocated by the spawner; message 1/8 does not `rs_malloc`):
  `union ShuttleFrame frame` (Mat4x3 / rows position, forward, up, velocity), mesh 0x30, `struct ShuttleTmpl *tmpl`
  0x34, object 0x38, wing materials `wingA/wingB` 0x3C/0x40 (`struct ShuttleHmNode`, same layout as HmNode in
  main/heavy_mech_effects.c, matrix at 0x1C) and their bones `boneA/boneB` 0x44/0x48 (`struct ShuttleBone`, same layout as
  CraftBone in npc_water_craft), radius 0x4C, scale 0x50, four slot ids 0x54-0x5A, gunPair 0x5C, `s16 state` 0x5E (0 idle,
  1 active, 2 falling, 3 crashed, 4 gone), wing angle/position/rate 0x60/0x64/0x68, `s32 outOfRange` 0x6C, spin
  axis/speed 0x70/0x7C (set by npcShuttleHandleDestruction), audio node 0x80 (0x44 bytes), audio-on 0xC4, `type` 0xC5
  (0 imp_shuttle 0x24, 1 v_hls_hi 0x2C, 2 mshuttle 0x48, 3 raptor 0x4D), `struct GlowNode` 0xC8.
  The five earlier functions still use the old partial `ShuttleNpc` / byte-offset view; they were not touched.
- `ShuttleTmpl` (dat item): pos/rot/scale 0x10/0x1C/0x28, `u16 unk34[]`, health 0x6C, objective 0x70, out-of-range
  flag 0x88, name offset 0x8C, actor floats 0x90-0x9C, flags 0xA0/0xA4, 0xA8, f32 0xAC, wings-open 0xB0, 0xB4, 0xB8,
  detail level 0xBC, fourth slot 0xC0, 0xC4/0xC8 (to updateActorTargetSelection), per-difficulty floats 0xE8 for
  the mshuttle (the words from 0xC8 depend on the kind; see npcShuttleResetState).
- `ShuttleParent` (same as GtParent), `ShuttleDrawMsg`, `ShuttleHitMsg` (f32 *at 0x08 = hit position+velocity),
  `ShuttleSetMsg` (message 9, union words as CraftSetMsg plus `char *` and two u16 halves), `ShuttleEvent` (12 bytes,
  sent with slotDispatcherIter in sub-kind 6). Added includes main/matrix_frame_math.h (setFrameFromEulerAngles,
  buildMat34FromFrame) and the sibling set (common_variables, main_heap, dat_file_loading, dat_npc_setup, bss_80139020, dat_event_triggers, object_context_pool,
  song_slots_cues, slot_action_dispatch, scripted_actor_effects); local prototypes for instantiateHobObjectByName, findMeshInstanceNodeByName, cosf,
  sampleTerrainHeightAtWorldXz (as in the siblings).

### What decided it
- **Missing prototypes.** setFrameFromEulerAngles and buildMat34FromFrame were called unprototyped (floats passed
  as doubles): include main/matrix_frame_math.h.
- **Stack frame.** The target has three buffers shared by every message: sp+0x28 (spin quaternion, debris position,
  msg 6 vector, msg 5 hit position), sp+0x38 (rotated row, debris velocity, msg 9 slot event) and sp+0x48 (smoke
  transform). Block-scope arrays never share slots in this compiler (tested), so they are function-level: `f32 v[4]`,
  a union of the 12-byte row / `f32[3]` / event, and `f32 transform[12]`.
- **u16 `flags`** for `updateActorFlags(obj, f, f ^ 0xFFFF)` with `f = (A0 != 0) << 6; if (A4) f |= 0x80;`
  gives the target's `move a2,a0; ori a2,a0,0x80; move a1,a2` (s32 folds the copy away).
- **Message 9 sub-kind 0 duplicated arms.** `if (dir == 0) { rate = -1/t; if (type != 3) sound; } else { rate = 1/t;
  if (type != 3) sound; }`: cross-jumping (after reload) merges the identical tails, leaving the target's arms that
  each load t and the constant, and one div.s after the join. Neither a ternary nor an if/else without the sound
  gets the div merged.
- **Register assignment (s2 arg2, s3, s4 self, s5 name, s6 kind, s7 msg, fp parent)** needed `kind` (the shuttle
  type chosen in the mesh switch) to stay live past the slot-table code, so that it conflicts with the table base in
  s3 and gets a lower priority than self and name. The code shows no later use of kind, and `if (kind != 3)` for the
  audio gives the right registers but a `beq s6` instead of the target's `lbu 0xC5`. What matched: a test of kind with
  **identical arms** around the wing-open store (`if (kind != 3) wingAngle = 110.0f; else wingAngle = 110.0f;`).
  Cross-jumping after register allocation merges the arms and deletes the branch, so no code remains, but kind was
  live there during allocation. The same branch is the block boundary that keeps `110.0f` loaded and stored before
  `1.0f` (a `do { } while (0)` did that before). Found with `cc1n64 -dg/-dl` dumps (`Register N used X times across
  Y insns`, "regs to allocate" order and dispositions): gcc 2.8.1 global.c allocates by
  `floor_log2(refs)*refs/live_length` and in pass 0 only reuses hard regs already used by earlier allocnos.
- **Case 2 rotated row per-call `addiu a2,sp,0x38`.** With the union at function level, cse keeps `&u` in s0 for both
  rotateVec3ByQuat calls. A second identical-arms branch (`if (state == 3) rotate(...); else rotate(...);` around the
  first call) puts a label between the two address computations (cse stops), and is deleted after reload, so the
  scheduler still sees one block.
- Smaller ones: message 9 sub-kind 7 uses its own block-local `char *` (not the message-1 `name`: sharing it made
  name's priority too high); the event stores are written in field order; the wing flap is a `static inline` used by
  states 0 and 1; the bone begin/end blocks of message 4 are the npc_water_craft craftBone inlines; state 3 is the
  npcShuttleHandleDestruction debris loop with `fabsfAsm`.

### New for the NPC handler family
- **Identical-arms branches as a register-allocation / cse tool.** A branch whose two arms are the same C is merged by
  cross-jumping and removed after reload (jump2), so it costs no code, but before that it (a) keeps the tested variable
  live (allocation priority and conflicts) and (b) splits the basic block for cse and sched1. If the target's register
  assignment needs a variable live where the code shows no use of it, look for this.
- Duplicated code in both arms of an if/else (here the sound call) is the source of "shared div/store after the join
  with operand loads in each arm".
- Harness: `~/rs64_work/giant_shuttle/{cc.sh,dump.sh,alloc.sh}` compile a scratch .c / the preprocessed file with
  cc1n64 under wibo and print the global-alloc order with dispositions; this settled the stack-slot and allocation
  questions much faster than check_func round trips.

### Timings (wall clock, approximate)
Briefs, reports, siblings, .s and m2c: 35 min; whole draft in one go: 30 min (compiled first time, 259); 259 -> 91
(frame, prototypes, flags, wing stores, wingRate): 1 h; register assignment and the stack-slot experiments: 1.5 h;
38 -> match: 30 min.

### For the orchestrator
- None required. `instantiateHobObjectByName` (definition `u8 *`) and `findMeshInstanceNodeByName` (definition
  `struct UnkHmtOwner *, u8 *, s32 *`, returns `u8 *`) still have local prototypes here as in npc_water_craft/world_devastator because no
  header declares them.

## Cleanup (2026-11-30)

One typed view per object; the file stays `OBJECT MATCH`.

- **ShuttleNpc and ShuttleActorRef deleted.** The five older functions now use `ShuttleCtx` and `struct ShuttleTmpl`
  like npcShuttleUpdate. ShuttleActorRef was the NPC slot (`struct D_80130BB8_type`): createAndInitObject calls the
  init callback with it and its `unk04` is the ShuttleCtx. ShuttleNpc fields mapped to ShuttleCtx: pos 0x24 =
  `frame.m[3]` (the sound position, as in the giant), meshInstance 0x30 = `mesh`, datItem 0x34 = `tmpl`,
  object 0x38, gunPair 0x5C, unk5E = `state`, unk60 = `wingAngle` (the guns fire only with the wings at least
  70/90 degrees open), type 0xC5.
- **npcShuttleResetState** now has the createAndInitObject callback signature
  `(struct D_80130BB8_type *, void *, struct UnkObjectSpawnData *)`, so the `(void *)` cast at the call is gone.
  The three tick callbacks take `struct D_80130BB8_type *self`.
- **npcShuttleHandleDestruction** takes `ShuttleCtx *`; the `(u8 *)ctx` cast at its call is gone. Byte offsets
  became `radius` 0x4C, `state` 0x5E, `type` 0xC5, `frame.m[0]` (position), `spinAxis` 0x70, `spinSpeed` 0x7C.
  The object's u16 at 0x198 is `struct ShuttleObject` (local, `u8 pad000[0x198]; u16 unk198;`, the owner NPC slot
  that createAndInitObject copies from `self->unk16`; same pattern as WalkerObj_7CEA0), read through
  `((struct ShuttleObject *)ctx->object)->unk198` because `ctx->object` stays `void *` (the callees each declare
  their own struct for it).
- **ShuttleTmpl from 0xC8** is a union `byType`: `struct ShuttleTmplGun gun` (types 0/1: motion pair 0xC8, anim
  0xD0, maxAimAngle 0xE0) and `struct ShuttleTmplTwoGun twoGun` (mshuttle: unkC8, motion 0xCC, anim 0xD4, unkE8
  0xE8, scndAnim 0xF0, maxAimAngle 0x100). The giant's `t->unkC8` / `t->unkE8` are now `t->byType.twoGun.*`.
  Per-difficulty reads are written `(gMissionDifficulty + array)[k]`: this gives the target's addu operand
  order where `array[D]` and `dat + D * 4` swap it (score 2-4). The old
  `(u8 *)(D * 4) + (s32)dat` integer-add artifact is no longer needed.
- Smaller: the tick functions' `u8 buf[0x30]` is a `Mat4x3` (`buf[0]` where the callee takes `f32 *`); the
  `gShuttleShotScaleA/85C/868` externs are `f32[]` (as triggerCueWithSlotEffect takes); the
  `(struct Unk3DVecCopy *)` / `(struct UnkActorMotion *)` / `(struct UnkObjectNpcOwner *)` casts on `void *`
  arguments are gone or `(void *)` as in the giant; the frame copy is `zmemcpy(transform, &ctx->frame, 0x30)` and
  spawnExplosionSprite gets `(s32)ctx->frame.m[0]` (its other caller passes a position too).

Left as is:
- Casts at calls into other files whose prototypes use a different type: `(s32)` for the s32 pointer parameters of
  spawnExplosionSprite, spawnShockwaveAtFrame, spawnDebris1Npc, updateActorTargetSelection,
  advanceMeshGlowBlink; `(struct UnkPooledObject **)&ctx->object` for createAndInitObject (that struct is
  local to object_context_pool.c); `(void *)tmpl` for setNpcHealth's `struct UnkNpcHealthStats *`.
- `*(f32 *)arg2` (message 3 dt) and `*(u16 *)arg2` (message 6 slot): scalar message payloads at offset 0, not
  struct fields.
- `ShuttleSlotEvent` (0x20 bytes, slotDispatcherIter kind 0xA) and `ShuttleEvent` (12 bytes, kind 5) are different
  messages, not duplicate views.

## Data and bss

Defined in C: gShuttleShotScaleA, gShuttleShotScaleB, gShuttleSecondaryShotScale, gShuttleLodDistances, pad D_mission_overlay_8010A87C. No aliases. check_func: OBJECT MATCH.

## Naming wave 9

`ShuttleSlotEvent` fields were wrong (`npcTypeId`, `x`, `y`, `z`, `flag`): it is message 0xA to the shot (kind,
targetSlot, steerPeriod, lifetime, maxSpeed, turnRate, avoidTerrain, as GuidedSetMsg). `anim`/`scndAnim` in the
template are `gunBurst`/`scndGunBurst` (initActorGun burst parameters).
