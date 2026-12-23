# src/main/explosion_effects.c report

Compiler: Makefile default (gcc 2.8.1 -O2). This was a pilot file of the breadth pass, so there is no earlier
report; the notes on the older drafts are in their `// NON_MATCHING` comments.

## Depth pass

Assigned: getNpcModelExtentAndCenter, buildRandomCameraFacingOrientation, spawnDebrisBurstFromTemplate,
heavyRandomBurstNpcHandler. No other draft or function in the file was touched.

### getNpcModelExtentAndCenter (116): MATCHED
The old draft (score 36 with -ffast-math) matched as soon as `sqrtf` in its `len3Inline` helper was replaced by
the standard `sqrtfAsm` inline (`__asm__ volatile("sqrt.s %0,%1" ...)`), without -ffast-math. The scheduling
note in the old comment (p1-p0 loads hoisted above the sqrt.s) was caused by the builtin sqrt; the volatile asm
keeps the order. The 0.5f literal (D_main_8003D11C) lived in the function's own .s, so no INCLUDE_RODATA change
was needed. `UnkLimbModel` / `UnkLimbObject` are now real (no longer inside `#if 0`).

### buildRandomCameraFacingOrientation (225): MATCHED
Signature `(f32 *out, f32 *dir, f32 scale, s32 range, s32 base, u8 mode)`. Frame is a `Mat4x3` at sp+0x10 from
`extractFrameFromMat34(frame, &camera->view)`; three `Vec4f` quaternions and three `Vec3f`.
- Deleted `INCLUDE_RODATA(... D_main_8003D15C)`: it is the `{0, 1, 0}` initializer of the `up` vector, only used
  here, now emitted by the compiler.
- `up` and `fwd` must be declared inside the `mode != 0 && range == 0` branch; declared at the top, the
  initializer copy is hoisted to the function entry.
- `(s16)rand() % range` and `(f32)(s16)rand()` give the sll/sra pairs.

### heavyRandomBurstNpcHandler (292): MATCHED
NPC handler `(struct D_80130BB8_type *self, u16 msg, void *arg)` with a 0x68-byte state at `self->unk04`
(`struct UnkHeavyBurstState`: list next/prev, s16 x3 at 0x08, color at 0x2C, pos at 0x30, ramp params
0x3C-0x64). Local structs: `UnkHeavyBurstArgs` (case 1 template: pos pointer + 8 floats; this is the template
that `spawnEffectNpcWithRampedScaleInline` fills, whose `UnkBurstTemplate` declares unk00 as s32),
`UnkHeavyBurstVis` (case 4 argument: object at 0, origin at 0x18-0x20, bucket list at 0x48) and
`UnkHeavyBurstList`. Prototypes added: `cosf`, `u8 isSphereInViewFrustum(void *, s32, void *, f32,
f32 *)`, `extern u16 D_main_bss_80139574`.
What mattered, in order of discovery:
- case 1 statement order is not the store order: `s->unk12 = ...` comes before the two 0.001f stores, and
  `s->unk40 = args->unk0C` before the two 1.0f stores; `unk20`/`unk24` and `unk58`/`unk5C` are separate
  statements; `s->unk64 = args->unk20; if (s->unk64 == 0.0f)` (compare the stored field, not the arg).
- case 3 clamps: `s->unk20 = s->unk58; if (s->unk20 < 0.001f) ...` (compare the stored field; comparing unk58
  adds a mov.s). Alpha test written `s->unk60 > s->unk64` to get the load order.
- case 4: the scale max must be a ternary inside the call arguments (puts `addiu a2,s0,0x30` before the branch).
- case 4: the target keeps a copy of `arg` (`move s1,s2`) used for everything except the final
  `arg->unk48->head = s`. gcc's -fcse-skip-blocks folds the copy back into `arg` across the max's branch (checked:
  with `--cflags=-fno-cse-skip-blocks` case 4 matches exactly). The permuter found that a no-op branch right after
  the copy prevents that. The kept form is `vis = arg; if (vis == NULL) { vis = NULL; }`, commented in the source
  as needed to match. `if (arg != NULL) vis = arg; else vis = arg;` also matches. These did not match: a ternary
  or `goto` at the same place, `if (msg == 4)`, an empty `if`, a function-scope `vis`, an inline helper for case 4,
  `do {} while (0)` around case 4, and if/else or ternary forms of the max.

### spawnDebrisBurstFromTemplate (240): NEW DRAFT, score 5
Signature `(struct UnkDebrisBurstOwner *owner, u8 idx)`; owner has `u16 unk104[2]`, `u16 unk108[2]`,
`Vec3f unk10C[2]`, `u8 unk124`. To enable the draft, delete the two `INCLUDE_RODATA` lines (D_main_8003D448, the
`{0,1,0}` vector, and D_main_8003D454, the `{FF,FF,FF,80}` colour) above the INCLUDE_ASM line. Both are used only
here.
- `up` must be `struct Struct3f`, not `Vec3f`: as `Vec3f`, gcc 2.8.1 merges its `{0,1,0}` initializer with
  buildRandomCameraFacingOrientation's identical constant and the .rodata layout breaks.
- The loop base pointer has to be integer arithmetic computed after the first call of the loop:
  `base = (f32 *)(arg1 * 12 + (s32)arg0 + 0x10C);`. That gives `addu s0,v0,s4` + `addiu s1,s0,0x10C`, keeps
  `arg1` in s5 and gives the 0xA8 frame. The pointer forms (`arg0->unk10C[arg1]` and casts of it) give one
  combined register and a 0xA0 frame.
- One reused temporary `t` for the first two random terms un-ties the abs.s input from its output (abs.s
  f22,f0 as in the target). Score 12 at that point.
- The target's float terms are in unscheduled order. With `-fno-schedule-insns -fno-schedule-insns2` mine matched
  there. Loop notes are scheduling barriers, so `do { ... } while (0)` blocks give the same order. Score 12 -> 9
  with one block from `a = ...` to the spawnDebris1Npc call. Score 9 -> 5 with a second block, nested inside,
  around the third term's final assignment and the call. A block that ends before the call breaks the hoisting of
  1.5f out of the loop (score 40-60). Blocks starting at `t = ...`, at `b = ...`, or around the if-block did not
  help.
- Remaining (score 5): the 1.0f literal load comes before the second abs.s instead of after it; the third term's
  mul.s writes f0 where the target writes f2 (the div.s result and the final value are both `c`); and in the
  `i & 1` block `base[0]` loads from 0(s1) instead of 268(s0). This last one appeared with the do-while blocks.
  Re-assigning `base` inside the if-block fixes it but stops `s1` being hoisted.
- Also tried without effect: `fabs` (double), an inline abs wrapper, a ternary abs (without -ffast-math it does
  not fold into abs.s), separate temporaries per term, self-reuse (`a = ...; a = fabsf(a) + 12`),
  `a = fabsf(t); a += 12`, `12.0f + fabsf(t)`, the third term passed directly as the argument, a separate variable
  for the third div.s result or the final value, `c = 320.0f; c = (...) / c` (from the permuter, also 5), and a `t`
  that is live across blocks.
- Permuter: four runs, best candidates reproduced at 12 / 5, no new match. The first run lost iterations because
  `fabsf` had no prototype (it is a gcc builtin). `float fabsf(float);` is now declared and does not change the
  code. Runs 2 and 3 overlapped for about a minute by mistake.

### Nothing needed outside the file

## Depth pass 2 (2026-11-28)

Assigned: spawnDebrisBurstFromTemplate, spawnNpcHitImpactEffects, spawnCameraConeSparkBurst,
spawnDistanceScaledDebrisBurst, buildNpcAnchoredCameraEffectTransform, explosionEffectNpcHandler.

### spawnDebrisBurstFromTemplate (240): MATCHED
`fabsf` replaced by the standard `fabsfAsm` inline (defined just above the function). With the volatile asm the
`do { } while (0)` blocks and the reused temporary `t` are no longer needed: each term is written in one
expression, `a = fabsfAsm(((rand() & 0x7F) - 64.0f) / 12.8f) + 12.0f;` etc. The two INCLUDE_RODATA lines
(D_main_8003D448, D_main_8003D454) are deleted; `up` stays a `struct Struct3f`.

### spawnNpcHitImpactEffects (71): MATCHED
Two fixes:
- frame 0x40: an extra unused `Vec3f unusedTmp;` local (gcc allocates stack for unused arrays).
- element 0 scheduled first: the inline's destination must be a struct pointer
  (`struct UnkVec3Struct *dst; dst->x = ...`). With `f32 *dst` the store `dst[0]` is a scalar MEM at a fixed
  address (folded to 16(sp)), and gcc 2.8's MEM_IN_STRUCT rule lets the in-struct loads `src[3..5]` (varying
  address) move above it. A component store is in-struct, so it conflicts and keeps source order.

### buildNpcAnchoredCameraEffectTransform (287): MATCHED
`(u16 arg0, void *out, s32 copyOut, f32 scale)`. Camera read as the raw `struct UnkCameraObject *` (not
`&->view`, which adds an addiu). `len` from vec3Length is reused for the first vec3Dot result (needed for the
f22/f24/f20 assignment of the three dots). `switch ((s16)((s16)rand() % 3))` with three cases written the same
way (`if (dot >= 0.0f) c[k] = d[k] * -0.5f * scale; else c[k] = d[k] * 0.5f * scale;`); the different branch
shapes in the target are cross-jumping, not different source.

### explosionEffectNpcHandler (305): MATCHED
NPC handler with a 0x6C-byte state (`struct UnkExplosionState`: Mat4x3 pos/dir/side/velocity at 0, list node at
0x30, s16 x3 at 0x38, colours at 0x5C/0x60, f32 at 0x4C-0x54, 0x64, 0x68). Local structs added before the
function: UnkExplosionNode/State/Args/List/Vis and `UnkWaterSprayTemplate3` (the spray template with a colour
pointer at 0x08), plus the inline `spawnColoredWaterSprayInline` (same as spawnWaterSprayInline with the
unk20[1] store second, as in spawnWaterSprayDebrisAndBurst, and `unk08 = color`). INCLUDE_RODATA D_main_8003D088
deleted: it is the `{0, -1, 0}` initializer of the case-3 local, which must be declared inside a `case 3: { }`
block, after `cross` (slot order). The sampleTerrainHeightAtWorldXz result reuses the `angle` variable (keeps it in
f20). Last fix: in case 1 the `s->unk64 = 0.0f` store sat in linkNpcIntoChain's delay slot; reading
D_main_bss_80139574 through a struct-typed alias
(`extern struct { u16 v; } D_main_bss_80139574_s __asm__("D_main_bss_80139574");`) makes the load in-struct, so
it conflicts with the store and stays below it. `*(f32 *)&s->unk64` did not help.

### spawnDistanceScaledDebrisBurst (141): MATCHED
Three things, found in this order:
- Statement order of the template stores. A scripted coordinate descent (move one statement to every position,
  keep the best, repeat) took the old draft from 32 to 11; the kept order is in the source.
- `arg1 *= 3.0f; arg1 *= 0.5f;` instead of `arg1 = arg1 * 3.0f * 0.5f;`: the target multiplies in place in f22.
  With the unk38/unk40 statements swapped as well: 9, and the .rodata order of this function correct.
- Permuter run on that restructured version (score 0 in 4 iterations): the 256.0f of the unk72 conversion goes
  through a local set just before `tmpl.unk64 = ...` (`k = 256.0f; ... (u32)(arg1 * k + 1.0f)`). This is what
  moves `li v1,4` (the gCurrentLevel compare) to the top in the target. The permuter's other edit (a pointer to
  gParticleSprites) is not needed.
Things that did not help before that: switch / ternary / reversed `if` for the gCurrentLevel test, a/b computed
after the stores (Anchored-style order, gives an extra lui), and `if (4 == gCurrentLevel)`.

### spawnCameraConeSparkBurst (188): IMPROVED, score 22 -> 2
Same statement-order descent as spawnDistanceScaledDebrisBurst (22 -> 19 -> 4), then swapping the unk38 and
unk40 statements (4 -> 2, and the function's .lit4 order is now right). Kept order is in the draft. What is
left: `lw v0,%lo(gParticleSprites)` is one slot above `li.s $f2,0.025` (the target has it below). This is the
sched2 tie-break between two priority-1 insns, decided by their order in the sched1 output.
Tried without effect at score 2: a grid over every position of the unk64 and unk38 statements, the 256.0f local
from spawnDistanceScaledDebrisBurst (any position), a float local for 0.025f (any position), a struct-typed alias,
a volatile read and a `u8 *` alias of gParticleSprites, `0x1E + D_...`, `0x100 + D_...C04`. One permuter run
(900 s, about 7000 iterations) on the score-2 version found nothing better.

### How the scheduling was understood (notes for later workers)
- gcc 2.8.1 sched.c schedules each block backwards from its end. An insn's priority is its longest latency path
  from the block start; ties go to the insn later in the original order, which is then placed lower. Latency-1
  insns barely move.
- A constant load (`li.s`) gets to the top of a block in the final code in two steps: sched1 puts it somewhere,
  local-alloc gives it a hard register, and sched2 then floats it upward as far as that register is free. So a
  "hoisted li.s" in the target is usually a register-allocation fact (its register is unused above), and the fix
  is in the sched1 order (statement order), not at the place where it appears.
- `-fno-schedule-insns2` and `-fno-schedule-insns` through `check_func.py --cflags=...` with `--keep` (then reading
  the kept `a.s`) show the sched1 and RA results. This is how the 5.0f/f2 and neg.s/f0 assignments were tracked.
- The MEM_IN_STRUCT alias rule (a store into a struct at a varying address does not conflict with a scalar load
  at a fixed address, and the reverse) decided two matches here: spawnNpcHitImpactEffects (struct
  destination) and explosionEffectNpcHandler (struct alias of a global).

### Nothing needed outside the file
All six functions' INCLUDE_RODATA bookkeeping is done in the file (D_main_8003D448, D_main_8003D454,
D_main_8003D088 deleted). initWaterSprayParticles is still blocked as described above.

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `initWaterSprayParticles` (117): matched, old score-1 draft removed. This lifts the earlier rodata block without
  asm: the four strings stay named symbols. strGnrcStuffWtrspray is now a `const char[]` in C; the CF04, CF10 and CF20
  INCLUDE_RODATA lines stay (npcWaterSprayUpdate, still asm, uses CF04) and are used through externs. The
  "waterwhite_1" copy is `__builtin_memcpy(mat.material_name, strWaterwhite1, 13)` with CF10 declared `u32[]`
  (gives the lw/lw/lw/lb copy). The CF38-CF44 includes are deleted (compiler float literals).
- When npcWaterSprayUpdate is matched, these can become ordinary literals.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Audit fixes, 2026-11-29

- C10 (`heavyRandomBurstNpcHandler` case 4, `vis = arg; if (vis == NULL) vis = NULL;`): not a bug. The branch is
  well-defined and emits no code. The target asm (`move s1,s2` then `lw a0,0(s1)` at +0x3a8) dereferences `arg`
  unconditionally for msg 4 with no NULL test, so the C behaves exactly as the original for every input. Only
  the comment changed, to say the branch is a codegen trick and not a NULL check. Object match.

## Depth pass 3 (2026-11-29, worker d738f0)

Assigned: spawnCameraConeSparkBurst, randomParticleWithParentNpcHandler, updateSullustAmbientBursts,
npcWakeUpdate, npcWaterSprayUpdate. New includes: main/main_heap.h, main/display_list_builder.h, main/streamed_voices_3d_audio.h, dat.h, main/matrix_frame_math.h.
`fabsfAsm` moved up next to the top of the file (one definition, used by several functions); `gNextSullustBurstTime`
is now declared `f32` (it is a float timer; initWaterSprayParticles stores `0.0f`, same code).

### npcWakeUpdate (411): MATCHED
NPC handler with a 0xA8-byte state (`struct UnkWakeState`: two Mat4x3 frames at 0/0x30, saved axes at 0x60/0x6C,
two "wake" mesh instances at 0x78/0x7C, six floats at 0x80, rgba at 0x98, radius 0x9C, rate 0xA0, t 0xA4); the
template is `struct UnkTrailTemplate` (its definition moved above the function). Matrix copies are struct copies
(`struct UnkMat43Copy`), quaternion copy via `struct Vec4Struct`. The one thing that mattered: the colour bytes are
read as `((u8 *)args->unk08)[i]` each time (the target reloads the pointer after each byte store); a local copy of
the pointer changes the schedule. linkNpcIntoChain uses the existing `D_main_bss_80139574_s` struct alias (see
below).

### npcWaterSprayUpdate (547): MATCHED
0x6C-byte state (`struct UnkWaterSprayState`: Mat4x3 at 0, mesh 0x30, Vec3 scale 0x34, rgba 0x40, floats
0x44-0x60, u16 0x64/0x66, u8 type 0x68, flag 0x69); template `struct UnkWaterSprayArgs` (type read as the low byte
at 0x1F). Switches on msg and on the type (case 0 and cases 1-3; identical bodies are cross-jumped by gcc). What
mattered:
- the max of the three scale components is `max = a[1] < a[0] ? a[0] : a[1]; if (max < a[2]) max = a[2];` (the
  ternary gives the extra mov.s; an if-form or a max inline does not).
- msg 1 types 1-3: zero/one stores in order m[1][0], m[1][1], m[1][2], m[2][0], m[2][1], m[2][2] (each a `sw zero`
  or the 1.0 register), then `s->m[3][0] = s->m[3][1] = s->m[3][2] = s->m[2][2];` (reloads m[2][2], as the target
  does), then unk5C/unk60 from the template, then `s->unk48 = 0.0f;` (CSE reuses the register that holds 0.0, and
  the store stays after the template loads).
- `s->unk4C = args->unk18; s->unk50 = asinfApprox(s->unk34[1] / s->unk4C);` (divide by the stored field).
- msg 3 type 1-3: `if (t < 1.0f) {...} else destroy` orientation, and `if (type == 2) { if (flag == 0 && ...) }`
  nested: with `type == 2 && flag == 0` in one condition gcc merges the two adjacent byte compares into one lw.
- `a = sinf(...); b = sinf(...);` as separate statements before the product.
Rodata: the now-unneeded INCLUDE_RODATA of strWtrspray is replaced by `const char strWtrspray[] =
"wtrspray";` (placed right after strGnrcStuffWtrspray). strWaterwhite1 stays asm data (the 13-byte word copy in
initWaterSprayParticles), and so does strGnrcStuffWtrsprayAnm: a C definition placed after an INCLUDE_RODATA line is emitted
into .text (gcc does not know the asm block switched sections back), which breaks the whole .rodata.

### updateSullustAmbientBursts (395): NEW DRAFT, score 8
`void (void)`. Level 13 only: scans the type-2 DAT entries (`gLevelDat.dat->type2_*`, local view
`struct UnkLevelDatView`/`UnkGeneratorDatEntry`) for ones within 30 units in front of the camera, picks one at
random, spawns a cluster of explosionEffectNpcHandler NPCs, a flash, debris, a sound and sets the next-time timer.
What mattered:
- the scan loop is `while (more) { if ((u32)i >= count) break; ... i++; }` with `u8 more = 1` (the target tests a
  register holding 1 at the bottom). `s32 more` swaps s4/s5; u8 fixes it.
- `if (found != 0) {...} else timer = now;`, `if (len > 0) count = 12/len; else count = 1;` (if/else layout),
  `D_80130BA4 > D_8013A8B4` (load order), `fwd[0] = fwd[1] = fwd[2] = 0`, one `i` for both loops, the camera
  distance through an inline copy of distanceFromCameraToPoint.
- Remaining: the target does NOT hoist the 0.001f literal of `if (scale <= 0) scale = 0.001f` out of the spawn
  loop; mine does. The loop dump (`--cflags=-dL --keep`) shows gcc moves at most five invariants in that loop and
  the target's fifth must be something invisible in the final code. Any extra movable before the 0.001f load fixes
  the 0.001f (a `p = ep;` pointer, or the `&tmpl` parameter of the `spawnExplosionNpcJitteredInline` helper kept
  in the draft, which took it from 17 to 8), but that movable then sits in s0. Extra reg copies or an unused call
  result do not count (CSE removes them before loop.c). Two permuter runs (900 s each, on the score-22 and the
  score-8 version) found only the `p = ep` trick. The draft keeps the inline helper and distanceFromCameraToPointInline
  above it (unused static inlines while the draft is off).

### randomParticleWithParentNpcHandler (309): NEW DRAFT, score 1
State 0x110 bytes (`struct UnkParentParticleState`: pos, f32 0x0C, a `UnkParticleNode` (meshdef0_inner-like list
node with Mat4x3 at 0x2C) at 0x10, a meshdef1 at 0x5C, then a burst-state-like tail 0xB8-0x10E). What mattered:
- field reads after field stores give the target's mov.s copies; `s->unkF8 = s->unkF4 * 2 - s->unkF4` before
  `s->unkD8 = s->unkDC = s->unkF4 + 0.0001f` (D8/DC chain in that order); `unk0C` before `unkEC` in msg 3.
- `s->unkC8 = 0x300; s->unkC8 |= rand() & 0x1C00;` then the colour bytes.
- linkNpcIntoChain through the `D_main_bss_80139574_s` alias (same reason as explosionEffectNpcHandler).
- Remaining: `addiu s0,s1,92` (&s->mesh) is first in the target, with the 0x49000000 store relative to s1. With
  `mesh->unk0C = ...` the addiu moves up but the store becomes `12(s0)`; with `s->mesh.unk0C` the addiu sinks
  below `addiu v0,s1,184`. Tried: mesh local at several positions, `self->unk04 = s = rs_malloc()`, the node.mesh
  store first, `&(s = rs_malloc())->mesh`, `(mesh + 1)` for the facegroup pointer. With sched1 off the addiu
  is at the top as in the target, so sched1 sinks it to its first use. One permuter run (900 s): nothing better.

### spawnCameraConeSparkBurst (188): UNCHANGED, score 2
One more permuter run (900 s, ~6400 iterations) on the score-2 draft: nothing better. `tmpl.unk64 = 0x1E;
tmpl.unk64 += D_...` is worse (7).

### Needs orchestrator
- npcWakeUpdate and randomParticleWithParentNpcHandler (draft) also use the `D_main_bss_80139574_s` alias; the
  planned symbol change (drop D_main_bss_80139574, use gNpcCategoryHeads[10]) should replace those uses too.

## Depth pass 4 (2026-11-29)

Assigned: randomParticleWithParentNpcHandler, spawnCameraConeSparkBurst, updateSullustAmbientBursts.
Rechecked first after the D_main_bss_80139574 -> gNpcCategoryHeads[10] symbol change: the drafts already use
`gNpcCategoryHeads[10]`, scores unchanged (1 / 2 / 8). Nothing matched; the file is `OBJECT MATCH`.

- **randomParticleWithParentNpcHandler, score 1 (unchanged).** Sched1 dumps (`--keep` with
  `-fno-schedule-insns2` and with both schedulers off) show the cause: unscheduled, `addu s0,s1,92` is at the top as
  in the target; sched1 moves it down to just above its first use (`sw s0,0x20(s1)`, the node.mesh store), which is
  gcc's register-pressure rule (a register birth is placed as late as possible). In the target it stays at the
  top, so there it must have had an early use. Tried: `s->mesh.unk0C` forms (2), a second `mesh = &s->mesh`, a
  `void *`/typed malloc temp that dies at the mesh computation, `self->unk04 = rs_malloc(); s = self->unk04;`,
  `mesh = &(s = rs_malloc())->mesh`. One more permuter run (900 s, ~5500 iterations): nothing better.
- **spawnCameraConeSparkBurst, score 2 (unchanged).** Tried `(u16 *)`, `(u8 *)` and `(u32)` forms of
  `gParticleSprites + 0x1E` (the global is really a u16 table pointer, see the `+ 0xC + idx * 2` reads), and the
  count clamp as if/else. No permuter run (four done already).
- **updateSullustAmbientBursts, score 8 (unchanged).** Tried a local for the jittered scale, `scale +=` in
  the inline, a trailing `return`. Not permuted again (two runs already). One untested idea: the target's fifth loop
  invariant may be a hoisted pseudo that got no hard register and was rematerialised by reload (an `sp+const`
  address such as `&tmpl` has a REG_EQUIV), which would explain why it is invisible.

Nothing needed outside the file.

## Depth pass (2026-11-30)

Assigned: randomParticleWithParentNpcHandler, spawnCameraConeSparkBurst, updateSullustAmbientBursts.
File ends `OBJECT MATCH` (32 functions in C). Nothing needed outside the file.

### randomParticleWithParentNpcHandler (309): MATCHED
Two pieces, both about gcc 2.8.1's first scheduler:
- sched1 gives an insn that sets a pseudo set only once ("birthing insn", `birthing_insn_p`) the maximum
  priority as soon as it becomes ready. In the backward list scheduler this places it directly above its first
  use, which is why `addiu s0,s1,92` (&s->mesh) sank to the node.mesh store. Wrapping `mesh = &s->mesh;` in
  `do { } while (0);` makes the loop notes a dependency barrier, so the addiu stays first. (Making the pseudo
  non-birthing, with a second set elsewhere in the function, also lifted it, which confirmed the cause.)
- After the barrier, the first insn after the loop-end note depends on everything before it and everything
  after it depends on it. The target has `lui v0,0x4900` before the `self->unk04 = s` store, so the constant
  must be the first insn there: `{ u32 meshFlags = 0x49000000; self->unk04 = s; s->mesh.unk0C = meshFlags; }`.
  With the constant written in the store, or the stores swapped, the score stays 2.

### updateSullustAmbientBursts (395): MATCHED
The earlier note was right that loop.c stops after five movables, but the limit is the `threshold * savings *
lifetime >= insn_count` test, and insn_count is the loop's size at loop.c time (48 real insns here). With 48
insns, five movables are moved (64.0, 106.67, 640.0, 0.0 and the 0.001f); with 50, only four are, and the
0.001f stays in the if-body as in the target. Wrapping the first `tpos[0] = ...` statement of the spawn loop in
`do { } while (0);` does exactly that: cse1 stops its block at the loop-end note, so 64.0f and 106.67f are
loaded a second time in the next block (+2 insns); loop.c then matches the duplicate constant loads to the
first ones ("done move-insn matches") and cse2 cleans up. The `spawnExplosionNpcJitteredInline` helper (whose
`&tmpl` parameter was the extra movable that sat in s0) is gone; the scale jitter is written out in the loop.
Wrapping the second statement instead, or both together in one block, gives 17. `-dL` (loop dump) shows the
insn count and every move/"not desirable" decision.
gSullustBurstColor stays INCLUDE_RODATA + extern: it is only used here, but it sits right before gSullustSplashColor
(also used by a C function further down), and a C definition placed after this file's earlier INCLUDE_RODATA
lines lands in .text (see the npcWaterSprayUpdate note above).

### spawnCameraConeSparkBurst (188): UNCHANGED, score 2
Same `lw gParticleSprites` / `li.s 0.025` swap. Both are birthing insns in sched1, so each sits directly
above its use (the unk64 store chain and the unk38 store); the sched2 tie between them follows the sched1 order.
Tried: an empty `do { } while (0);` barrier before each template statement (best 7), the unk38 statement at
every position (2 at best), the unk64 statement at every position again (2 at best), an `s32` temp for the C08
value with `+=` (50). No permuter run (five already).

### Notes for later workers
- `-dL`, `-ds`, `-dt`, `-dl`, `-dg` dumps through `check_func.py --keep --cflags=...` show loop.c's
  movable decisions, the cse blocks ("Processing block from ...") and local-alloc's register choices.
- Birthing insns (pseudo set once) are sunk to their first use by sched1. If the target has such a set far
  above its use, either a `do { } while (0)` barrier or a second set of the same pseudo explains it.

## Depth pass: giant npcPowerGeneratorUpdate (2026-11-30)

Assigned: npcPowerGeneratorUpdate only (spawnCameraConeSparkBurst left alone). **MATCHED** (1235 insns per
check_func, 1283 in the queue; one jump table). File ends `OBJECT MATCH`, 33 functions in C; only
spawnCameraConeSparkBurst and the `fake_func_80079278` padding stay asm. No permuter run.

Started from the build-check fork's C (`~/rs64_work/build-check-fork`, b470215) for control flow and literal
order only; every alias, byte offset and the fork's stack union are gone. The function is the **power generator**
NPC handler (level.dat item type 74, see dat_npc_setup's spawnNpcOfType switch): a spinning base / main transmitter / top,
eight coils ("cb_trns1".."8", each with its own health and child NPC "cb1".."cb8"), and an energy beam
("engybeam"). When all eight coils are down it sets state 1: the parts spin down (quadraticEaseInOut), two
heavy-mech effects are spawned, and each reports back with message 15 where spawnDebrisBurstFromTemplate should
burst; the NPC destroys itself after both bursts (`debrisDone == 2`).

### Structs added (local, just above the function)
- `PgTemplate` (the dat item): `dat_item_header`, pos/rot/scale 0x10/0x1C/0x28, mesh name 0x5C,
  `UnkObjectiveArgs objective` 0x70, out-of-range flag 0x88, detail 0x8C, extra-slot flag 0x90, spin speed 0x94.
- `PgCtx` (0x214): `Mat4x3 frame` 0, mesh 0x30, `Mat4x3 beamMtx` 0x34 (the "03" anchor), beam mesh 0x64, tmpl
  0x68, obj 0x6C, `meshdef0_inner *node[3]` 0x70 / `coilNode[8]` 0x7C, `meshdef0 *joint[3]` 0x9C / `coilJoint[8]`
  0xA8, beam scale 0xC8, coil health `s32[8]` 0xD4, coil slots `u16[8]` 0xF4, fx `u16[2]` 0x104, debris `u16[2]`
  0x108, `PgVec3 debrisPos[2]` 0x10C, debrisDone 0x124, state 0x125, coilsDown `s16` 0x126, radius, scale, three
  angles, t, ease (0x128-0x140), four slot ids 0x144-0x14A, out-of-range counter 0x14C, audio 0x150 (0x88 bytes),
  audio flag 0x1D8, `GlowNode dat` 0x1DC. This is the same object that `UnkDebrisBurstOwner`
  (spawnDebrisBurstFromTemplate) and `UnkSpawnedNpcCtx` (initSpawnedNpcHealthAndDetail) view partially; they were
  not touched (not assigned), the call passes `(struct UnkDebrisBurstOwner *)ctx`.
- `PgHeavyTmpl` (same layout as WdHeavyTmpl), `PgTickMsg`, `PgDrawMsg`, `PgHitSrc`/`PgHitMsg` (as in world_devastator),
  `PgDebrisMsg` (message 15), `PgVec3`.
- The joint pose uses the typed `struct meshdef0` fields (flags, somevector0/1/2, somequat0) in two static inlines
  `pgJointBegin` / `pgJointEnd` (same code as poseSpeederFlap in mission_overlay/player_snow_speeder), around each joint's own
  rotation. `pgIsAlive` is the `B39 == 0 ? health > 0 : 1` u8 helper.
- Includes added: mission_overlay/object_context_pool.h, main/dat_file_loading.h, main/dat_npc_setup.h, mission_overlay/slot_action_dispatch.h, npc_common.h.
  Local declarations: findMeshInstanceNodeByName (`u8 *(void *, char *, void *)`, as world_devastator), setRandomPartLaunch,
  spawnHeavyMechSubEffect, sprintf, quadraticEaseInOut, `extern u8 gCutsceneIsExtro / 80130B39`
  (common_variables.h clashes with this file's `gCurrentLevel`). Strings and floats are literals; the
  "cb_trns1"/"cb1" copies are `strcpy` (gcc expands them to the lw/lw/lb and lw/sw block moves).

### What decided the match
- First compiling draft: score 5, only the two spill slots swapped. **Spill slots follow pseudo creation order**:
  `idx` must be declared before `alive` in message 5 (both are spilled; the first-created pseudo gets the lower
  slot, 0xB8). Commented in the source.
- **Stack layout without a union.** Rule found here (gcc 2.8.1, block locals are temp slots of their binding
  level): a block local whose address is passed to a call keeps its slot for the rest of the function when its
  block ends in `return`; locals of an inner block that ends normally are freed, merged with adjacent free slots,
  and reused (best fit, split) by later messages. So message 1's `name` sits in the case block (kept, sp+0x28),
  and its heavy template / unused "cb<n>" tag / sprintf text are declared in the inner `if (gCutsceneIsExtro)`
  block (freed): message 4's scale vector then splits the old template slot (sp+0x38), and message 5's template
  takes the merged rest (sp+0x48, leaving the 8-byte hole at 0x78), with its matrix and tag new at 0x80/0xB0. With
  all three message-1 locals in the case block the frame was 0x38 bigger (score 67); the fork had a padded union.
- Everything else came out of the plain C: `gNpcCategoryHeads[detail == 1 ? 7 : 9]` style slot selection, the
  sibling out-of-range tail, the `t = ctx->tmpl` objective call, explicit `c0`/`c1`/`c7` name characters (reused for
  the "cb<n>" texture name), a plain `for` loop for the 7 pre-destroyed coils.

### Timings
Reading briefs/reports/asm and writing the typed draft: about 45 min; compiled first time at score 5; match and the
union removal: 15 min.

Nothing needed outside the file. (`symbol_files/main_overlay.txt` still names the "cb1" string `strCb1`; it is now a
compiler literal, so that entry is only a label for splat.)

## Depth pass (2026-12-03)

Assigned: spawnCameraConeSparkBurst only. **MATCHED** (188 insns). File ends `OBJECT MATCH`, 34 functions in C;
only the `fake_func_80079278` padding stays asm. No permuter run.

### spawnCameraConeSparkBurst (188): MATCHED (was draft, score 2)
- The fix: write the template stores in plain field order, as in the sibling spawners (unk00, pos, unk14, unk10,
  unk18 ... unk34, unk38, unk3C, unk3E, unk40 ... unk5C, unk64, unk6C, unk68, unk6D, b, unk70, unk72, unk74, unk78,
  unk7C). It matched on the first compile. The old draft's order came from a single-move statement-order descent
  (22 -> 2), which got stuck in a local minimum: every single move from there scored 2 or worse (re-checked here:
  moving unk64 to each position gives 2 to 57).
- How it was found: the `-dS -dR` dumps showed the problem was the sched2 tie between the `lw gParticleSprites`
  and the `li.s 0.025` (both priority 3, both independent of the insn scheduled just before them, so the later luid,
  meaning the later position in the sched1 output, is placed lower). Both are birthing insns in sched1 and sit just
  above their uses, so the order they come out of sched1 depends on which stores come first in the source. Single
  moves that put the unk38 store before the unk64 store also change register allocation (sched1 runs before
  local-alloc) and scored 17-47. Rewriting the whole order fixed both at once.
- Lesson: when a descent-found statement order plateaus at a small score, try the struct's natural field order (or
  a matched sibling's order) as a fresh start before analysing further.

Nothing needed outside the file.

## Vec3f cleanup, 2026-12-06

In `UnkWakeState`, `f32 unk80, unk84, unk88;` became `Vec3f unk80;`. Kept: the 2548/2549 `buildMat34FromFrameScaled3` / `submitMeshInstanceIfVisible` warnings on `ctx->beamMtx` (48 bytes in a region of size 12; the 2549 one is the orchestrator's, and the cause looks shared). OBJECT MATCH.

## B11 fix, 2026-12-07

spawnDebrisBurstFromTemplate: up is union { struct Struct3f s; Vec3f v; } (a plain Vec3f initialiser changed the rodata, DIFF 40); spawnOrientedNpc gets (struct UnkVec3 *)up.v and (struct UnkVec3 *)owner->debrisPos[which]. Object still matches.

## Data and bss

Defined `gWhiteWakeColor` (u8[4]) and the pad `D_main_800A0D74` (u32[3], leftover code words). OBJECT MATCH.

## Data and bss

Defined (80139990 0xF20-0xFC0): `gGroundHitMarkerTime`, `gNextSullustBurstTime`, `gNextCraftWakeTime`, `gDebrisBurstForceField`, `gUnusedBurstForceField` (both struct UnkSprayParticleSlot, 0x30), `gSparkBurstForceField`, `gWaterSprayLoaded`. `gSparkBurstForceField` is 0x24 in the target and `gWaterSprayLoaded` sits at +0x24 of it, so it has its own struct `UnkSparkForceField` (0x24); `addEmitterForceField` takes `void *`. No aliases. check_func: OBJECT MATCH.
