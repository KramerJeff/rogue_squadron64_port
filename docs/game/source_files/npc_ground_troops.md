# mission_overlay/npc_ground_troops

## Port from build-check

Matched `aimGroundTroopAtTarget` (308), `tickGroundTroopFireEffect` (72), `initGroundTroopObject` (59). All matched on the first build.

- Uses the `main/math_vec_trig.h`, `main/192E0.h` and `main/matrix_frame_math.h` prototypes (`Mat4x3` locals; one cast on the npc pointer passed to `buildMat34FromFrame`).
- Local types: `FsNpc`, `FsV3i` (integer 12-byte copy of a float vector), `AttachMtx`.
- Not tried: `tryGroundTroopFire` and `npcGroundTroopUpdate` (tier B).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass (2026-11-30)

**Both remaining functions MATCHED; the file is now fully C** (only the `fake_func_800E8A34` padding stays
`INCLUDE_ASM`) and ends in `OBJECT MATCH`. No `INCLUDE_RODATA` lines existed; all strings, floats and both jump
tables come from the compiler and no padding `.word` block was needed.

- `tryGroundTroopFire` (112): first draft score 26, matched on the second attempt.
- `npcGroundTroopUpdate` (1010 per check_func, 1044 in the queue; two jump tables): first compiling draft score 83
  (same instruction count) -> 18 -> MATCH in three check runs. No permuter.

Timings (wall clock): reading the briefs, both `.s` files, the m2c output and the npcDebrisFieldUpdate sibling and
collecting every callee prototype about 25 minutes; function 1 about 15 minutes; writing the whole giant in one go
with typed structs about 20 minutes (compiled first time); 83 -> match about 10 minutes.

### Structs (all local to the file)
- `FsNpc` is now the full ground-troop context (it was a partial view used by aimGroundTroopAtTarget,
  which still matches with the old field names `obj`, `f48`, `f4C`, `f5C`): `GtFrame frame` at 0 (union of `Mat4x3`,
  `AttachMtx`, `struct BankingBasis`, `struct GtVec3 row[4]`; rows are position, forward, up, velocity), mesh 0x30,
  `struct GtTemplate *tmpl` 0x34, `void *obj` 0x38 (was `s32`), `struct CraftNpcCtx *path` 0x3C, radius 0x40,
  scale 0x44, aim angles f48/f4C, four NPC slot ids 0x50-0x56, 0x58 (anim speed, set by initGroundTroopObject),
  f5C, `s16 anim` 0x60 (0 strun, 1 rprun, 2 civrun, 3 iburun), `s16 frameIdx` 0x62, `s16 state` 0x64 (0 start,
  1 run, 2 dying, 3 stop-and-aim, 4 shooting), `u8 unk66` 0x66, `s8 outOfRange` 0x67, `f32 timer` 0x68.
- `GtTemplate` (level dat item, type 0x3B/0x3C/0x3D/0x50 = the four `spawnNpcOfType` cases in main/dat_npc_setup): pos 0x10,
  rot 0x1C, scale 0x28, `u16 unk34[]` (to checkDatTriggerZoneCrossings), objective boolean/count/threshold
  0x60/0x64/0x68 (checked only on level 0x14), `struct UnkObjectiveArgs` 0x70, out-of-range flag 0x88, name offset
  0x8C, floats 0x90-0x9C, detail level 0xA0, 0xA4, 0xA8 (to updateActorTargetSelection).
- `GtDatItem` (what the troop is placed on: kind 3 static, 7 circle with radius rot[0], 6 box with extents
  scale[0]/scale[2]), `GtParent` (same layout as NpcDebrisParent), `GtDrawMsg` (msg 4: render ctx 0, CraftNode ** 8),
  `GtHitMsg` (msg 5), `GtSetMsg` (msg 9, same as NpcDebrisSetMsg), `GtObject` (only the u16 at 0x198),
  `GtAnimPair` (`gGroundTroopAnimSlots[4]` = {run, shoot} pool entries per anim).
- Local copies of `struct CraftNpcCtx` (first 7 floats) and `struct BankingBasis` from main/craft_npc_spawning.c, so the path
  context and `updateCraftShadow(..., &ctx->frame.basis, ...)` need no casts.
- Separate externs `gTrooperShootAnimSlot/EC/F0/F4` and `gNpcCategoryHeadGroundTroops`: the target references them as their own
  symbols (only `gNpcCategoryHeads + 0x14` appears as an addend).

### What decided the match
- **Inline helpers with constant arguments.** The target passes `1.0f`/`0.0f` to `initActorGun` as
  integer immediates (`lui a1,0x3f80`, `sw zero`, `lw a2,0x24(sp)`) and does not share the 0.0 with the following
  `tickActorGun` (`move a2,zero`). Literals written at the call give FPR pseudos (`lwc1`/`mfc1`, and
  the 0.0 kept in `$f20` across the call). The fix is `static inline gtFireCue(npc, dt, f32 one, f32 zero)` called
  with `1.0f, 0.0f`: gcc substitutes constant actuals straight into the inlined call, so they are never forced into
  pseudos. The same inline is used in state 4 of the giant. Worth trying whenever a float-literal call argument shows
  up as `lui aN` or a `sw zero`/`lw` pair instead of `lwc1`/`mfc1`.
- **String order revealed a second inline.** The target's `.rodata` has `"gt_strun", "gt_stsht", "-", "gt_rprun"...`,
  although `"-"` is used first in the giant. Strings are emitted when an inline function's body is expanded, so a
  `static inline gtSwapMesh(ctx, shoot)` (release mesh, `instantiateHobObjectByName(shoot == 0 ? "gt_strun" : "gt_stsht")`,
  re-point the npc context's mesh, recompute the mesh matrix) defined just before the giant gives exactly that order.
  This one change took the score from 83 to 18 (the string offsets were most of it, and it also fixed an s2/s3 swap).
- Case 3's level-0x14 objective check uses a block-local template pointer: the function-wide `tmpl` (live across calls
  in message 1) put it in `s2` instead of `a0`.
- `ctx->radius = ...` written before the five zero stores, not after them (scheduling of the `createAndInitObject`
  argument setup).
- The scatter tail (sampleTerrainHeightAtWorldXz, random forward vector, normalize) is written out in both the kind 7 and
  the kind 6 branch; cross-jumping merges them and drops the second copy's `0.015625f`, which matches the single
  literal in the target. The kind 6 offsets use `fabsfAsm`.

### Shared with npcDebrisFieldUpdate (npc_debris_field) - the NPC handler family
- Same message set and layout: `switch (msg)` with 1/8 init (case code first), 2 teardown, 3 tick, 4 draw, 5 hit,
  9 set, 7 `dispatchSlotAction5IfActive((s32)self, arg2)`; `self` is `struct D_80130BB8_type *`, `msg` is `u16`,
  context in `self->unk04`.
- Init: `!(self->unk14 & 0x20)` picks template vs parent record (`GtParent`/`NpcDebrisParent` are the same layout),
  `name = (char *)(tmpl->nameOffset + (s32)tmpl)`, `"-"` for no dat item, `setFrameFromEulerAngles`, the chained
  `m[3][0] = m[3][1] = m[3][2] = 0.0f`, `inv = 1.0f / mesh->object_entry->afloat` scale block, the
  `rotateMat34X/1/2` + `translateMat34` mesh matrix, `self->unk08/unk0C`, slot ids from
  `gNpcCategoryHeads[cond == 1 ? a : b]`, `createAndInitObject(&ctx->obj, 0, self, cb, msg == 1 ? NULL : parent)`.
- Teardown: `initActorRenderDescriptorIfUninit(obj, health < 1, tmpl, 0, &tmpl->objective)`,
  `clearPendingAndDestroyChildNpc(&obj)`, `releaseMeshInstance`.
- Tick tail: `if (tmpl->unk88 == 0 || isNpcWithinActiveReferenceRange(pos) != 0) counter = 0; else if (++counter >=
  0x15) { destroy; return 1; }` then `destroyObjectOwnedNpcSlot`. Here it compiled to the target's `beql` form first
  time (counter is an `s8` field here, `s32` in the debris field).
- Hit: sndAddEmitter, detail level 1 && `gCinematicActive == 0` -> `func_mission_overlay_800EFD6C(500)`,
  `dealDamageToNpc <= 0` -> unregister the four slots, `linkNpcIntoChain(gNpcCategoryHeads[10])`,
  `datItemSetObjectiveBooleanCount(t->v[2], t->v[3], t->v[0], t->v[1], t->v[4], ctx->tmpl->v[5])`,
  `tallyMidDetailObject`, `setObjectFlagBit4`; then destroy the projectile slot if not 0xFFFF.
- Set (msg 9): sub-kind 1 `setType1ActorParams`, 8 detail-level change (re-pop slots with the `== 1 ? :` tables),
  9 here is "die and become a spline walker" (`spawnStaticShadowNpc`).
- Repeated `destroyNpcSlotByIndex(self->unk16); return 1;` written inline at each site; cross-jumping merges them.
- Advice: write the whole handler in one go with typed structs, then read the diff for structure first. If the
  `.rodata` strings are out of order, look for an inline helper defined before the handler.

Other notes: `tickGroundTroopFireEffect` and `initGroundTroopObject` still use byte offsets on the same
context; they could be moved onto `FsNpc` in a later cleanup (not done here, they were not assigned).

## Data and bss

Defined in C: `gGroundTroopForwardAxis` (Vec3f), `gGroundTroopShotScale` (f32[3]) and the unreferenced non-zero pad
`D_mission_overlay_8010B0C8` (u32[2]). No aliases, no INCLUDE_RODATA lines removed. `OBJECT MATCH`.
