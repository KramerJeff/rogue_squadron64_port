# mission_overlay/player_tie_interceptor

## Port from build-check

Matched `playerTieInterceptorInit` (143) and `playerTieInterceptorUpdate` (266). The file had no C before this.

- Both follow the T16 versions in `mission_overlay/player_t16.c` (same raw-offset init, same handler shape) with the TIE values from the fork. Both matched on the first compile.
- `playerTieInterceptorUpdate` keeps the second local copy of `arg2` (`spawnArgs`).
- Local types: `TiePlayer`, `TieCell`.
- `INCLUDE_RODATA` for `D_mission_overlay_800A5FD4` is gone (the 2.0f literal is emitted); its two padding words are `const u32 rodata_pad_0BC930[2]`.
- Not tried: `playerTieInterceptorUpdateFlight` (tier C), `playerTieInterceptorFireBlaster` and `playerTieInterceptorUpdateWeapons` (tier B).

## Legitimacy fixes

`D_main_bss_80137DBC` is gone from the C: every use is now `gPlayers[i].inner` with the real `struct inner_player_struct` (the local views of it are deleted), and the store that indexed before the array is `gPlayers[i].unk002`. The only differences left are relocation names (same address). `playerTieInterceptorInit` writes the f32 fields as floats (`0.0f`) instead of through `s32 *`.

`reloc_addrs.txt` lines needed (check_func shows a name-only DIFF until they are added):

```
rom:0xBC950 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBC954 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBD4C8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBD4CC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBD62C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBD630 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBD698 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBD69C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBD720 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBD724 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBD768 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBD76C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

## Tier B/C pass

Matched: `playerTieInterceptorFireBlaster` (154) and `playerTieInterceptorUpdateWeapons` (198). They follow the X-wing
versions in `mission_overlay/player_xwing.c` (`playerXwingFireBlaster`, `playerXwingUpdateWeapons`), with TIE values: the
Orientation function has no wing/`b19` handling, fire modes 1/2 add no sound, and `findLockOnTarget` uses range 8.0f.
`playerTieInterceptorUpdateWeapons` takes `f32 dt` (it arrives in `a1`), so `playerTieInterceptorUpdate` now calls it
with `*arg2`; the `Transform` call keeps the `s32` prototype while it is in asm.

Matching tricks in `playerTieInterceptorFireBlaster`:
- `u32 sd = side;` and use `sd`: a copy of the argument swaps which saved register holds `e` and `side`.
- `computeAttachPointTransform` is written out in both arms of `if (sd & 2)` (`"c_d"` / `"a_b"`); with a `name` variable
  or a `?:` the string address goes through `v0` instead of straight into `a1`.

`playerTieInterceptorUpdateFlight` stays asm with a draft (see the `NON_MATCHING` comment in the file). It is the
A-wing `playerAwingUpdateFlight` shape with TIE constants (0.225 steps, limits 2.25/3.375/4.5 times `e->f4`, the
`countTrailingZeros16` call whose result is dropped, and the final `setCameraFollowDistances(idx, 0.375f, 0.375f,
...)`). What blocks it: the target loads `0.375f` into a callee-saved float register at the top of the
`flags & 1` block and writes `0.0f` into it on the brake path, but never reads it; the same register is reloaded
with a second `0.375f` literal for the call. A local `k` assigned there is deleted by gcc as dead, which leaves the
frame 16 bytes small and shifts every later register. The same thing is open in `player_xwing.c`
(`playerXwingUpdateFlight`).

### Transform draft update (score 39)

The permuter found how to keep the dead float local: a never-false test that uses it, `if (p->unk0CC || k)` (`unk0CC`
is an array, so the test is always true and `k` is never read). With it the frame is the right size (72 bytes, 3
float registers) and the draft is 201 instructions. Also from the permuter: the first brake test reads
`gPolledControllerPads[e->idx].button` directly instead of through `btn`. What still differs: `e`, `p` and the
`gControllerBindings` base sit in s3/s2/s1 (target s2/s1/s3), the `gButtonHoldTime` base is loaded
before the first `countTrailingZeros16` call instead of in its delay slot, and the `0.45f` mul operands come out
swapped. A second pointer to the player struct (`new_var` in the permuter output) improved its score but needs an
uninitialised read as written; initialising it at the top made the output larger.

## Depth pass (2026-11-30)

### playerTieInterceptorUpdateFlight: MATCHED (201)

The matched `playerT16UpdateFlight` (player_t16, same day) with TIE constants and without the animation-slot block matched
on the first compile: `thr` max after the speed line (replaces the `if (p->unk0CC || k)` trick), and the 4.5 clamp
as `one = e->f4; tmp = 4.5f; tmp *= one;` with `one` also set in the 3.375 block. See the player_t16 report for why.
Prototype is now `playerTieInterceptorUpdateFlight(TieState *, f32)`; `playerTieInterceptorUpdate` calls it with
`((TieState *)state, *(f32 *)arg2)` and still matches. `TieState` moved to file scope.

## Data and bss

Defined: gTieInterceptorShotScale, gTieInterceptorCraftAnimList (zeros), gTieInterceptorCockpitBlasterOffsets f32[12], D_mission_overlay_801099F4[3] (non-zero pad words). No aliases, no strings. check_func: OBJECT MATCH.
