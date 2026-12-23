# src/main/npc_cues_emitters.c report

Compiler: Makefile default (gcc 2.8.1 -O2). Final: `OBJECT MATCH`.

## Matched (10 new)
- findNpcHitAlongVelocityExcluding (66), findNpcHitAlongVelocity (73), findNpcAlongDirectionRay (84)
- loadTieBombSprite (12): the earlier `#if 0` draft said it was blocked because the string is shared with
  loadWeaponsHobObjects. Fixed by keeping `INCLUDE_RODATA(tieBombSpriteName)` and using
  `extern char tieBombSpriteName[];` in both functions.
- loadWeaponsHobObjects (101): the countdown fill loop only matched as `i = 3; p = &arr[i]; do { *p-- = i--; } while (i >= 0);`,
  and `i = 4; gCueAudioFreeCount = i;` (reusing the loop variable).
- damageNpcsInRadius (101): bare `sqrt.s`, so it uses the `sqrtfAsm` inline from the brief.
- steerHomingCueToTarget (153): needed `if (idx != 0xFFFF) { ...body... } else { active = 0; }`
  (else block placed after the body, so reorg makes the beql). Writing the early return first gives j+nop instead.
- dispatchCueByCategory (307, two switches): the second switch needs a `ret = spawnNpcOfType(...)` call in each case
  (cross-jumped by gcc), with `handler`/`cat` locals only in default. `tmpl.unk10 = arg5;` must be the first store.
  arg4 is an `s32` on the stack (lw), stored to a u16 field. Floats are set with chains like `s[0] = s[1] = s[2] = x`
  (the rightmost store is emitted first).
- sprayEffectEmitterNpcHandler (592, two switches): matched. Notes:
  - case 3 contains an inlined copy of findNpcHitAlongVelocity. It is a `static inline s32 findNpcInScaledBoxRegionInl`
    copy, because the real function is defined later in the file. The return type must be s32 (u16 adds an extra andi or copy).
    `excl` must be `s16` (li -1).
  - State struct layout: `seg0` plus `tail[2]` (not `seg[3]`). This was needed for the loop's address givs
    (a0 = s + 48*i with offset 0x38, separate from the (i+1)*48 value giv).
  - The list insert must be a plain `{ }` block, not `do { } while (0)`, or the scheduling differs.
  - Alias trick: `gTieBombSprite` and `D_main_bss_80139568` are read through array aliases
    (`extern u16 D_80139738_arr[] __asm__("gTieBombSprite");`). This sets MEM_IN_STRUCT, so the loads do not
    move above the stores to the state struct. It fixed the case-1 scheduling, a reusable trick for gcc 2.8 too.
  - The case-1 tail store order matters: strength, owner, unkCC, kind, radius, done.

## Not attempted
- weaponCueNpcHandler (1126 insns, float plus jump table): over the 600 limit.

## Local declarations added (file-local only)
Structs: Vec3s, Blk30, CueTracker, EffectSource, NpcEffectMsg, SprayLink/SpraySeg/SprayState/SpraySrc/SprayInitMsg/
SprayListOwner/SprayDrawMsg/SprayParamMsg/SprayHitMsg/SprayProbe/SprayHit, CueSpawnTmpl,
MissionStatsLocal (a local view of `missionStats` with only the first 3 u32 fields; the header's `struct mission_stats` has
the same first fields).
Prototypes declared locally: revalidateNpcSlotIterator, findSegmentObjectSphereHit, transformMeshPartIntoWorld,
the vec3/quat helpers, rs_memset, spawnScaledOrientedEffectTriple, sndAddEmitter, sampleTerrainHeightAtWorldXz,
isTerrainCellBlockedAtWorldXz, spawnWaterSprayDebrisAndBurst, isSphereInViewFrustum, rs_malloc,
getPlayerNpcSlot, func_mission_overlay_800EFD6C(s32) (it takes 0xFA here, but song_slots_cues.c defines it as `void(void)`),
the three effect handlers, and the asset loaders used by loadWeaponsHobObjects.
Added `#include "PR/os.h"` for OSId.

## Header notes
- include/main/npc_cues_emitters.h has the guard `MAIN_5AD20_H` (typo, harmless).
- func_mission_overlay_800EFD6C is defined as `void (void)` in mission_overlay/song_slots_cues.c, but here it is called with an argument (0xFA).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass (2026-11-30): giant weaponCueNpcHandler

**weaponCueNpcHandler (1078 insns, two jump tables) MATCHED.** The file is now fully C (only the
`fake_func_8005EE64` padding stays `INCLUDE_ASM`) and `check_func.py` ends in `OBJECT MATCH`. The jump tables and
all 36 float literals come from the compiler; nothing else in rodata changed. No permuter run.

Despite its name the function is the weapon-cue (laser bolt / missile / torpedo) NPC handler spawned by
dispatchCueByCategory: 1 init, 2 teardown, 3 tick (lifetime, hit search, ground hit, explosion, homing, trail,
3D sound), 4 draw, 10 set parameter, 11 type query.

Score history: first compiling draft 146 (1080 insns) -> 92 (1078) -> 59 -> 18 -> 9 -> MATCH.

### Structs (local to the file)
- `struct CueTracker` (the context, `self->unk04`, rs_malloc(0x120) for kinds 1/4/5) is now the full layout:
  `struct MeshInstance mesh` 0x00 (its `meshdef0[0].mtx` at 0x28 is the draw matrix),
  `union CueFrame frame` 0xB4 (`Mat4x3 m` / `struct CueRows r` = pos, fwd, up, vel as `struct Vec3s`), scale 0xE4,
  age 0xF0, lifetime 0xF4, owner 0xF8, trail NPC slot 0xFA, strength 0xFC, kind 0xFE (category, 0x40 "explode at
  end of life", 0x80 "ignore ground"), audio node index 0xFF (0xFF = none), homing data 0x100-0x11C (`unk100`
  saved forward as `struct Vec3s`, speed, cos of the cone angle, turn rate, slot, target, active).
  steerHomingCueToTarget was rewritten onto it (`frame.r.pos` / `frame.m[1]`), still matches.
- `struct CueSpawnTmpl` moved above the giant; `frame` is now `union CueFrame *` (the 0x30 struct copy needs a
  struct type; dispatchCueByCategory assigns `(union CueFrame *)arg2` because the header declares that parameter
  `f32 *`), `unk1A` is `s16` (read with `lh`). `kind = t->type` gives the `lbu 0x17` narrowing load by itself.
- `CueTypeQuery` (message 0xB: `u16`, `s16 type`), `CueDrawMsg`, `CueSetMsg` (message 10: id, target, turn rate
  0x0C, angle 0x10, value 0x18, flag 0x1C), `CueAudioNode` (`factor5_list_node` + one word, 0x44 bytes:
  `gCueAudioNodes[]`).
- Moved above the giant (unchanged): `sqrtfAsm`, `SprayHit`, `SprayHitMsg`, `UnkByteDebrisTemplate`,
  `MissionStatsLocal`, and the `findNpcInScaledBoxRegionInl` static inline, which the giant expands three times (the
  three hit-search blocks are exactly that inline). Added includes `factor5_list.h`, `levels.h`
  (`LEVEL_TALORAAN`); local prototypes for cosf, buildMat34FromFrameScaled3 (main/matrix_frame_math.h would clash with this
  file's `orthonormalizeFrame(void *)`) and spawnTerrainPointLightColored (defined later in the file).

### What decided it
- **Explode-at-end-of-life branch**: the target's `bnezl v0,<explode test> / li s8,1` comes from reorg stealing
  `explode = 1` from the branch target. Written as `if (s->kind & 0x40) goto boom;` with `boom:` on the
  `explode = 1;` arm of the ground test (`if (height <= pos.y) { boom: explode = 1; } else explode = 0;`).
  `explode = 1; goto check;` gives `beqz` + `j` (+2 insns).
- The hit-search chain is `if (phase == 0 && ...) {...} else if (phase == 1 && ...) {...} else if (phase == 2 &&
  ...) {...} else found = 0xFFFF;`. Initialising `found` before the chain puts it and `phase` in different registers.
- Search arguments: `step = *dt * 3.5f` in a variable declared at case level (block-local or written in the call
  changes the float registers), and `s16 excl = age < 1.0f ? owner : -1` (an `s32` gets copied, the ternary in the
  call folds to `0xFFFF`).
- Message 10 sub 0 written as nested positive ifs (`if (target != 0xFFFF && angle != 0.0f) { if (slot == 0xFFFF)
  slot = alloc; if (slot != 0xFFFF) {...} }`); early returns made CSE use the slot value as the 0xFFFF constant
  (56 -> 18 in one step). `kk`/`k` (kind & 0x1F) must be `s32` (a `u8` adds a `move`).
- Message 11: `if (...) q->type = 0x1001; else q->type = 0x1000;` (the ternary computes into a0).
- Init: `s->strength = t->amount; s->owner = t->owner; s->age = 0.0f; s->lifetime = 1.5f;` in that order, and
  `s->owner == player` (operand order of the bne).
- **Distance to the listener**: one difference temporary reused, `d = x - L[0]; d2 = d * d; d = y - L[1]; d2 += d
  * d; ...`. With `dx/dy/dz` (or the expression written out, or an inline) local-alloc ties the position load to
  the difference and square (`sub.s $f6,$f6,$f0`); the target has the load in f2 and the difference in f0. Found
  with a 60-line test file compiled by cc1n64 under wibo (three variants side by side, seconds).
- Everything else (the two-call `sndAddEmitter` with float immediates in a3, the shared
  `destroyNpcSlotByIndex(self->unk16); return 1;` cross-jumped into the expire block, the `goto sound` into the
  explosion block for the "hit absorbed" case, stack layout incl. the `big` byte spilled to sp+0xA0, the 0x30
  frame copy loop) came out right from the first draft.

### Timings (wall clock, approximate)
Briefs, reports, .s and m2c: 25 min; whole draft in one go: 25 min (compiled first time, 146); 146 -> 9: 30 min;
the distance-block register tie: 15 min (RTL dump, then the test file). About 1 h 40 min in total.

### For the orchestrator
- include/main/npc_cues_emitters.h declares `dispatchCueByCategory(s32, u16, f32 *, f32 *, ...)`; the third parameter is the
  cue's frame (pos/fwd/up/vel rows, 0x30 bytes), so a `Mat4x3`-style type would remove the cast in this file.
  Not required for the match.

## Phase 4 trick cleanup, 2026-12-06

`check_func.py`: 13 matched in C, 1 still asm, 0 not matching, OBJECT MATCH.

- The two `u16[]` aliases in `sprayEffectEmitterNpcHandler` are gone. Plain scalar reads of `gTieBombSprite` /
  `D_main_bss_80139568` score 15: the target keeps both loads below the stores to the new state block, which gcc 2.8.1
  only does when the load is an aggregate member (MEM_IN_STRUCT). They are now read as
  `((struct { u16 v; } *)&sym)->v`. `D_main_bss_80139568` is element [4] of the slot pool `gNpcCategoryHeads`;
  `gNpcCategoryHeads[4]` gives the same code, only the relocation name differs. A `((u16 *)&sym)[0]` cast does not
  help (gcc folds `*(T *)&x` back to `x`).
- `dispatchCueByCategory`: the repeated `if (gCinematicActive == 0) func_mission_overlay_800EFD6C(0xFA)` in cases
  9, 6, 11 and 2-5 is real (four separate calls in the target); comment added.

## Data and bss in C (2026-12-12)

bss 0x1F0 defined before the includes, in target order: `gNpcCategoryHeads[0x20]`, `gRayProbeStep` (f32[4]), `gRayProbeHit` (f32[12]), `gWeaponHobObjects`, `gWeaponInfo`, `gCueAudioNodes[4]` (struct `CueAudioNode` moved above the includes), `gCueAudioFreeCount`, `gCueAudioFreeStack`, `gTieBombSprite`, `gCueCollisionPhase`, `gHomingShotMaxSpeed`, `gLightsPalette`. The two local `gRayProbe*` externs were deleted.

## Aliases

All are elements of `gNpcCategoryHeads` (u16, index = offset/2): `D_main_bss_80139566` [3], `D_main_bss_80139568` [4], `gNpcCategoryHeadCollidables` [0xE], plus `gNpcCategoryHeadPlayers` [1], `D_main_bss_80139574` [0xA], `gNpcCategoryHeadHud` [0xB], `D_main_bss_8013957E` [0xF], `gNpcCategoryHeadTowableAtAts` [0x10], `gNpcCategoryHeadGroundTroops` [0x11], `gNpcCategoryHeadWingmen` [0x12], `D_main_bss_80139594` [0x1A], `gNpcCategoryHeadPointLights` [0x1B], `gNpcCategoryHeadSoundEmitters` [0x1C], `gNpcCategoryHeadMusicZones` [0x1E], `gNpcCategoryHeadChildNpcs` [0x1F]. At the Task 8 flip every use in other files and the overlays became `gNpcCategoryHeads[i]`, and the names left the symbol files.
