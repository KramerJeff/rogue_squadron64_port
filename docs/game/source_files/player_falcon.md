# mission_overlay/player_falcon

## Port from build-check

Matched `playerFalconFireBlasters` (92), `playerFalconUpdateWeapons` (138), `playerFalconUpdate` (266).

- Aliased array types replaced by local view structs over `D_main_bss_80137DBC[][0x2A0]` (`FalconEngPlayer`, `FalconSpawnPlayer`, `FalconUpdPlayer`, `FalconUpdCam`).
- `playerFalconUpdate` uses `struct D_80130BB8_type`, `gNpcCategoryHeads[1]`/`[14]`, and the header prototype of `refreshPlayerSecondaryWeaponHud` (their extra `& 0xFF` is not needed).
- It needs a second local copy of `arg2` (`spawnArgs`) for the `playerFalconInit` argument; without it the frame shrinks (seen on the identical T16 handler).
- `playerFalconFireBlasters` needs the cue-name table address in its own local before adding the index.
- Pad input uses `gPolledControllerPads[].button`; key masks use `union ControllerSettings` (`fire_blasters`, `(u8)fire_secondary`, `fire_mode`).
- Not tried: the tier B and C functions. The `playerFalconStepTurretAngle` draft is unchanged.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`D_main_bss_80137DBC` is gone from the C: every use is now `gPlayers[i].inner` with the real `struct inner_player_struct` (the local views of it are deleted), and the store that indexed before the array is `gPlayers[i].unk002`. The only differences left are relocation names (same address).

`reloc_addrs.txt` lines needed (check_func shows a name-only DIFF until they are added):

```
rom:0xBB628 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBB644 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBC21C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBC238 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBC4E8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBC4EC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBC64C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBC650 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBC6B8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBC6BC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBC740 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBC744 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBC788 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBC78C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

## Second pass

Matched `playerFalconStepTurretAngle` (54), `playerFalconInitTurrets` (151). `playerFalconInit` (140) is a draft at score 32.

- `playerFalconStepTurretAngle`: `d = arg1 - arg0` computed once (reused by `fabsfAsm(d)` and the `d > 180` test); the two step values are a nested ternary inside `arg0 += arg2 * (...)`; the 0.35 early exit is `else { arg0 = arg1; }` followed by one `return arg0;` (the target's `bc1fl mov.s` joins the shared return). Uses the approved `fabsfAsm`. The two garbage rodata padding words are a `const u32 rodata_pad_0BAFF0[2]` at the end of the file.
- `playerFalconInitTurrets`: the two material-chain loops are one `static inline foldMaterialChain(p, mat, m)` called twice (`setMat34Identity(m)`, then for each list node up to the sentinel `object + 0xC`: copy `m` to a stack `FalconMat` struct and `mat3x4Multiply(node->mtx, tmp, m)`). Written inline in the function the s3/s4 registers came out swapped. Local `FalconState` (the 0xC4-byte state block malloc'd by `playerFalconUpdate`) and `FalconMat`/`FalconVec` wrappers (struct copy of 0x30 bytes / 3 floats) are defined at the top of the file. The vec3 copy is a struct copy of `somevector0`; the zero branch needs a `f32 zero` local to get `mtc1` + `swc1`.
- `playerFalconInit`: draft under `INCLUDE_ASM`. All 140 instructions match in kind; the remaining differences are float register numbering and rodata order. The target loads 1.0f (`state->one`), 20.0f, 5.0f and 0.5f next to their stores (reusing `$f8`) while hoisting every other constant above the stores. Moving the source statements for these four only changes which stores are scheduled early; one ordering (the four moved to just before `blaster_to_fire = 0`) gives a matching rodata but score 53. Not permuted.
- Header notes: `playerFalconInit`/`playerFalconInitTurrets` are not in `player_falcon.h`; local `findMeshInstanceNodeByName(void *, char *, s32 *)` is declared locally (three other files declare it three different ways; a header in `main/mesh_objects.h` would be right). `setMat34Identity`/`mat3x4Multiply` are declared locally although `main/math_vec_trig.h`/`main/192E0.h` have them (not included to avoid touching other includes).

## Depth pass 2 (2026-11-29)

### playerFalconInit: MATCHED (140)

The constant registers are decided by local-alloc priority (`2 refs / live length`), not by the scheduler. sched1
hoists every `li.s` to the top of the block in first-use order; the four single-use constants with the longest
lives lose their register, reload rematerialises them in `$f8` next to their stores, and sched2 pulls that chain
up. The source order that reproduces this (checked against the `-da` dumps: `.sched`, `.lreg`, `.greg`):
`state->one = 1.0f` right after `unk0CC[8] = 3.0f` (it is also the store the integer zero stores cannot cross),
`unk0CC[27] = 20.0f` moved to just before `unk0CC[34] = 40.0f` (one insn between the `2.0f` and `40.0f` uses
makes 40's life one longer, so it ranks after the 2.0 group), everything else in field order. Commented in the C.
The draft needed `playerFalconInit(FalconState *, ...)` and a `playerFalconInitTurrets` prototype; the two
callers in `playerFalconUpdate` cast `state`.

### playerFalconUpdateFlight: NEW DRAFT (248) score 3

Same family as playerT16UpdateFlight (player_t16), playerTieInterceptorUpdateFlight (player_tie_interceptor), playerXwingUpdateFlight (player_xwing)
and playerNabooStarfighterUpdateFlight (player_naboo_starfighter). Two findings that fix the saved-register problem all those drafts have:
- The lone second `countTrailingZeros16(...)` and the "dead" `k = 0.65625f / k = 0.0f` loads are what is left of
  `thr = D_8010BEA8[idx][countTrailingZeros16(...)]; if (k < thr) k = thr;` (a max). `k` is reassigned before the
  final call, so flow deletes `k = thr`, jump2 then deletes the empty branch and its compare and load, leaving the
  call. Until then the branch splits the block (the BE18 base becomes a global pseudo: s3, not s1), keeps `k` live
  across the calls (fs1), and the BEA8 high part is evaluated before the first call (`lui s0` in the delay slot).
  No `bea` pointer and no `if (p->unk0CC || k)` trick are needed. Direct `D_8010BEA8[idx][...]` indexing.
- Prototype is now `(FalconState *, f32)`; the caller passes `*(f32 *)arg2` (playerFalconUpdate still matches).
Left: `tmp = state->one * 5.625f` gets `one` in $f2 and the constant in $f0 (target the reverse; the result is
$f2 in both). Tried: `5.625f * one`, `tmp = 5.625f; tmp *= one` (registers right, but the constant load then
comes before the `one` load: score 2 with an `f32 one` local, kept out because it is no better), a separate
variable for the clamp. The same $f0/$f2 swap is the last difference in playerNabooStarfighterUpdateFlight (its `6.0f`
clamp) and in the T16 draft ("one mul operand order"), so it is probably one more construct in the shared source.
Permuter: one 900 s run in this form found nothing better (an earlier, aborted run was on the older
bea/`p->unk0CC || k` version and is in `~/permuter_runs/playerFalconUpdateFlight.old1`).

### playerFalconAimTurrets: NEW DRAFT (527) score 26

Complete. `FalconState` now has `u16 unk28[2]; Mat4x3 m[2]; Vec3f v[2]; f32 aimYaw[2], yaw[2], aimPitch[2],
pitch[2]` (same offsets; playerFalconInitTurrets still matches) so the loop's three pointer givs (s0/s2/s3 +
the 0x2C+0x30i offset in s5) come out as in the target. Loop over `u32 i < 2`: `acquireLockOnTarget(&p->posX,
target, s->unk28[i], 18, 0.89, 12.5, i + 1)` (local prototype with `void *`/`f32 *` for player_awing's local structs),
`mat3x4Multiply(object + 0x28, s->m[i], m)`, inverse, transform, aim yaw/pitch from two normalizes, then two
inlined angle steps; after the loop four `buildFalconSubmodelMatrix` calls (static inline; quat before rotation,
Slot1/Slot0 chosen by a constant argument). `p` lives in its stack home (all s-regs are used), as in the target.
The step is a separate `static inline stepFalconAngle` (playerFalconStepTurretAngle is defined later in the file
and its ternary shape gives one shared multiply; the target has `arg0 += arg2 * 70` / `* -70` in separate arms).
Left (the only difference, in both inlined steps): with the nested if/else the target's jump2 cross-jump merges
the first arm's `+70` copy into the else arm's copy (`bc1f` to it, `j` to the -70 copy); ours keeps both +70
copies (+2 insns each). Tried: swapping either or both arms (`!(x > 180)`), `else if`, goto layouts (these make CSE
merge the two 180.0 loads and loop.c hoist them), one combined `?:`/`||` condition (same), ternaries inside the
arms. Not permuted.

### Declarations added

`acquireLockOnTarget`, `mat3x3InverseInto`, `transformVec3ByMat34`, `normalize_vector`, `acosfApprox`,
`translateMat34`, `applyScaleToMat3x4`, `rotateMat34X/1`, `rotateMat34ByQuat` (local prototypes,
types as in `main/math_vec_trig.h`/`main/192E0.h`), `gPlayerCraftMatrices` (0x2A0-stride view), `updatePlayerCraftPhysics`,
`setCameraFollowDistances`.

## Depth pass (2026-11-30)

### playerFalconUpdateFlight: MATCHED (248)
The 5.625 clamp is `thr = state->one; tmp = 5.625f; tmp *= thr;` (reusing the existing `thr` and `tmp` locals).
Mechanism (from the `-dS`/`-dl`/`-dg` dumps): sched1 boosts a ready insn whose destination pseudo is set exactly
once, so with `tmp = state->one * 5.625f` both loads are boosted, stay in source order, the constant has the
shorter life and local-alloc gives it `$f0`. With both values in multi-set variables neither is boosted, the
`one` load stays first, and the product shares the constant's register (`$f2`). The player_t16 worker found the same
for the T16 6.0 clamp (coordinator lead), arrived after this match. Tried on the way: `5.625f * one`, a fresh
`one` local (block-local, or also set in the 3.0 block), `k`/`thr` holding 5.625 (score 2: registers right, load
order wrong), ternary/inline clamp forms.

### playerFalconAimTurrets: draft, score 26 -> 14
Root cause of the angle-step difference, from the `-dg`/`-dJ` dumps: jump2 cross-jumps each arm's `j wrap` first
against the code that falls into the wrap label. With the arms followed directly by the wrap code, the -70 arm (A)
matches the last arm (D) completely, but the +70 arms then match only D's final `add.s` (1 insn is enough for the
fall-through case), so both keep their own multiply. In the target the +70 arms merged with each other instead,
which needs the fall-through match to fail: the code right before the wrap must not end in that `add.s`.
`stepFalconAngle` is now `if (|d| > 0.35) { arms } else { arg0 = arg1; goto end; } wrap; end: return arg0;`: the
else block sits between the arms and the wrap, the last arm ends in a jump, and both pairs merge as in the target.
The yaw step now matches completely. Left (pitch step only): the target's wrap ends `bc1tl end; sub.s; j end+4;
swc1 (delay)` where ours falls through into the store. The original layout (else after the wrap) produces exactly
that end, so the target seems to have the else after the wrap for this step, but then the arms do not merge.
Tried: wrap after the if (15), returns in the arms/else (30-53), else-first, an explicit `else goto end` / `goto end`
after the wrap, two different helpers for yaw and pitch (18), ternary forms (the fold distributes `arg2 * (c ? k1 :
k2)` into the arms, 32). Permuter: one 900 s run on the old form (nothing below base), one on this form (nothing).
Note: the ternary `playerFalconStepTurretAngle` at the end of the file is probably the out-of-line copy of the
same helper; making it a non-static inline (deferred output) changes its codegen (23) and puts
`rodata_pad_0BAFF0` before its literals, so it stays a separate function.

Both files are `OBJECT MATCH`; the draft compiles when enabled (14). Nothing needed outside the file.

## Depth pass (2026-11-30, wave 4)

### playerFalconAimTurrets: UNCHANGED, score 14
- Read the jump2 dumps (`-dgJ`). With the else block after the wrap (the layout the target's pitch step has:
  wrap, `j end`, else, end), the -70 arm A cross-jumps fully with the arm D that falls into the wrap label, and
  the two +70 arms B and C each match only D's final `add.s` (a one-insn fall-through match is accepted), so each
  keeps its own `mul.s`. The target pitch step has B and C merged with each other, so in the target the code
  falling into the wrap label must not have ended in that `add.s` at jump2 time; no source form found for that.
- Tried a separate helper for the pitch step only (yaw keeps the current one): wrap inside the if with else after
  (18), inverted inner tests (31), inverted outer test (33), else first (22), goto skip/end layout (18), else-
  between with inverted inner tests (23), the arms in an inline returning the value (47), shared arms through
  gotos (133). No permuter run (no structural improvement).
- Note: the draft still has `(f32 (*)[3])((u8 *)p->object + 0x28)` (byte offset into the object); the same form is
  in matched code in player_craft_physics/player_vwing/npc_at_st. The proper fix is the type of `inner_player_struct.object` (it points
  to something with a 4x3 matrix at 0x28, not a `struct object_entry`).

## Depth pass (2026-12-03)

### playerFalconAimTurrets: MATCHED (527)
- The fix is the step's shape, taken from the build-check fork's `PF_STEP` macro: each arm assigns a temporary
  (`s = arg2 * -70.0f;` / `s = arg2 * 70.0f;`) and one shared `arg0 += s;` follows the arms, before the wrap. The
  else (`arg0 = arg1;`) goes after the wrap in plain if/else form, with no `goto`. One `stepFalconAngle` is used for
  both yaw and pitch. The whole file is `OBJECT MATCH`, and the four-arm structure with the `j end+4; swc1` end of the
  pitch step comes out on the first compile.
- Why it works (read from the `.greg`/`.jump2` dumps): with `arg0 += k * c` written in each arm, every arm ends in
  the same `add.s`. jump2 first checks each `j wrap` against the code that falls into the wrap label, and a one-insn
  match is enough there. So the +70 arms each merged only the final `add.s` of the -70 fall-through arm and kept
  their own `mul.s`. With the shared add, the arms end in multiplies. These differ by constant register (`$f30`
  hoisted 70 against the reloaded -70), so the fall-through check fails, and the arms pair up through the
  jumps-to-the-same-label check: +70 with +70, -70 with -70. The older "else between arms and wrap" workaround got
  the pairs right but moved the else block, so the pitch step's tail was wrong.
- Ruled out on the way: a two-arm form with a conditional-expression test
  (`if (a < b ? !(d > 180) : a - b > 180)`). It is 133 instructions off: the loop gets smaller, loop.c hoists 180.0
  into `$f30`, and 70.0 loses its register.
- Not permuted. Nothing needed outside the file.

## Data and bss

Defined: gFalconCraftAnimList (zeros), gFalconBlasterAttachNames char *[2], gFalconShotScale, D_mission_overlay_801099AC (pad word). The data block sits where the old INCLUDE_RODATA lines were: the strings must come after the earlier functions' rodata. No aliases. INCLUDE_RODATA removed: strFalconBlasterAttachCD, strFalconBlasterAttachAB. Strings in the craft anim table are literals now; their INCLUDE_RODATA lines are gone. check_func.py prints a .data first-difference PROBLEM and 'symbol str...: other objects reference it' because the target relocation names the string symbol while ours names .rodata+offset (tool gap, not a code difference). Checked by hand: rodata size and bytes match, and every string reloc offset equals the original symbol's offset in build/ref.
