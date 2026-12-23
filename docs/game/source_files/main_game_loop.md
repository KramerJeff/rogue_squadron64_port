# main/main_game_loop report

## Breadth pass (worker b12ca40)

Compiler: default (gcc 2.8.1 -O2) is right; no override needed.

### mainGameLoop (373 insns): DRAFT, score 46
Draft is under the `INCLUDE_ASM`. Structure that reproduces the target's hoisting (this took most of the effort):
- ONE real outer `for (;;)` loop (E048); the menu "loop" (E114) is a `goto menuLoop` label, NOT a loop; the mission
  loop (E304) is a real inner `for (;;)`; the level-list cinematic loop is a real `for (i...)` with `u8 i`.
  gcc 2.8 only hoists `&gMissionState`, `&gGameSettings`, `&gBootConfig.unk10`, the jump table and `gMissionStateMedalPerLevel`
  into s-registers when the loop nest is exactly that.
- The two blocks the target places between the 0x400 block and the cheat-flag test (`case0Continue`: loadOverlay(1);
  menuOverlayInit(.,3,2); continue, and `idleCycle`: clear 0x800/0x20, unk21 = 0, cycleIdleDemoId, back to the menu) are
  labels INSIDE the `if (flags & 0x400) { ... }` body, after its `goto menuLoop`. The mission switch jumps to them.
- Switch case order in source is 1, 2, 0, 3, 4/5 (case 0 falls into case 3; case 2 jumps to case 3 with `goto case3`).
- `s32 mode` (not u8) for the `unk21 == 1 ? 1 : 2` argument, otherwise the constant 1 is hoisted into a register.
- `gHighResTextureVariant = gHudHighResVariant = gGameSettings.unlockAndSettingsFlags[1] % 2;` for the first statement:
  `& 1` is narrowed to an `lhu`, `% 2` on the u32 keeps the `lw; andi`.
- `u8 *cine = gMissionStateMedalPerLevel;` assigned just before the mission loop is what makes gcc hoist the jump table and
  that address (s0 / s1).
- `(s8)--gMissionState.numLives[0] > 0` gives the `sll 24; blez/bgtz`.

What still differs:
1. Relocation: the target has literal `0xB40($s5)` / `2880` / `0xB10($fp)` (splat did not pair them). Needed lines, all
   `MIPS_LO16` addend +0x0 (the matching `lui` already has the HI16): symbol `gGameSettings` at rom
   0x3EE18 0x3EFF0 0x3F008 0x3F03C 0x3F08C 0x3F0B8 0x3F0E4 0x3F128; symbol `gMissionState` at rom
   0x3F0BC 0x3F0CC 0x3F0FC 0x3F104. (`rom:0xXXXXX reloc:MIPS_LO16 symbol:gGameSettings addend:+0x0`.)
2. Register choice for the `-0x801` mask constant (target v0, ours a3) and for the `li 1` temporaries (target a3, ours
   v0/v1); in the cinematic-loop exit block the target keeps `lw flags` after the two `sb` stores, ours schedules it above.

### Local declarations added (all inside the draft or as externs near the top)
`extern u8 gMissionFirstAttempt; extern u8 gMissionStateMedalPerLevel[];`. Header warning only: `main/game_settings_save.h` uses
`struct account_data` before declaring it (harmless, just a warning).

## Depth pass (2026-12-03)

### mainGameLoop (367 insns): MATCHED (score 35 -> 0)
File ends `OBJECT MATCH`; only the `fake_func_8003E55C` padding stays as asm. Nothing needed outside the file.

Ported the shape of the build-check fork (`~/rs64_work/build-check-fork/src/main/main_game_loop.c`) onto this tree's types;
the first compile scored 4. What the fork's shape fixed (each one confirmed by reverting it):
- `gs = &gGameSettings; ms = &gMissionState; boot = &gBootConfig.unk10;` set at the top of the outer loop and used
  for most accesses, with some accesses still through the plain globals (`gGameSettings.currentLevel`,
  `gMissionState.numLives[0]`). The mix of pointer and symbol bases is what keeps the `lw flags` after the two `sb`
  stores in the level-list exit block. `boot + 0x1C` / `boot + 0xC` byte offsets: the `&gBootConfig.unk2C` field form
  gives 13.
- `m20 = ~0x20` as a variable shared by the top-of-loop masks and the idle-cycle block, and `m800 = ~0x800` assigned
  again in the idle-cycle block (`flags & m800 & m20`): that is the v0/a3 choice for -0x801 and the `li a3,-33`
  rematerialisation (an unallocated constant pseudo reloaded into a3). Without `m800` there: 20.
- `{ s32 one = 1; gMissionState.numLives[0] = one; }` in the cheat block (`li a3,1`); the literal gives 6.
- The max-level clamp as `lv = ms->maxUnlockedLevel; if (lv < n) lv = n; ms->maxUnlockedLevel = lv;` (unconditional
  `sb` in the `loadOverlay` delay slot); the `if (...) max = ...` form is one instruction short (10).
- The case0Continue / idleCycle blocks after the `if (flags & 0x400)` body, reached by `goto checkCheat` around them
  (fork order), and the `if (lvl < 0x10) { if (...) {...} else lvl++; } goto nextOuter;` nesting in case 1.

Last difference (score 4): the target hoists the jump table address and THEN `gMissionStateMedalPerLevel` into s0/s1 in the
mission-loop preheader. A user init before the loop always lands before loop.c's hoisted invariants; the address
written inside case 1 is either folded into `a0` by cse (`cine = D; f(cine)`: the copy is merged and nothing is left
to hoist) or, as a user variable set in a conditional block, is not a movable at all (loop.c condition: a user
variable must be used only in its own basic block). The fork gets a second use in the block from
`x = y + (s32)cin; y = x;` with `y` never set, which is not allowed. Initialising the accumulator
(`s32 deadSum = 0;`) matches the same way: the two-variable cycle survives cse's `delete_trivially_dead_insns` (a
single `acc += cine` does not: a register's use in its own set is not counted), loop.c then sees `cine` used only in
its block and hoists it after the jump table (it records `deadSum` as a biv it cannot eliminate), and flow deletes
the dead cycle, so it costs no code. It is commented in the source as needed to match. No uninitialised read and no
`__asm__`; it is in the same class as the dead block-scoped computation kept in `updateBridgeHologram`
(bridge_level_select), but the orchestrator may want the owner to look at it.

Tried and not needed: the fork's `{ s32 f0 = ...; }` top statement (the draft's chained `% 2` form matches too), its
`m200` block and `t1` block (plain `&=` statements match), and `m800` in the 0x400 block (the literal matches).
No permuter.

## Owner decision (2026-12-03)

The owner rejected the `deadSum` accumulator. The function is back in `INCLUDE_ASM` with the trick-free draft beneath it
(score 9); the section above records what the trick did. A match needs a form that reads like real code.

## Depth pass wave 16 (2026-12-03)

### mainGameLoop (367 insns): DRAFT, score 9 -> 2 (code identical; relocation name only)

Trick-free form found. The cinematic argument is `gMissionState.medalPerLevel` (`gMissionStateMedalPerLevel` is
`gMissionState + 0xC`; menu_overlay/menu_screens passes the same address to `calculatePlayerRank`). The draft now writes it
as two-step address arithmetic in a block-local:

```c
u8 *medals = (u8 *)&gMissionState;
medals += 0xC;
playEndingCutscene(medals, 0);
```

Why it works (from the `.loop` dumps): in a loop with calls, `scan_loop` substitutes a pseudo that is set once and used
once in the same block straight into its use (`reg_single_usage` + `validate_replace_rtx`) and deletes the set. That is
what folded every `cine = ...; f(cine)` form into `a0` (score 9). The substitution needs `n_times_set == 1`; with two
consecutive invariant sets of the same pseudo (`consec_sets_invariant_p`) the pair is a "consec" movable instead, is
hoisted after the jump table (insn order), cse2/combine fold the `+ 0xC`, and flow deletes the dead first set. Result:
the target's `lui; addiu s1, %lo(..+0xC)` and `move a0,s1`, byte for byte. The old `deadSum` accumulator only worked
because it was a second use of `cine`.

The one difference: this tree's target `.s` names the address `gMissionStateMedalPerLevel`, so the relocation is
`gMissionStateMedalPerLevel` vs our `gMissionState+0xC` (score 2, `OBJECT DIFFERS` only on these two relocations; the linked
bytes are the same). Written with `gMissionStateMedalPerLevel - 0xC` as the base it is a full `MATCH`, which proves the rest,
but that form is not acceptable code. **Orchestrator:** add to `reloc_addrs.txt`
```
rom:0x3EEFC reloc:MIPS_HI16 symbol:gMissionState addend:+0xC
rom:0x3EF00 reloc:MIPS_LO16 symbol:gMissionState addend:+0xC
```
re-split, rebuild, check the hash, snapshot, then switch the draft on (`try_enable_drafts.py` will do it). Also removed
the now unused `extern u8 gMissionStateMedalPerLevel[];` from the file.

Forms tested (scores): `cine = D` / direct `D` / `gMissionState.medalPerLevel` / `&...medalPerLevel[0]` / set before
`loadOverlay(2)` / `(u8 *)&gMissionState + 0xC` / `(u8 *)((u32)&gMissionState + 0xC)` / inline returning the address:
all 9 (single set, folded). `struct MissionState *st = &gMissionState; f(st->medalPerLevel)`, an inline taking
`struct MissionState *`, and `f(medals + 0xC)`: 3 (hoists `&gMissionState`, then `addiu a0,s1,12`). `if (cine != NULL)`:
11. Consecutive-set forms (`p = &gMissionState; p += 0xC`, `p = &p[0xC]`, `(u8 *)&...activeUnlockFlags` plus
`sizeof(u32)`, a `u32` variant, a function-level or block-local variable): all 2. No permuter run.

## Wave 16 gate (orchestrator)

`mainGameLoop` enabled and matching after the reloc_addrs override `gMissionState addend:+0xC` at rom 0x3EEFC/0x3EF00.

## Data and bss

Defined the 0x80130B10 range above the includes, in target order, with `#include`s of `mission_state.h`, `game_settings.h`, `levels.h`, `mission_stats.h` interleaved so gcc keeps address order (the headers' externs would otherwise fix a different order). Defined: `gMissionState`, `gEndingCutsceneActive`, `gCinematicActive`, `gMenuOverlayActive`, `gGameSettings`, `gCurrentLevel`, `missionStats`, `gPolledControllerPads[4]`, `gCutsceneIsExtro` (u8), `gTerrainRenderNpcSlot` (u16), `gMissionElapsedTime`. No fillers.

## Aliases
- In `gMissionState`: `D_main_bss_80130B12` (+2), `gMissionStateResult` (+4), `gMissionStateCompletedObjectiveFlags` (+5), `gMissionStateHiddenObjectiveFlags` (+6), `D_main_bss_80130B17` (+7), `gMissionStateActiveUnlockFlags` (+8), `gMissionStateMedalPerLevel` (+0xC), `gMissionStateMaxUnlockedLevel` (+0x1F), `D_main_bss_80130B34` (+0x24), `D_main_bss_80130B35` (+0x25).
- In `gGameSettings`: `gGameSettingsVehicleId` (+1), `gGameSettingsSaveSlot` (+4), `gGameSettingsLanguage` (+6), `D_main_bss_80130B47` (+7), `gGameSettingsFlags0` (+0xC), `gGameSettingsFlags1` (+0x10), `gGameSettingsNoControllerAtBoot` (+0x16), `gGameSettingsCheatCodeFlags` (+0x18), `gGameSettingsMusicVolume` (+0x20), `gGameSettingsSoundFxVolume` (+0x21), `gGameSettingsSpeechVolume` (+0x22), `D_main_bss_80130B63` (+0x23), `D_main_bss_80130B64` (+0x24), `gGameSettingsNabooStarfighterCheatHash` (+0x28), `D_main_bss_80130B6C` (+0x2C).
- In `missionStats`: `D_main_bss_80130B86` (+0xE).
- `gPolledPad2Errno` = `gPolledControllerPads[1].errno` (+0xA).

At the Task 8 flip every other file's use of these alias names was rewritten to the field (`gGameSettings.unlockAndSettingsFlags[1]`, `gMissionState.missionResult`, `gPolledControllerPads[1].errno`, ...), the `main_game_loop.h` externs `gGameSettingsFlags0/1` and `gGameSettingsCheatCodeFlags` were deleted, and the names left the symbol files.

`check_func.py`: OBJECT MATCH.
