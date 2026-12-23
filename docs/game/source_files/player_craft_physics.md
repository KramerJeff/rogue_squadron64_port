# src/mission_overlay/player_craft_physics.c report

Final state: `20 matched in C, 9 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2, no override).

## Matched this pass (9)
playSpeechClipOncePerLevel (59), startCraftGroundWashSound (61), findNearestSceneObjectToPoint (86),
initPlayerRumblePatterns (117), startPlayerCraftDeathSpiral (142), initPlayerCraftMovementMode (148),
playRandomDamageSpeech (230), handlePlayerCraftHit (271, jump table now emitted from C),
updateCrashedCraft (239).

## Drafts (#if 0, under the INCLUDE_ASM)
- applyCraftPushVelocity, score 1. **Really a match at ROM level.** The only diff is one instruction:
  the target `.s` has `lw $v0, 0xB50($v0)` as a literal after `lui %hi(gGameSettingsFlags1)` (spimdisasm did not pair
  the %lo because the lui is in a bc1fl delay slot), while C emits a `%lo` reloc. The final bytes are identical. To fix:
  edit that line in `asm/nonmatchings/mission_overlay/player_craft_physics/applyCraftPushVelocity.s` to
  `%lo(gGameSettingsFlags1)($v0)`, or let check_func accept the difference, then enable the draft.
- loadPlayerStartPosition, score 3. Target loads `item->margin` (0x8C) twice; C CSEs the second load into mov.s.
  Reading the second one through `((f32 *)&item->rangeMin)[2]` got it from 23 down to 3.
- steerCraftBackInsideFlightBounds, score 4. Scheduling only: target leaves `abs.s` before the `dist > 0` branch, C
  puts it in the bc1f delay slot.
- updateCraftDeathSpiral, score 10. Target stores unk014 and then reloads it for the `> 0.5f` clamp (bc1tl);
  C keeps the value in a register. Routing the store through a pointer temp does force the reload, but then the
  store goes through the pointer register.
- crashPlayerCraft, score 39. **When enabling, delete the `INCLUDE_RODATA(..., D_mission_overlay_800A55C0)`
  line right above it**: the local `u8 color[4] = {0x9C,0x52,0x10,0xFF}` initializer becomes that data. Remaining diffs:
  the loop `i++` is hoisted into the first rand() delay slot, the fabsf temps get different FPRs, and the
  currentHealth=0 store is scheduled differently.
- damagePlayerCraft, score 172. Logic is complete; it uses a static inline copy of
  playSpeechClipOncePerLevel. The target crossjumps duplicated inlined tails (case 0 into case 1, case 5 into case 2)
  and so has 2 fewer 5.0f literals in .rodata; my C does not merge them. The hp/shield FPRs are also swapped.
  A macro or statement-expression version was worse (190).

## Not attempted
updateCraftGroundEffectsAndAltitudeLimits (810 insns) and updatePlayerCraftPhysics (1733): both are over the 600-instruction limit.

## Helpers / locals added in the file
- Structs: UnkPlayerFlags184 (gPlayers viewed as u16 flags at 0x184), SceneObjectEntry/SceneObjectList
  (gLevelDat as a pointer to {count, items}), RumbleTrailEntry (12-byte D_8010BBD0 entries), UnkVec3f,
  UnkPlayerMtx (gPlayerCraftMatrices, stride 0x2A0), LevelStartItem, UnkPlayerVec2A0 (gPlayerCraftAngles),
  UnkSceneSlot144/UnkSceneSlotTarget (gSceneViewSlots), UnkSlot3E0 (gCrashCameras),
  UnkSpatialSoundArg, UnkSlotEvent.
- Macros for inner_player_struct fields that the header only has as u32 arrays: INNER_VEL (0x198),
  INNER_FLAGS180 (u16 at 0x180), INNER_TIMER184 (f32 at 0x184), INNER_F18C (f32 at 0x18C).
- Static inline helpers that the original clearly inlined: scheduleSceneFormatMessageTimedInline (inlined
  with constant args in 5 functions), destroySceneNpcsAndUnlinkInline, updateCraftScaledMatrix (shared tail of
  computeOriented/updateSpline), playSpeechClipOncePerLevelInline.
- Added `#include "hmp.h"` and `#include "main/math_vec_trig.h"`, plus local prototypes. The local
  damagePlayerCraft prototype returns s32.

## Header notes
- include/dat.h `struct D_main_bss_801375D8_type` does not match how this file uses gLevelDat: here it is a
  pointer to {u32 count; entry **items}. I declared it locally.
- inner_player_struct offsets 0x180..0x1BC are typed u32 unk178[] in player.h, but they hold u16 flags at 0x180 and
  floats at 0x184, 0x18C and 0x198..0x1A0.

## Tricks that worked
- Getting a constant float (0.0125f) into a GPR as lui/ori: write two literal calls inside an inline helper
  (`if (x) f(m, A, A, A); else f(m, B, B, B);`). A float variable or a ternary always went through an FPR. The same
  inline also fixed the `move a2,zero` for a 0.0f argument elsewhere in the function.
- In a search loop, `i = 0xE; break;` after the hit stops strength reduction, so the address is recomputed with sll
  every iteration as in the target (playSpeechClipOncePerLevel).
- Reading the same field through a different pointer expression (`((f32 *)&s->a)[2]`) defeats CSE and brings back a
  load the target repeats.
- `u16 f2 = flags; global |= x; flags = (f2 & m) | y;` gives the target's interleaved load/store order.

## Depth pass

Assigned: loadPlayerStartPosition, steerCraftBackInsideFlightBounds, updateCraftDeathSpiral,
crashPlayerCraft, damagePlayerCraft. File ends at `OBJECT MATCH`.

### Matched
- **loadPlayerStartPosition** (230). The first `item->margin` read is `*(volatile f32 *)&item->margin`, the second
  a plain `item->margin` into the `margin` local. A volatile load is never recorded by CSE, so the second load
  survives, and the scheduler still hoists both loads above the stores. (Reading the second through
  `((f32 *)&item->rangeMin)[2]`, or the first through that cast, changed nothing: CSE does not look at MEM_IN_STRUCT.)
- **updateCraftDeathSpiral** (359). The ternary `unk014 += arg1 * (unk014 < 0 ? 0.5f : 0.25f)` is really
  `if (unk014 < 0) unk014 += arg1 * 0.5f; else unk014 += arg1 * 0.25f;`. The store then sits in each arm, CSE is
  flushed at the join label, and the clamp reloads unk014. jump2 crossjumps the two identical
  `mul.s/add.s/swc1` tails back into one, which is why the target looks like a ternary. A volatile read does NOT
  work here: CSE forwards the stored value into a following volatile load of the same address.

### Still drafts
- **damagePlayerCraft**, score 172 -> 2. Two source changes made jump2 crossjump the duplicated
  inlined tails exactly as in the target (text and .rodata sizes now right):
  - case 0/8 ends `goto clear;` and case 1 ends `clear: gLowHealthWarningPending = 0; return 0;`;
  - cases 2 and 5 do `if (inline(...)) goto end;` with `end: return 0;` after the `playRandomDamageSpeech`
    call. A bare `goto` (no `v0 = 0` insn before the jump) is what lets case 2's tail match case 5's.
  - `newHp = hp - (shielded ? 0.0f : arg1)` as a second variable fixed the hp FPR swap.
  Left: the incoming `mtc1 a1,$f6` is scheduled after `move s1,a0` instead of before `addiu sp`. Tried
  declaration order, statement order, an if/else for the ternary (worse, 35); one 900 s permuter run found nothing
  better than base.
- **steerCraftBackInsideFlightBounds**, score 4, unchanged in C. See the fabsf finding below: with an asm abs.s it
  matches. Plain-C tries: splitting the fabsf into its own statement (11), `0.0f < dist`, do-while(0) around the
  tilt (15), manual `if (t < 0) t = -t` (13), static inline wrappers (4, 31). One 900 s permuter run: nothing
  better than base.
- **crashPlayerCraft**, score 39 -> 36 (INCLUDE_RODATA D_800A55C0 must still be deleted when
  enabling). Writing the health store as `*(f32 *)((u8 *)arg0 + 0xC0) = 0.0f` (a non-struct MEM, so it now
  conflicts with the gGameSettingsFlags1 load in the inline and stays above it) fixed that diff. Everything left
  is fabsf scheduling: loop `i++` going into the rand() delay slot and abs.s sinking below the next literal
  load. Loop shape (do-while, i++ moved), args inlined into the call, split statements: no change.

### Finding for the orchestrator: fabsf was probably an inline-asm abs.s
The remaining diffs in steerCraftBackInsideFlightBounds and crashPlayerCraft are all explained if
the original's fabsf was a volatile inline-asm `abs.s`, exactly like the sqrtfAsm case. A volatile asm is a
scheduling barrier and reorg's stop_search_p refuses to move across it. As an experiment only (reverted, not in
the file):
`static inline f32 fabsfAsm(f32 x) { f32 r; __asm__ volatile("abs.s %0,%1" : "=f"(r) : "f"(x)); return r; }`
- steerCraftBackInsideFlightBounds: MATCH (non-volatile asm: score 6).
- crashPlayerCraft: 36 -> 17. Loop scheduling now right; what is left is FPR allocation around the
  asm (an extra $f26 save).
Several other drafts carry the same "abs.s scheduled late / i++ into rand delay slot" note: npc_at_st (score 38),
npc_water_craft (45), npc_train_car (4), npc_actor_helpers (2), main/explosion_effects (5), menu_overlay/hangar_scene (67). If the orchestrator approves a
second allowed helper (`fabsfAsm`, same shape as sqrtfAsm), those are worth retrying with it.

Approved by the repo owner on 2026-11-28. `fabsfAsm` is now defined in this file: steerCraftBackInsideFlightBounds
MATCHES with it, and the crashPlayerCraft draft uses it (score 17, confirmed with check_func.py).

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- crashPlayerCraft (411): MATCH. It was our score 17 draft, not their body. The one change, suggested
  by their version: in the first debris loop, pass `fabsfAsm(...)` straight into spawnExplosionSprite instead
  of storing it in `a` first (that removed the extra $f26 save). Draft removed, and the INCLUDE_RODATA
  D_mission_overlay_800A55C0 line deleted (the `color[4]` initializer emits it).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

`include/player.h` now types 0x178-0x1BF (`unk180` is a union of `u32 word` / `u16 flags`, plus `unk184`, `unk18C`, `unk198[3]`, `unk1BC`); the `INNER_*` cast macros and `u32 unk178[]` casts are gone. `nudgeCockpitSway` is now defined with the 3 parameters this file passes (the third is unused), declared in `mission_overlay/cockpit_model.h`. Object match.

Not changed (C before 9543262): in `handlePlayerCraftHit`, `scale` is unset if `unk0B4 > 8`. All craft ids 0-8 are listed, so valid inputs do not reach it. The target's jump-table range check skips the assignment; adding `default:` to the first case scores 1.

## Audit fixes, 2026-11-29

- **B9** `steerCraftBackInsideFlightBounds`: `pos = &arg0->posX; pos[2]` indexed past the `posX` field. The target
  keeps `arg0 + 4` in `$s2` and reads it at +0/+4/+8 (writing `arg0->posX/posY/posZ` directly reads `4/8/12($s1)`
  and loses the match, score 30), so the original declared the position as an array. Added a local view
  `struct PlayerPosView { struct object_entry *object; Vec3f pos; }` and take `pos` from it: still matches. The real
  fix is in the shared `include/player.h` (`f32 posX, posY, posZ` -> `Vec3f pos`; SN gcc 2.8.1 has no anonymous
  unions, so all ~128 `posX/Y/Z` uses in 10 files would change); not done here.
- **C5** `resetSpeechOncePerLevelFlag`: `gOnceSpeechClipPlayed[var_v1] = var_v1 = 0;` was unsequenced. The
  target writes the element at the found index (`addu v0,v1,a1; sb zero,0(v0)`). Now
  `gOnceSpeechClipPlayed[var_v1] = 0; var_v1 = 0xE; break;` (the same shape as `playSpeechClipOncePerLevel`),
  which matches. A plain `= 0; break;` or `return` lets gcc strength-reduce the loop (score 12).
- **U5** `handlePlayerCraftHit`: not a bug. `unk0B4` is the craft id: every craft init writes a constant
  (`playerXwingInit` ... `playerNabooStarfighterInit`, `playerAtStInit` = 0), all in 0-8, and the switch covers
  0-8. The target has no default (an out-of-range id would use the stale `$f20`); adding `default:` moves the
  jump-table branch target (score 1). Left as is with a comment.

## Depth pass (giants wave): updateCraftGroundEffectsAndAltitudeLimits, damagePlayerCraft

### damagePlayerCraft (514): MATCH
The score-2 draft (incoming `mtc1 a1,$f6` scheduled after `move s1,a0`) matched once the shield test became a
`static inline u8 isShieldActiveInline(arg0)` (the build-check fork's `tcInv`) used as
`newHp = arg0->currentHealth - (isShieldActiveInline(arg0) ? 0.0f : arg1);`. With the test as an inline the incoming
`mtc1 a1` lands before `addiu sp` as in the target. The rest of the earlier draft (gotos for the crossjumped tails,
`playSpeechClipOncePerLevelInline`) is unchanged.

### updateCraftGroundEffectsAndAltitudeLimits (810, no earlier draft, fork has INCLUDE_ASM): new draft, score 4
Signature from the caller in updatePlayerCraftPhysics: `(player, f32 dt, f32 *a2, f32 *a3, f32 *a4, u8 *a5, u8 *a6)`.
What decided the structure (first compile 224 -> 4):
- The first switch needs `case 0: case 1: break;` (jump table starts at 0, not 2).
- The second `switch (unk0B4) { case 3: case 4: ... default: ... }` is a real switch (signed `>4`, `<3` tests); the
  later `unk0B4 == 3 || unk0B4 == 4` is fold's `(u32)(x - 3) < 2` range check.
- The ground-normal smoothing loop: `u32 i` (biv elimination gives `sltu`), the normals read through a cast view
  `((struct PlayerNormalView *)arg0)->n[i]` (0x1A4 stays a displacement), `ground[i].normal` indexed directly (a
  `g = &ground[i]` pointer is not strength-reduced), no local copy of the view pointer (that costs a saved reg).
- `f` (the fade factor, $f22) is reused for the look-ahead scale `unk0CC[7] * dt`; `unk0CC[13] = -posY` must come
  before the second look-ahead (a store through arg0 after p[0] kills CSE of p[0] and reloads it).
- In the sinf/cosf heading block the swap is `t = tmp.z; tmp.z = -tmp.x; tmp.x = t;`.
- `57.295776f` (0x42652EE0), not `57.29578f` (0x42652EE1, used elsewhere in the file).
- spawnGatedDistanceEffectPair is called with a `lhu` first argument: local prototype with `u16` (defined `s16` in
  main/explosion_effects.c; no header declares it). gPrimaryViewCamera is a local extern (pointer to a slot whose u16 at +4 is
  compared to 3). gGroundPitchBlend/8010BC70 are f32 (the old local `extern s32` in front of
  initPlayerCraftMovementMode was removed; that function still matches with the float stores).
Left: the 0.4f default (`a`, $f20) is scheduled before the `posX`/`posZ` argument loads of sampleTerrainHeightAtWorldXz
instead of after them (0.7f is already after). sched1 picks it by "potential hazard"; tried: a/b order (5),
a/b after the memset (8), thresh before the call (64), `h` split in two statements, arguments through locals,
declaration order, an inline for the ground height, `do {} while (0)` around the call (48). One permuter run.
One 900 s permuter run (2 threads) found nothing better than base. The draft sits under the INCLUDE_ASM; its helper
structs, externs and prototypes stay outside the `#if 0` (initPlayerCraftMovementMode now uses the f32 externs).
When enabling it no INCLUDE_RODATA line has to go: the function's rodata is inside its `.s`.

Final state: 26 matched in C, 3 still asm (updateCraftGroundEffectsAndAltitudeLimits draft, updatePlayerCraftPhysics, fake_func), OBJECT MATCH.
Nothing needed outside this file.

## Depth pass (giants wave): updatePlayerCraftPhysics

### updatePlayerCraftPhysics (1733): new draft, score 1 = instructions identical, blocked on one relocation
No fork lead (INCLUDE_ASM there too). First full draft 614 (13 insns short), then 437 -> 225 -> 96 -> 64 -> 1.
The only remaining diff is the `lw $v0, 0xB50($v0)` at rom 0xB37F0: its `lui` (0xB37EC) sits in a `bc1fl` delay
slot, so spimdisasm left the `%lo` unpaired (the same problem applyCraftPushVelocity had). With the draft
enabled, `check_func.py` shows nothing else, no PROBLEM lines, and every other function still matches. To finish:
add to `reloc_addrs.txt`

    rom:0xB37EC reloc:MIPS_HI16 symbol:gGameSettingsFlags1
    rom:0xB37F0 reloc:MIPS_LO16 symbol:gGameSettingsFlags1

re-split, then enable the draft (remove the INCLUDE_ASM line and the `#if 0` / comment / `#endif`; no INCLUDE_RODATA
line has to go, the rodata and the 9-entry jump table are inside the `.s`).

Structure (the function is the player craft's per-frame flight model): shield timer decay; stick x/y with dead zones
(the y branch subtracts `unk0CC[23]`, the x dead zone, an original bug kept as is); squared response unless craft 3/4;
`decaySpeechCooldownTimer` and `regeneratePlayerCraftHealth` inlined (a `static inline` copy of the latter, which works on
currentHealth/maxHealth); dispatch on the 0x08/0x10/0x20/0x40 player flags; roll/yaw/pitch rate accumulation; the bank
angle (`-asin(side . up) * 180 / pi`, computed twice); auto-level and D_mission_overlay_801096B9 logic;
`steerCraftBackInsideFlightBounds`, `updateCraftGroundEffectsAndAltitudeLimits`, `applyCraftPushVelocity`,
`deflectCraftFromCollisions` and its crash/scrape handling (inlined isShieldActiveInline and
scheduleSceneFormatMessageTimedInline 7/4/5/6); bank auto-centering; `floatModulo` wraps; pitch limit; the 9-entry jump
table (craft 3/4 rebuild the matrix from yaw/pitch, the others multiply by an euler delta); velocity, then the shared
`updateCraftScaledMatrix` inline.

Helpers added outside the `#if 0` (unused while it is off): `struct CraftFrame` (posX..unk030 as pos/fwd/up/vel,
`arg0 + 4` is held in s6 from the prologue), local externs for gMissionDifficulty/80138838/80130B88 and prototypes for
checkDatTriggerZoneCrossings and updateCraftGroundEffectsAndAltitudeLimits, `advancePitchTowardTargetInline`, `orthogonalizeCraftAxesInline`,
`playCraftSound3DInline`.

What decided it, in order of points:
- **fabsf is fabsfAsm everywhere** (437 from 589): every `abs.s` stays where the source puts it and is recomputed
  after each branch.
- **Bank vectors are function-level arrays, their addresses in block-local pointers** (`{ f32 *pr = right, *pu = up,
  *pf = fwd; ... }` around each bank computation): 456 -> 225. The target keeps the three addresses in s0-s2 across the
  calls; caller arrays passed straight to an inline, or arrays local to an inline, give `addiu aN, sp` at every use
  (inline parameters that are frame addresses are substituted) and, as inline locals, free their slot so the scale
  matrix lands at sp+0x98 instead of sp+0xD8.
- **Frame hole**: the target frame has 0x60 unused bytes between the inlined scale matrix (sp+0xD8) and the
  address-taken pitch/yaw/roll/level/hit (sp+0x168, placed by purge_addressof after everything else). A function-level
  pad is allocated before the inline's slot, so the pad is a braced block with an unused `f32 unused[0x18]` after the
  `updateCraftScaledMatrix(arg0)` call (commented). 225 -> 97 with the rotY spill now right (sp+0x178).
- `damp = fabsfAsm(rotX) * dt; damp *= ...;` as two statements: damp then conflicts with bank, which spills rotY as in
  the target.
- The zero that the shield block compares against is a separate register copied into damp (`mtc1 zero,$f6` ...
  `mov.s $f30,$f6`): an initializer `f32 target = 0.0f;` creates that zero first, then `damp = 0.0f` is CSE'd to a copy.
- Scale block as duplicated arms `if (rotX < 0) { if (inverted) {X} } else if (!inverted) {X}` (crossjumped later):
  with a `goto` into one shared arm, the rotX<0 && !inverted path is not jump-threaded past the second `inverted` test.
- Stick blocks read `gStickNormalized[i][k]` each time (no `x` local): pseudo order gives x f2 / deadzone f4.
- Separate variables where the target has separate registers: `t = sx * k11` recomputed before `rotX -= t * k19 * k11`,
  `x` for the rotY increment, `t = -bank * k26; t *= dt;`, a ternary for the 801096B9 pitch command, chain
  `rotY = rotX = rotZ = 0.0f` (rotX copy before the rotY spill store).
- `&((struct UnkPlayerMtx *)&gPlayers[0].inner.unk250)[idx]` for the case-2 matrix (`idx*0x2A0 + (gPlayers+0x254)`).
- **The 24.0f in case 2** (64 -> 1, also fixed the 1.0f register and a 2-instruction shift): a direct call with a float
  constant in a register argument first loads it into a pseudo (calls.c precomputes "expensive" arguments). CSE then
  merged the two 24.0f of case 2 (head sound and hit sound) into one pseudo that lived in $f20 across the calls
  (`lwc1` + `mfc1 a3`). Proved by perturbing one constant (score 22). Routing all five sndAddEmitter calls through
  `static inline playCraftSound3DInline(arg0, f32 vol, f32 range, ...)` passes the constants as inline parameters;
  substituted parameters skip the precompute pseudo, so each call gets `lui a3, 0x41c0` as in the target.
- Not tried / not needed: permuter. Tried and dropped: one bank inline with pointer parameters (352), an inline for
  the hit/no-hit block (no change), `do {} while (0)` around the case-2 head (112, it ends the CSE region and loses s5).

updateCraftGroundEffectsAndAltitudeLimits left as it was (score 4); nothing here suggests a fix for its remaining 0.4f scheduling.

Final state: 26 matched in C, 3 still asm (updateCraftGroundEffectsAndAltitudeLimits draft, updatePlayerCraftPhysics score-1 draft,
fake_func), OBJECT MATCH.

**Orchestrator (2026-11-30):** the two `gGameSettingsFlags1` lines went into `reloc_addrs.txt`; after the re-split the draft matched unchanged and `updatePlayerCraftPhysics` (1733) MATCHES.

## Depth pass (giants wave 14): updateCraftGroundEffectsAndAltitudeLimits

### updateCraftGroundEffectsAndAltitudeLimits (810): MATCH
The score-4 draft matched with one change: `a = 0.4f; b = 0.7f;` go **after** the
`h = sampleTerrainHeightAtWorldXz(...) - arg0->posY;` call, not before it. Found from the `.sched` dump (cpp, then
`cc1n64 -dsLtjflgcSR`), not by trial:
- `a` and `b` are live across later calls (`REG_N_CALLS_CROSSED > 0`), so sched1 adds no dependence that ties
  them to their side of the `sampleTerrainHeightAtWorldXz` call. Scheduling backwards from the block end, both constant
  loads are ready from the first cycle and are placed just before the call only because higher-priority insns win
  every cycle until then.
- Once there, they compete with the `$f12`/`$f14` argument loads: all have priority 1 and the same potential hazard,
  so the first insn in the luid-sorted ready list wins (highest luid first, because the scheduler works backwards).
  With the assignments written before the call, their luids are lower than the argument loads and they come out
  first in the final code. Written after the call, their luids are higher and they come out after the argument
  loads, in the target's order. sched2 keeps sched1's order.
- No permuter run.

Final state: 28 matched in C, 1 still asm (fake_func), OBJECT MATCH. Nothing needed outside this file.

## Phase 4 trick cleanup, 2026-12-06

- `initOnceSpeechClips`: the `do {why = var_v1;} while(0); // Permuter magic` is **gone**. The loop is
  a plain `for (i = 0; i < 14; i++) gOnceSpeechClipPlayed[i] = 0;`: gcc 2.8.1's loop reversal turns it into
  the target's count-down `bgez` loop with a decrementing address giv. The count-down source forms all score 4.
- `loadPlayerStartPosition`: the `*(volatile f32 *)&item->margin` read is **gone**. Reading `item->margin` at each
  of its four uses (no `margin` local) gives the two loads of the target.
- Final: `28 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.

## Vec3f cleanup, 2026-12-06

`include/player.h` now declares 0x004-0x033 of `struct inner_player_struct` as `union PlayerFrame frame` (rows
`v.pos`, `v.fwd`, `v.up`, `v.vel`; `m` as a `Mat4x3`; `f` as 12 floats), replacing `posX/posY/posZ` and
`unk010`-`unk030` (ISSUES B9). The local `PlayerPosView` and `CraftFrame` views are gone:
`steerCraftBackInsideFlightBounds` reads `arg0->frame.v.pos` and the cutscene update uses `&arg0->frame.v`. The frame
functions take `arg0->frame.m`. Same code; the file is still `OBJECT MATCH`.

## Data and bss

bss defined: gOnceSpeechClipIds u32[16], gOnceSpeechClipPlayed u8[16], gFlightLimitMinX/MaxX/MinZ/MaxZ/MinY/MaxY, rumblePatternOnTimes/OffTimes u16[13][20], gRumblePatterns u8[13][12], gGroundPitchBlend, gGroundRollBlend. All extern lines removed. Three invented filler globals were needed because the target leaves gaps that gas will not produce: D_mission_overlay_8010B7A8[2] (8 bytes after gFlightLimitMaxY), D_mission_overlay_8010B9B8[2] and D_mission_overlay_8010BBC8[2] (8 bytes after each rumble time array, whose target slots are 0x210 apart for 0x208 bytes of data: the original aligns them to 16). They are not in the splat object; delete nothing at the flip. check_func: OBJECT MATCH.
