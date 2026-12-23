# src/mission_overlay/npc_turret.c

## Port from build-check

Source: fork `MikeSemicolonD/rogue_squadron64`, branch `build-check` (b470215). All five tier A functions match
under the default compiler (gcc 2.8.1 -O2). `check_func.py` ends in `OBJECT MATCH`.

Matched: `npcTurretResetState`, `fireTurretTwinLasers`, `fireTurretLasersOrGuidedShots`,
`swapTurretToDestroyedModel`, `fireTurretSingleLaser`.

What it took: nothing beyond the translation. All five matched on the first compile. The code was then tidied
(locals renamed, redundant `& 0xFF` masks and a block removed, and the final test in
`fireTurretLasersOrGuidedShots` changed from `(u16)idB != (u16)idA` to `(u16)idB != 0xFFFF`), and it still matches.

- `swapTurretToDestroyedModel` uses our `main/math_vec_trig.h` and `main/mesh_objects.h` prototypes (with `f32` fields in the local
  template struct and a cast to `f32 (*)[3]` at mesh + 0x28), not their `s32` prototypes.
- The `.rodata` strings `800A6994` and `800A69A0` ("a_b", "a") and `800A6A0C`-`800A6A30` stay as
  `INCLUDE_RODATA` with `extern` use: functions still in assembly share some, and the others sit between blocks
  that those functions own.
- The `INCLUDE_RODATA` for `800A6B70` is gone (the compiler emits the 0.5f). Their file-level `__asm__` for the
  three padding words became `const u32 D_mission_overlay_800A6B74[3]`.
- Local types: `struct NiObj`, `NiActor`, `ImpactSlotArgs`, `NpcModelTemplate`, `NpcModelOwner`. Most field
  access is still by raw offset.
- No header fixes needed. The file has no header of its own.

Not attempted (tier B, still assembly): `fireTurretGuidedShots`, `aimTurretAtTarget`,
`npcTurretUpdate`. Their versions of these use symbol aliases.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass (2026-11-30)

**All three assigned functions MATCHED; the file is now fully C** (only the `fake_func_800CA26C` padding stays
`INCLUDE_ASM`) and `check_func.py` ends in `OBJECT MATCH`. No permuter run.

- `fireTurretGuidedShots` (227): first compile score 74 -> 5 -> MATCH (about 15 minutes).
- `aimTurretAtTarget` (326): first compile score 35 -> MATCH (about 10 minutes).
- `npcTurretUpdate` (1151, two jump tables): first compiling draft 231 (1153 insns, frame 0xE8) -> 126 -> 60 ->
  49 -> 27 -> 12 -> 4 -> MATCH, about 70 minutes including a small cc1 test harness.

Rodata: the `INCLUDE_RODATA` lines for `800A6A0C`-`800A6A30` ("megaturdst", "r_tur_dst", "b_ttu_dst",
"i_gtu_hi_dst") and `800A6994` ("a_b") are gone; `swapTurretToDestroyedModel` and the giant use literals (string
merging shares them), and the turret's own strings, both jump tables and all floats come from the compiler.
`800A69A0` ("a") stays `INCLUDE_RODATA`: its only user is `fireTurretSingleLaser`, the last function, but the
string sits before `fireTurretGuidedShots`'s floats, so a literal would be emitted in the wrong place (it was
probably emitted by something defined between `fireTurretTwinLasers` and `fireTurretGuidedShots`, e.g. a
static inline; not pursued).

### Structs (local to the file)
- `struct TurretCtx` (the turret NPC context, `self->unk04`; not malloc'd in message 1): `union TurretFrame frame`
  (Mat4x3 / `TurretVec3 row[4]`: position, forward, up, velocity), mesh 0x30, `struct TurretTmpl *tmpl` 0x34,
  `void *obj` 0x38, `struct meshdef0_inner *mat[3]` 0x3C ("top_tran", "barrel_t", "rohr_tra" or "barrels"; the
  material matrix is `mat[i]->mtx`), `struct meshdef0 *bone[3]` 0x48 (flags 0x4C, pivot `somevector0`, scale
  `somevector1`, quat `somequat0`, offset `somevector2`: the hob.h struct, so no byte offsets), scale 0x54, radius
  0x58, yaw 0x5C, pitch 0x60, `u16 slot[4]` 0x64, out-of-range counter `s32` 0x6C, kind `s16` 0x70 (0 gun, 1 mega,
  2 megaturret, 3 r_tur, 4 b_ttu), state `s16` 0x72 (0 start, 1 active, 2 dying, 3 destroyed), alternating barrel
  `u16` 0x74, turn rate 0x78, recoil phase/offset 0x7C/0x80, timer 0x84, burst count 0x88, audio node 0x8C (0x44),
  sound id `u16` 0xD0, audio-active flag 0xD2.
- `struct TurretTmpl` (dat item, types 0xD/0x1E/0x28/0x41/0x42 -> kinds 0/1/2/3/4): pos/rot/scale, `u16 unk34[]`,
  a union at 0x6C of `s32 health[4]` (per difficulty) and the `struct UnkObjectiveArgs` at 0x70, detail level 0x8C,
  fourth-slot flag 0x90, 0x94 (to updateActorTargetSelection), then a `union { s32 i[]; f32 f[]; } p` at 0x98
  for the per-kind parameters (per-difficulty entries are read at `[gMissionDifficulty + k]` and overlap the
  following words; kind 1's are documented in the struct comment). `fireTurretLasersOrGuidedShots` (kind 4) reads
  the same area shifted by one word.
- `struct TurretOwner` (callback argument, ctx at +4), `TurretPitchLimit` (`gTurretPitchLimits[kind]`:
  up/down limits), `TurretDrawMsg` (4), `TurretHitMsg` (5), `TurretSetMsg` (9, sub-kind 8 = detail change),
  `TurretTypeMsg` (11: returns the dat type).
- `swapTurretToDestroyedModel` now takes `struct TurretCtx *` (its old `NpcModelOwner`/`NpcModelTemplate` views of the
  same object are gone; the field it switches on is the kind at 0x70). The other four older functions still use
  `NiObj`/`NiActor` and byte offsets; they could move onto `TurretCtx` in a cleanup.

### What decided each match
- fireTurretGuidedShots: the `ImpactSlotArgs` local declared first (it is at sp+0x28); the decremented count in
  a new variable (`left = v - 2 / v - 1; *shots = left; if (left <= 0)`; reusing `v` gives `bnezl`); the cue time
  read as `(gMissionDifficulty + tmpl->p.i)[13]` (index-first: `addu idx,base`) while the shot counter is
  `&tmpl->p.i[gMissionDifficulty + 10]` (`addiu 0xC0; addu base,idx`).
- aimTurretAtTarget: the sibling of aimWaterCraftTurrets (npc_water_craft); its two helpers are
  copied as `turretSignedYaw` / `turretSignedPitch`. The `kind == 1 ? 5.0f : 10.0f` ratio is two calls
  (`if (kind != 1) call(..10.0f..) else call(..5.0f..)`, cross-jumped into one): a ternary puts the value in an FPR
  (`lwc1`/`mfc1`), literals in an argument register become `lui a2`. This one change also stopped the 180.0f
  literal from being shared across the whole function.
- npcTurretUpdate:
  - **Statement expression for the line-of-sight test in state 1** (the forward-row rotate/test/restore that
    aimTurretAtTarget also starts with). Target: its `saved`/`m` at sp+0x28/0x38 are reused by the
    dying burst's `pos`/`at`/`vel` (0x28/0x38/0x48), *and* `&m` is kept in s0. Tested with a small cc1 harness:
    block-scope locals are never freed (all five vectors get their own slots, frame +0x30); inline-function
    locals are freed but every `&m` becomes its own `addiu aN,sp,56` (the inline frame base is
    const-substituted); a GNU statement expression `({ TurretVec3 s; Mat4x3 m; ...; ok; })` gives both, slot
    reuse and `&m` in a saved register. Written as the `TURRET_AIM_HAS_LOS(ctx)` macro.
  - `s16 kind` local in message 1: the switches on it then work on a copy (`move a0,s4`, `move v0,s4`); with
    `s32` the decision trees used s4 directly. The mesh-part names are `if (kind == 0 || kind >= 3) rohr else
    barrels` (a switch adds a `bltz`).
  - `(s16)((s16)rand() % 4) + 3` written out: a `static inline s16 randMod(n)` keeps the divisor in a register
    (`div` with traps) even with a constant argument.
  - `fabsfAsm` for every abs. `a = fabsfAsm(..); a += k;` (two statements) writes abs.s straight into the saved
    register; the third value of each spawnDebris1Npc call is written in the call (a shared variable put it in
    one register in both branches, the target has $f2 and $f0).
  - Last diff (score 4): in the megaturret branch, `b = fabsfAsm(..); b += 3.0f;` had its add sunk below the next
    `rand()` call by sched1 (b and the hoisted 3.0f both cross calls, so nothing pins it). Wrapping those two
    statements in `do { } while (0);` makes the loop note pin the add before the call (it fills the jal delay slot).
  - `step = dt * 4.0f` before the recoil test (as in npcWaterCraftUpdate); the inner state-1 switch has `k = 0;`
    before it plus an explicit `case 0: k = 0;` (the target keeps k in a0).
  - Callee prototypes: findMeshInstanceNodeByName `(void *, char *, s32 *)` like the siblings (result cast to the
    material type); `spawnTerrainPointLight(f32 *)` and `spawnTerrainPointLightColored(f32 *, u8)` match their
    definitions in main/npc_cues_emitters.c; `sndEmitterVoiceID(void *)`. Added includes main/random_numbers.h, matrix_frame_math.h,
    random_effect_npcs.h, debris_npcs.h, explosion_effects.h, musyx_synth.h, mission_overlay/object_context_pool.h, slot_action_dispatch.h, levels.h (the file's three local mat34
    prototypes were dropped for matrix_frame_math.h).
  - `(s32)` casts at spawnRandomScaleEffectDefault / spawnExplosionSprite / spawnDebris1Npc (their headers
    take `s32` for what are vector / context pointers), as in the sibling files.

### For the NPC handler family
- Same skeleton as the siblings (1 init, 2 teardown, 3 tick with a state switch and the out-of-range tail, 4 draw,
  5 hit, 9 set falling through into 7 `dispatchSlotAction5IfActive`), plus message 11 (report the dat type). The
  out-of-range tail has no `tmpl->unk88` test here and compiled to the target's `bnel` first time.
- New tricks: (1) a GNU statement expression is a third kind of scope: its locals are freed like an inline's, and
  their addresses are CSE'd into saved registers like the function's own; (2) a `do { } while (0)` around a
  statement pair pins an insn before the next call when every pseudo it uses already crosses calls; (3) a float
  literal chosen by a ternary goes through an FPR, two calls with literals give `lui` immediates; (4) modulo by a
  constant must not go through an inline parameter.
- Harness for frame/scope questions (takes seconds): `mips-linux-gnu-cpp` + `tools/wibo-x86_64
  tools/compilers/gcc281sn/cc1n64.exe -quiet -O2 -G0 -mips3 -mhard-float x.i` on a 30-line test file, then read
  the `.frame` line (`vars=`) and the `addu $N,$sp,K` lines.

Nothing needed outside the file.

## Vec3f cleanup, 2026-12-06

`TurretVec3` is now `struct { Vec3f v; }` (still copyable as a whole); every `&x.x` / `.x/.y/.z` use became `x.v` / `x.v[0..2]`,
including the `gTurretForwardAxis` extern and the `TURRET_AIM_HAS_LOS` macro. Region warnings 21 -> 1. Kept: line 471,
`buildMat34FromFrame(m2, ctx->frame.m, 1.0f)` (48 bytes in a region of 12): the same class as the `submitMeshInstanceIfVisible`
call, the prototype is the orchestrator's; adding an `f32 f[12]` member to `union TurretFrame` did not change it. The file stays
`OBJECT MATCH`.

## Data and bss

Defined `gTurretForwardAxis`, `gTurretShotScale`, `gTurretAimHeightOffsets`, `gTurretPitchLimits[5]` and the pad `D_mission_overlay_8010A5F8`. The 11th float of the pitch-limit run (0.0f at 0x8010A5F4) has no splat label, so it is the filler global `f32 D_mission_overlay_8010A5F4`. `gTurretShotScale` keeps a forward `extern` near the top because functions above the definition use it. `check_func`: OBJECT MATCH.
