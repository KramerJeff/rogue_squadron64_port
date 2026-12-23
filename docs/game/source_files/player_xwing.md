# mission_overlay/player_xwing

## Port from build-check

Matched `playerXwingUpdateWeapons` (312) and `playerXwingUpdate` (266).

- `playerXwingUpdate` has the same shape as the matched `playerT16Update` in `player_t16.c` (including the second copy of `arg2` for the init call), and was written from that.
- `playerXwingUpdateWeapons`:
  - The target forms `gPlayers` as `D_main_bss_80137DBC - 4` from the same address register. Using the `gPlayers` symbol gives a different relocation (score 22-26). The local `players = D_main_bss_80137DBC[0] - 4` points before the declared array: strictly out of bounds in C, though it is the real start of `gPlayers`.
  - The last block keeps a branch whose two arms store the same halfword to `e->h1A`. Removing it makes the function 7-8 instructions short.
  - The 5th argument of `updateSecondaryWeaponFireState` must be prototyped `u8` (gives the two `lbu` loads).
- Local types: `XwState`, `XwPlayer`, `XwCell`.
- Not attempted: `playerXwingInit` and `playerXwingFireBlaster` (tier B), `playerXwingUpdateFlight` (tier C).

## Legitimacy fixes

- `playerXwingUpdateWeapons`: no more `D_main_bss_80137DBC[0] - 4`. It uses `gPlayers` and the real
  `struct inner_player_struct` (no `XwPlayer` view in this function). Only two relocation names differ from the
  target (check_func score 2, all 312 instructions the same). It needs these `reloc_addrs.txt` entries:
  ROM 0xB5B94 `MIPS_HI16` and ROM 0xB5B98 `MIPS_LO16`, symbol `gPlayers`, addend 4 (0x80137DB8 + 4 = 0x80137DBC).
- `p = &gPlayers[i].inner;` must come before `players = gPlayers;` so gcc derives `gPlayers` as that address minus 4.
- The flag test is `(players[n].inner.unk178[2] >> 16) & 1`. It compiles to the target's `lhu` at 0x184 without a
  halfword pointer cast. `inner_player_struct` really has a u16 at 0x180; `include/player.h` could say so.
- `fire_mode` is `u32` in the header, so the `< 3` test casts to `s32` (the target uses `slti`).
- Not changed: `playerXwingUpdate` still writes `((u16 *)D_main_bss_80137DBC[i])[-1]`, which is
  `gPlayers[i].unk002`.

`playerXwingUpdateWeapons` uses the real `sndAddEmitter`, `playSpeechClipOncePerLevel` and `findLockOnTarget` prototypes; `found` is `u16`. Object match. Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`D_main_bss_80137DBC` is gone from the C: every use is now `gPlayers[i].inner` with the real `struct inner_player_struct` (the local views of it are deleted), and the store that indexed before the array is `gPlayers[i].unk002`. The only differences left are relocation names (same address).

`reloc_addrs.txt` lines needed (check_func shows a name-only DIFF until they are added):

```
rom:0xB60EC reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB60F0 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB6250 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB6254 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB62BC reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB62C0 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB6344 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB6348 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xB638C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB6390 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```

## Breadth pass (Init / FireBlaster / playerXwingUpdateFlight)

- `playerXwingInit`: matched. The `1.6f` store to `unk0CC[0xB]` has to sit after the `unk0CC[0xA] = 0.0625f` store
  (positions after `[8]`..`[0xA]` all match; earlier or later positions swap two float registers). `XwState` now
  names `wingA`/`wingB` (the two `wngrot_*` materials) and `f14`. Calls use `findMeshInstanceNodeByName` through a local
  prototype (`u8 *(void *, u8 *, s32 *)`), `countTrailingZeros16`/`buildRotationMatrixFromEulerAngles` from headers.
- `playerXwingFireBlaster`: draft, score 36 (165 instructions in the target, 164 in the draft). Same code but the
  registers rotate: the target keeps `e` in s3 and `side` in s0, and does not carry `&dir` / `&forward` across the
  `k = 0.8 / 0.4` branch (it recomputes `addiu ...,sp,80/44` before the two `rotateVec3ByQuat` calls). A scoped
  second temp array removes the carry but the frame grows (gcc 2.8 does not share the slots) -> score 53-57.
  The permuter (600 s, 2 jobs) got no better than the base. Locals: `Mat4x3 m` (pos, forward, up filled by
  `computeAttachPointTransform`), `dir`, `axis`, `quat`. Vector copies use an 12-byte struct (`lw/sw` like the target).
- `playerXwingUpdateFlight`: draft, score 193 (target 462, draft 454 instructions). Structure follows m2c and matches
  the control flow, but: the target loads `0.28125f` and `-0.09375f` into a float (`$f22`) that is dead until it is
  reassigned (a plain dead local is deleted by gcc, so the original has a different shape), keeps the
  `gControllerBindings` base in s3 and `gButtonHoldTime` in s0, and the frame is 88 bytes (draft 80).
  `(u8)idx` is read as `lbu 3(e)`, written `((u8 *)&e->idx)[3]`.
- No header, symbol or reloc fixes needed for these three.

## Third pass (playerXwingUpdateFlight, playerXwingFireBlaster)

- `playerXwingUpdateFlight` draft improved 193 -> 52. What helped: the `player_tie_interceptor` never-false test `if (p->unk0CC || fs1)` keeps the dead `0.28125f` local alive (frame becomes 88 bytes); testing `(speed - [7]) < -[0xA]` un-negated; `bea = gButtonHoldTime;` assigned right after `speed = p->unk0CC[8]` so the BEA8 base takes a saved register; no `btn` temporaries (plain `gPolledControllerPads[e->idx].button & ...`); `==3` arm first in the two 3-way sound tests; `ready = !(...)`. Left: saved-register numbering (target e=s2 p=s1 BE18=s3 BEA8=s0, ours BEA8=s3), dt move to $f24 and idx in a2, the extra `move v0,a1` on `ready`, tail fs1 order. Calling it needs a `f32` prototype (`playerXwingUpdateFlight(state, *arg2)`), which compiles the caller identically.
- `playerXwingFireBlaster`: unchanged, still score 36.

## Depth pass (2026-11-30)

### playerXwingFireBlaster: MATCHED (165)

- The 0.8/0.4 choice is one `quatFromAxisAngleSafe(quat, axis, angle * k)` call per arm, `!= 3` arm (0.4) first
  (the playerNabooStarfighterFireBlaster trick from player_naboo_starfighter): CSE no longer carries the `&dir`/`&m[1]` addresses across the
  branch. That alone took it 36 -> 4.
- The last 4 points were the prologue order of the `e`/`side` copies: the function now takes `XwState *e` directly
  instead of `void *ep` plus a local `XwFire *e = ep`.
- `XwFire` is gone. It was a second view of the same 0x28-byte state block (`rs_malloc(0x28)`) as `XwState`; the old
  `XwState.b1C[0x10]` ran past the end of the block. `XwState` now ends with `f32 target[3]` at 0x1C (the lock-on
  position `findLockOnTarget` writes; `playerXwingUpdateWeapons` passes `e->target` as before, still matches).
- Prototype `playerXwingFireBlaster(XwState *, u32, f32 *)`; the `sp28` caller passes `(f32 *)&sp28`.

### playerXwingUpdateFlight: MATCHED (462)

Rewritten with the transform-family recipe from player_t16/player_falcon plus findings of its own:
- `thr` max after the speed line (instead of the `bea` pointer and `if (p->unk0CC || fs1)`): fixes the saved
  registers (e=s2, p=s1, BE18=s3, BEA8=s0), dt in `$f24`, the frame.
- The ready flag is `areXwingSFoilsOpen`'s body inlined (`(u8)e->idx` argument gives the `lbu 3(e)`): a
  `static inline u8 weaponSlotReadyInline(u8)` copy above the function, since the real one is defined later in the
  file. Its local must be `s32 ret` (a `u8 ret` gives `andi v0,a1,0xff` instead of the target's `move v0,a1`; an
  `s32` return drops the move). The condition is `(button & thrust) && weaponSlotReadyInline(e->idx)` with a single
  else-arm (jump cross-jumping merged the two identical else bodies in the old draft).
- The zero in `if (e->f4 != 0.0f)` sits in `$f4` in the target. That is a dead `if (tmp < 0.0f) tmp = 0.0f;` after
  the 3.75 clamp: CSE (skip-blocks) reuses the compare's zero there, so the zero is a global pseudo live across the
  3.75 blocks (it avoids `$f0`/`$f2`), and jump2 deletes the empty branch after allocation. On `k` instead of `tmp`
  it also matches the zero but keeps `k = thr` alive.
- Tail: `thr = 1.0f; one = e->f4; one *= 0.5f; e->f14 = one + 1.0f; k = e->f4; k = thr - k; k *= 10.0f;`. `one` multi-set
  keeps sched1 from boosting the f14 multiply (see the birth rule in the player_t16 report); `k` loaded and computed in
  place gives the all-`$f22` chain. `scale = e->f14;` before the final call gives the target's load order there.
- Prototype `playerXwingUpdateFlight(XwState *, f32)`; `playerXwingUpdate` calls it with `((XwState *)state, *(f32 *)arg2)`.
- Needs no header, yaml or reloc change.

- The last two points (the `e->f4` reload placed before the shared `1.0f` load) came from the permuter (one 900 s
  run, -j 2): `thr = 1.0f; ... k = thr - k;`. With the 1.0 in the multi-set `thr`, sched1 no longer gives it the
  birth boost, so the reload (larger LUID) is placed next to the subtract as in the target. The sched1 trace
  (`-da`, ";; ready list" lines) shows the boost; gcc 2.8.1's `sched.c` `adjust_priority`/`birthing_insn_p`
  explain it. Each of `one`, `k` computed in place, `scale`, the `tmp` clamp and the `thr` max was re-tested
  without the others: all are needed (scores 2 to 96 without them).

Tried before the permuter found the last change (kept for reference): a set-once load `w = e->f4; k = 1.0f - w`
fixes the order but local-alloc puts `w` in `$f0`; a dead `if (one < 1.0f) k = 1.0f;` after `one *= 0.5f` fixes the
order by moving the 1.0 into an earlier block, but the f14 add then cannot tie to `one` (4; `one += 1.0f` 6; after
the store 13); `k = -k + 1.0f` adds a `neg.s`; `k = 1.0f - e->f4` loads into `$f0`; a set-once `ang = k * 10.0f`
swaps speed/k.

## Data and bss

Defined: gXwingShotScale, gXwingCraftAnimEntries[8], gXwingCraftAnimList, gXwingCockpitBlasterOffsets[12], D_mission_overlay_801097F4[3] (non-zero pad words). Local CraftAnimEntry/CraftAnimList structs. Call site now passes &gXwingCraftAnimList. No aliases. INCLUDE_RODATA removed: strXwingGlwb, Glwa, Trl4, Trl3, Trl2, Trl1. Strings in the craft anim table are literals now; their INCLUDE_RODATA lines are gone. check_func.py prints a .data first-difference PROBLEM and 'symbol str...: other objects reference it' because the target relocation names the string symbol while ours names .rodata+offset (tool gap, not a code difference). Checked by hand: rodata size and bytes match, and every string reloc offset equals the original symbol's offset in build/ref.
