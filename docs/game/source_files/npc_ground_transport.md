# src/mission_overlay/npc_ground_transport.c

Final: `check_func.py` prints OBJECT MATCH. 7 newly matched functions, 1 draft, 1 not attempted (1297 insns).

## Matched
- initGroundTransportObject (147): needed a separate loop counter `j` for the init loop. If you reuse `i` (which also holds gMissionDifficulty), a1 and v1 get swapped.
- fireRebelTransportGun / D, fireCombatTransportGun (81 each): same template as fireTrainEngineGunA in npc_train_car.c. The key detail is that the `u8 hit` from checkGunLineOfFire is passed as arg 5 of triggerCueWithSlotEffect.
- fireCombatTransportTwinGuns (106): the literal "a_b" comes from the compiler (it was in the function's own .s), and `gCombatTransportTwinGunParams` is a separate extern (a single NpcCueDef).
- fireGroundTransportGunsWhenVisible (96): a cut-down copy of fireTrainCarGunsWhenVisible in npc_train_car.c (save the matrix struct, rotate, LOS check, switch(i), restore).
- updateGroundTransportTurretMatrices (200): the same node-transform body as rotateWingNodes in cinematic_overlay/cutscene_player.c (HmtNodeTransform flags 1/2/4/9/8), written twice: for unk3C/unk4C with rotateMat34Y, and for unk44/unk54 with a bob offset and rotateMat34X.

## Draft
- aimGroundTransportTurrets (583), score 65. It is the two-axis (yaw/pitch) sibling of the aimTrainEngineGuns draft in npc_train_car.c.
  - Constants: 57.29578 and 0.1 appear once each in rodata, even though they are used many times. They must be local variables set before the loop. SN gcc does not dedupe float literals within a function: initGroundTransportObject's three `15.0f` give three rodata entries.
  - Stack: both branches start their scratch locals at sp+0xD8. Plain block-scoped locals do not share stack slots in gcc 2.8.1 (I tested this). I modelled the sharing with a union of two padded structs, which gives the exact layout and code shape.
  - Remaining differences:
    - loop.c hoists the 0.0f (f24) into the prologue, where the target does `mtc1 zero,fs2` inside each branch.
    - It also hoists the merged `sp+0x108` address (`u.a.refFlat` / `u.b.axis2` are the same address in the union).
  - Static inline helpers for the two branches do share the frame, but only once the first helper's frame is at least as big as the second's. I got there with padding (draft saved as work/npc_ground_transport/inline_spare.c), but address hoisting then differs much more (score 186).
  - A local `zero` variable assigned in each branch stops the hoisting, but it then CSEs into the `.y = 0` stores (score 74).
- npcGroundTransportUpdate (1297, jump table): not attempted, over 600 instructions.

## Local types added (top of file)
NpcTmpl, NpcNodeXform (same as HmtNodeTransform), NpcActor (0x24 pos, 0x30 model, 0x34 tmpl, 0x38 obj, 0x3C/0x44 u8* model parts [2], 0x4C/0x54 node [2], 0x60 f32, 0x64/0x6C f32 angles [2], 0xCF u8 kind, 0xD1, 0xD2, 0xD4, 0xD8, 0xDC f32[2], 0xE4 f32[2]), NpcOwner, NpcCueDef {pos[3], val} (stride 0x10, gGroundTransportGunParams), NpcMat, NpcVec3, NpcBobDef (stride 0x50, gGroundTransportTurretDefs: unk10 vec[2], unk28/30/38/40/48 f32[2]), NpcObjState (unk44 u16, unk46 u8), NpcObj (unk1A8).
Externs: gCombatTransportTwinGunParamsVal (f32, which is &D_8010A9F4.val), gGroundTransportForwardAxis (vec3), strTransportAttachPointA ("a", INCLUDE_RODATA kept because it is a separate symbol).

## Notes
- No header changes needed. buildMat34FromFrame's 3rd arg is an f32 passed in a2.
- Reusable trick: sharing of inline-function frames (assign_stack_temp) only happens when the earlier helper's freed slot is large enough for the later one (best fit, no growth).

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass (2026-11-30)

**Both remaining functions MATCHED; the file is now fully C** (only the `fake_func_800DFB8C` padding stays
`INCLUDE_ASM`) and ends in `OBJECT MATCH`. No `INCLUDE_RODATA` line was involved: the strings, the jump table and all
floats of both functions come from the compiler. No permuter run. `check_func.py -W` shows no warnings in either
function (the older warnings in the effect-channel functions are unchanged).

Timings (wall clock): briefs, the five sibling reports, both `.s` files and m2c about 25 minutes;
aimGroundTransportTurrets about 15 minutes (two check runs); npcGroundTransportUpdate: struct work and writing the
whole handler in one go about 30 minutes (compiled first time, score 132, 1244 vs 1243 insns), then 132 -> 115 -> 68
-> 3 -> MATCH in four check runs (about 10 minutes).

### aimGroundTransportTurrets (575 per check_func): MATCH (65 -> 159 -> 0)
- Rewritten with the two inlines that matched aimTrainEngineGuns (npc_train_car) and its npc_water_craft variant, here
  `npcSignedYaw` (locals cross/ref/cur, two `return`s) and `npcSignedPitch`, and block-scope locals per branch
  (branch 1: axis, quat; branch 2: m2, rotated, tvec, flat, quat2, the Dual order). The old union of padded structs
  and the `toDeg`/`vol` locals are gone: plain `57.29578f` / `0.1f` literals are hoisted out of the loop by loop.c
  into one rodata entry each, exactly as in the target.
- That alone gave score 159: the frame was 0x20 too big because branch 2's locals did not reuse branch 1's slots.
  **The cause was the `goto off`** out of both branches (the shared "stop the engine sound" code). Written as
  `if (angle > 0.001f) { ... } else { stop sound }` in each branch (cross-jumping merges the two copies into the
  target's single block), branch 1's locals are freed and merged with the inline chunk, m2 lands at sp+0xD8 and the
  function matches. New rule for the family: a `goto` out of a block that has its own locals keeps those locals'
  stack slots from being reused by later blocks; write the duplicated code instead and let cross-jumping merge it.

### npcGroundTransportUpdate (1243 per check_func, 1297 in the queue; one jump table): MATCH
Score history: 132 (1244 insns) -> 115 (1243) -> 68 -> 3 -> MATCH.

Structs (all local to the file; the eight earlier functions were moved onto them and still match):
- `struct NpcActor` now has its whole layout: `union NpcFrame frame` at 0 (`Mat4x3` / `NpcMat` / `struct
  BankingBasis` / `NpcVec3 row[4]`; rows are position, forward, up, velocity; the old `unk24` is `frame.m[3]` and
  fireGroundTransportGunsWhenVisible's `*(NpcMat *)actor` casts are `actor->frame.mat`), mesh 0x30 (now typed
  `struct MeshInstance *`), tmpl 0x34, object 0x38, limb materials/nodes 0x3C-0x5B, radius 0x5C, scale
  0x60, limb yaw/pitch 0x64/0x6C, four slot ids `u16` 0x74-0x7A, path (`struct CraftNpcCtx *`) 0x7C, bobbing
  phase/speed 0x80/0x84, engine audio node `u8[0x44]` 0x88, `u16` 0xCC, audio-active 0xCE, kind 0xCF (0 rebel
  transport, 1 cargo, 2 combat), `s8` out-of-range counter 0xD0, state 0xD1 (0 start, 1 alive, 2 destroyed).
- `struct NpcTmpl` is the full dat item (type 0x2B/0x2D/0x2E; pos/rot/scale, `u16 unk34[]`, health 0x6C, objective
  0x70, out-of-range flag 0x88, name offset 0x8C, floats 0x90-0xA4 (0xA4 bobbing amplitude), detail 0xA8, 0xAC, 0xB0,
  0xB4), same layout as the water craft's `CraftTmpl`.
- `struct NpcObjState` (object +0x1A8) gained `struct GlowNode dat` at 0x48: this handler keeps its dat tree in the
  object state, not in the context. `struct NpcBobDef` (D_8010AA04) gained the two material-name pairs at 0x00/0x08.
- New: `struct NpcPathDef` (gGroundTransportShadowParams, stride 0x1C, same as npc_water_craft's CraftPathDef), `NpcDrawMsg`,
  `NpcHitMsg`, `NpcSetMsg`, local copies of `UnkObjectiveArgs`, `GlowNode`, `CraftNpcCtx`, `BankingBasis`.
- `updateGroundTransportTurretMatrices` now takes `(actor, f32 dt)`: the handler passes dt in a1; dt is unused and the
  function still matches. `gGroundTransportNextHitSpeechTime` is `f32` (the handler loads/stores it with lwc1/swc1;
  resetGroundTransportSpeechTimer's `= 0.0f` is still `sw zero`).

What decided it (the first draft was written from the npcWaterCraftUpdate sibling and had the right structure):
- **Three different variables for the object state.** The target keeps `obj->unk1A8` in s2 in message 1, in s0 in
  messages 2/3/4, and in a0 in message 5's destroy block, so they are three variables: `state` (message 1), `st`
  (2-4) and a block local in message 5. One shared `st` put arg2 and st in swapped registers (132 -> 68).
- **Two loop counters.** The material loop in message 1 (s6) and the debris loops in the destroy branch (s0) are
  different variables (`i` and `k`). Sharing `i` shifted s0/s2/s3 through both loops and left an unfilled delay slot
  at the end of each debris loop (68 -> 3).
- **Message 9: `void *obj = ctx->unk38;` read before the `switch (set->unk18)`** and used only by case 8's
  `getNpcCurrentHealth(obj)`: the target loads `0x38(s1)` into a0 at the switch head. Using `obj` in case 1 as well
  breaks it (case 1 reloads). The case tree (`slti 4`, `slti 2`, `==1`; `==8`) needs `case 2: case 3: break;`.
- The bobbing block is `static inline groundTransportBob` (the npc_water_craft waterCraftBob, separate zero stores); its
  freed chunk is reused by the destroy branch's `pos`, `vel`, `mat` (declared in that order, in a block inside case 2).
- The destroy branch is `switch (ctx->unkCF) { case 0: case 1: ...; default: ... }`: the grouped case range gives the
  target's `slti 2` + `bltz`. Each arm ends with its own `spawnStaticShadowNpc(..., 4.0f / 2.5f ...)`;
  cross-jumping merges the tails from the `mul.s` on, and the 1.5 is shared with the spawnShockwaveAtFrame
  argument through CSE. Branch 2's count is `n = (s16)((s16)rand() % 3) + 3` (sll/sra on both sides of the modulo).
- The out-of-range tail tests `isNpcWithinActiveReferenceRange(...) != 0 || ctx->unk34->unk88 == 0` (the reverse
  order of the siblings), then the usual `else if (++counter >= 0x15)`.
- Message 5's three identical sound cases are written out (cross-jumped in the target; one 0.5 literal).
- Everything else (the `name` integer add, the `== 1 ? :` slot tables, the objective call through a block-local `t`,
  `ctx->unk84 = 1.0f` sharing the `1.0f / afloat` register) came straight from the siblings.

### For the NPC handler family
- New: `goto` out of a block with locals pins those locals' stack slots (see aimGroundTransportTurrets above).
- New: when one struct field (`obj->unk1A8` here) sits in different registers in different messages, it is a different
  variable per message; the same holds for loop counters of unrelated loops.
- New: a field load that the target does at a `switch` head and only one case uses is a local initialised before the
  switch.

### For the orchestrator
- `npcGroundTransportUpdate` has no header prototype; main/dat_npc_setup.c declares it as `s32 npcGroundTransportUpdate();`.
  It could go into include/mission_overlay/npc_ground_transport.h as `s32 npcGroundTransportUpdate(struct D_80130BB8_type *, u16,
  void *);` (not done: header changes belong to the orchestrator).

## Vec3f cleanup, 2026-12-06

Retyped the file-local `NpcVec3` from `{ f32 x, y, z; }` to `{ f32 v[3]; }` (struct kept so whole-struct copies still work) and rewrote every `.x/.y/.z` use as `.v[0..2]`, passing `X.v` instead of `&X.x`. This clears all 13 "region of size 4" warnings. No sites kept; `check_func.py` ends in OBJECT MATCH.

## Data and bss

Converted 2026-12-12 by the wave orchestrator, after the check_func fix that maps a `.rodata` offset to the name the
reference object defines there. Defined in address order: `gGroundTransportLodDistances` (one float),
`gGroundTransportForwardAxis`, `gGroundTransportShadowParams[3]`, `gGroundTransportGunParams[3]`,
`gCombatTransportTwinGunParams`, `gGroundTransportTurretDefs[3]` (stride 0x50) and the pad
`D_mission_overlay_8010AAF4[3]` (`0, 0xC7C00058, 0x3C018010`); bss `gGroundTransportNextHitSpeechTime`.
`struct NpcTurretDef` and `struct NpcPathDef` moved above the data. The yaw limits are 181 / -181 degrees, not 180.
The five node strings are literals in the table; their `INCLUDE_RODATA` lines are gone (gcc emits them in reverse
order of first use, which is the target order). check_func: OBJECT MATCH.

## Struct fields

The field notes below were comments on the structs before they moved above the data (base 44824f8).

`struct NpcTurretDef` (`gGroundTransportTurretDefs`, stride 0x50): one kind's two turrets.

| Offset | Field | Meaning |
|---|---|---|
| 0x00 | `yawNodeNames[2]` | mesh node names of the parts that yaw |
| 0x08 | `barrelNodeNames[2]` | mesh node names of the barrels (pitch, recoil) |
| 0x10 | `aimOffset[2]` | added to the target position, times the scale |
| 0x28 | `yawMax[2]` | degrees |
| 0x30 | `yawMin[2]` | |
| 0x38 | `pitchMax[2]` | |
| 0x40 | `pitchMin[2]` | |
| 0x48 | `recoilDistance[2]` | |

`struct NpcPathDef` (`gGroundTransportShadowParams`, stride 0x1C): shadow parameters per kind, for `allocateCraftShadow`.

| Offset | Field | Meaning |
|---|---|---|
| 0x00 | `unk00` | shadow fadeHeight (0x14) |
| 0x04 | `unk04` | shadow lightShift (0x10) |
| 0x08 | `unk08` | shadow halfLength, scaled |
| 0x0C | `unk0C` | shadow halfWidth, scaled |
| 0x10 | `unk10` | shadow forwardOffset (0x04), scaled |
| 0x14 | `unk14` | shadow alphaScale (0x18) |
| 0x18 | `unk18` | |
| 0x1A | `unk1A` | shadow type |

## Aliases

- `D_mission_overlay_8010AA54` is `gGroundTransportTurretDefs[1]`.
- `D_mission_overlay_8010AAA4` is `gGroundTransportTurretDefs[2]`.
- `gCombatTransportTwinGunParamsVal` is `gCombatTransportTwinGunParams.val`; its one use now reads the field.

## Naming wave 9

`struct NpcPathDef` is now `struct NpcShadowDef` (its fields are the `CraftShadow` ones: fadeHeight, lightShift,
halfLength, halfWidth, forwardOffset, alphaScale, shadowType). NpcTmpl's `unk90`-`unkD8` are named for the calls they
feed (path*, targetMode/targetAltMode, gunBurst*); NpcActor `unkCC` and NpcObjState `unk44` are `pitchBend`.
