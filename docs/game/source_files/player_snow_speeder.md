# mission_overlay/player_snow_speeder (snow speeder)

Compiler: default (SN gcc 2.8.1 -O2), no override needed. `check_func.py` follows the Makefile.

## Matched
- `playerSnowSpeederFireBlasters` (289): MATCH. Needed an inlined helper `turnShotTowardLockTarget` (static inline,
  called twice: the hoisted `addiu s0,sp,0x34` per call is the tell) and a pointer local `pv = &sp28.r0.x` assigned
  after the first `accumulateVectorInObjectFrame`, then used for every later use of the matrix in that arm
  (that gives the `4(s1)`/`8(s1)` loads and `move a2,s1`). A real third parameter `f32` exists (passed in `a2`, unused
  by the callee): the caller does `lw a2,0x164(s2)`.
- Name-only diffs (see "reloc_addrs lines" below): `playerSnowSpeederInit` (215), `playerSnowSpeederUpdateWeapons` (386),
  `playerSnowSpeederUpdate` (366). Every instruction equals the target; the only differing lines are
  `D_main_bss_80137DBC` (target) vs `gPlayers+0x4` (mine). Same situation as `player_t16`.

## Not attempted
- `playerSnowSpeederUpdateFlight` (1415): over the breadth limit, left as asm.

## Notes per function
- `playerSnowSpeederInit`: stores into `gGameSettings` through the header struct:
  `gGameSettings.cheatCodeFlags[0] & 0x40` and `((u32 *)&gGameSettings + arg1)[3] &= 0xFEFFFFFF` (the second needs a
  `u32 *gs = arg1 + (u32 *)&gGameSettings; gs[3] &= ...` local; `gGameSettings[arg1 + 3]` folds the index differently).
  The last of the four `unk2D ? 2x : x` float selects is a separate local (`v2`), the others share `v` (target keeps the
  last one in `$fs5`).
- `playerSnowSpeederUpdateWeapons`: goto-heavy state machine kept as the target lays it out (labels `L_B04`, `L_B10`, ...);
  every attempt at pure structured C changed the layout. The `if (btn) { if (!held) {...} } else { held = 0 }` shape is
  what gives the branch-likely `beqzl ... sb zero,0x11C`. `findLockOnTarget` result: `u16 lock; u32 lo = lock;`
  with `if (lo != 0xFFFF) st->unk10C = lock; else st->unk10C = lo;` reproduces the two different store registers.
  `findNearestNpcWithinRange` result is used as `(st->unkF0 = f(...)) == 0xFFFF` (andi after the sh).
  `rand()` after `st->unk2D = 0` (the store sits in the delay slot of the jal).
- `playerSnowSpeederUpdate`: two switches. The `gCableCamActive` path has its own small switch (cases 2, 3, 4, 9) and
  its case 2 jumps into the table switch's case 2 after `stopPlayerRumblePattern` (`goto L_destroy`). The main switch
  is written after `if (arg1 != 2 && (gMissionFlags & 4)) return 1;` (an `else if` makes gcc CSE the
  `andi`). Case 4 of the table switch needs a copy of `arg2` (`a4 = arg2`), like `spawnArgs` in case 1. In case 1 the
  global store `gSnowSpeederState = state` has to come after the `p = &gPlayers[(s32)arg2[0]]` line.
  `arg2[0]` is passed straight on as `f32` (a `lw` into the argument register) to the two callees.
  Local `union { f32 xf[12]; u16 args[2]; }` shares the stack slot at `sp+0x18`.
- Rodata: `D_mission_overlay_800A53D4` (2.0f) is now emitted by `playerSnowSpeederUpdate`, so its `INCLUDE_RODATA` is gone;
  the two alignment words that followed it (`0x03C0E821`, `0x8FBF001C`) are emitted at the end of the file with the
  approved `__asm__(".section .rodata ...")` form. `strSnowSpeederCableAttach` stays `INCLUDE_RODATA` (a string used
  by two functions in C: declared `extern char[]`). `"ab"` (800A5348) is a real literal now.

## Local types and prototypes added
`struct SnowSpeederState` (the 0x120-byte state at `self->unk04`: player index, `unk2C..2F`, `Mat4x3 unk30`, `unkF0`,
`unkF4`, `unkF8`, `unkFC[3]`, `unk108[2]`, `unk10A`, `unk10C`, `unk110[3]`, `unk11C`; the material pointers/ints at 0x0C-0x28),
`EffectV3`, `EffectM43`, `EffectSceneSlot`, `EffectSlotEvent`, `fabsfAsm` (approved helper), and local prototypes for
`findMeshInstanceNodeByName`, `findNearestNpcWithinRange`, `playSpeechClipOncePerChange`, `fireTowCable`,
`startPlayerRumblePattern`, `updateTowCable`, `countTowCableLaps`,
`getTowCableAttachId`, `instantiateHobObjectByName`, `handlePlayerCraftHit`, `updatePlayerHudFrame`,
`attached3DSoundEmitterNpcHandler`, `attachedMeshOverlayNpcHandler`, `dropTowCableOnAtAtFall`,
`playerSnowSpeederUpdateFlight`, `accumulateVectorInObjectFrame`. The state struct is the same object that the
older `UnkVehicleSlotState` view (used by `releaseSnowSpeederTowCable`) describes.

## Header fixes wanted
- `include/main/mesh_objects.h`, `computeAttachPointTransform(struct MeshInstance *, u8 *, s32, f32 *, Mat4x3, s32)`:
  callers here pass a Vec3/Mat4x3 buffer for the 4th argument and a `NULL`/Mat4x3 for the 5th; works with casts.
- Several prototypes used here only exist locally in `.c` files (`findNearestNpcWithinRange` in npc_at_at,
  `playSpeechClipOncePerChange` in player_craft_physics, `fireTowCable` / `countTowCableLaps` /
  `getTowCableAttachId` in tow_cable, `startPlayerRumblePattern` in player_craft_physics). Adding them to the owning headers
  would let this file drop its local copies.
- `playerSnowSpeederFireBlasters` takes a third `f32` argument (unused); no header declares it.

## reloc_addrs lines needed (for the three name-only DIFFs)
```
rom:0xAB704 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xAB708 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xAD3C8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xAD3E0 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADA30 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADA34 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADA6C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADA70 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADAC0 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADAC4 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADB74 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADB78 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADCDC reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADCE0 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADD48 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADD4C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADDFC reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADE00 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xADE44 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xADE48 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```
(`playerSnowSpeederUpdateFlight` also has one at `rom:0xABA1C` / `0xABA20`, only needed once it is in C.)
Until these lines are in, `check_func.py` reports DIFF score 2 / 2 / 16 for Init / tickCinematic / Update (all lines
are `D_main_bss_80137DBC` vs `gPlayers+0x4`, checked with a grep for any other differing line) and `OBJECT DIFFERS`.

## Depth pass (2026-11-30): playerSnowSpeederUpdateFlight (1367)

**Draft, score 2** (same instruction count; the only difference is that sched1 puts `lui a1,0x3d40` one slot
before `lw v0,0(s2)` at the start of the final call block, where the target has them the other way round). The
function stays `INCLUDE_ASM` with the draft under it; the file ends in `OBJECT MATCH`. Written from scratch in
this tree's types; the build-check fork's C was only used as a map (it relied on `__asm__` aliases, register
`asm` variables and an empty `asm volatile` to fake the dead loads at the end).

What the function does: the snow speeder's per-frame flap/speed update. Brakes2/brakes3 (left/right) open the
lower flaps over 0.5 s and slow the craft to `min + (max - min) / 3`, both brakes give `min`, thrust gives the
boost speed; the speed limits are halved while the tow cable is attached (`unk2D`). The upper flaps follow the
stick roll (`gStickNormalized[i][0]`) through `1 - cos(x * pi/2)` when look-around is not held. Then
the usual accel/decel step on `unk0CC[7..10]`, `updatePlayerCraftPhysics`, `setCameraFollowDistances`.

Score history: 89 (first compile, two instructions short) -> 61 -> 47 -> 7 -> 5 -> 3 -> 2. Permuter: two runs
(the first could not compile the base: its printer misreads `sizeof(struct x) + 0x180`; write the size
multiplication last or parenthesised).

### What decided it
- **Struct fields**: `SnowSpeederState` 0x0C-0x18 are now `u8 *` materials (their 4x3 matrix at +0x1C) and
  0x1C-0x28 `struct meshdef0 *` nodes (the init passes `(s32 *)&st->unk1C` to `findMeshInstanceNodeByName`, whose
  definition declares `s32 *`). `unk04`/`unk08` are the flap timers.
- **Flap inline** `poseSpeederFlap(obj, node, angle)`: the same node transform as player_awing's `poseAwingNode` but with
  `rotateMat34X` before the quaternion. Called with a literal `0.0f` it gives `move a1,zero`; the one
  call right after `cosf` in the positive-roll arm gets the 0.0 pseudo of the `rot < 0.0f` test from cse
  (`mfc1 a1,$fs2`), as in the target.
- **Speed macros** `SPEEDER_MAX/MIN/BOOST(st)` = `st->unk2D == 0 ? a : b`: fold distributes `x < (c ? a : b)` into
  per-arm compares, exactly the target's duplicated `c.lt.s` blocks; as values they load the else constant first.
  `min + (max - min) / 3.0f` written with the macros gives the target's literal order and jump threading.
- **Both roll arms** are `rot = 1.0f - cosf(+-rot * 1.5707964f); pose(..., rot * 45.0f)`; computing `* 45` in a
  separate statement puts the `lw` of the material after the 1.0 load.
- **gPlayers addressing** (worth 40 points): the target reads the target player's flags as
  `(gPlayers+4) + i*0x2A0` with the symbol register *first* in the `addu`, and its matrix column as
  `((gPlayers+0x254) + i*0x2A0)[0/3/6]`, the +0x250 derived from the gPlayers+4 register (`addiu a1,a1,0x250`).
  `gPlayers[i].inner.x`, `&gPlayers[i].inner` inlines and pointer views all give the mult first and fold the field
  offset into the sum. What matched is integer address arithmetic from player 0's field:
  `SPEEDER_PLAYER_ADDR(i) = (s32)&gPlayers[0].inner + i * sizeof(struct player_struct)` (flags read as
  `*(u16 *)(ADDR + 0x180)`) and `SPEEDER_PLAYER_MTX(i)` the same from `&gPlayers[0].inner.unk250`. Reading the flags
  through a `struct inner_player_struct *` cast of the same address instead of `+ 0x180` swaps the `addu`
  operands back.
- **`0.046875f` as `lui a1` + `move a2,a1`**: literals at the call give an FPR pseudo (`lwc1`/`mfc1`) and an extra
  rodata word; an inline `setSpeederFollowCamera(st, k, scale, dt)` called with the literal substitutes it (npc_ground_troops trick).
- **Dead clamp at the end**: after `updatePlayerCraftPhysics` the target loads boost, min and `unk0CC[7]` into
  $f2/$f4/$f6 and never uses them, and reloads `unk2D` for the scale ternary. That is
  `t0 = BOOST; t1 = MIN; t2 = unk0CC[7]; if (t0 < t2) t2 = t0; else if (t2 < t1) t2 = t1;` with t2 unused: flow
  deletes the moves, jump2 deletes the branches and compares after allocation (delete_computation stops at the
  ternary labels, so the loads stay), and the labels make cse reload `unk2D`. A single compare (`(cur-lo)/(hi-lo)`,
  `cur - lo < hi - lo`) deletes the `unk0CC[7]` load too; identical-arm calls lose the reload.
- **Registers of the dead loads** ($f2/$f4/$f6, never $f0): the three temps are shared with the speed step. The
  original used one float temp for the speed in the accel step and the decel in the decel step, a second for the
  accel and the boost, a third for the speed in the decel step and the clamp:
  `t1 = unk0CC[7]; t0 = unk0CC[9]; if (t0 < spd - t1) ... = t1 + t0;` then
  `t2 = unk0CC[7]; t1 = unk0CC[10]; if (spd - t2 < -t1) ... = t2 - t1;`. The target's register choices in those
  two steps (E8 in $f4 then $f6, F0 in $f2, F4 in $f4) were the tell; the permuter pointed at it by reusing a
  variable for `unk0CC[10]`.

### Still different (score 2) and what was ruled out
`lui a1` (the substituted constant) is scheduled before the `lw v0,0(s2)` of `&gPlayerCraftMatrices[idx]`. sched1
is backward here: the index load gets the "birth" priority 0x7f000001 and the constant set into the hard reg
does not, and the set is blocked one cycle by the `move a2,a1`. Tried without effect: the matrix pointer as a
local or an inline parameter computed before the call, scale as a variable or inline parameter in every order,
`k` as a variable (gives an FPR and `mfc1`, score 7), the call outside an inline (FPR again). Probably the
original set a1 from a pseudo born in the call block (an SF pseudo allocated to a1), which this compiler's
regclass will not do for an SF variable.

### For the orchestrator
Nothing outside the file. The draft needs no rodata change: enabled, the function emits its own 40 literals in
place of the `.s` file's (check_func reports no rodata problem at score 2).

## Depth pass (2026-12-03): playerSnowSpeederUpdateFlight MATCHED (1367)

The score-2 draft (`lui a1,0x3d40` of the substituted `k` scheduled before the `lw v0,0(s2)` index load) is matched
and enabled; the file ends in `OBJECT MATCH`.

How it was found, from the `-dS` dump of the final block: sched1 runs backward. The index load sets a pseudo that is
set once and live, so `adjust_priority` / `birthing_insn_p` raise it to the maximum priority (0x7f000001); the
`lui a1` (a hard-register set) keeps priority 1. Both become ready in the same cycle (the stores to sp+16/20 block
the memory unit for both), and the birth wins, which puts the load last, i.e. after the `lui` in the output. With
equal priorities `rank_for_schedule` would pick the `lui` first (it is independent of the last scheduled store,
class 3, while the load has an anti dependence, class 2), which is the target order.

Fix: make the index load's destination a pseudo with two sets, so it is not a birth. One `s32 i` holds the tow flag
for the scale ternary and then the player index, which the inline now takes as a parameter:
```c
i = st->unk2D;
scale = i ? 0.75f : 1.0f;
i = st->playerIndex;
setSpeederFollowCamera(st, i, 0.046875f, scale, dt);   /* &gPlayerCraftMatrices[idx], a0 still st->playerIndex */
```
Both sets live in v0 in the target, so global allocation gives the shared pseudo v0. A second set made inside the
same expression (`off = st->playerIndex; off *= 0x2A0;`) does not work: combine folds the second move away and the
pseudo is back to one set.

## Vec3f cleanup, 2026-12-06

Retyped `EffectV3` as `{ f32 v[3]; }`; `turnShotTowardLockTarget` and `playerSnowSpeederFireBlasters` use `.v`. OBJECT MATCH.

## Data and bss

Defined (address order): gSnowSpeederShotScale f32[3], gSnowSpeederCraftAnimList (struct CraftAnimList, zeros), gSnowSpeederCockpitBlasterOffsets f32[6], D_mission_overlay_8010966C (non-zero pad word 0x244301A4); bss gSnowSpeederState (pointer). Local CraftAnimEntry/CraftAnimList structs added (the header only forward-declares CraftAnimList). Both extern lines for gSnowSpeederState removed. No aliases. strSnowSpeederCableAttach keeps its INCLUDE_RODATA (used by functions). check_func: OBJECT MATCH.
