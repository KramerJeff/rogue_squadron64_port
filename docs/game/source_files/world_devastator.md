# src/main/world_devastator.c report

Compiler: Makefile default (gcc 2.8.1 SN, -O2). No overrides needed. Final: OBJECT MATCH.

## Matched (14 functions in C now, 12 new)
initWdTurretActor (160, jump table emitted by compiler OK), fireWdTurretTwinShot (115),
fireWdTurretTwinShotType2 (115), fireWdTurretTripleMuzzleShot (79), fireWdTurretAlternatingShot (79),
aimOrientNpcTowardTarget (272), spawnWorldDevastatorVortices (241), emitGroundDustBurst (128),
updateWalkerLegStrideAndDust (128), updateWorldDevastatorFall (134), settleWorldDevastatorWreck (110),
vacuumDebrisParticleHandler (202).

## Drafts (#if 0 // NON_MATCHING)
- initWorldDevastatorActor score 3: only the copy direction of ctx->unk34 differs (target `lw a2; move s1,a2`,
  mine `lw s1; move a2,s1`). Needed a `do { ... } while (0)` around the whole body to get the float-constant
  order/scheduling right (loop opt hoists the 1.0/0.0174 constants). Index-first `(gMissionDifficulty + (f32 *)data)[N]`.
- fireWdTurretGuidedShot score 1: first early `return` gets `move v0,s3` (cse of done=0) where target has
  `move v0,zero`. Everything else matches. Tried goto/nesting/moving done=0.
- spawnWorldDevastatorTurrets score 26: loop optimizer in target hoists `&av` (sp+0x28) and the
  `%hi(worldDevastatorTurretNpcHandler)` into s2/s3 (frame 0xE8); mine doesn't hoist (frame 0xE0). Tag dispatch
  is an if-chain (not switch). Tried for/do-while/pointer var.
- tiltWorldDevastatorForDeadParts score 26: both jump tables come out right (needs explicit `case 0:`); remaining is
  regalloc: quat ptr p and &tmp swap s0/s1; target reuses s0 for &unk80 then q.

## Not attempted
npcVortexUpdate (415), spawnWorldDevastatorVacuumDebris (493), npcShieldGeneratorUpdate (501) - out of time;
npcWorldDevastatorUpdate (1129), worldDevastatorTurretNpcHandler (1218) - over 600.

## File-level changes
- `struct D_main_800A0D9C_type` rewritten with named members (Vec3f unk0C, Vec3f unk18, f32 unk24..unk38) instead of
  `f32 block_o_floats[12]` (same data). Needed: `D[idx].unk18` gives `%lo(D+0x18)` folded addressing that the
  array-of-floats form does not.
- `WdVec3` (struct {f32 x,y,z}) typedef at top for 12-byte struct copies.
- Local structs per function (`*_7CEA0` suffix) and local prototypes; `setNpcHealth` local prototype changed to
  `s32 setNpcHealth(struct UnkSpawnNpcObject *, u8 *, void *)` (returns value, third arg is the template pointer).
- `extern char gTurretMuzzleAttachPoint[]` ("a_b") used from C; its INCLUDE_RODATA stays (still referenced by asm/draft
  fireWdTurretGuidedShot).

## Reusable tricks found
- Two identical calls passing the same float constant in a GPR arg (sndAddEmitter 25.0f twice): CSE keeps the
  constant in a callee-saved FPR and emits mfc1. Wrapping the call in a `static inline` helper restores `lui a3`
  per call (updateWorldDevastatorFall).
- `do { } while (0)` around a statement range moves float-constant loads (loop invariant hoisting) and changes
  scheduling/rodata order (initWorldDevastatorActor).
- `x = vec3Dot(..)/ (vec3Length(..) * vec3Length(..))` as a single expression gave the target's delay-slot/reg
  pattern where split statements did not (aimOrientNpcTowardTarget).
- Store order `a = b = c = 0` assigns rightmost first; use it to match store order.
- Constant float literal order in .rodata follows final instruction order: when it is off, the fix is scheduling
  (statement order / temporaries), e.g. assigning a template field through a temp after a call.
- Sparse switch with <5 cases compiles to compare tree; target with a table needs an explicit empty `case 0:`.

## Depth pass

Compiler unchanged (gcc 2.8.1 -O2). Final: OBJECT MATCH, 16 functions in C.

### File-level changes
- `struct WdVecFrame`: the two padding blocks are now `f32 unk0C[3]` / `f32 unk24[3]` (same layout;
  spawnWorldDevastatorVortices still matches).
- `struct WdNpcContextView` (local `getNpcContextByIndex` return type) gained `void *unk0C` at 0xC.
- Forward declarations of `npcVortexUpdate` / `npcShieldGeneratorUpdate` are now full prototypes
  `s32 f(struct WdNpcSelf *, u16, void *)` (a u16 parameter conflicts with a K&R `()` declaration);
  `initShieldGeneratorActor` forward declaration is `void` to agree with its definition.
- New local types for the NPC handlers: `Vortex{Node,MeshDef,Mesh,State,Self,Event,Kill,FieldCtx}_7CEA0`,
  `WdShieldCtx`, `WdShieldHitMsg`, `WdForceField`, `WdVacuumCtx`, local prototypes for their
  callees (dealDamageToNpc declared returning s32: its result is tested), `extern u16 gNpcCategoryHeads[]`
  (gActiveSlots, indexed [14] and [6]).

### npcVortexUpdate (394) - MATCHED
NPC message handler (1 init, 2 free, 3 update, 4 draw, 5 kill, 9 event), every case `break`, one `return 1` at the
end plus the self-destroy `return 1` in case 3. Scheduling fixes: `s->unk99 = 0` after the unk44 product, unk52
stored right after unk9C, event stores in the order unk18, unk00, unk02, and `if ((node.next = **head) != NULL)`.

### npcShieldGeneratorUpdate (475) - new draft, score 13
- Destruction test is `switch (s->unk7C) { case 0: break; case 1: ... return 1; }` (target beqz + bne).
- Cases 1, 2, the explosion and the destroyObjectOwnedNpcSlot path `return 1` (target puts `li v0,1` in the jump
  delay slot); separate pointers for getNpcFrame in case 1 (q) and case 3 (p) fix a case-1 s0/s1 swap.
- Debris rand terms in the explosion_effects/npc_at_st shape: `t = ...; do { a = fabsf(t) + 12.0f; t = ...; b = ...; t = ...;
  do { c = fabsf(t) + 0.2f; spawnDebris1Npc(...); i++; } while (0); } while (0);` puts the pre-abs temps in $f0, and
  `i++` inside the inner block (for header without increment) gives i=s0, pos=s3, vel=s1 like the target.
- Left: gcc's reorg forward-fills the first rand() delay slot with `addiu s0,s0,1` (seen in cc1's .s with --keep;
  -fno-schedule-insns changes nothing). The target leaves that slot a nop. One nop short, so later branches and
  the jump table in .rodata are off by 4. Tried while/for/do forms and five i++ positions. Permuter 900 s from
  base 160: nothing.
- Likely fix, not applied: reorg's forward scan stops at an asm insn, so the newly allowed `fabsfAsm` helper
  (volatile `abs.s`) in place of `fabsf` would keep `i++` out of that slot. My attempt to add it was refused by
  this session's permission classifier, so it is untested.

### spawnWorldDevastatorVacuumDebris (493 in queue, 451 compiled) - new draft, score 137
Complete: timer at +0x2B8, `"vacu"` + `(s16)rand() % 7 + '0'` (3 and 6 map to 0), four 0x24-byte segments at
+0x228, two WdEmitterTemplate bursts with `(u32)` float conversions (unk74 converts tmpl.unk40 read back),
addEmitterForceField twice per burst. Left: sched1 sinks the second rand() chain (andi..abs) below the template
constant loads in both bursts, where the target keeps it right after the call; this also swaps 64.0/42.67 between
f22/f20 and reorders literals. Tried: `t` temp (144), splitting `*0.3f` (same), handler store moved last (158),
do-while(0) around the template stores (139-157). The same fabsfAsm helper may pin the chain (volatile asm)
and is the next thing to try.

### spawnWorldDevastatorTurrets - improved, score 26 -> 15
- `pav = &av;` at the loop top, passed to spawnNpcOfType: loop.c then hoists sp+0x28 into s2 (26 -> 21).
- `rate = ...; do { av.unk34 = ...; } while (0);` keeps the rate store first and lets its lwc1 rise above the
  prologue (21 -> 15). `f32 rate[1]` and `volatile` did not.
- Left: target also hoists only `lui %hi(worldDevastatorTurretNpcHandler)` into s3. A function-pointer local
  hoists the whole address; an inline spawn wrapper, a do-while around the spawn and a smaller loop do not hoist it.

### initWorldDevastatorActor - unchanged, score 3
Target needs the ctx->unk34 load to die at the a2 argument with a separate long-lived copy made before the call;
cse always keeps the load canonical. Tried copy before the call, declaration swaps, loads moved before the
do-while (11), a second do-while after the call (3). Permuter 900 s, base 20: nothing.

### tiltWorldDevastatorForDeadParts - unchanged, score 26
The &tmp address temp is local to each join block, so local-alloc gives it s0 before global alloc places p; the
target has it in s1. Tried p = q inside/after the slerp call (wrong semantics / 35), separate p per case (26 or
worse), long-lived `t = &tmp` (45), a `qp = q` pointer at top or per case, an inline rotate+copy helper (its
&tmp argument is substituted as a constant). Permuter 900 s: 530 -> 300 only via an uninitialised variable, not
usable.

### For the orchestrator
- fabsfAsm: worth trying in shield and vacuum (see above); I could not add it here.
- The rand-spread idiom is also open in npc_at_st and npc_water_craft; the `t` + nested do-while shape fixed its registers here.

### fabsfAsm follow-up (orchestrator, 2026-11-28)
After the repo owner approved the `fabsfAsm` helper, it was applied in this file:
- **npcShieldGeneratorUpdate** MATCHES with `fabsfAsm` for its three fabsf calls (the do/while(0) shape from the
  depth pass kept as is). The volatile asm stops reorg from moving `i++` into the first rand() delay slot.
- **spawnWorldDevastatorVacuumDebris** draft now uses `fabsfAsm`: score 137 -> 107. Nothing differs before +0x2DC;
  the second burst still loads gParticlePalette/C08 and the handler address in a different order, and its 0.3f
  literal lands after the u32-to-f32 0x4F000000 in .rodata.

## Port from build-check

Compiler unchanged (gcc 2.8.1 -O2). Final: OBJECT MATCH, 18 functions in C.

- worldDevastatorTurretNpcHandler (1188): MATCH. The only code change needed after translation was
  `(s16)((s16)rand() % 3)` (rand is declared u16 in this file). Their FABSF_VAL became `fabsfAsm`; no sqrt is used,
  so the volatile on the helpers caused no difference.
- Their `f32 sp[76]` scratch array was replaced by named locals (parentMat, invMat, rel, localMat, frameMat,
  worldMat) and a union `tmp` (random position / saved frame / dispatch message) at the same stack slots.
- Two message-pointer copies must stay (`spawn` in case 1, `hit` in case 5): using arg2 directly changes register
  allocation (score 47 / 2).
- The three joint updates in case 4 use two macros (WD_TURRET_JOINT_HEAD / WD_TURRET_JOINT_TAIL). The spin-up block
  is written out in both state cases, as in their version.
- Local types added: WdTurretFrame, WdTurretCtx, WdTurretDeathMsg, inline avRotateSaved, local prototypes. The forward
  declaration is now `s32 worldDevastatorTurretNpcHandler(u8 *, u16, u8 *);`.
- Drafts in this file were not changed; tier B functions were not attempted.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`sndAddEmitter` is declared as defined in `main/streamed_voices_3d_audio.c` (header, or a matching local prototype where `main/streamed_voices_3d_audio.h` clashes with this file's `sndRemoveEmitter`); arguments are cast. `zmemcpy` has a matching prototype. Object match.

## Audit fixes, 2026-11-29

U2 (`spawnWorldDevastatorVortices` sets `v.src` only when `gCinematicActive != 0`, `npcVortexUpdate` message 1
always copies it to `s->unk9C`): not a bug in effect. `unk9C` is read only in message 3, under the same
`gCinematicActive != 0` test. That flag is the cinematic-mode flag: `cinematicLoopBody` sets it at 0x800A5EA0
and clears it at 0x800A6568 after `freeCutsceneResources`; `runIdleFramesAndLoadSaveData` also clears it. It does
not change while a vortex exists. No code change; a comment above the function records this. Object match.

## Depth pass 2 (2026-11-29)

Compiler unchanged (gcc 2.8.1 -O2). Final: OBJECT MATCH, 20 functions in C.

### spawnWorldDevastatorTurrets - MATCHED (score 15 -> 0)
Each tag branch has its own `slot = spawnNpcOfType(worldDevastatorTurretNpcHandler, &av, 2, ...)` call (five
copies), followed by one shared `if (slot != 0xFFFF)` block. Cross-jumping merges the five calls afterwards (that is
why the "tpt" branch stores separately and jumps past the shared stores). The five copies of the handler address in
the loop are what make loop.c hoist its `%hi` into s3, and `&av` into s2, so the `pav` pointer trick is no longer
needed. Putting the `slot != 0xFFFF` test inside each branch too hoists `0xFFFF` as well (one register too many).
The `do { } while (0)` around the `av.unk34` store is still required (without it: score 6).

### tiltWorldDevastatorForDeadParts - MATCHED (score 26 -> 0)
The same idea: every branch writes its quaternion rotate / struct copy tail out in full (`rotateVec3ByQuat(q, ...)`
in the slerp branch, `rotateVec3ByQuat(arg0->unk70, ...)` in the other branch and in case 1, and in case 3/4 the
final copy plus `orthonormalizeFrame(arg0)` inside both branches). Cross-jumping merges the tails later. With one
shared tail through a `p` pointer, p is a global pseudo and the join block's local `&tmp` takes s0 first, which was
the s0/s1 swap. Duplicated tails make both pointers block-local, so local-alloc gives the quat pointer s0 and `&tmp`
s1. Putting orthonormalizeFrame in both case-3/4 branches also fixed the `move a0,s2` / `sw t0,24(a0)` copy before
the call (reload_cse sees a0 = arg0). `p` is gone. Tried first, without effect: an inline rotate helper (with its own
tmp the frame grows by 16; with a `&tmp` argument the address becomes a constant), a `t = &tmp` pointer per case
(score 89), `p = arg0->unk80` reused for the quat-from-axis call (27).

### spawnWorldDevastatorVacuumDebris - improved, score 107 -> 4
Store-order fixes, all in the template block (between the volatile abs.s and the spawn call):
- `b = (fabsfAsm(...) + 0.5f) * 0.3f;` as one expression (107 -> ~83). With `b *= 0.3f`, b is one pseudo set
  twice, which put 64.0 and 0.5 in f24/f22 swapped and the 0.3 multiply late.
- Burst 1 stores `tmpl.unk60 = vacuumDebrisParticleHandler` last, after unk7C (-> 77). The target loads the handler
  address in the spawn call's delay slot.
- Burst 1: `tmpl.unk6C = 1;` before `tmpl.unk68 = gParticlePalette;` (-> 33 together with the next point).
- Burst 2: `tmpl.unk64 = ...` between unk58 and unk5C (this came from permuter run 2; the same move in burst 1 is
  worse) -> 4.
- Left (score 4, burst 2 only): the target loads the constant 1 for unk6C into v1 above the abs.s and stores it
  before the unk68 store. Mine loads it into v0 after the unk68 store. Sweeping burst 2's `tmpl.unk6C = 1` across
  every position from the rand to the call gives 4 at best (6 before unk10, 20 before unk68). A third 900 s permuter
  run from the score-4 version found nothing better than its base.
- Notes: rodata literal order follows final instruction order (SN emits li.s and the assembler builds the pool), so
  a literal mismatch is a symptom of scheduling. The volatile abs.s blocks memory ops but not register-only insns.
  Permuter candidates that reuse the C08/C04 value across the calls, or copy unk6C between the bursts, are not
  legitimate and were not used.

### initWorldDevastatorActor - unchanged, score 3
Same a2/s1 copy-direction difference. Reasoning, from the cse/lreg dumps: the target needs a short-lived pseudo for
ctx->unk34 that dies at the a2 argument (local-alloc ties it to a2) plus a separate long-lived copy. Any copy written in
C goes into cse's equivalence class and is merged, because the whole function is one cse block. Tried as well: a
comma-expression copy inside the argument, and an artificial block split (`if (one)`) after the call. Neither changes
the register choice.

### For the orchestrator
- Reusable trick (both matches here): when the target has a cross-jumped tail, or a loop invariant hoisted only
  partly, write the shared code out in every branch. Cross-jumping merges it back, and the duplicates change
  loop.c's movable savings and which pseudos are block-local for local-alloc.

## Depth pass (2026-11-30)

Assigned: initWorldDevastatorActor, spawnWorldDevastatorVacuumDebris. Neither matched; both drafts unchanged
(comments extended). File ends `OBJECT MATCH`. Nothing needed outside the file.

### initWorldDevastatorActor - unchanged, score 3
Cause, from the cse/cse2/lreg dumps: the target needs the loaded ctx->unk34 pseudo (dies at the a2 argument,
so local-alloc ties it to a2) and a separate long-lived copy made before the call (`move s1,a2` in the jal delay
slot). cse's `make_regs_eqv` keeps the older register canonical unless the copy lives beyond the current cse
block. In cse1 a `do { } while (0)` end is a block boundary (`cse_end_of_basic_block` stops at
NOTE_INSN_LOOP_END before loop.c), so `do { obj = ...; p = ctx->unk34; ctx->unk1B2 = 0; data = p; } while (0);`
followed by the call and the uses of `data` keeps `data` canonical in cse1. cse2 (rerun after loop) ignores loop
notes, sees one block and merges the copy again. With `--cflags=-fno-rerun-cse-after-loop` the result is
`lw a2` + `move s2,a2` (close to the target: s1/s2 swapped and the copy before the arg setup), which confirms
the mechanism. An unused C label does not help (jump1 deletes it before cse). Not found: a legitimate source
form that gives cse2 a block boundary there without emitting code.

### spawnWorldDevastatorVacuumDebris - unchanged, score 4
The burst-2 constant 1 for unk6C is in v1 in the target and placed right after the rand() call; mine is a
birthing `li v0,1` sunk by sched1 to just above the sb, so local-alloc gives it v0. For v1 its live range must
overlap the C04 value (v0), i.e. in sched1 it must not be sunk: a pseudo set more than once. Tried: unk68 at
every position (4 at best), an empty `do { } while (0);` barrier before every statement of burst 2 (8 at best),
a `void *c04` local set in both bursts (non-birthing; moves the C04 load to the top: 54). A local for the
constant 1 cannot be shared with burst 1 (there the 1 is the seg-store constant in s0, and s0 is `slot` in
burst 2). No permuter run (three already, structure not changed).

## Depth pass 2 (2026-11-30): npcWorldDevastatorUpdate giant

**npcWorldDevastatorUpdate (1129 insns, two jump tables) MATCHED.** File ends `OBJECT MATCH`, 21 functions in C
(only spawnWorldDevastatorVacuumDebris and initWorldDevastatorActor stay as drafts, unchanged). All 36
`INCLUDE_RODATA` lines of the giant are gone, and so is `D_main_8003D708` ("vacu0", see below); strings, the
`{0xFF,0xFF,0xFF,0xFF}` colour initializer, both jump tables and all floats now come from the compiler.

Score history: first compiling draft 304 (1170 insns: callees without prototypes passed floats as doubles) -> 198
(prototypes) -> 58 (stack layout) -> 29 (loop variables, store order) -> 2 (inline helpers) -> MATCH.

### Structs (local to the file)
- `WdCtx` (0x2F4, rs_malloc in message 1): `union WdFrame frame` (Mat4x3 / 4 row vectors), mesh 0x30,
  `WdTemplate *tmpl` 0x34, obj 0x38, radius 0x3C, scale 0x40, 0x44, slot ids 0x4C-0x52, sway phase/speed
  0x54/0x58, 0xD9 (set by tiltWorldDevastatorForDeadParts: all parts down), vacuum dot/range/pull 0xDC-0xE4, part
  health `s32[4]` 0xE8, shield-up flag 0xF8, dead-part bits 0xF9 / count 0xFA, slot arrays `u16[4]` at 0xFC (vortex),
  0x104 (dead vortex), 0x10C (shield parts), 0x114, 0x11C (heavy-mech effect per part), out-of-range counter 0x124,
  two 0x44 audio nodes 0x128/0x16C with flags 0x1B0/0x1B1, state `s16` 0x1B2 (0 start, 1 active, 2 walking, 3
  falling, 4 explode), emitter count `s16` 0x1B4 + `u16[0x20]` 0x1B6, shield generator slot 0x1F6, saved frame
  0x1F8, `WdForceField seg[4]` 0x228, vacuum timer 0x2B8, `struct GlowNode` 0x2BC. The other functions of the
  file still view this object through their own partial structs; calls pass `(void *)ctx`.
- `WdTemplate` (dat item): pos/rot/scale 0x10/0x1C/0x28, `u16 unk34[]`, objective 0x70 (death), 0x88
  out-of-range flag, name offset 0x8C, actor floats 0x90-0xA0, sway amplitude 0xA4, detail 0xB4, 0xB8, objective2
  0xC0 (shield generator destroyed).
- Messages: `WdTickMsg` (3), `WdDrawMsg` (4), `WdHitMsg` + `WdHitSrc` (5; the part name at
  src+0x24, "f_?<n>"), `WdSetMsg` (9; union of the float for kind 1 and sender/sub-kind for kind 15),
  `WdPartDoneMsg` (15), `WdEvent` (sent with message 9), `WdHeavyTmpl` (same layout as
  AtStHeavyMechTmpl in npc_at_st), `WdActorMoveView` (only the byte at 0x112).
- `UnkObjectiveArgs` and `GlowNode` copied from npc_actor_helpers / debris_npcs as the siblings do. `WdForceField` moved above
  them (unchanged).
- Added includes `mission_overlay/scripted_actor_effects.h`, `mission_overlay/dat_event_triggers.h`, `main/craft_npc_spawning.h`; local prototypes for
  setFrameFromEulerAngles (matrix_frame_math.h clashes with this file's local mat34 prototypes), setPlayerCraftPushVelocity,
  transformMeshPartIntoWorld, setRandomPartLaunch, concatChildTransformAlongChain, spawnHeavyMechSubEffect,
  spawnTerrainPointLight, registerTextureAnimSlot (see below).

### What decided the match
- **Stack layout: block locals are permanent, inline frames are reusable.** Tested with small files compiled by
  the same cc1: in SN gcc 2.8.1 a block-scope array normally keeps its slot (in the tests a later block reused it
  only when the earlier switch case ended in `return`), but an inline function's locals are one stack temporary
  that is freed after the call, and
  later locals are carved out of it (best fit, split). The target frame (0xD0 of locals) needs msg 3's matrix,
  vector and output at 0x28/0x58/0x68, msg 4's node/vector at 0x28/0x58, msg 5's `at` at 0x68 and msg 15's pos at
  0x68 with p2/v2/col at 0x78/0x88/0x98. That comes out exactly with: no function-level arrays; msg 3 states 0/1
  tail in `static inline wdSwayAndVacuum` (locals `union { Mat4x3 m; WdEvent ev; } u; f32 v[3]; Vec3s w;`), msg 3
  state 3 in `static inline wdFallUpdate` (its scale vector); plain block locals elsewhere, msg 15 declaring pos
  first.
- **Inline locals also fixed the last extra instruction.** Written in the handler, `&v` (frame offset 0x30) is a
  pseudo per call and cse1 merges them into one saved register (`addiu s0,sp,88; move a1,s0`). Inside an inline the
  frame base is const-substituted and every call gets its own `addiu aN,sp,88`, as in the target. (Offset-0 objects
  are always direct; inline *parameters* holding an offset-0 address do get a saved register as soon as they are
  loaded through, which is why the "vacu0" lookup in message 4 is a direct call, not the inline.)
- **"vacu0" lives at 0x3D708, between spawnWorldDevastatorVortices's and tiltWorldDevastatorForDeadParts's
  literals**: `static inline wdLookupVacuumNode(ctx, out)` defined there (used by wdSwayAndVacuum). Same trick as the
  npc_ground_troops string order.
- The loop count and radius of the msg 15 debris burst are variables (`slt s0,s5`, run-time `4.0 * 0.5`): `spread =
  4.0f` before the first spawn call and `n = 40` just before the loop (n anywhere earlier leaves `li s5,40` one slot
  too early: score 2).
- The 3.6 passed to the first spawnOrientedNpc is 0x40666667 in rodata (one ulp above 3.6f): written `3.6000001f`
  with a comment; it is probably a folded product in the original (e.g. 2.4f * 1.5f).
- Loop variables: messages 2, 3 (inline), 9 share `i` (s1); message 4 and the msg 15 inner loop use a second
  function-level `j` (s0); the msg 15 outer loop has its own block-local `k` (a0).
- Message 5 template stores: `unk2C = 45.0f` before `unk18 = -1.0f` (literal order -1, 0.3, 1.2, 45).
- Out-of-range tail `tmpl->unk88 == 0 || isNpcWithinActiveReferenceRange(...) != 0` exactly as the siblings;
  `char *name = (char *)(tmpl->nameOffset + (s32)tmpl)` in a block local to message 1; objective calls through a
  block-local `t = ctx->tmpl` (a function-wide pointer put it in s2).
- Permuter: one 900 s run at score 29 (before the inline insight) found nothing; not needed afterwards.

### Shared with the sibling giants (npc_debris_field, npc_ground_troops)
Same NPC handler skeleton (1 init, here from the template only, 2 teardown, 3 tick with an inner
state switch and the shared out-of-range tail, 4 draw, 5 hit, 9 set, 7 dispatchSlotAction5IfActive), the
`linkNpcIntoChain(gNpcCategoryHeads[cond == 1 ? a : b])` selection, `createAndInitObject`, the integer-add
name pointer, the objective-args calls, and an inline whose strings set the rodata order. New here: inline
functions also decide the stack layout and address-register sharing.

### Timings (wall clock, approximate)
Briefs, reports, .s, m2c (needed the two jtbl .s files passed as extra m2c inputs) and prototypes: 40 min; whole draft
in one go: 25 min (compiled first time, 304); 304 -> 29: 40 min; the `&v` register and stack layout: about 2 h, most
of it spent before building a small test-file harness for the compiler (`cc1n64` under wibo on a scratch .c), which
settled the slot-reuse and address-cse rules in a few minutes; 2 -> match: 10 min.

### For the orchestrator
- `registerTextureAnimSlot` is declared `(char *, s8, s8, f32, u16)` in include/main/animation_phase_pools.h and its definition in
  main/animation_phase_pools.c, but the only caller passes 0x80/0x90/0xA0/0xB0 as positive values (`li a1,0x80`); with s8 they
  would be sign-extended. This file uses a local prototype with `u8, u8`. Suggest changing header and definition
  to u8 (the definition only stores them with sb, so animation_phase_pools.c should still match), then this local prototype can go.

## Depth pass (2026-12-03)

Assigned: initWorldDevastatorActor (draft, score 3), spawnWorldDevastatorVacuumDebris (draft, score 4). **Both
MATCHED.** File ends `OBJECT MATCH`, 23 functions in C (only the `fake_func_80082268` padding stays as asm). Nothing
needed outside the file. Both were worked from the RTL dumps (`cc1n64 -dsLtjflgcSR` on the cpp output), not by
trial edits.

### initWorldDevastatorActor (75) - MATCHED (score 3 -> 0)
The earlier passes had the cause right: in one cse block, `make_regs_eqv` keeps the loaded ctx->unk34 pseudo
canonical, so a C copy is always merged and the load ends up in the long-lived s-register. gcc 2.8.1 makes the new
register of a copy canonical only when it lives past the cse block, and then it also rewrites the call argument.
What works is a cse2-visible block boundary that costs no code: an if/else with **identical arms**, which
cross-jumping (jump2, after reload) deletes.
- `if (obj) { ctx->unk1B2 = 0; q = p->unk6C; data = p; } else { same }` before the call. After the join label,
  cse no longer knows `data == p`: p dies at the a2 argument, and `data` gets its own saved register. The copy is
  the last insn before the jal, so reorg puts `move s1,a2` in the delay slot. With `q` (the a1 argument) computed
  in the arms ahead of the copy, the copy ends up last. Without `q`, the `addiu a1` takes the delay slot (35).
- With that split, ctx and data became global pseudos and the `%hi(gMissionDifficulty)` pseudo, local to the last
  block, got s0 from local-alloc ahead of them (ctx s1 / data s2 / hi s0, score 4). A second identical-arms branch
  after the cosf call, `if ((s32)ctx > 0) { tail } else { tail }`, with both arms holding the remaining D_main
  reads, makes the hi pseudo span blocks (cse path-follows into both arms, so it stays one pseudo). It becomes
  global and is allocated after ctx and data: s0/s1/s2 as in the target. The condition is on ctx, which is live
  to the end anyway; a `>` test records no equivalence, so cse does not change the arms. With `ctx` in an `==` test,
  cse would substitute 0 in the else arm.
- The cosf result goes through `c` and is stored inside the arms (`ctx->unkDC = c;`), which puts the swc1 after
  the `lw` of D_main as in the target (4 -> 0).
- The old `do { } while (0)` wrapper is no longer needed (loop.c calls it phony and hoists nothing).

### spawnWorldDevastatorVacuumDebris (451) - MATCHED (score 4 -> 0)
- In the `.sched` dump, the `fabsfAsm` volatile asm depends on every register and every memory reference
  (reg_pending_sets_all + flush_pending_lists). Nothing crosses it in either scheduling pass. The target's
  `li v1,1` above the abs.s therefore has to be a register set in the source before the fabsfAsm call. It is a
  `u8 one = 1;` set just before the `a = ...` line, and `tmpl.unk6C = one;` (score 4 -> 18 at first, with v1 already
  right).
- After that, only the store order of the burst-2 tail was left. The final order comes from sched2 (after reload,
  with no birthing priority). An enumeration of the 120 orders of unk64/unk5C/unk68/unk6C/unk6D found exactly one
  match: `unk5C, unk64, unk6C, unk68, unk6D`.

### Reusable lessons
- **Identical-arms if/else as a free cse boundary.** When cse merges a copy that the target keeps (a value loaded
  into an argument register plus a saved-register copy made before the call), put the copy into both arms of an
  identical-arms `if` placed before the call. jump2 cross-jumps the arms and deletes the branch after reload, so
  no code is left, but cse1/cse2, flow and local-alloc all saw the join label.
- Splitting a function into blocks turns block-local pseudos into globals and changes who goes first: local-alloc
  hands out s0 to a block-local pseudo before global-alloc runs. A second identical-arms branch that a pseudo spans
  makes it global as well. Use a `>`/`<` condition on a register that is live anyway: an `==`/`!=` test makes cse
  substitute the constant in one arm, the arms differ, and the branch stays.
- `fabsfAsm` (volatile asm) is a full scheduling barrier for registers too, not only for memory. An insn the target
  shows above it must come before it in the source.

## Phase 4 trick cleanup, 2026-12-06

- `npcShieldGeneratorUpdate`: the 2-deep `do { } while (0)` nest in the case-1 debris loop is **gone**; a plain
  `for (i = 0; i < n; i++)` matches. The nest dated from before the `fabsfAsm` fix and was no longer needed.
- `initWorldDevastatorActor`: `if ((s32)ctx > 0)` with identical arms is now `if (ctx != NULL)` (same code: jump2
  deletes the branch and its compare). Both identical-arm ifs carry `TODO(revisit)`. Without the split it scores
  35, with the stores in a do/while(0) 36, with only the stores under the NULL check (a real branch) 4.
- Final: `23 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.

## B11 fix, 2026-12-07

Every site that passed a whole object, or the first float of an x/y/z triple, as a vector or frame now passes a real
member. No offsets moved; no function changed code (`OBJECT MATCH` after each step).

- `WdTurretCtx` (turret): the four `WdVec3` rows are now `union { struct WdTurretFrame r; Mat4x3 m; } frame`,
  with `WdTurretFrame` built from the new file-local row type `WdRow { f32 v[3]; }` (a struct, so rows and
  frames still copy whole). `worldDevastatorTurretNpcHandler` passes `frame.m`, `frame.m[0]` (submit),
  `frame.r.pos.v` / `frame.r.vel.v`; its signature is unchanged.
- Frame members (`Mat4x3 frame` at 0x00) replace the leading pads/rows of `WdTurretShotCtx`, `WdGuidedShotCtx`,
  `WdTurretAimCtx`, `WdVortexSpawnCtx`, `WdTiltCtx`, `WdFallCtx` (also `savedFrame`) and
  `WdSettleCtx`; `WdParentFrame` (getNpcFrame view) is a frame union. `WdCtx` already had one.
- `wdSwayAndVacuum`: `w` is `f32 w[3]` (was `&w.x`, the GCC 12-bytes-in-4 report).
- The u8[0x30] attach-point buffers and spawn-message frames are `Mat4x3`; `checkGunLineOfFireAhead` and
  `getObjectMeshTransformOrLocal` still take `u8 *` in their header, so those get `(u8 *)buf`.
- Shield generator / vortex: frame calls take `(f32 (*)[3])&s->tex` / `(f32 *)&s->tex` (the HmtTex member is the
  frame); sound calls take `(struct SndFVector *)` / `(struct Unk3DVec *)` casts of `s->tex.pos` / `s->tex.vel`.
- Left alone: the raw `u8 *` node matrices in `AV_JOINT_*` and the `getNpcFrame` `u8 *p` reads in the turret
  handler (byte pointers into another object, not this object passed whole), and the whole-context `(void *)ctx`
  calls to partial-view helpers (settle/tilt/fall/spawn*), which take the object itself.

## Data and bss

Defined (80139990 0xFF0-0x1000): `u8 gVacuumTextureAnimsRegistered`. check_func: OBJECT MATCH.
