# mission_overlay/player_t16

## Port from build-check

Matched `playerT16Init` (141), `playerT16Update` (266), `playerT16FireBlaster` (62).

- `playerT16Update` needs a second local copy of `arg2` (`spawnArgs`); without it: score 47, three instructions short. Their duplicate `return 1` in case 5 was not needed.
- Local types: `T16Player`, `T16Cell`, `T16SlotArgs`. `playerT16Init` still uses raw offsets into the player slot.
- The `INCLUDE_RODATA` for `D_mission_overlay_800A60C8` is gone (the literal 0.2f is emitted); its padding word is `const u32 rodata_pad_0BD840`.
- `strT16BlasterAttach` ("a_b") stays `INCLUDE_RODATA` + `extern` because `playerT16UpdateWeapons` (still asm) uses it.
- Not tried: `playerT16UpdateFlight` (tier C: register pins in their version) and `playerT16UpdateWeapons` (tier B).

## Legitimacy fixes

`D_main_bss_80137DBC` is gone from the C: every use is now `gPlayers[i].inner` with the real `struct inner_player_struct` (the local views of it are deleted), and the store that indexed before the array is `gPlayers[i].unk002`. The only differences left are relocation names (same address). `playerT16Init` writes the f32 fields as floats instead of through `s32 *`.

`reloc_addrs.txt` lines needed (check_func shows a name-only DIFF until they are added):

```
rom:0xBD860 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBD864 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBE1E8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBE1EC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBE34C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBE350 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBE3B8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBE3BC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBE440 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBE444 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBE488 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBE48C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBE594 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBE598 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

## Second pass

- `playerT16UpdateWeapons` (183) matched. It is the Falcon `playerFalconUpdateWeapons` shape (player_falcon) with the `playerT16FireBlaster` body inlined; locals must be declared `tex`, `args`, `out`, `p`, `q` to get the target stack layout. It takes `f32 dt` and the caller passes `*(f32 *)arg2`; it needs `mission_overlay/player_xwing.h` for the `f32` prototype of `updateSecondaryWeaponFireState`.
- `playerT16UpdateFlight` stays asm with a draft (score 121). It is the simple form of player_xwing's `playerXwingUpdateFlight` (same unresolved issue): the target keeps a dead `0.375f` in `$fs1` (zeroed on the braking path) and reloads it at the end. gcc drops the dead stores, so the frame is 8 bytes small and the constants/registers differ. Local `T16State {s32 idx; f32 f4;}`.

## Third pass (playerT16UpdateFlight)

Draft improved 121 -> 28 (same 248 instructions, frame matches). Tricks: never-false `if (p->unk0CC || fs1)` keeps the dead 0.375f alive; `bea = gButtonHoldTime` assigned early (a saved register for the BEA8 base); no `btn` temporaries; second speed test written un-negated. Left: saved-register numbering (target BE18=s3 BEA8=s0, ours swapped), dt `mtc1` position / idx reg (a2 vs a1), one `mul.s` operand order. For a matching build the function needs prototype `(T16State *, f32)` and the call `*(f32 *)arg2`.

## Depth pass (2026-11-30)

### playerT16UpdateFlight: MATCHED (248)

Rewritten in the shape of `playerFalconUpdateFlight` (player_falcon): the `bea` pointer and the never-false
`if (p->unk0CC || fs1)` trick are gone. Two constructs do the work:
- `thr = D_8010BEA8[idx][countTrailingZeros16(...)]; if (k < thr) k = thr;` after the speed line (`k` = the dead
  0.375/0.0 value). Flow deletes `k = thr` and jump2 the empty branch after allocation; until then it splits the
  block, which gives the target's saved-register numbering (BE18 base in s3, BEA8 `lui s0` in the call's delay slot).
- The 6.0 clamp is `one = e->f4; tmp = 6.0f; tmp *= one;` with `one` also set in the 3.0 block
  (`one = e->f4; tmp = one * 3.0f;`). This fixed the last `$f0`/`$f2` swap (score 3 -> 0). Why it works, from the
  `-da` dumps and gcc 2.8.1's `sched.c`/`local-alloc.c`: sched1's `adjust_priority` boosts a ready insn that
  "births" a register (sets a pseudo with `REG_N_SETS == 1`) to the maximum priority, and in the backward list
  scheduler that places it nearer its use. With `tmp = e->f4 * 6.0f` both loads are births and stay in source order,
  so 6.0 is the shorter-lived pseudo and local-alloc gives it `$f0`. With 6.0 in the multi-set `tmp` and the load
  in the multi-set `one`, neither is boosted, the load stays first, 6.0 lives longer and gets `$f2`. The Falcon
  worker's `tmp = 5.625f; tmp *= one` got the registers right but the load order wrong because `one` was set once.
- Prototype is now `playerT16UpdateFlight(T16State *, f32)`; `playerT16Update` calls it with
  `((T16State *)state, *(f32 *)arg2)` and still matches. `T16State` moved out of the draft to file scope.

The same 6.0 trick should finish `playerFalconUpdateFlight` (player_falcon, its 5.625 clamp) and
`playerNabooStarfighterUpdateFlight` (player_naboo_starfighter, its 6.0 clamp), both score 3 with exactly this difference.

## Data and bss

Defined: gT16CraftAnimEntries[4], gT16CraftAnimList, gT16ShotScale, D_mission_overlay_80109A54[3] (pad words). No aliases. strT16BlasterAttach keeps its INCLUDE_RODATA; strT16Glwa and strT16Trl removed. Strings in the craft anim table are literals now; their INCLUDE_RODATA lines are gone. check_func.py prints a .data first-difference PROBLEM and 'symbol str...: other objects reference it' because the target relocation names the string symbol while ours names .rodata+offset (tool gap, not a code difference). Checked by hand: rodata size and bytes match, and every string reloc offset equals the original symbol's offset in build/ref.
