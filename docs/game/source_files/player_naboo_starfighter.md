# mission_overlay/player_naboo_starfighter (Naboo starfighter)

Compiler: default (gcc 2.8.1 -O2), same as the sibling craft files. `--try-compilers` was not needed.

## Matched except for relocation names

`playerNabooStarfighterInit` (147), `playerNabooStarfighterUpdateWeapons` (202) and `playerNabooStarfighterUpdate` (267)
are instruction-for-instruction identical to the target. `check_func.py` reports `DIFF score=2` (Init, Blink) and
`score=10` (Update) only because the target relocations are still named `D_main_bss_80137DBC` where the C says
`gPlayers+0x4` (same address). Same situation as player_falcon. These `reloc_addrs.txt` lines fix it (after a re-split):

```
rom:0xBE670 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBE674 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBF0E8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBF0EC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBF488 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBF48C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBF5F0 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBF5F4 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBF65C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBF660 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBF6E4 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBF6E8 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBF72C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBF730 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

(If `playerNabooStarfighterFireBlaster` is ever enabled, also `rom:0xBEE8C` HI16 / `rom:0xBEE90` LO16, same symbol and addend.)
Until these are added the file ends `OBJECT DIFFERS` with only those name diffs; section sizes and rodata match.

## Notes per function

- `playerNabooStarfighterInit`: modelled on `playerTieInterceptorInit` in player_tie_interceptor. The `unk0CC[11] = 1.6f` store has to
  sit right after `unk0CC[12] = 3.0f`; earlier or later placements swap `$f10`/`$f12` (scores 9 to 30).
  `gButtonHoldTime` is declared locally (`f32 [4][0x10]`, as in input_and_demo_playback.h) with a local
  `gControllerBindings`. State layout: `[0]` player index, `+4` u8 toggle, `+6` u16 lock target, `+0x14/+0x18`
  the two material out-values, `+0x1C/+0x20` the `f_trns_l` / `f_trns_r` materials.
- `playerNabooStarfighterUpdateWeapons`: same shape as `playerFalconUpdateWeapons`. Needs: `gPlayers[arg0->playerIdx].inner.fire_mode == 1`
  (reading it through `gPlayers[...]` rather than `p` is what produces the target's separate `-4` base register),
  `f32 sp28[3]` declared before `u16 out[2]` (puts out at sp+0x38), the `(button & 0xFF) & (u8)fire_secondary` mask,
  and the `if (t != 0xFFFF) lockTarget = t; else lockTarget = 0xFFFF;` tail for the lock-on result.
  Player index is `s32` (signed).
- `playerNabooStarfighterUpdate`: modelled on `playerFalconUpdate`. Needs the second copy of `arg2` (`spawnArgs`) and
  the string `"koelsch"`, floats `0.15f`/`0.25f` (`allocateCraftShadow(.., .., 8)`), `2.0f`.
  Case order in the C switch is 1, 12, 2, 3, 5, 4 as in the Falcon file. The case 2 teardown order differs from Falcon
  (rs_free and releaseMeshInstance last). The trailing `INCLUDE_RODATA(D_mission_overlay_800A61D8)` is gone (the compiler
  emits `2.0f`); the file ends with `__asm__(".section .rodata\n.word 0x93C20012 ...")` for the padding word that was
  in that `.s` file, as the brief describes.
- `playerNabooStarfighterFireBlaster` (160): DRAFT, score 47. Functionally correct. The target uses 8 saved registers (tmp
  vector pointer in s0, dirA in s1 and then re-used for the quat pointer, axis in s2, dirA re-addressed as `sp+0x2C`
  in the rotate calls); mine needs a 9th and a different numbering. Tried: one struct with pads, separate locals
  (worse, 81), pointer temporaries (50), inline `arg1 & 1`. Stack layout (pos 0x20, dirA 0x2C, dirB 0x38, tmp 0x50,
  axis 0x60, quat 0x70) and rodata (`"a_b"`, 57.29577637f, 0.8f, 0.4f, 15.0f) are right in the draft.
- `playerNabooStarfighterUpdateFlight` (355, float): not attempted.

## Local declarations added (no header edits)

`NabooCamSlot`, `NabooVec`, `NabooState`, `gSceneViewSlots` (u16 at `unk4->unk4`), `gNabooStarfighterCockpitBlasterOffsets`,
`gNabooStarfighterShotScale`, `gControllerBindings`, `gButtonHoldTime`, `gNabooStarfighterCraftAnimList`,
`gGameSettingsCheatCodeFlags`, and local prototypes for `accumulateVectorInObjectFrame`, `updateSecondaryWeaponFireState`,
`fireSecondaryWeapon`, `instantiateHobObjectByName`, `findMeshInstanceNodeByName`, `countTrailingZeros16`,
`handlePlayerCraftHit`, `updatePlayerHudFrame`, the two NPC handlers, `playerNabooStarfighterInit`,
`playerNabooStarfighterUpdateFlight`.

## Header fixes wanted

None required. (`findLockOnTarget` in player_awing.h takes `void *` for its first two args, fine; `computeAttachPointTransform` in
mesh_objects.h takes `u8 *` for the name, so a string literal needs a `(u8 *)` cast.)

## Depth pass 2 (2026-11-29)

### playerNabooStarfighterFireBlaster: MATCHED (160)

Rewritten like playerTieInterceptorFireBlaster (player_tie_interceptor): separate locals `Mat4x3 m; f32 dir[3], axis[3], quat[4]`
(sp+0x20/0x50/0x60/0x70) instead of one padded struct. Two things fixed the registers:
- The `0.8f`/`0.4f` choice is one `quatFromAxisAngleSafe(quat, axis, ang * k)` call per arm
  (`if (... != 3) { call(.., ang * 0.4f) } else { call(.., ang * 0.8f) }`); jump2 cross-jumps the identical call
  tails into one. With a `scale` variable and one call, CSE follows the branch and keeps the `dir`/`m[1]`/`quat`
  addresses in saved registers across it (the old draft's 9th saved register); with the two arms CSE stops at the
  join, but `axis`, computed before the branch, is still reused. The rodata order (0.8 before 0.4) needs the `!= 3`
  arm first.
- The `"a_b"` string goes through a local (`u8 *name = "a_b"`), which puts its `lui` in v0 instead of a1.
The same branch trick should fix playerXwingFireBlaster in mission_overlay/player_xwing (its draft note says "does not
carry the &dir/&fwd address across the k branch").

### playerNabooStarfighterUpdateFlight: NEW DRAFT (355) score 3

The craft-speed half is the same as playerFalconUpdateFlight (player_falcon; see that report): the second
`countTrailingZeros16` is `tmp = D_8010BEA8[idx][ctz(...)]; if (k < tmp) k = tmp;`, which jump2 deletes after
flow has used it (this gives the BE18 `lui v0`/`addiu s1` split, the BEA8 `lui s0` before the call and the dead
`k = 0.375f/0.0f` loads). The submodel half is a `static inline buildNabooSubmodelMatrix(mat, node, angle)` over
`struct meshdef0` (flags 0x4C, pivot `somevector0`, scale `somevector1`, quat `somequat0`, pos `somevector2`)
called for `(arg0[7], arg0[5], D_8010BDD8[p->unk0B8][0] * 45)` and `(arg0[8], arg0[6], ... * -45)`.
Left: the `6.0f` clamp constant is in $f0, target $f2 (same as the 5.625 clamp in the Falcon file). Tried: a `tmp`
variable for 6.0 and/or 3.0, `speed > 6.0f`, ternary/MIN forms, a later dead `k` test, a `btn` local. One 900 s
permuter run (score 15 on its scale) found nothing.
The `bea` pointer and `if (p->unk0CC || k)` dead-value trick used in the sibling drafts are not needed.

## Depth pass (2026-11-30)

### playerNabooStarfighterUpdateFlight: MATCHED (355)
The `6.0f` clamp needed `$f2`. That happens when 3.0 and 6.0 live in the same pseudo (`tmp`), whose 3.0 life
overlaps the `unk0CC[7]` load in `$f0`, so global alloc gives it `$f2`. But `p->unk0CC[7] < (tmp = 3.0f)` alone
(score 2) puts the 3.0 load before the `unk0CC[7]` load: `tmp` is set more than once, so sched1 does not boost it,
and the set-once `unk0CC[7]` temp is boosted and ends up later. The permuter (one 900 s run, score 0 after ~800
iterations) found the fix: a separate set-once local, `lim = 3.0f;` before the condition and `p->unk0CC[7] < (tmp = lim)`.
local-alloc's `update_equiv_regs` moves the constant load next to its single use (after sched1), which gives the
target order. Any placement of `lim = 3.0f` works (function top, before the `if`, as an initialiser); kept just
before the `if`. The clamps are `if (tmp < speed) speed = tmp;` with `tmp = 6.0f` before the second.

The coordinator's lead from player_t16 (set-once vs multi-set registers and sched1's boost) is the same mechanism;
this function was already matched when it arrived.

File: `OBJECT MATCH`, 5 matched in C. Nothing needed outside the file.

## Data and bss

Defined: gNabooStarfighterShotScale, gNabooStarfighterCraftAnimEntries[4], gNabooStarfighterCraftAnimList, gNabooStarfighterCockpitBlasterOffsets NabooVec[2] (typedef moved to the top), D_mission_overlay_80109ACC (pad word). No aliases. INCLUDE_RODATA removed: strNabooStarfighterGlwa, strNabooStarfighterTrl. Strings in the craft anim table are literals now; their INCLUDE_RODATA lines are gone. check_func.py prints a .data first-difference PROBLEM and 'symbol str...: other objects reference it' because the target relocation names the string symbol while ours names .rodata+offset (tool gap, not a code difference). Checked by hand: rodata size and bytes match, and every string reloc offset equals the original symbol's offset in build/ref.
