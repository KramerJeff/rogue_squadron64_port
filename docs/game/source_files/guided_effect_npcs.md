# main/guided_effect_npcs

## Port from build-check

Matched `levelOrientationToReferenceAxis` (138) and `emitTrailPuffAndCue` (191).

- `levelOrientationToReferenceAxis`: needs `fabsfAsm` (with `fabsf` the `abs.s` moves past the constant load, score 4). Their one-line `do { } while (0)` wrapper was not needed. The reference axis is now a local initialiser, so `INCLUDE_RODATA` for `D_main_8003B224` is gone.
- `emitTrailPuffAndCue`: their version had a `goto` into an `if` body and a dead `cp = 0`. Both are gone. What matched:
  - the target query is a `static inline` (`findTrailPuffTargets`) used as `if (active == 0 || find(...) == 0) active = 0;`. This gives the target's branches and the saved `hits` pointer.
  - the query struct and the later emit locals share stack space, written as a union in the caller. `unused8C[0x1C]` is frame space the code never touches.
  - the command struct is 0x20 bytes, the fill loop uses its own `TrailAimQuery *`, and `pos` is first copied one float at a time through an `f32 *`.
- `INCLUDE_RODATA` for `D_main_8003B248` is gone (`kTrailTargetTypes` emits it). `D_main_8003B2F4` stays because `guidedEffectNpcHandler` uses it.
- Local vector prototypes use `f32 *`; `main/math_vec_trig.h` and `main/192E0.h` use `Vec3f` / `Vec4f` and were not included.
- Not tried: `steerOrientationTowardTarget` (tier B) and `guidedEffectNpcHandler` (tier D).

## Legitimacy fixes

`TrailAimQuery.hits` is `u16[32]`, the size `acquireNpcTargetsInAimCone` writes; the union is still 0x78 bytes, set by the `emit` member. The field at 0x20 is `f32` as the callee reads it. `zmemcpy` comes from its header. Object match.

## Depth pass (2026-11-30)

**Both remaining functions MATCHED; the file is all C** (no `INCLUDE_ASM` / `INCLUDE_RODATA` left). The
`D_main_8003B2F4` line is gone (the giant's `0.4f` emits it); its two garbage padding words (`0x8E420030,
0x8E630010`) are a `.word` block at the end of the file.

- `steerOrientationTowardTarget` (388): the fork's tier B draft (aliases for every callee) rewritten onto real
  prototypes and the new `GuidedEffect` struct. Score 1 on the first compile, then MATCH: the `len > 6.0f` compare
  uses the call result register while `len` lives in `$f22`; `f32 l = vec3Length(d); len = l; ... if (l > 6.0f)`
  gives that (commented in the code). The fork's `soLenI` inline wrapper was doing the same job.
- `guidedEffectNpcHandler` (815, two jump tables): first compiling draft 817 insns / score ~90 -> 67 -> 44 -> 19 ->
  MATCH in about ten check runs. No permuter.

Wall clock: briefs, both `.s` files and the npc_cues_emitters sibling about 25 min; steer about 15 min; the giant written in one
go (compiled first time) about 25 min; 90 -> 19 about 30 min; the last s3/s4 swap about 30 min with RTL dumps.

### Structs (all local to the file)
- `GuidedEffect` (0xC4, the handler's context, also what `steerOrientationTowardTarget`,
  `levelOrientationToReferenceAxis` and `emitTrailPuffAndCue` take): mesh pointer 0, `GuidedFrame frame` 4 (union of
  `Mat4x3` and pos/dir/up/vel rows of `AimConeVec3`), scale 0x34, age 0x40, owner 0x44, trail NPC 0x46, strength
  0x48, `s16 type` 0x4A (weapon category: 0xA/0xB/0xD/0xE), target slot chain 0x4C and link 0x4E, homing flags
  0x50-0x53, lifetime 0x54, speed/accel 0x58/0x5C, steer timer/period 0x60/0x64, turn rate 0x68, max speed 0x6C,
  homing delay 0x70, lock-beep timer 0x74, multi-event NPC 0x78, lock warning 0x7A/0x7B with its audio node 0x7C,
  flight sound node index 0xC0, burst-on-expiry 0xC1, 0xC2 (set by message 10 id 5, never read here), burst
  targeting 0xC3. `levelOrientationToReferenceAxis` and `emitTrailPuffAndCue` were moved onto it (their `f32 *` /
  `TrailPuffObj` views are gone; both still match). `emitTrailPuffAndCue` gained an unused `f32 dt` parameter: the
  handler passes `dt` in `a1`.
- `gGuidedSoundNodes` is now `GuidedAudioNode[4]` (0x44-byte 3D audio nodes) instead of `u8[4][0x44]`;
  `gGuidedSoundFreeCount` / `80139864` are `u8` (the handler reads them with `lbu`). `initGuidedSoundFreeList` still
  matches with a `u8 *`. The filler `bss_pad_5FA70[3]` between them is gone: modern-asn64 now 4-aligns the
  4-byte `gGuidedSoundFreeList` itself (2026-12-12).
- Message structs: `GuidedSpawnTmpl` (message 1, the same layout as npc_cues_emitters's `CueSpawnTmpl`), `GuidedTrailTmpl`
  (npc_cues_emitters's `UnkByteDebrisTemplate`), `GuidedHitMsg`/`GuidedHurtMsg` (message 5 out / in), `GuidedDrawMsg`,
  `GuidedSetMsg` (message 10), `GuidedTypeQuery` (message 11).

### What decided the match
- **The excluded index of `findNpcHitAlongVelocityExcluding` is an `int` at the call** (`li a3,-1` / `lhu`
  with no `andi`). With the definition's `u16` the caller adds `andi a3,0xffff`. Local prototype with `s32`
  (commented); see NEEDS ORCHESTRATOR. Written as the ternary `s->age < 1.0f ? s->owner : -1` in the argument list,
  which also puts the `self->unk16` load before the compare as in the target.
- **Homing layout:** `if (homing == 0 || chain == 0xFFFF) { integrate: ... } else if ((idx = find..) != 0xFFFF) {
  steer twice } else { s->homing = 0; goto integrate; }`. The else block between the steering calls and the join
  stops jump2 from cross-jumping the two `steerOrientationTowardTarget` calls (a one-insn fall-through match is
  enough), and reorg then gives the target's `beql ... sb zero` back into the integrate block and the
  `j join+4; li a3,-1` tails.
- **The s3/s4 swap (self vs the msg-3 `0xFFFF` constant) is global-alloc priority:** self had 14 refs over 850
  insns (priority 3*14/850) and the constant 3 refs over 54 (1*3/54), so the constant won. Writing
  `destroyNpcSlotByIndex(self->unk16); return 1;` at all three destroy sites (puff-on-expiry, explode, message 5)
  gives self 16 refs at flow time; jump2 merges the copies afterwards. With all three as `return 1` jump2 merges
  into the first (puff) copy; message 5 must end in `break` so the other two merge into its copy as in the target
  (commented). `goto` into message 5 gives the right layout but only 14 refs.
- Message 10 id 0: the npc_cues_emitters form `if (target != 0xFFFF) { if (chain == 0xFFFF) chain = alloc(); if (chain !=
  0xFFFF) { ... } } return 1;` keeps `0xFFFF` in its own saved register (`li s2,0xffff`); early `== 0xFFFF return 1`
  forms let cse reuse the loaded chain value as the constant (`lhu s2`).
- Message 1 store order: `strength, owner, age, homingDelay, type, targetChain`, then the flags (load/store
  dependencies through the template pointer decide the schedule); `lifetime = 3.0f` before `puffOnExpire = 0` in the
  else arm (otherwise `bnel`); `maxSpeed = turnRate = 5.0f`.
- `s->age >= s->lifetime` (load order), the distance to the listener with one reused difference temporary (as in
  npc_cues_emitters), `0.03f` / `24.0f` / `0.4f` straight in the calls (integer immediates).
- Message bodies in source order 1, 2, 3, 4, 10, 5, 11 (the literal order in `.rodata` and the text layout).

Casts left, all at call boundaries: `(npc_update)terrainPointLightNpcHandler` (grid_cell_mesh.h declares it with a
`struct DebrisMsg *`), the audio pointer types of the streamed_voices_3d_audio.h prototypes, `(s32)` for the `s32` pointer parameters of
spawnTrailNpc / spawnRandomScaleEffectDefault / spawnExplosionSprite, and `npc->unk08` / `unk0C`
(`void *` / `u32` fields of `struct D_80130BB8_type`).

### NEEDS ORCHESTRATOR
- `findNpcHitAlongVelocityExcluding` (defined in main/npc_cues_emitters.c with `u16 arg3`, no header prototype): the
  caller here needs arg 3 as `s32`. A header prototype with `s32` (and, if it still matches, the definition changed
  to `s32`) would remove the local prototype here.
- `instantiateHobObjectByName` has no header prototype (defined in mesh_objects.c as `struct MeshInstance *(u8 *)`;
  several files declare `u8 *(char *)`). Declared locally here to match the definition.

## Data and bss

Defined `gGuidedEffectLodDistances` (f32[4]). OBJECT MATCH.
