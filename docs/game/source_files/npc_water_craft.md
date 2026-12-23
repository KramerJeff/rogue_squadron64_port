# src/mission_overlay/npc_water_craft.c - worker report

Compiler: Makefile default (gcc 2.8.1 -O2). `--try-compilers` on fireAssaultBoatSingleGun: gcc281 O2/O3 score 1, gcc272 score 38. No pin needed.
Final: `check_func.py src/mission_overlay/npc_water_craft.c` -> 6 matched in C, 4 still asm, OBJECT MATCH.

## Matched (6)
- initWaterCraftObject (125): same shape as npc_train_car initTrainCarObject; `(i + (s32 *)actor->unk34)[off/4]` idiom for the per-difficulty template arrays, `switch (actor->unk99)` with case 0 / case 1.
- fireAssaultBoatTwinGun (128), fireWaveskimmerGuns (127): nested `if (tick(...) == 1) { if (tick(...) == 1) {...} }`; the first triggerCueWithSlotEffect gets literal `1` as 5th arg (gcc's jump-equivalence CSE reuses the register that holds the compared value 1), the second gets 0.
- fireAssaultBoatSingleGun (80): the trigger's float arg needed `((f32 *)gWaterCraftGun2ShotParams)[actor->unk99 * 8 + 4]` to get the target's `addu base,idx` operand order (struct indexing gave `idx,base`). The asm uses a separate symbol gWaterCraftGun2ShotParams (= gWaterCraftGunShotParams + 0xC), so it has its own extern.
- fireWaterCraftTurretsWhenAimed (132): like npc_ground_transport fireGroundTransportGunsWhenVisible, but with `switch (actor->unk99) { case 0: case 1: hit = validateActorTargetLOS(...); break; default: restore; continue; }`. Then `if (hit == 1) switch (i) {...}` and a second restore. Writing the restore twice is what produces the target's duplicated copy loop.
- poseWaterCraftTurrets (291): matched on the first try with static inline craftBoneBegin/craftBoneEnd helpers, copied from npc_train_car debrisBoneBegin/End. buildMat34FromFrame is called first in this variant.

## Drafts (2)
- npcWaterCraftHandleDestruction (389), score 45. Everything except the debris loop matches. The rand-spread temps (`t = ((rand() & 0x7F) - 64.0f) / 12.8f; a = fabsf(t); a += 12.0f;`) land in $f2 instead of $f0, so abs.s is scheduled after the constant load. `at.z += pos.z` load order differs, and the loop `i++` lands in the first rand delay slot (the target has a nop). Other forms I tried scored worse: no temp 75-79; `fabsf(t / k) + c` 85; inline helpers 45 to 119. npc_at_st npcAtStHandleDestruction (score 38) has exactly the same loop problem, so a fix for one will probably fix both.
- aimWaterCraftTurrets (571), score 171. Control flow, calls and literals line up. The remaining diff is the stack layout. The target reuses the block-1 frame slots for block-2 locals: m2 at 0xD0, dir2 at 0x100, out at 0x110. gcc's temp-slot reuse leaves our block-2 vars after the first one 0x10 too high, so the frame is 0x1F0 vs 0x1D8 and &dir2 gets an extra hoisted pointer. 57.29578f and 0.0f also land in f26/f24 where the target has f24/f26. Swapping declarations and moving refFlat/curFlat into an inner block changed nothing. The original probably used an inline helper or a different block nesting for the flat-angle part.

## Not attempted
- npcWaterCraftUpdate (1113 insns, jump table): over 600.

## Local types / externs added (all in the .c)
- struct CraftActor: 0x24 vec, 0x30 hmt, 0x34 tmpl, 0x38 obj, 0x3C/0x44/0x4C child objects [2], 0x54/0x5C/0x64 bones [2], 0x6C/0x70 f32, 0x74/0x7C f32[2] rotations, 0x99 kind, 0x9A/0x9B, 0x9C, 0xA0, 0xA4[2], 0xAC[2] f32.
- struct CraftTmpl: 0x6C, 0x90, 0xA8, 0xCC..0xD8; per-difficulty arrays at 0xB8..0xC8 and 0xDC, indexed by gMissionDifficulty.
- struct CraftCueDef (D_8010AFB0, stride 0x20: pos[2][3], val[2]); CraftCueDefB view for D_8010AFBC.
- struct CraftAnchorDef (D_8010AFF0, stride 0x60: unk18[2][3], unk30/38/40/48/50/58 [2]).
- struct CraftBone (same layout as npc_train_car DebrisBone), CraftMat (f32 m[4][3]), CraftVec3/CraftColor, SplVec3; extern D_8010AF6C (reference vec3), D_800A82D4 ("a", also used by asm), D_800A8304 (color, still INCLUDE_RODATA).
- Prototypes: buildMat34FromFrame third arg declared f32 (as npc_train_car/npc_at_st do); checkGunLineOfFire third arg s32 here (npc_train_car uses void *).

## Rodata
- The literals for the matched functions ("b_c", "b", 0.1f, 1.0f, 15.0f) come out of the compiler and the layout checks clean. The INCLUDE_RODATA lines that are still needed were kept: the gun_1/rohr_trn/... strings (used by npcWaterCraftUpdate), D_800A82D4 (named "a" string) and D_800A8304.

## Depth pass

Final: `check_func.py src/mission_overlay/npc_water_craft.c` -> 8 matched in C, 2 still asm (npcWaterCraftUpdate, the
fake_func padding), OBJECT MATCH. Both assigned drafts matched; nothing outside the file is needed.

- npcWaterCraftHandleDestruction (389): MATCH (45 -> 4 -> 0).
  - `fabsfAsm` (worker brief helper, defined just above the function) for all six `fabsf(t)`. The rand-spread temps
    move back to $f0, and the loop `i++` leaves the rand() delay slot: 45 -> 4.
  - `at.z += pos.z;` instead of the draft's `at.z = pos.z + at.z;` (the draft form was a workaround for the abs.s
    scheduling, and is wrong once fabsfAsm is used): 4 -> 0.
- aimWaterCraftTurrets (571): MATCH (171 -> 2 -> 0). It is the 2-limb sibling of
  aimTrainCarGuns in npc_train_car.c. The fix was to reuse that function's two inline helpers, adapted to
  `SplVec3` / `gWaterCraftForwardAxis` and defined just above the function:
  - `craftSignedYaw(SplVec3 *v)` (locals cross/ref/cur, two `return`s) replaces the inline yaw angle plus the
    refFlat/curFlat block in both branches. The inline frame is one chunk, so the block-2 locals sit where the target
    has them (frame 0x1D8), and the f24/f26 constant swap went away with it.
  - `craftSignedPitch(SplVec3 *v)` (`if (v->y <= 0.0f) return angle; return -angle;`). Branch 1 goes through a
    `result` temp (`result = craftSignedPitch(&axis); actor->unk7C[i] = result + def.unk30[i];`). Branch 2 assigns
    directly (`actor->unk7C[i] = craftSignedPitch(&flat);`).
  - Block-2 locals follow the Dual order: m2, rotated, tvec, flat, quat2 (the draft's out = tvec, dir2 = rotated).
  - Last diff (2): in the unk30 == 0 clamp, write `if (actor->unk74[i] > SPL_DEF.unk38[i])` so that unk74 is loaded
    first. This is the same operand-order fix Dual needed.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass (2026-11-30): giant npcWaterCraftUpdate

**npcWaterCraftUpdate (1055 insns per check_func, 1113 in the queue; two jump tables) MATCHED.** The file is now
fully C (only the `fake_func_800E71C8` padding stays `INCLUDE_ASM`) and ends in `OBJECT MATCH`. The handler's strings,
both jump tables and all floats come from the compiler; the gun_1/rohr_trn/... and `D_800A84B8` `INCLUDE_RODATA` lines
stay (the asm `.data` and the end-of-file padding need them). No permuter result was used (one 14-minute run found
nothing below the base score; it was killed once the hand fix matched).

Timings (wall clock): reading briefs, sibling handlers, the `.s` and m2c about 30 minutes; writing the whole handler in
one go with typed structs about 25 minutes (compiled first time, score 485); 485 -> 1 in four check runs (about 15
minutes); the last point (one register in a store) about 45 minutes, most of it reading gcc RTL dumps.

Score history (check_func): first compiling draft 485 (1058 insns) -> 138 (1060) -> 56 (1061) -> 1 (1055, same
instruction count) -> MATCH.

### Structs (all local to the file; the eight earlier functions still match on them)
- `struct CraftActor` (0x138, `rs_malloc`ed in message 1) now has its whole layout: `union CraftFrame frame` at 0
  (`Mat4x3` / `CraftMat` / `struct BankingBasis` / `struct CraftRow row[4]`; rows are position, forward, up, velocity;
  the old `unk24` is now `frame.m[3]`), mesh 0x30, tmpl 0x34, object 0x38, the per-limb materials and bones
  0x3C-0x6B, radius 0x6C, scale 0x70, aim angles 0x74/0x7C, bobbing phase/speed 0x84/0x88, wake path
  (`struct CraftNpcCtx *`) 0x8C, four NPC slot ids 0x90-0x96, `s8` out-of-range counter 0x98, kind 0x99 (0 assault
  boat, 1 waveskimmer), state 0x9A (0 start, 1 alive, 2 destroyed), audio node 0xB4 (0x44 bytes), audio-active flag
  0xF8, audio param 0xF9, wake timer 0xFC, `struct GlowNode dat` 0x100 (copied from main/debris_npcs.c).
- `struct CraftTmpl` (level dat item, type 0x3E/0x40): pos 0x10, rot 0x1C, scale 0x28, `u16 unk34[]`, health 0x6C,
  `struct UnkObjectiveArgs objective` 0x70, out-of-range flag 0x88, name offset 0x8C, floats 0x90-0xA4 (0xA0 goes to
  `setType1ActorHeightOffset`, 0xA4 is the bobbing amplitude), detail level 0xA8, 0xAC (fourth slot wanted), 0xB0/0xB4
  (to updateActorTargetSelection), then the per-difficulty arrays.
- `struct CraftAnchorDef` (D_8010AFF0, stride 0x60) gained its first 0x18 bytes: three `char *[2]` material-name
  pairs (the gun_1 / rohr_trn / ... strings; those stay `INCLUDE_RODATA` because the asm `.data` references them).
- `struct CraftPathDef` (D_8010AF78, stride 0x1C: wake-path parameters), `extern f32 D_8010AF60[3]` (LOD distances),
  `struct CraftDrawMsg` / `CraftHitMsg` (same as the ground troop's), `struct CraftSetMsg` (message 9; the words
  after 0x00 are a union because sub-kind 1 reads bytes at 0x08 and sub-kind 5 reads floats at 0x04-0x0C).
- `poseWaterCraftTurrets` now takes `(actor, f32 dt)`: the handler passes dt in a1 (`mfc1 a1`).
  dt is unused, the function still matches.

### What decided it
- Message 9's inner switch has a jump table for sub-kinds 1..8 with only 1, 5 and 8 handled. gcc 2.8.1 emits a table
  only from five case labels, so `case 2: case 3: break;` was added (any two unused values in 2..7 give the same
  table). This also put `set` into its own register (s0) and fixed the s0/s1/s2 shift in sub-kind 8: 56 -> 1.
- The bobbing block (phase update, `buildMat34FromFrame`, sinf offset, `transformVec3ByMat34`, position add) is
  a `static inline waterCraftBob(ctx, dt)`. Its locals form one stack chunk that is freed afterwards, so the wake
  matrices of the waveskimmer (m0 at sp+0x38, m1 at 0x88, extra at 0xB8) reuse it: frame 0x170 -> 0x140, and
  `&m` stopped being hoisted into a saved register.
- The zeros in the bobbing block are separate statements (`m[3][2] = 0; m[3][1] = 0; m[3][0] = 0; off[2] = 0;
  off[0] = 0;`). A chained `a = b = 0.0f` loads 0.0 into a pseudo that CSE then keeps in $f22 across calls; separate
  stores give the target's `sw zero` and a fresh `mtc1 zero` at each compare.
- Message 3 has its own loop counter `j` (a0 in the target; reusing the init loop's `i` put it in a saved register)
  and `step = dt * 4.0f` computed before the loop (the target hoists the multiply).
- Message 1: the mesh name is its own variable (`meshName`, set to NULL before `rs_malloc(0x138, 0)`, which the
  compiler then reuses as the 0 argument); `name` for the dat-item name stays in a0. The LOD test is
  `if (lod_scan[2] == NULL) [0] else [1]` (gives `bnezl`), and the wake-path test is `!= 0.0f` with the NULL store
  in the else (gives `bc1tl`).
- Float literal order in .rodata follows the final instruction order (the assembler places `li.s` literals), so it
  needed no separate work.

### Shared with the sibling giants
- Same handler skeleton as npcDebrisFieldUpdate (npc_debris_field) and npcGroundTroopUpdate (npc_ground_troops): `self` is
  `struct D_80130BB8_type *`, `msg` `u16`, context in `self->unk04`; slot ids from
  `gNpcCategoryHeads[cond == 1 ? a : b]`; `name = (char *)(tmpl->nameOffset + (s32)tmpl)`; the
  `initActorAsType1(..., ctx->tmpl->unk9C, ctx->tmpl->unk94, ctx->tmpl->unk98, 0.0f)` reload pattern; the
  out-of-range tail `if (unk88 == 0 || isNpcWithinActiveReferenceRange(..) != 0) c = 0; else if (++c >= 0x15) {...}`
  (`s8` counter, compiled to the target's `beql` form first time); teardown, hit and detail-change blocks are the
  same code. The draft written in one go from these compiled first time.
- New trick for the family: an unhandled-but-tabled inner switch needs dummy case labels to reach gcc's five-label
  jump-table threshold.

### The last point: `sw v0` vs `sw v1` after instantiateHobObjectByName
The target stores the mesh straight from v0 (`move v1,v0; sw v0,0x30(s3); lw v0,0(v1)`); every plain form
(`ctx->unk30 = call()` then `ctx->unk30->...`, a `mesh` local set from the call, chained assignments, casts, an inline
wrapper, a ternary) stores from the pseudo in v1. The `-dscl` RTL dumps of cc1n64 showed why: the call value is
copied into a pseudo P, and when a user variable M is then set from it (`mesh = ctx->unk30`, which CSE turns into
`M = P`), gcc 2.8.1's `make_regs_eqv` only makes M the canonical register of the pair if M lives beyond the current
CSE block and longer than P. Otherwise every later use is rewritten to P and M disappears. So `mesh` must be used
again later in the function, where it is not live across a call: `mesh = ctx->unk30;` before
`submitMeshInstanceIfVisible(..., mesh, ...)` in message 4 does it. P then dies at the store and is allocated v0, M gets
v1. Worth remembering for any "store from v0 while a copy in v1 is used" difference: the copy is a variable that is
reused elsewhere in the function. (Recipe for looking at the RTL: run `tools/wibo-x86_64
tools/compilers/gcc281sn/cc1n64.exe -quiet -O2 -G0 -mips3 -mhard-float -dscl x.c` on the permuter's preprocessed
`base.c`, in `/tmp`; it writes `x.c.cse`, `.combine`, `.lreg`.)

### Header / declaration notes for the orchestrator
- `spawnSpeedGatedTrailEffect` has no header prototype; its definition in main/explosion_effects.c takes `s16 arg0`, but the
  caller loads `self->unk16` with `lhu`, so the first parameter is really `u16` (or `s32`). The local prototype here
  uses `u16` (and `void *` for the trail source, whose type is local to explosion_effects.c).
- `instantiateHobObjectByName`, `setFrameFromEulerAngles` and `sinf` have local prototypes that match the definitions;
  `findMeshInstanceNodeByName` is declared `(void *, char *, s32 *)` (definition: `struct UnkHmtOwner *, u8 *, s32 *`). The
  owning headers main/192E0.h and main/matrix_frame_math.h cannot be included because this file's older local prototypes of
  `transformVec3ByMat34` / `buildMat34FromFrame` (taking `CraftMat *` / `void *`) conflict with them.

## Vec3f cleanup, 2026-12-06

`SplVec3` is now `struct { Vec3f v; }`; its uses became `.v` / `.v[0..2]`, including `gWaterCraftForwardAxis` and
`SPL_POS`. The `(f32 *)actor` argument of `predictTargetLeadPosition` is now `actor->frame.m[0]`.
Region warnings 14 -> 0. The file stays `OBJECT MATCH`.

## Data and bss

Converted 2026-12-12: the batch D draft was applied by the wave orchestrator after the check_func fix for `.rodata`
names. The structs `CraftCueDef`, `CraftAnchorDef`, `CraftPathDef`, `SplVec3` moved to the top, then the definitions
in address order with the five turret node strings (`gun_1`, `gun_2`, `rohr_trn`, `brrl_trn`, `top_trn`) as literals;
their `INCLUDE_RODATA` lines are gone. check_func: OBJECT MATCH.

## Struct fields

The field notes below were comments on the structs before they moved above the data (base 44824f8).

`struct CraftAnchorDef` (`gWaterCraftTurretDefs`): one craft kind's two turrets.

| Offset | Field | Meaning |
|---|---|---|
| 0x00 | `topNodeNames[2]` | yaw nodes, found into topNodes/topBones |
| 0x08 | `barrelNodeNames[2]` | pitch nodes, barrelNodes/barrelBones |
| 0x10 | `recoilNodeNames[2]` | recoilNodes/recoilBones |
| 0x18 | `aimOffset[2][3]` | added to the target direction, times the craft scale |
| 0x30 | `baseAngle[2]` | |
| 0x38 | `yawMax[2]` | |
| 0x40 | `yawMin[2]` | |
| 0x48 | `pitchMax[2]` | |
| 0x50 | `pitchMin[2]` | |
| 0x58 | `recoilDistance[2]` | |

`struct CraftPathDef` (`gWaterCraftShadowParams`, stride 0x1C): shadow parameters per kind, for `allocateCraftShadow`.

| Offset | Field | Meaning |
|---|---|---|
| 0x00 | `unk00` | shadow fadeHeight (0x14); 0 = no shadow |
| 0x04 | `unk04` | shadow lightShift (0x10) |
| 0x08 | `unk08` | shadow halfLength, scaled |
| 0x0C | `unk0C` | shadow halfWidth, scaled |
| 0x10 | `unk10` | shadow forwardOffset (0x04), scaled |
| 0x14 | `unk14` | shadow alphaScale (0x18) |
| 0x18 | `unk18` | |
| 0x1A | `unk1A` | shadow type |

## Aliases

- `gWaterCraftGun2ShotParams` is `gWaterCraftGunShotParams[0].shotScale[1]` (+0xC); its `range` read at float index
  `kind*8+4` is `gWaterCraftGunShotParams[kind].range[1]`.
- `D_mission_overlay_8010B050` is `gWaterCraftTurretDefs[1]`.

## Naming wave 9

`struct CraftPathDef` is now `struct CraftShadowDef` (the `CraftShadow` fields); CraftTmpl's `unk90`-`unkD8` are
named as in npc_ground_transport; CraftActor `unkA0` is `pathSpeed`, `unkF9` is `engineVolume`.
