# src/mission_overlay/npc_train_car.c - breadth pass report

Final: `check_func.py src/mission_overlay/npc_train_car.c` -> 11 matched in C, 6 still asm (one is fake_func), OBJECT MATCH.
Compiler: the Makefile default (gcc 2.8.1 SN, -O2), no override needed.

## Matched (9 new)
tickTrainCarStateMachine (80), fireTrainEngineGunB (99), fireTrainEngineGunA (101),
fireTrainEngineGuidedShot (104), fireTrainDefenseGuidedShot (109), fireTrainDefenseTwinGuns (213),
initTrainCarObject (246), fireTrainCarGunsWhenVisible (251), updateTrainCarTurretMatrices (296).

## Drafts (#if 0 under INCLUDE_ASM)
- spawnTrainCarBurnEffects, score 2: only the `lw gParticlePalette` is scheduled one slot late (after the
  1.0f load). It needed `f32 zero = 0.0f; f32 one = 1.0f;` locals (target keeps 0.0 in $f20 across calls), template stores
  in the order unk40, unk38, unk54, unk48 after unk10, and `idx = spawn...(); offset = ...; assign(idx, ...)`. Moving the
  unk68 store or the zero/one declarations around did not move the lw. Good permuter candidate.
- tickTrainCarFall, score 4: `abs.s` of the angle is scheduled after the 1.0f literal load (f0/f2 swapped).
  Tried `fabsf(a) > 1`, `1 < fabsf(a)`, a temp, `angle *= RAD2DEG` split. The ternary clamp form
  `quatFromAxisAngle(q, axis, (angle < -5.0f) ? -5.0f : angle)` in both branches fixed everything else. It reuses `angle`
  for the sampleTerrainHeightAtWorldXz result (that is why it lands in $f20). NOTE: the draft uses a local initializer
  `AttVec3 target = {0, 1, 0}`, so when it is enabled the `INCLUDE_RODATA(... D_mission_overlay_800A805C)` line just above it
  must be deleted. (Only this function uses 805C.)
- aimTrainEngineGuns (445), score 37: right structure and right float registers. What is left is s-register
  allocation (target: s2=&dir, s3=&local, s4=big flag, s5=actor+i*4; mine rotates s3/s4/s5), plus the unk98 clamp. In the
  target the first stores of the clamp go through an `a0` copy of s5 with a bc1f+j shape, where mine has bc1tl. An inline
  clamp helper with a pointer arg and a `lim` pointer local both made it worse.

## Not attempted
- aimTrainCarGuns (681): over 600 instructions.
- npcTrainCarUpdate (1625, jump tables): over 600 instructions.

## Local types/prototypes added at the top of the file (all local, no header changes)
- `AttVec3`, `AttMat` (f32 m[4][3]); `struct AttachState` (obj->unk1A8: unk8, unkC, f32 unk10[3], f32 unk1C[3],
  u8 unk28[0x88] sound handle, unkB0 flag, unkB3, anim substruct at 0xB4); `struct AttachObj` (unk198 u16, unk1A8);
  `struct AttachActor` (the craft actor: frame at 0..0x30, unk30 model, unk34 CraftTemplate*, unk38 obj, bone attachment
  ptrs at 0x3C/0x48/0x54, bone defs at 0x60/0x6C/0x78, f32 unk88, f32 unk8C[3]/unk98[3] angles, unkB1..unkB6, unkC6/C7,
  u16 unkC8 pool entry, unkFC/unkFD); `struct CraftTemplate` (actor->unk34; per-level data read as
  `(gMissionDifficulty + (s32 *)tmpl)[off/4]`); `struct AttachCueDef` (gTrainCarGunParams, 0x30 stride:
  f32 pos[3][3], f32 val[3]); `struct DebrisDef` (gTrainCarTurretDefs, 0x90 stride); `struct DebrisBone`;
  `struct WalkerBurstTemplate` (0x80 burst template for spawnParticleEmitter); Train* structs.
- `#define ATTACH_CUE_DEFS_B` = `(struct AttachCueDef *)((u8 *)gTrainCarGunParamsGun1 - 0xC)`. VariantB really indexes
  `D_8010ABA0[b2].pos[1]` and `.val[1]`, but the asm relocates against the separate symbol gTrainCarGunParamsGun1
  (= ABA0+0xC). Writing it this way gives the target's base-first addu and the right reloc.
- The fireTrainDefenseTwinGuns prototype the file already had (`void (s32, s32, s32)`) was wrong. The function is
  `s32 (struct AttachOwner *, s32 arg1, s32 mode)` and returns 0. The Mode0/Mode1 wrappers now cast arg0 (they still match).

## Wrong or conflicting declarations elsewhere (worked around locally)
- `initActorTargeting`: the second parameter is really f32. fireTrainCarGunsWhenVisible passes 180.0f, and it only
  scheduled right when called through `((void (*)(void *, f32, s32, s32, f32))initActorTargeting)`. npc_at_at.c and this
  file declare it `(void *, s32, s32, s32, f32)`.
- `buildMat34FromFrame(void *, actor, f32)`: the third arg is f32 (1.0f is passed). actor->unk88 is f32.
- `tickActorGun(void *, f32, f32, s32)`: the third arg must be f32 0.0 (an int 0 gets CSE'd into `move a3,a2`).
- `gLevelDat` is used here as a pointer (`lw` then `->type0_ptrs`). include/dat.h has a struct type for it, and
  src/main/dat_file_loading.c declares it as a struct object, not a pointer. I declared it locally as a pointer to {count, ptrs}.

## Reusable tricks found here
- `u8 ok` for a 0/1 result held across branches stops gcc reusing that register for a literal 0/NULL argument (fixed
  fireTrainDefenseTwinGuns).
- Loops `for (i = 0; (x->kind == 0) ? i < 2 : i < 3; i++)` reproduce the "skip first test when kind==0" layout. The
  `i < (kind ? 3 : 2)` form adds a loop-var copy.
- Nested `if (k < 5) { if (k >= 2) return; }` with `s32 k = u8field` avoids gcc's unsigned range-test fold (keeps slti/slti).
- Turning a struct field into an array (`unk10[2]` then `[mode]`) flips the addu operand order compared with `(&f)[mode]`.
- A float constant kept in a callee-saved register across calls (`mtc1 zero,$f20`) means a local `f32 zero = 0.0f` was
  used.

## Depth pass

Final: `check_func.py src/mission_overlay/npc_train_car.c` -> 15 matched in C, 2 still asm (npcTrainCarUpdate and the
fake_func padding), OBJECT MATCH. All four assigned functions matched; no changes needed outside the file.

- spawnTrainCarBurnEffects (105): MATCH. The `f32 one = 1.0f;` local was the problem. With plain
  `1.0f` literals for unk58/unk48 (CSE still loads 1.0 once), the `lw gParticlePalette` is scheduled before the
  1.0 load. Keep `f32 zero = 0.0f;`, because the target keeps 0.0 in $f20 across calls.
- tickTrainCarFall (158): MATCH with `fabsfAsm(angle) > 1.0f` (helper added just above the function).
  The `INCLUDE_RODATA(... D_mission_overlay_800A805C)` line is deleted, because the `{0, 1, 0}` initializer now
  emits that data.
- aimTrainEngineGuns (434): MATCH. The answer was two small inline helpers, not regalloc tweaks:
  - `static inline f32 craftSignedPitch(AttVec3 *v)`: angle between D_8010AB08 and v in degrees, written as
    `if (v->y <= 0.0f) return angle; return -angle;`. With it, the s3/s4/s5 rotation and the odd
    `move a0,s5` + bc1f/j store shape of the unk98 clamp both went away (score 37 -> 3). Writing the second branch
    as `actor->unk98[i] = craftSignedPitch(&flat);` (no `result` temp) fixed the last f2/f4.
  - `static inline f32 craftSignedYaw(AttVec3 *v)`: the same angle, with its sign taken from the y of
    cross(ref.xz, v.xz). It has locals cross, ref, cur, and ref/cur are struct copies with .y zeroed. It does not
    change this function's code, but aimTrainCarGuns needs it (below), so both use it.
- aimTrainCarGuns (668 insns per check_func, new): MATCH. It is the 3-limb version of the above. Its shape:
  `kind<5 {kind>=2 return}`; `kind==0` -> tail-call aimTrainEngineGuns; then `for (i<3)` with
  `if (unkB2 != 1) return;` and `switch (i) {case 0: LOS; case 1: case 2: flip unkC and call
  evaluateTargetTrackingVisibility(+0xFC, +0xF8); default: continue;}`. That is followed by the two branches, which
  add the per-limb offset `unk48[i]` and apply a second set of clamps (unk54/unk60 for 8C, a 180/360 wrap when
  unk48 != 0). What made it match:
  - Stack layout: the frame was 24 bytes too big, because br2's vectors did not reuse br1's freed stack slots.
    gcc 2.8 frees block-scoped locals (assign_temp keep=1) and merges adjacent free slots. However, a 12-byte
    AttVec3 slot only counts 12 of its 16 bytes as reusable. With cross/ref/cur inside an inline
    (`craftSignedYaw`), the inline frame is one 48-byte chunk and the space adds up. Lesson: when two sibling
    blocks' locals do not overlap the way the target's do, look for an inline function with its own locals.
  - `craftSignedYaw` must use two `return`s. With `if (!(0 <= y)) angle = -angle; return angle;`, CSE reuses the
    hoisted 0.0 register for the following `x.x = 0.0f` stores (swc1 instead of `sw zero`), and that also swapped
    the f24/f26 constant registers.
  - `s16 ok` (u16 also works): the target computes the visibility compare into v0 and copies it into s0, and
    compares without andi. With s32 the sltiu writes straight into s0. With u8 there is an extra
    `andi` before `ok == 1`.
  - Br1 and br2 use block-scoped locals (br1: axis, quat; br2: m2, rotated, tvec, flat, quat2, in that order).
    dir/local/meshBuf are function-level; dir doubles as the unkC backup in case 1/2.
  - `if (actor->unk8C[i] > def.unk54[i])` (operand order) in the unk48 == 0 clamp, for load order.
- Local struct change: `struct DebrisDef` now names `f32 unk48[3], unk54[3], unk60[3]` at 0x48..0x6B (was padding).
- Permuter: one 900 s run on the old aimTrainEngineGuns draft (best 630 -> 235 on the permuter's
  scale). It was not needed after the inline fix.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`sndAddEmitter` is declared as defined in `main/streamed_voices_3d_audio.c` (header, or a matching local prototype where `main/streamed_voices_3d_audio.h` clashes with this file's `sndRemoveEmitter`); arguments are cast. `initGunFireCycle` is declared in `mission_overlay/npc_actor_helpers.h`. Object match.

## Depth pass (2026-11-30): giant npcTrainCarUpdate

**npcTrainCarUpdate (1543 insns per check_func, 1625 in the queue; three jump tables) MATCHED.** The file is now
fully C (only the `fake_func_800E406C` padding stays `INCLUDE_ASM`) and ends in `OBJECT MATCH`. The handler's
strings, all three jump tables and all floats come from the compiler. The `INCLUDE_RODATA` lines for
`D_mission_overlay_800A8084` ("r_tr_dst") and `800A8090` ("tr_destro") are gone (see the inline below). The
`800A7F60`-`800A7F94` strings stay: the `.data` table D_8010AC90 references them. No permuter run.

Score history (check_func): first compiling draft 189 (1543 insns, frame 0xC8 vs 0xB8) -> 76 -> 75 -> 15 -> 12 ->
MATCH, in about 15 check runs. Timings (wall clock): briefs, sibling reports, the `.s` and m2c about 30 minutes;
whole handler written in one go with typed structs about 25 minutes (compiled first time); 189 -> match about
45 minutes.

### Structs (local to the file; all earlier functions still match on them)
- `struct AttachActor` is now the whole train car context (`self->unk04`, not malloc'd): position/forward/up/velocity
  rows `unk0[3]`, `unkC`, `unk18`, `unk24[3]`; mesh `unk30` (now `struct MeshInstance *`; the
  `(u8 *)actor->unk30 + 0x28` in updateTrainCarTurretMatrices is `actor->unk30->meshdef0[0].mtx`); radius `unk84`
  (was `s32`, is `f32`); path `struct CraftNpcCtx *unkA4` (local copy of the craft_npc_spawning struct start); slot ids
  `unkA8`-`unkAE`; `s8 unkB0` out-of-range counter; `unkB1` hatch destroyed; `unkB2` kind (0 tr_engine, 1 tr_defense,
  2 tr_container, 3 r_tr_engine, 4 r_tr_cargo; dat types 0x2F, 0x30, 0x31, 0x34, 0x35); `s8 unkB3` explosions left;
  `s16 unkB4` state (0 start, 1 alive, 2 burning, 3 waiting to fall, 4 falling); `unkB8/unkBC/unkC4` (the
  tickTrainCarFall fields); `f32 unkC0` explosion timer; `unkC5`, `unkC6` (ready to fall); `unkC8`
  hatch pool entry; `unkCA[16]/unkEA[16]/unkFA/unkFC/unkFD` (the car list tickTrainCarStateMachine fills).
- `struct AttachState` (obj->unk1A8, 0xE0 bytes): bob phase/speed `unk0/unk4`, two 0x44 audio nodes `unk28`/`unk6C`,
  flags `unkB0/unkB1`, audio parameter `unkB2`.
- `struct CraftTemplate` is the full dat item: type, pos/rot/scale, `u16 unk34[]`, health 0x6C, `objective` 0x70,
  0x88 out-of-range flag, name offset 0x8C, floats 0x90-0xA0 (0xA0 bob amplitude), detail 0xA4, fourth-slot flag
  0xA8, `objective2` 0xAC (hatch destroyed), hatch hit points 0xC4 (per difficulty, read index-first), 0xC8/0xCC
  (updateActorTargetSelection; for kind 3 also an objective boolean/count/threshold with 0xD0), 0x11C-0x124
  (engine objective gate). `struct UnkObjectiveArgs` copied from npc_actor_helpers.
- `struct DebrisDef` (D_8010AC90) names its first 0x24 bytes: three `char *[3]` material names.
- `CraftPathDef` (D_8010AB14), `CraftDrawMsg`, `CraftHitMsg`, `CraftSetMsg`: same layouts as in npc_water_craft.
- `gRebelTrainLastHitSpeechTime`/`C0B4` are `f32` (last speech time); initTrainCarObject stores `0.0f`
  and still matches. updateTrainCarTurretMatrices takes an unused `f32 dt` (the handler passes it in a1).
- Calls to tickTrainCarStateMachine and tickTrainCarFall pass `(TrainCar *)ctx` / `(struct SlerpFrame *)ctx`
  (those two functions still use their own partial views; folding them into AttachActor is a possible cleanup), and
  matrix/vector parameters get `(void *)ctx` as in the existing code.

### What decided the match
- **Stack frame (0xB8).** The message-3 dead-car check (tickTrainCarStateMachine, then walk the car list back to
  front and send message 9 sub-kind 10 to every dead car up to the first live one) is `static inline
  trainCarCheckDeadCars` with its message local: called from kind 3 and kind 0, its chunk at sp+0x28 is freed.
  The other vectors are block locals in the innermost block (state 2's spark position, state 4's `pos/dir/frame`
  inside `if (landed == 1) {... return 1;}`, message 5's effect position). A function-level `pos` pushed the
  inline chunk to 0x38 and the frame to 0xC8.
- **The "r_tr_dst"/"tr_destro" strings sit before spawnTrainCarBurnEffects's floats**, so the wreck-mesh
  swap (release mesh, instantiateHobObjectByName, update the npc context's mesh, buildMat34FromFrame) is `static inline
  trainCarSwapToWreckMesh` defined at the old INCLUDE_RODATA position. It needs one call per branch
  (`if (kind == 3 || kind == 4) unk30 = walk("r_tr_dst"); else unk30 = walk("tr_destro");`, cross-jumped): a
  ternary argument gives `lui v0` + `addiu a0,v0` and a reordered reload.
- **Separate loop counters.** One function-level `i` for the init, particle, dead-car-send and debris loops put them
  all in one pseudo (s1). Block-local `k` for the last three and `i` only for the init loop gives the target's s7/s0.
- `trainCarStopAudio` inline (the two `if (st->unkB0 == 1) { ...; sndRemoveEmitter }` blocks, teardown and
  death): with the function-wide `st` the pointer went to s0 instead of a0.
- Message 5 speech: target tests `kind < 0`, `kind < 3` (case A), `kind < 5` (case B) and skips the check for other
  kinds; the check itself is shared. `if (kind >= 0) { if (kind < 3) A else if (kind < 5) B else goto speechDone;
  check; }` with an `s32 kind`. Two copies of the check (or a switch with ranges) put clip in s0 and last in s3; one
  copy gives the refs that make last win s0.
- Hatch damage: `hp = &ctx->unk34->unkC4;` before `if (ctx->unkB1 == 0)` and then `*(gMissionDifficulty + hp) -= dmg`
  as an expression (a `cur` variable or `hp += D` gives `addu base,idx`).
- State 2's `unkB4 = unkC6 == 0 ? 3 : 4` is two stores in an if/else (a ternary or a temp gives v1).
- State 4: `u8 landed = tickTrainCarFall(...)` (target keeps the full return in s0 and masks after the
  next call).
- Everything else came out right from the sibling forms the first time: the message-1 `case 0x2F: default:` table,
  the `== 1 ? :` slot tables, `createAndInitObject`, integer-add name pointer, chained velocity zeroing, the
  `initActorAsType1` reload pattern, `step = dt * 4.0f` before the flash loop, `case 0: unkB4 = 1;` falling into 1,
  inner kind switch `case 3: ...; break; case 0: ...; case 1:`, the out-of-range tail, `fabsfAsm` with `a += 20.0f`
  as its own statement, `(s16)((s16)rand() % 5) + 5`, message 5 `switch (hit->unk04) { case 0xC: ...; case 0xB: if
  (own shot) break; default: ... }`, message 9 order 1, 10, 5, 8 plus a dummy `case 2:` for the jump table.

### For the NPC handler family
- New: a shared tail after an if-chain that some arms must skip is a `goto` past it, not a duplicated tail: the
  duplicate (cross-jumped later) doubles the tail's register references before global allocation and can flip
  which variable gets the lower saved register.
- New: one function-level loop counter shared by several message cases is one pseudo; separate block-local
  counters give separate saved registers.
- Confirmed: inline string literals are emitted where the inline is defined (here before an unrelated function's
  floats); inline locals form freed chunks that later block locals are carved from.

Nothing needed outside the file.

## Cleanup (2026-11-30)

Goal: one typed view per object. `check_func.py src/mission_overlay/npc_train_car.c` -> 16 matched in C, 1 still asm
(fake_func padding), OBJECT MATCH after every step. No header or other file touched.

Unified:
- **SlerpFrame deleted.** tickTrainCarFall takes `struct AttachActor *` (pos/fwd/up/vel are
  `unk0`/`unkC`/`unk18`/`unk24`; `unkB8`/`unkBC`/`unkC4` were already there). The call in npcTrainCarUpdate has
  no cast.
- **TrainCar, TrainDatEntry, TrainRelList, TrainLink deleted.** tickTrainCarStateMachine takes
  `struct AttachActor *` (`unkFC` is now `s8` there: the `--unkFC > 0` test needs the signed load; the only other
  use is a store). The dat items are `struct CraftTemplate`, which now has `u16 unk6` (npc slot) and a per-type
  union at 0xC8 (`u`):
  - `u.gun` (`struct CraftGunData`, types 0x2F/0x30): `unkC8`/`unkCC` (updateActorTargetSelection),
    `f32 unkD0[5]` and `f32 unkF4[5]` (per-difficulty, read index-first as `(gMissionDifficulty + t->u.gun.unkD0)[k]`),
    `unkE4`-`unkF0`, `unk108`-`unk114`, `unk118`, then `u11C.engine` (0x11C-0x130 objective gates, `next` list at
    0x134) or `u11C.next` (defense car's list at 0x11C).
  - `u.rebel` (0x34): objective boolean/count/threshold at 0xC8-0xD0, `next` list at 0xD4.
  - `u.next` (0x31/0x35): the list at 0xC8.
  The lists are `struct DatRelList {count, offset}` with `struct DatLink {unk0, idx}` entries; the old
  `TRAIN_REL` null-pointer-offsetof macro is `DAT_REL_LINKS(list)` = `(u8 *)&list + list.offset` (same code).
  `gLevelDat` (local extern) is `{count, struct CraftTemplate **ptrs}`. gcc 2.8.1 has no anonymous
  unions (tested: "structure has no member"), hence the `u.`/`u11C.` member names.
- **Per-difficulty byte offsets gone:** every `(gMissionDifficulty + (f32 *)actor->unk34)[0xNN / 4]` and
  `((f32 *)(i + (s32 *)actor->unk34))[0xNN / 4]` is now `(idx + actor->unk34->u.gun.unkD0)[k]` / `.unkF4)[k]`
  (identical code, including the two former s32-pointer forms).
- **DebrisBone deleted.** It was `struct meshdef0` (hob.h) field for field; the bone pointers `unk60/6C/78` are
  `struct meshdef0 *` (pivot/scale/quat/offset = somevector0/somevector1/somequat0/somevector2, as in mesh_objects), and
  the limb nodes `unk3C/48/54` are `struct meshdef0_inner *`, so `(AttMat *)((u8 *)node + 0x1C)` is `node->mtx`.
  The debris inlines take `Mat4x3`.
- **AttachOwner deleted.** It was the npc slot (`struct D_80130BB8_type`, `unk04` = the actor). The cue callbacks
  and the Mode0/Mode1 wrappers take `struct D_80130BB8_type *` (the wrappers were `s32`; their casts are gone).
- **AttachCueDefB deleted.** `gTrainCarGunParamsGun1` (= `D_8010ABA0[0].pos[1]`) is `f32 [][12]`; VariantB reads
  `D_8010ABAC[k]` (pos[1]) and `(k + D_8010ABAC)[0][7]` (val[1]; index-first for the target's base-first addu,
  `D_8010ABAC[k][7]` gives score 1). The old `(u8 *)D_8010ABAC - 0xC` macro is gone.
- Local matrices: `&m` / `(f32 (*)[3])&m` arguments are `m.m`, the local `transformVec3ByMat34` prototype is
  `(Mat4x3, f32 *, f32 *)`, and `((AttMat *)actor)->m[2]` is `&actor->unk18.x`.

Left as-is:
- `saved = *(AttMat *)actor` / `*(AttMat *)actor = saved` in fireTrainCarGunsWhenVisible: the frame is copied
  as one 0x30-byte block. A matrix view inside AttachActor would need an anonymous union (or renaming every
  `unk0/unkC/unk18/unk24` access); commented in the code.
- Casts at calls into other files' functions (their prototypes use other structs): `(void *)ctx` / `actor` as a
  Mat4x3 (setFrameFromEulerAngles, buildMat34FromFrame and orthonormalizeFrame via loose local prototypes,
  submitMeshInstanceIfVisible, updateCraftShadow, sndAddEmitter*, sndUpdateEmitter), `ctx->unk38` as
  the various `Unk*` object views of npc_actor_helpers/object_context_pool etc., `(struct meshdef0_inner *)findMeshInstanceNodeByName(...)`
  (returns `u8 *`) with `(s32 *)&ctx->unk60[i]` (its out-param is `s32 *`), `(struct MovingPoint *)ctx`,
  `(s32)pos` arguments, `(void *)initTrainCarObject` for createAndInitObject.
- `name = (char *)(tmpl->nameOffset + (s32)tmpl)` (self-relative name; integer add is load-bearing, commented).
- `struct AttachObj` (ctx->unk38) stays the file's only view of that object.

## Vec3f cleanup, 2026-12-06

Retyped the file-local `AttVec3` from `{ f32 x, y, z; }` to `{ f32 v[3]; }` (struct kept so whole-struct copies still work) and rewrote every `.x/.y/.z` use as `.v[0..2]`, passing `X.v` instead of `&X.x`. This clears all 28 "region of size 4" warnings. No sites kept; `check_func.py` ends in OBJECT MATCH.

## Data and bss

Converted 2026-12-12 by the wave orchestrator. Defined in address order: `gTrainCarLodDistances[2]`,
`gTrainCarForwardAxis`, `gTrainCarShadowParams[5]`, `gTrainCarGunParams[5]` (`struct AttachCueDef`, 0x30 each),
`gTrainCarTurretDefs[5]` (stride 0x90; entries 2-4 are zero); bss `gRebelTrainLastHitSpeechTime`,
`gImperialTrainLastHitSpeechTime`. `struct TrainTurretDef` and `struct CraftPathDef` moved above the data. The six
node strings are literals and their `INCLUDE_RODATA` lines are gone. `fireTrainEngineGunB` now reads
`gTrainCarGunParams[kind].scale[1]` and `.val[1]` instead of the row-of-12 view through `gTrainCarGunParamsGun1`;
it still matches. check_func: OBJECT MATCH.

## Struct fields

The field notes below were comments on the structs before they moved above the data (base 44824f8).

`struct TrainTurretDef` (`gTrainCarTurretDefs`, stride 0x90): one car kind's three guns.

| Offset | Field | Meaning |
|---|---|---|
| 0x00 | `yawNodeNames[3]` | mesh node names of the parts that yaw |
| 0x0C | `pitchNodeNames[3]` | mesh node names of the parts that pitch |
| 0x18 | `barrelNodeNames[3]` | mesh node names of the barrels (recoil) |
| 0x24 | `aimOffset[3]` | added to the target position, times the scale |
| 0x48 | `angleOffset[3]` | rest angle added to yaw and pitch (non-zero: the 360 wrap limits) |
| 0x54 | `yawMax[3]` | degrees |
| 0x60 | `yawMin[3]` | |
| 0x6C | `pitchMax[3]` | |
| 0x78 | `pitchMin[3]` | |
| 0x84 | `recoilDistance[3]` | |

`struct CraftPathDef` (`gTrainCarShadowParams`, stride 0x1C): shadow parameters per kind, for `allocateCraftShadow`.

| Offset | Field | Meaning |
|---|---|---|
| 0x00 | `unk00` | shadow fadeHeight (0x14) |
| 0x04 | `unk04` | shadow lightShift (0x10) |
| 0x08 | `unk08` | shadow halfLength, scaled |
| 0x0C | `unk0C` | shadow halfWidth, scaled |
| 0x10 | `unk10` | shadow forwardOffset (0x04), scaled |
| 0x14 | `unk14` | shadow alphaScale (0x18) |
| 0x18 | `unk18` | |
| 0x1A | `unk1A` | shadow type |

`gRebelTrainLastHitSpeechTime` and `gImperialTrainLastHitSpeechTime` hold the time of the last hit speech line.

## Aliases

- `gTrainCarGunParamsGun1` is `gTrainCarGunParams[0].scale[1]` (+0xC).
- `D_mission_overlay_8010AD20`, `D_mission_overlay_8010ADB0`, `D_mission_overlay_8010AE40`,
  `D_mission_overlay_8010AED0` are `gTrainCarTurretDefs[1]` to `[4]`.

## Naming wave 9

`struct CraftPathDef` is now `struct CraftShadowDef`. AttachState `unkC` is `pathSpeed`, `unkB2` is `engineVolume`.
`AttachCueEvent` is message 0xA to the guided shot (kind, targetSlot, steerPeriod, lifetime, maxSpeed, turnRate,
avoidTerrain, as GuidedSetMsg). `TrainBurstTemplate` has the field names of `NpcCtxInit`.
