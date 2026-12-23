# npc_debris_field

## Port from build-check

Source: fork MikeSemicolonD/rogue_squadron64, branch build-check (b470215). File ends in OBJECT MATCH.

- Matched: initDebrisFieldObject (106, with `fabsfAsm`), advanceDebrisFieldSway (100).
- Local types: `NpcDebrisTemplate`, `NpcDebrisContext`, `NpcDebrisSlot`, `NpcDebrisParent`, `NpcDebrisVec3`.
- `gMissionDifficulty`-indexed reads of template+0xC8 need the index-first form `(i + (s32 *)tmpl)[0x32]`.
- Context offsets 0x58 and 0x5C are cleared as integers in the init (`sw zero`) and used as floats in the spin update,
  so they are int/float unions.

## Depth pass (2026-11-30): giant trial

**npcDebrisFieldUpdate (886 insns, jump table) MATCHED.** The file is now fully C and ends in `OBJECT MATCH`.
Both `INCLUDE_RODATA` lines are gone (the `"-"` string, the jump table and all 20 float literals come from the
compiler); the three garbage words after the last literal (`0x00000000, 0x2404004B, 0x0C01E9C9`) are emitted by a
`.word` block at the end of the file.

Score history: first compiling draft 176 (890 insns) -> 22 (886 insns, after three structural fixes) -> MATCH.

Structs (all local to the file; the two earlier functions were rewritten onto them and still match):
- `NpcDebrisContext` (0x104, `rs_malloc`ed in message 1/8): `union NpcDebrisFrame frame` at 0 (a `Mat4x3` whose rows are
  position, forward, up, velocity; also viewable as `struct NpcDebrisVec3 row[4]` for the 12-byte struct copies), mesh
  0x30 (`struct MeshInstance *`), tmpl 0x34, object 0x38 (`void *`), radius 0x3C, four NPC slot ids
  0x40-0x46, out-of-range counter 0x4C, health max/current 0x50/0x54, spin state 0x58-0x68, saved forward/up 0x6C/0x78
  (now `struct NpcDebrisVec3`, which removed the old `*(struct NpcDebrisVec3 *)` casts), audio node 0x84 (0x44
  bytes), audio-active flag 0xC8, state 0xC9 (0 idle, 1 active, 2 spinning, 3 destroyed), `struct GlowNode` 0xCC
  (copied from main/debris_npcs.c, size 0x38).
- `NpcDebrisTemplate` (the level dat item): pos 0x10, rot 0x1C, scale 0x28, `u16 unk34[]` (passed to
  checkDatTriggerZoneCrossings), mesh name 0x5C, health s32 0x6C, two `struct UnkObjectiveArgs` (6 words, same
  layout as mission_overlay/npc_actor_helpers.c) at 0x70 (on death) and 0xB0 (on shield/hit-count depletion), out-of-range-destroy
  flag 0x88, name offset 0x8C, `initActorAsType1` floats 0x90-0x9C, 0xA0, detail level 0xA4, 0xA8, 0xAC, `s32 unkC8[4]`.
- `NpcDebrisParent` (spawn record when slot flag 0x20 is set): name, kind (`u8` at +2), pos pointer, template.
- `NpcDebrisHitMsg` (message 5) and `NpcDebrisSetMsg` (message 9).
- `self` is the header's `struct D_80130BB8_type *` and `msg` is `u16` (the `npc_update` typedef).

What decided the match (each one was a visible difference in an earlier draft):
- Message 3's inner `switch (ctx->unkC9)`: an explicit `case 0: break;` (for the target's decision tree: ==1, <2,
  ==2, ==3) and `case 2` written last, after `case 3`, so its block sits just before the shared tail. Both were
  changed in one step, so it is not known whether each is needed on its own.
- The out-of-range counter is `if (tmpl->unk88 == 0 || isNpcWithinActiveReferenceRange(..) != 0) unk4C = 0; else if
  (++unk4C >= 0x15) { destroy; return 1; }`. The `&&`/else and the three-way `else if` forms both give a `bnezl`
  instead of the target's `beqz` + `j` with the store in the delay slot.
- The name pointer: `(char *)(tmpl->nameOffset + (s32)tmpl)`. Both `(char *)tmpl + off` and `off + (char *)tmpl`
  give `addu s5,s2,v0`; the target has `addu s5,v0,s2`.
- Message 9's sub-kind is an `s32` local (a `u8` local adds an `andi`), and `ctx->unkC9 = kind;` stores it from the
  saved register (the target's `sb s0`).
- The slot table `gNpcCategoryHeads` is indexed by element (`[tmpl->unkA4 == 1 ? 0x17 : 0x16]` and so on): gcc
  folds the scaling into the selected constants and emits exactly the target's `li 0x2C/0x2E; addu`, so the
  byte-offset `*(u16 *)(o + b)` form other files use is not needed here.
- `*(gMissionDifficulty + tmpl->unkC8)` (index-first on the array field) gives `addu (idx, base)`; `unkC8[idx]` gives
  the operands swapped. This also replaced the old `(gMissionDifficulty + (s32 *)tmpl)[0x32]` in
  initDebrisFieldObject.
- Everything else (register allocation of s2-s7, the reloads of `ctx->tmpl` between stack-argument stores, the
  hoisted 2.0f/64.0f, `fabsfAsm` in the debris loop) came out right from the plain C.

Casts used only at call boundaries where the shared headers name the same object with different forward-declared
types: `(void *)ctx->audio`, `(void *)ctx`, `(struct UnkPooledObject **)&ctx->object`, `(void *)initDebrisFieldObject`,
`(s32)vec` for the `s32` parameters of spawnDebris1Npc/spawnExplosionSprite/spawnRandomScaleColoredEffectAltVariant
/dispatchSlotAction5IfActive. No field is accessed through a different struct type.

Advice for the next giant (timings for this one, wall clock):
- Reading the .s, the m2c draft, the brief and the tank-droid sibling (npcTankDroidUpdate in npc_tank_droid.c has the same
  init / damage / detail-change code): about 20 minutes. Finding a matched sibling handler was worth more than m2c:
  m2c got the control flow, the sibling got the idioms (slot-table selection, the `ctx->tmpl` reloads for stack
  arguments, the rand/fabs debris loop).
- Writing the whole draft in one go with typed structs from the start, checking every called function's prototype in
  `include/` first: about 25 minutes, and it compiled first time at score 176. Typing the structs up front meant no
  struct rework later.
- 176 -> match took three check runs (about 10 minutes). With a giant, read the diff for *structure* first (the
  instruction-count deltas: switch decision trees, block order, branch-likely vs branch+jump); register allocation in
  a handler this size fell into place once the structure was right, so no permuter run was needed.
- `check_func.py <file> <func>` output for a giant is long; filter out the `... matching ...` lines and the
  `warning:` lines and look only at `!`/`<`/`>` rows.

## Vec3f cleanup, 2026-12-06

NpcDebrisVec3 became struct { f32 v[3]; }; rotateVec3ByQuat now takes unk6C.v / unk78.v / out.v; 2 region warnings fixed. All functions still match.
