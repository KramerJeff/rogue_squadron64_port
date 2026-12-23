# src/mission_overlay/npc_at_st.c (AT-ST NPC + player AT-ST)

Final state: `OBJECT MATCH` under the default compiler (gcc 2.8.1 -O2, Makefile default). No override needed.
`--try-compilers` on updatePlayerAtStCameraFollow: gcc281 -O2 was best; initAtStObject matched first try at the default.

## Matched (5)
- initAtStObject (63)
- tickAtStCannonFireEffect (92)
- playAtStFootstepSounds (95)
- advancePlayerAtStLocomotion (110): the else branch needs two separate temporaries for the negations
  (`t = -vel[0]; pos.x = pos.x + t; u = -vel[2]; pos.z = pos.z + u;`). `a + -b` folds to sub.s, and reusing
  one temp gives the wrong registers.
- playerAtStInit (112): store order matters for register allocation. `unkF8 = 1.4f` goes between F4 and FC, and
  `unk128 = 0.2f` goes just before `unk12C = 0.15f`. The first param is unused (the s16 comes in a1).

## Drafts (4 functions in C, plus the 16-insn one)
- updatePlayerAtStCameraFollow, score 8. The target does `mtc1 a1,$f4; swc1` for the passed-through f32 arg1,
  and `lui a1,0x3d40; move a2,a1` for the two 0.046875f args. With a (s32,s32,s32,...) prototype only the
  arg1 store differs (sw a1). With a proper f32 prototype gcc CSEs the constant into an FPR and uses a pool load.
  Enabling it also needs the D_mission_overlay_800A73B8 INCLUDE_RODATA swapped for the 1.0f literal plus a
  trailing `.word 0x8FBE0008` rodata pad. The scripted_actor_effects.c precedent uses an `__asm__(".section .rodata ...")` block.
  I tested this and the rodata then matched.
- switchAtStWalkAnim, score 11. It needs the `setAtStAnimRate` static inline (kept above the draft,
  outside the #if) so the per-case `1.0f` literals are not cross-jumped into one. The only remaining diff is
  $f4/$f6 swapped between the product t and unk54 in the three case blocks. About 20 variants tried (statement
  order, parameters, temps).
- spawnPlayerAtStCannonFire, score 14. The aim-cone struct is 0x70 bytes (frame layout depends on it). The `scale`
  local initializer {1,1,1.5} is D_mission_overlay_800A721C, so enabling the draft needs that INCLUDE_RODATA
  deleted. Remaining: the no-target path in the target is `bnez; j end` with `move a2,s0` (&buf kept in s0 from
  before the call, which looks like CSE through a skipped block); ours is a single beqz. There is also a small
  abs.s / 0.01f register-order difference. An inline-helper variant (if/return inside) got the s0 but broke other things.
- npcAtStHandleDestruction, score 38. The level check matches with
  `if (B63 != 0) { spawn: ... } else { switch (level) { case 3,6,9,13: break; default: goto spawn; } }`.
  The count is `(s16)((s16)rand() % 3) + 5`. Remaining: in the target the rand-spread intermediates
  (`((rand()&0x7F)-64.0f)/12.8f` etc.) sit in $f0 and abs.s writes $f22/$f20. Ours ties them. Plus small
  scheduling differences (loop i++, at.z load order).
- aimAtStHeadAtTarget (419), score 52. The code is effectively identical; only the stack layout differs. In
  the else-branch block every local from `from2` onward is 0x10 higher (frame 0x1C8 vs target 0x1B8). The block
  scopes reproduce the target's slot reuse for the then-branch and for m2/out, but not after that. Reordering
  declarations did not help. It may need the two branches as inline functions or a different block nesting.

All drafts compile when enabled (tested with every #if 0 switched on and those INCLUDE_ASMs removed).

## Not attempted
- playerAtStUpdate (597, jump table): skipped for time. It needs a full player-AT-ST struct (about 40 fields
  from 0x00 to 0xB0, different from AtStActor: unk44 f32, unk48/4C angles, unk74 anim ids, unkA4 saved
  buffer, unkAC u16, unkB0 s32 health). m2c output is reasonable as a start. Its jtbl_mission_overlay_800A7320
  sits in this file's rodata, so a C switch is fine.
- updatePlayerAtStBehavior (694) and npcAtStUpdate (1155, jump table): over 600 instructions.

## Local types/externs added (top of file)
- struct AtStTemplate (NPC template: 6C, A0, A8, C8..D4; per-difficulty arrays at B4.. indexed by
  gMissionDifficulty via `(i + (s32 *)tmpl)[N]`), struct AtStModel (unk18), struct AtStActor (AT-ST NPC
  actor: pos 0..8, 24 vec, 30 model, 34 tmpl, 38 obj, 50..9C motion/anim, AB phase, AC/B0 sound phase, B4 list
  node, F8/FA/FB flags), struct AtStOwner, AtStVec3, struct AtStPlayer (player AT-ST for
  locomotion/cannon), struct AtStPlayerState (D_main_bss_80137DBC = gPlayers[0].inner, fields C0..194).
- `extern u32 gGameSettings[]`, so I did not include game_settings.h (`gGameSettings[3] &= 0xFEFFFFFF`).
- initPlayerCraftMovementMode is declared locally as `(void *)`. The header version takes
  `struct inner_player_struct *`, and I did not include player.h.
- `fabsf` is used undeclared (gcc builtin), as in other mission_overlay files. It warns but emits abs.s.
- The strings D_mission_overlay_800A700C/7010 ("a"/"b") and 7060 ("atstdest") are also referenced by asm
  functions (spawnPlayerAtStCannonFire, npcAtStUpdate), so they stay INCLUDE_RODATA and are used via extern.

## Tricks worth reusing
- A `static inline` helper keeps duplicate per-case float literals from being cross-jumped (switchAtStWalkAnim).
- `li.s` float constants into GPR args work with proper f32 prototypes. The pool order is final instruction order
  (gas emits the literals).
- A trailing rodata pad after a compiler-literal float can be reproduced with a top-level `__asm__` .word block.

## Depth pass

File ends at `OBJECT MATCH` (7 matched in C). All four drafts compile when enabled (checked with every draft on at once).

### Matched
- **spawnPlayerAtStCannonFire (204)**: three changes. `fabsfAsm` for the |ang| test (fixed the abs.s/0.01f order);
  `cone.unk28 = arg0->unk72;` before `cone.unk2A = 0;`; and the no-target path written as its own call:
  `if (acquire(&cone) == 0) { dispatchCueByCategory(...buf...); } else { ...; dispatchCueByCategory(...buf...); }`
  with the sndAddEmitter/return after the if. The two identical dispatch calls are cross-jumped, which gives the
  target's `bnez; j; move a2,s0` (with &buf kept in s0). The D_mission_overlay_800A721C INCLUDE_RODATA is gone.
- **aimAtStHeadAtTarget (419)**: the then-branch vectors (axis, cr, kf, af) are 16-byte types (`AtStVec3P`,
  a vec3 padded with a w). gcc 2.8 temp-slot reuse works on the *requested* sizes: with 12-byte vectors the freed
  then-branch region is too small after the else-branch's m2/out splits, so from2 got a new slot (frame 0x1C8). With
  16-byte ones from2 reuses 0x118 and the frame is 0x1B8. Copies of those vectors use `*(AtStVec3 *)&x` so they stay
  3-word copies. Any three of the four padded also match.

### Drafts
- **updatePlayerAtStCameraFollow, score 8 (unchanged)**. Root cause found with RTL dumps (`-da`): combine merges
  `p = a1` into the stack-arg store (`sw a1,20(sp)`); the target keeps p in an FPR, which only happens when p lives
  across a block boundary. An if/else with two identical calls (cross-jumped away) produces `mtc1 a1,$f2`, but then the
  register ($f2 not $f4) and the a0/a1/a2 order differ (still score 8). Also tried: f32 prototype for the 0.046875
  args, register/local copies, struct/union params, inline wrappers, do-while, switch, non-static inline (moves the
  function to the end). The batch permuter found the same if/else trick (best 300).
- **switchAtStWalkAnim, score 11 (unchanged)**. From the lreg dump: per case, qty {l98, t} (4 refs, long life)
  loses to qty {unk54} (2 refs, short) in local-alloc priority, so unk54 takes $f4. sched1 normalises every
  statement order tried, so the lives do not change. Tried: 15 more inline/statement shapes, unkAB/unk7E/unk94 store
  placement, extra inline params, plus a second permuter run (900 s, no candidate). Two permuter passes now: do not
  permute again without a new structure.
- **npcAtStHandleDestruction, score 38 -> 7**. `fabsfAsm` fixed the whole debris loop. Left: case 1,
  `spawnStaticShadowNpc(arg0, unk54 * 1.75f, unk54 * 2.25f, 12)`: combine folds both products straight into a1/a2,
  so the mul results are reload registers; unk54 should be in $f0 and the constants in $f2. Tried temps (block and
  function scope), reordered/split products, constant locals before the switch (CSE folds them), inline helpers of
  several shapes, and one permuter run (900 s, no candidate).
- **playerAtStUpdate (597), new draft, score 9**. Everything matches except case 3's
  `setCameraFollowDistances(0, 0x3D400000, 0x3D400000, gPlayerCraftMatrices, 1.0f, *dt)`: the target loads *dt
  first and stores it (0x14) before the 1.0f (0x10, delay slot) - the same arg-order shape as
  updatePlayerAtStCameraFollow, so they probably share a cause. What mattered to get here:
  - `at` (case 5's first vec3) at function scope, the case-5 tmpl/pos and case-4 matrices block-scoped (stack layout).
  - a typed copy of arg2 per case (`f32 *dt = arg2;`, `struct AtStUpdateArgs *args = arg2;`): this is where the
    target's s0/s1/s6 copies of s5 come from (CSE uses arg2 inside the first extended block, the copy after joins).
  - case 1 uses `D_main_bss_80137DBC.` directly, with `ps = &D_main_bss_80137DBC;` re-assigned after the
    gGameSettings store (gives `lui s0; addiu s4,s0`); `pl->unkAF = (gGameSettings[3] & 0x80) >> 7;` (lbu 0xF);
    `pl->unk72 = self->unk16;` right after `pl->unk60 = 0.1f;`; and the order unkB6, unk0C, unk08, [-1] for the
    stores before loadPlayerStartPosition.
  - case 5's template stores in the order 180, -0.05, 4, -3 (the constant pool order follows reload, not source).
  - the switch uses `break` everywhere and one `return 1;` at the end; dbr produces the `j end; li v0,1` pattern.
  Tried for case 3: a local for *dt, a local for 1.0f / the 0x3D400000 / the buffer, inline helpers taking f32,
  (s32, f32) and f32 *, a function-pointer cast. One permuter run (900 s, -j 1): its best candidate only moves *dt
  into a function-scope temp, which `check_func.py` scores 12 (worse than the draft's 9).

### Local types added
`AtStModelHdr` (AtStModel.unk00), `AtStPlayerMaterial`, the full `AtStPlayer` layout (0x00-0xB0), `AtStPlayerMesh`
and the unk000/unk004/unkB6/unkB8/unkBC fields of `AtStPlayerState`, `AtStVec3P`, and above playerAtStUpdate's
INCLUDE_ASM: `AtStCraftCtx`, `AtStHeavyMechTmpl`, `AtStUpdateArgs`, view structs for gControllerBindings,
gNpcCategoryHeads and gSceneViewSlots (stride 0x144), and the prototypes it calls. The atst strings
(800A70E0/70E8/70F4/7100) stay INCLUDE_RODATA because npcAtStUpdate (asm) also uses them.

### Tricks worth reusing
- Two identical calls in if/else arms (cross-jumped later) reproduce a "jump into the middle of the call setup"
  branch and keep a cross-block value in a register (spawnPlayerAtStCannonFire).
- Stack-slot reuse between sibling blocks depends on the requested sizes of the freed temps, not their rounded
  slots: padding a few 12-byte vectors to 16 fixed a 0x10 frame difference (aimAtStHeadAtTarget).
- A pointer copy of a parameter (`T *p = arg;`) shows up as a separate s-register used only after a control-flow
  join, while uses inside the first extended block still use the parameter's register.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`D_main_bss_80137DBC` is gone from the C: every use is now `gPlayers[i].inner` with the real `struct inner_player_struct` (the local views of it are deleted), and the store that indexed before the array is `gPlayers[i].unk002`. The only differences left are relocation names (same address). `AtStPlayerState` is deleted. The `playerAtStUpdate` draft now uses `gPlayers` (score 9 -> 16, the extra being relocation names). `zmemcpy` declaration fixed.

`reloc_addrs.txt` lines needed (check_func shows a name-only DIFF until they are added):

```
rom:0xD1C90 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xD1C94 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

## Depth pass 2

### Matched
- **switchAtStWalkAnim (92)**: the per-case helper is now a plain-block macro `AT_ST_SET_ANIM_RATE(a, k)`
  (`{ f32 t_ = l98 * l9C; unk9C = k / unk54; unk98 = 1.0f / t_; }`) instead of a static inline. From the lreg dump:
  with an inline, the parameter `k` is a pseudo set at the very start of each case, so sched1 places the unk54 load
  after the `k` load, its life gets short and its local-alloc priority beats the `{l98, t}` qty (unk54 got `$f4`).
  With the literal at the use, unk54 is loaded before the mul and the qtys come out as in the target. Wrapping the
  macro in `do { } while (0)` breaks it (the three per-case `1.0f` loads get cross-jumped into one literal), so it
  must be a bare block.

### Drafts
- **updatePlayerAtStBehavior (694), new draft, score 2.** Complete; the only difference is the order of two loads
  at the top (`lwc1 $f20, stick` is scheduled before the `unk64` load instead of after it). What it took:
  - `struct AtStPlayer`: `pad18` is `f32 unk18[3]` (the frame's third row; rotated by the quat), and `unk64`,
    `unk68`, `unk6C` are `f32` (timer and the two target angles).
  - `advancePlayerAtStLocomotion` now has the signature `u8 (struct AtStPlayer *, f32 dt)`: the caller passes
    `dt` in a1 and masks the result with `andi 0xFF`. The definition still matches (dt unused).
  - Includes `main/bss_80130B10.h` (`OSContPad gPolledControllerPads[]`) and `mission_overlay/input_and_demo_playback.h`
    (`gControllerBindings[4]` ControllerSettings, `gStickNormalized[4][2]` sticks). The local
    `AtStSettingsBE18` view and `extern u16 gPolledControllerPads` are deleted; the playerAtStUpdate draft now uses
    `gControllerBindings[0].asStruct.look_around` and `gPolledControllerPads[0].button`.
    `extern u8 gPolledPad2Errno;` (controller 2 status byte, = `gPolledControllerPads[1].errno`) stays a
    separate symbol because the target relocates against that name.
  - The target has a dead `lwc1 $f2, gStickNormalized[0][0]` right after the stick load: reproduced
    with `sx = *(volatile f32 *)&gStickNormalized[pad][0];` (unused value). The variable `sx` is then
    reused as a temp in the 4C easing (`sx = arg0->unk6C; unk4C += (sx - unk4C) * dt * 3.0f;`, found by the
    permuter): that fixed the frame (no `$f24` save) and the register choices at the top.
  - The A2/A3 clamp is `if ((A2 && v > 0) || (A3 && v < 0)) v = 0; else if ...`: the shared store block is a
    join, so CSE stores `sw zero` instead of the 0.0 register.
  - `fabsfAsm` for `|unk60| > 0.05` (the target loads unk60 into `$f10` and keeps abs.s in place); plain `fabsf`
    for the stick dead-zone test.
  - The thrust multiplier is `stick * ((button & thrust) ? 5.0f : 3.0f)` (puts the `and` before the literal load).
  - Footstep sounds are written out in all 8 places; cross-jumping makes the shared tails.
  Tried for the last swap: a local for unk64, volatile reads of stick/unk64 (ordered), a row pointer, reordering the
  declarations and the if/else, `!= 0.0f` with swapped branches.
- **playerAtStUpdate, score 16 -> 11 (incl. relocation names)**. setCameraFollowDistances's real prototype is
  `(s32, f32, f32, void *, f32, f32)`: every other caller passes one f32 variable twice via `mfc1 a1; move a2,a1`.
  The local prototype is changed to that. The target's `lui a1,0x3d40; move a2,a1` for the 0.046875f constant only
  comes out of an *inlined* call (in a normal call gcc precomputes the SF constant into a pseudo, which regclass
  puts in an FPR -> pool load + mfc1; in an inline expansion the constant is substituted directly into a1). So case 3
  is now `bootScaleInl(dt)` with `static inline void bootScaleInl(f32 *dt) { setCameraFollowDistances(0, 0.046875f,
  0.046875f, gPlayerCraftMatrices, 1.0f, *dt); }`. Left: the `*dt` load is late (`$f0` instead of `$f2`), and the two
  stack stores come out 0x10 then 0x14 where the target has 0x14 before 0x10 with `move a2,a1` between them. A
  by-value `bootScaleInl(f32 dt)` gets the `$f2` load but a worse order (16). One permuter run (900 s) found
  nothing better. updatePlayerAtStCameraFollow is very likely the out-of-line copy of this same helper (it sits last in
  the file, where gcc puts deferred inline functions), but a non-static inline would be emitted after the
  fake_func_800D2C98 padding, so it cannot be expressed that way here.
- **updatePlayerAtStCameraFollow, score 8 -> 7**. The draft is now `bootScaleInl(&arg1);` (the same helper as
  playerAtStUpdate case 3): the constants come out as the target's `lui a1; move a2,a1`, and what is left is the
  param stored with `sw a1` (plus a dead spill of a1) instead of `mtc1 a1,$f4; swc1`. Calling with a literal
  0.046875f directly is worse (pool load + mfc1); the old s32 bit-pattern call needed a wrong prototype. Combine always merges the param copy into the store unless the param crosses a block
  boundary; an if/else with two identical inlined calls gives the right instruction shape (`mtc1 a1,$f2`, li.s a1,
  `s.s` order) but `$f2` instead of `$f4`. Tried also: K&R definition, union/pointer views, inline taking `f32 *`,
  identity inlines, `-fno-expensive-optimizations` (diagnostic only).
- **npcAtStHandleDestruction, score 7 (unchanged)**. The analysis: local-alloc gives the two constant pseudos (life
  1 insn) priority over unk54 (3 refs, life 4), so the constants get `$f0`. The target looks like the products were
  separate pseudos tied to their dying operand ({u54, P2} with 5 refs ties the constant's priority and wins on qty
  number), i.e. combine did not merge the mul into the a1/a2 copy. Tried: block and function-scope temps for unk54
  and for either product, an inline taking the constants as parameters, one taking unk54. Same "no combine into
  the argument register" pattern as updatePlayerAtStCameraFollow; probably one cause I could not find.

### Tricks worth reusing
- A static inline's parameter is set at the inline's entry, which lengthens or shortens other values' lives in
  local-alloc. When a per-case helper gets one register pair swapped, try it as a plain-block macro.
- An SF constant passed in a GPR argument comes out as `li.s aN` (lui) only when the call is inside an inlined
  function; in a normal call it becomes an FPR pseudo with a pool load and `mfc1`.
- A dead load in the target = a `volatile` read whose value is unused.
- Reusing an otherwise dead local as a temp for an unrelated expression changes allocation order (permuter find).

All four drafts compile together when enabled (checked: 7 / 2 / 11 / 7, no rodata PROBLEM). Disabled, the file is
`OBJECT MATCH` (8 matched in C). Nothing needed outside the file beyond the `gPlayers+4` reloc lines above.
Note: npcAtStUpdate (1155) was not attempted.

## Depth pass 3 (2026-11-29)

Assigned: updatePlayerAtStBehavior, npcAtStHandleDestruction, updatePlayerAtStCameraFollow, playerAtStUpdate.

### Matched
- **npcAtStHandleDestruction (285)**: case 1 falls through into `default` instead of repeating
  `arg0->unkFA = 3; break;` (`/* fallthrough */`). With the shared tail, combine no longer folds the two products
  into the a1/a2 copies, and local-alloc gives unk54 `$f0` and the constants `$f2` as in the target. Also matching,
  not kept: `f32 a = arg0->unk54; f32 b = a; a *= 1.75f; b *= 2.25f;` (multiply-set pseudos are not combined).

### Drafts
- **playerAtStUpdate, score 11 -> 4.** The gPlayers+4 reloc lines are in now, so only case 3 is left: `*dt` should
  be loaded first into `$f2` and stored to 0x14 before the 1.0f store to 0x10 (in the delay slot). Unscheduled
  output has the `*dt` load first; sched1 sinks it to just above its store (register-pressure rule), after the 1.0f
  store, so both share `$f0`. Tried: helpers by value (`f32 dt`), with the player index (`&gPlayerCraftMatrices[p]`),
  with the constants, the buffer or 1.0f as parameters, all six arguments as parameters, nested inlines, a local
  copy of `*dt` in the helper or the case, an if/else on the value, `return 1` instead of `break` (all 4 or 9).
  A non-static `inline updatePlayerAtStCameraFollow` called from case 3 gives the right `$f2` load but is emitted at
  the end of the file with pool constants (9 / 23). A second permuter run (900 s, ~2200 iterations) found nothing better.
- **updatePlayerAtStBehavior, score 2 (unchanged).** sched1 output (`--keep --cflags=-fno-schedule-insns2`) is
  already the final order, so this is a sched1 decision: the stick load stays at the top. Tried: unk64 into a
  temp (new or reused `k`) before the stick load, a volatile unk64 read (31), the volatile read without a variable
  (8), `do {} while (0)` after the loads (4), a row pointer (22), the reversed compare, the dead-zone test as a
  ternary or inverted if, `stick = 0` at the top, the stick read through `k`.
- **updatePlayerAtStCameraFollow, score 7 (unchanged; best seen 5).** `if (<anything>) bootScaleV(arg1); else
  bootScaleV(arg1);` with a by-value helper and a float compare (`arg1 > 0.0f`, `arg1 != 0.5f`...) gives the target
  shape except the param register (`$f2`, target `$f4`): score 5. Not kept, since the fake condition is a worse
  source than the draft. Something else must hold `$f2` across the call setup in the target. The out-of-line copy
  of a non-static inline (deferred output) gives pool loads (8-23).

Nothing needed outside the file.

## Drain pass 2 (2026-11-29)

The local `extern u32 gGameSettings[]` is gone: `gGameSettings[3]` is `gGameSettings.unlockAndSettingsFlags[0]`
from `game_settings.h`, and `D_main_bss_80130B63` reads are `gGameSettings.unk23`. Still `OBJECT MATCH`.

## Depth pass (2026-11-30)

Assigned: updatePlayerAtStBehavior, playerAtStUpdate, updatePlayerAtStCameraFollow.

### Matched
- **updatePlayerAtStBehavior (694)**. The last swap was a sched1 decision, now understood from the `-dS` dump:
  sched1 (backward list scheduler) boosts an insn to LAUNCH_PRIORITY when it becomes ready if its destination is
  live and the register is set exactly once (`birthing_insn_p`). The unk64 load and the `0.0f` were boosted, the
  stick load (`stick` is set twice, by the dead zone) was not, so it was scheduled first. Two changes give the
  target order (unk64, 0.0f, stick, sx):
  - both stick reads are volatile (`volatile f32 *row = gStickNormalized[pad]; stick = row[1];` and the
    existing `sx = *(volatile f32 *)&...[pad][0]`). Two volatile reads depend on each other in the scheduler, so
    the sx read can only be scheduled after the stick read. The pointer local keeps the target's address form
    (`addiu v0,v1,%lo; lwc1 4(v0)`); `((volatile f32 *)x[pad])[1]` and `*(volatile f32 *)&x[pad][1]` fold to `x+4`.
  - sx must be live out of the first block, so its load is boosted too: `if (sx < 0.0f) { k = sx; }` at the top of
    the unk64-nonzero arm. `k` is reassigned before any use, so flow deletes `k = sx`, and jump2 deletes the empty
    branch and compare after register allocation, leaving only the volatile load. (In the other arm the use would
    keep sx in `$f2` over the 0.1 constant.)

### Drafts
- **playerAtStUpdate, score 4 (unchanged)**. New facts: in the pointer-helper form the `*dt` load has a true
  dependence on the 0x10 (1.0f) stack store (a `mem:SF` through a pointer may alias the outgoing-argument area),
  which is why it comes after that store. A by-value helper (`bootScaleV(*dt)`) loads it first, into `$f2`, but
  sched keeps the stack stores in argument order (0x10, 0x14) where the target has 0x14, `move a2`, 0x10 (score 9).
  In this big function the a0-a3 sets are not boosted (the hard regs are set many times); in updatePlayerAtStCameraFollow
  they are, which is why that function gets the right store order with the same helper. Not permuted again.
- **updatePlayerAtStCameraFollow, score 7 -> 6**: the draft is now `bootScaleV(arg1)` (by-value helper, defined next to
  `bootScaleInl`). Store order and the `lui a1; move a2,a1` are right; left: arg1 stored with `sw a1` instead of
  `mtc1 a1,$f4` at entry + `swc1`, and `sw ra` lands late.

Both drafts compile when enabled (checked together: 4 / 6, no rodata PROBLEM). File: `OBJECT MATCH`, 10 matched.

### Tricks worth reusing
- sched1 boosts insns whose destination is set exactly once. A load that should come *after* other loads
  feeding the same compare: make its variable set once (or the others set more than once); to make it come *before*,
  the reverse. Two `volatile` reads keep their source order relative to each other.
- A dead value kept live only until jump2 (`if (x < 0) k = x;` with `k` overwritten later) changes sched1 and
  register allocation, then disappears from the output.

## Depth pass (2026-11-30): giant npcAtStUpdate

**npcAtStUpdate (1155 insns per check_func, 1192 in the queue; one jump table) MATCHED.** File: `OBJECT MATCH`,
11 functions in C; only playerAtStUpdate (draft, score 4), updatePlayerAtStCameraFollow (draft, score 6) and the
fake_func padding stay `INCLUDE_ASM`. Both drafts still compile when enabled and keep their scores (checked together).
No permuter run.

Score history (check_func): first compiling draft 100 (1158 insns) -> 43 (1155) -> 21 -> 6 -> MATCH, in seven check
runs. Timings (wall clock): briefs, sibling reports and C, the `.s` and m2c about 30 minutes; whole handler written in
one go with typed structs about 20 minutes (compiled first time after one header clash); 100 -> match about 25
minutes.

### Structs (local to the file)
- `struct AtStActor` now has its whole layout: `union AtStFrame frame` at 0 (`Mat4x3` / `struct Struct3f row[4]`;
  rows are position, forward, up, velocity; the old `unk00`/`unk04`/`unk24` fields are now `frame.m[0][0]`,
  `frame.m[0][1]`, `frame.m[3]`, and npcAtStHandleDestruction's `*(AtStVec3 *)arg0` is `arg0->frame.row[0]`), mesh 0x30,
  tmpl 0x34, object 0x38, head/chin part nodes 0x3C/0x40 (`struct AtStHmtNode`, matrix at 0x1C) and their materials
  0x44/0x48 (`struct AtStPlayerMaterial *`), path 0x4C (`struct CraftNpcCtx *`, local copy as in the siblings),
  radius/scale 0x50/0x54, head yaw/pitch 0x58/0x5C, flash timer/amount 0x64/0x68 (0x68 is `f32` now; initAtStObject
  still matches), slot ids `u16` 0x70-0x7A (0x7A = spawnInheritedNpcVariantA result), anim index `s16` 0x7E (0 walk,
  1 start, 2 stop), setType1ActorParams arguments 0xA0-0xAA, pending phase 0xAB, out-of-range counter `u8` 0xF9, state
  0xFA (0 start, 1 alive, 2 destroyed, 3 remove).
- `struct AtStTemplate` is the full dat item (pos/rot/scale 0x10/0x1C/0x28, `u16 unk34[]`, health 0x6C, `struct
  UnkObjectiveArgs objective` 0x70, out-of-range flag 0x88, name offset 0x8C, 0x90-0x9C, detail level 0xA0, 0xA4, 0xA8,
  0xAC/0xB0 for updateActorTargetSelection). Health is read as `*(gMissionDifficulty + &tmpl->unk6C)` (index-first
  gives `addu (idx, base)`); with the objective at 0x70 this can only be a one-element "array", so the index is
  probably always 0 for this template. Open question, not resolved.
- `struct AtStModel` gained `f32 *unk04` (LOD distances; `gAtStLodDistances` is now `f32[]`, +8 = `[2]`) and
  `Mat4x3 unk28`; `AtStModelHdr` gained `unk44`. `AtStParent` (= GtParent), `AtStDrawMsg`, `AtStHitMsg`, `AtStSetMsg`
  as in the siblings. `extern struct AtStModel *gPrimaryViewCamera` (the camera mesh; it is
  `gSceneViewSlots[0].unk004`, but the target relocates against this name).

### What decided the match
- **An inline for the head line-of-sight test.** Message 3 saves the frame, turns rows 1/2 by the head angles, calls
  validateActorTargetLOS and restores the frame. As `static inline s32 atStHeadHasLos(ctx)` (locals `union AtStFrame
  saved; Mat4x3 m;`) its 0x60 chunk is freed, and message 4's block-local matrices are carved out of it (sp+0x38 and
  0x68); the three message-4 vectors then get new slots at 0x98/0xA8/0xB8. Message 4 must declare the matrices before
  the vectors (vectors first: score 14). Written as a plain block in case 3 instead: score 38 (+2 insns, `&m` CSE'd into
  s0). Same rule as world_devastator: block locals are carved from freed inline chunks, inline addresses are not CSE'd.
- **One variable for two matrices.** Message 4's camera matrix pointer (`gPrimaryViewCamera->unk28`) and the head/chin
  part matrix are the same `f32 (*m)[3]`: the target keeps the camera pointer in s3, which only happens when it shares
  the pseudo with the part matrix that lives across calls.
- **`mesh` reused (the npc_water_craft rule).** `ctx->unk30 = instantiateHobObjectByName(...); mesh = ctx->unk30; mesh->unk04 = ...` and
  `mesh = ctx->unk30;` again before submitMeshInstanceIfVisible in message 4: the store then goes from v0 with the copy
  in a0. With `mesh` used only in message 1 (or no variable), the store was from v1 (score 6 -> 0).
- **`f32 size = 0.15f;` in the hit-spark branch** (message 5): one literal loaded into an FPR and `mfc1`'d into a1/a2
  of both calls. A literal at each call (or a static inline taking the size) is passed as `li.s` (lui/ori); the local
  at the top of case 5 is loaded one block too early.
- `step = dt * 4.0f;` before `if (unk64 < 1.0f)` (the target multiplies before the branch, as in npc_water_craft's loop).
- Message 1: `ctx->unk50 = ...` before the four zero stores, and `unkFB = 0; unkAB = 0;` after the `unkB0` store
  (scheduling); case 1 of the anim switch is `unk94 -= 1.0f; unkAB = 3;`; set kind 1 stores `unkA0` before `unkAB`.
- `isMeshSphereVisible` is called with the full return register (no `andi`): the same `#define ..._hdr` around
  `main/mesh_objects.h` plus a local `s32` prototype as in npc_at_pt.c.
- Adding `common_variables.h` (for `gCinematicActive`) brings `levels.h`, whose `enum Level gCurrentLevel` is
  unsigned in this compiler; npcAtStHandleDestruction's switch needs `(s32)gCurrentLevel` to keep its `slti` (the old
  local `extern s32 gCurrentLevel` is gone).
- Everything else came out right from the sibling idioms: `case 0: ctx->unkFA = 1;` falling into case 1, an explicit
  `case 2: break;` and case 3 `destroyNpcSlotByIndex; return 1;` (decision tree ==1, <2, ==2, ==3); the out-of-range tail
  `unk88 == 0 || isNpcWithinActiveReferenceRange(..) != 0` (u8 counter, `sltiu`); the template/parent init with
  `tmpl = arg2; parent = arg2;`, `ctx->unk34 = arg2;` and the integer-add name pointer; the `== 1 ? :` slot tables; two
  separate initActorRenderDescriptorIfUninit calls in teardown (template: `unkA8 != 0`, parent: health < 1); the
  objective call through a block-local `t`; the chained `m[3][0] = m[3][1] = m[3][2] = 0.0f`; `fabsfAsm` for the
  random anim start time; the head/chin part code copied from the playerAtStUpdate draft's case 4.

### Rodata
The handler's own strings ("imp_stuff/atst_start", "imp_stuff/atst_stop"), the jump table and all 28 floats come from
the compiler. "-" (`D_mission_overlay_800A70DC`), "atst", "atst_hed", "atst_chn" and "imp_stuff/atst_walk" stay
`INCLUDE_RODATA` with externs: playerAtStUpdate (asm) references the last four by symbol, and "-" (used only here)
must stay ahead of them. In the original all five were simply npcAtStUpdate's literals (use order = rodata order), so
once playerAtStUpdate matches they can all become literals and the five INCLUDE_RODATA lines go.

### Declarations (for the orchestrator)
- `spawnInheritedNpcVariantA` has no header prototype; its definition (main/npc_slots.c) is `u16 (s16, s32)`, but the
  caller loads `self->unk16` with `lhu` and passes a vector address, so the local prototype here is `u16 (u16, f32 *)`.
- `raycastTerrain` has no header prototype (the local one matches main/terrain_sampling.c).
- The local `mat3x4Multiply` prototype is now the header's `(Mat4x3, Mat4x3, Mat4x3)` (192E0.h still cannot be included
  because of this file's older `transformVec3ByMat34` prototype); the playerAtStUpdate draft only warns.
- Added includes: object_context_pool.h, dat_file_loading.h, dat_event_triggers.h, song_slots_cues.h, dat_npc_setup.h, slot_action_dispatch.h, common_variables.h.

### For the NPC handler family
- New: when a block's stack slots are shared with a *later* case, look for an inline in the *earlier* case (the
  freed chunk), and check the declaration order of the later block's locals (largest-first carving).
- New: a float literal passed to two calls in sibling branches through one FPR register = a local variable assigned
  in the block just before the branch.
- Address registers: blocks whose stack addresses the target CSEs into saved registers (`addiu s1,sp,0x38` once) are
  plain block locals; blocks with an `addiu aN,sp,N` per call are inline locals.

## Seeded permuter pass (2026-12-01)

`updatePlayerAtStCameraFollow`: the permuter reached 0 only by reading two uninitialised locals (`if (new_var3)`,
`new_var4 = new_var2`). That is undefined behaviour, so it was **rejected** and the draft is unchanged. Seven legal
forms of the same idea (local copy of `arg1`, same-arm `if` on `arg0`, empty `if`, `do { } while (0)` around the
copy or the call, self-assignment of `arg1`) all stay one instruction short (15 of 16).

## Depth pass 3 (2026-12-03)

Assigned: playerAtStUpdate (draft 4), updatePlayerAtStCameraFollow (draft 6). Neither moved; both drafts are unchanged
apart from a longer note on playerAtStUpdate. File: `OBJECT MATCH`, 11 in C.

Worked from the RTL dumps (cpp, then `cc1n64 -O2 -G0 -mips3 -mhard-float -dsLtjflgcSR`; the dumps have CRLF line
ends, strip them before matching `;; Function` headers).

### playerAtStUpdate (case 3), score 4
- What the target needs from sched1 (backward list scheduler; ties: priority, then "class" relative to the last
  scheduled insn, independent > anti/output > true dependence, then later luid): S10 (the 1.0f store to 0x10) chosen at
  T-3, `move a2,a1` at T-4, S14 (the *dt store to 0x14) at T-5, and the 1.0f load placed *before* S14 so `*dt` cannot
  share `$f0`. In every source form the two stores are emitted 0x10 then 0x14 (store_one_arg order), have equal
  priority and class, so S14 wins on luid; and the 1.0f load is a "birthing" insn (pseudo set once) and is pulled to
  just above S10 as soon as S10 is scheduled.
- `do { call } while (0)` *inside a by-value static inline* (`bootScaleV(*dt)`): the loop notes survive integration and
  make the first insn of the loop body (the `lui a3` of the buffer address) a full barrier. That gives the target store
  order (S14, move a2, jal, S10) with the load first, but pins `lui a3` before `move a0` and the 1.0f load still comes
  after S14 (shared `$f0`): score 7. The same do-while written in the case itself, or around the inline call, leaves no
  barrier (9).
- Score-4 forms are all the same output: pointer helper, or the call written directly with `*dt` in place (with or
  without the `union { f32 f; u32 i; }` 0.046875 trick from player_vwing, with or without a struct-typed read of `*dt`): the
  load depends on the 0x10 store (may-alias, a struct-typed load does not break it).
- Also tried (9-18): `f32 one = 1.0f` set before the updatePlayerAtStBehavior call (rematerialised, 4), set after it
  (lives in `$f2`, 12), a function-scope `k` shared with case 4 (`$f20`, 14-18), `f32 v = *dt` locals inside/outside
  a do-while, nested do-whiles, inline taking `(one, dt)`.

### updatePlayerAtStCameraFollow, score 6
- The arg1 store is `sw a1` because combine folds the `pseudo <- a1` parameter copy into the stack store; it can only
  refuse when the pseudo has a second use, crosses a block, or a1 is set between the copy and the store
  (`use_crosses_set_p`), and the stack stores are always emitted before the register arguments. The target keeps the
  copy in `$f4`, i.e. two other FPRs (`$f0` and `$f2`) are live over it, which no tried source produces.
- Tried in a standalone test file (same output as in the file): if/else with an int condition (`mtc1 a1,$f0`), union
  0.046875, `register` param, `void *` arg0, local copies with dead tests, `f32 one`, do-while in or around the inline,
  `&arg1` / local `&dt` pointer inlines (address-taken local keeps `mtc1` but adds a stack home), deferred non-static
  inline copies (same code as a normal function, and they are emitted after `fake_func_800D2C98`).
- Both targets share the same schedule shape (value first, then lui a3 / a0 / 1.0f / lui a1, addiu a3, swc1 0x14,
  move a2, jal, swc1 0x10 in the slot), so they very likely share one cause in the original source; it is not an
  inline-vs-call or operand-order difference.

Nothing needed outside the file.

## Depth pass 4 (2026-12-03)

Assigned: playerAtStUpdate (draft 4), updatePlayerAtStCameraFollow (draft 6). **Both MATCHED**; the file is complete
(13 functions in C, only `fake_func_800D2C98` padding left). `OBJECT MATCH`. No permuter.

### What decided both: a dead clamp from the build-check fork
- **playerAtStUpdate (597)**: the fork's case 3 has a dead block
  `f32 d = *dt; { f32 x = ps->unkE8; if (x < d) x = d; } call(..., 1.0f, d);` (`unkE8` = `unk0CC[7]`, the field the
  speed clamp in player_awing/player_ywing updates). gcc deletes it (flow drops `x = d`, jump2 deletes the empty branch and,
  through `delete_computation`, the compare and the `x` load). But at allocation time `d` crosses a block boundary, so
  it is loaded first into its own FPR (`$f2`) and stored to 0x14 before the 1.0f store: matched on the first compile
  with the existing by-value `bootScaleV(d)` helper. Every earlier pass had attacked this through sched1; the cause was
  the block boundary.
- **updatePlayerAtStCameraFollow (16)**: the same idea. The fork pinned `arg1` with `register asm("$f4")`; the legal form
  is a dead clamp before `bootScaleV(arg1)`. With `f32 x` it gives the target shape (`mtc1 a1` at entry, `swc1`) but
  `$f2` (score 2): global-alloc only sees `x` in `$f0`. With **`f64 x = gPlayers[0].inner.unk0CC[7]; if (x < arg1)
  x = arg1;`** the double compare holds `$f0-$f3` (x and the converted arg1) and arg1 lands in `$f4`: MATCH.
  `if (x < arg1 * 2.0f)` (f32) and `if (x < 0.5)` also give `$f4`; the f64 form is the closest to playerAtStUpdate's.
  A scratch harness (`~/rs64_work/depth_0CFB20/gen.sh`, a 10-line file per variant) answered each variant in a second.
  The rodata pad after the 1.0f is a `.word 0x8FBE0008` `__asm__` block at the end of the file.

### Rodata cleanup
With every function in C, all `INCLUDE_RODATA` lines are gone: "a", "b", "atstdest", "-", "atst", "atst_hed",
"atst_chn", "imp_stuff/atst_walk" are literals, the death-debris colour is `{ { 0x9C, 0x52, 0x10, 0xFF } }`, and the
unused `bootScaleInl` helper and `extern f32 D_mission_overlay_800A73B8` are deleted. No other file references these
symbols. Still `OBJECT MATCH`.

### Tricks worth reusing
- A target that keeps a parameter or a loaded value in its own FPR across a call setup (`mtc1 aN` at entry, or a load
  scheduled first) where yours folds it into the store: look for a dead compare in the fork. It keeps the value live
  across a block for allocation and then vanishes. The compare's operands also occupy registers at allocation: a
  `double` compare takes two FPR pairs, which moves the kept value up to `$f4`.

Nothing needed outside the file.

## Phase 4 trick cleanup, 2026-12-06

- `updatePlayerAtStBehavior`: the `volatile f32 *row` and the volatile sx read are **gone**; plain
  `stick = gStickNormalized[pad][1]; sx = gStickNormalized[pad][0];` matches (either order).
  The owner-approved dead `if (sx < 0.0f) k = sx;` alone keeps the (dead) sx load: flow keeps the load while the
  branch exists, and jump2 deletes the branch later.
- Final: `13 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.

## Vec3f cleanup, 2026-12-06

local axis in the aim-cue function became f32 axis[3] (AtStVec3 is struct Struct3f from a shared header, so only the local was retyped); 1 region warning fixed. All functions still match.

## B11 fix, 2026-12-07

AtStVec3U (union of f32 v[3] and AtStVec3 s) for locals in npcAtStHandleDestruction and the playerAtStUpdate death branch; spawnOrientedNpc gets (struct UnkVec3 *)pos.v; computeTurnVectorTowardTarget gets (struct Struct3f *)axis; atStHeadHasLos passes m, not m[0], as the matrix. Object still matches.

## Data and bss

Defined in C: gAtStLodDistances, gAtStForwardAxis, gAtStShotScale, gAtStWalkStepTimes/Sounds, gAtStStartStepTimes/Sounds, gAtStStopStepTimes/Sounds, gAtStCameraDefs (u32[90], was extern u8[]), and the pad D_mission_overlay_8010A844 (u32[3]). No INCLUDE_RODATA removed, no aliases. check_func: OBJECT MATCH.

## Naming wave 9

AtStActor `unkA0`-`unkAA` are the saved setType1ActorParams arguments (waitTime, waitCountMin, waitCountIdx,
waitBooleanIdx, waitBooleanValue). `AtStHeavyMechTmpl` fields follow heavyMechSubEffectNpcHandler.
