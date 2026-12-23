# src/mission_overlay/scripted_actor_effects.c - breadth pass report

Final state: `27 matched in C, 11 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2, no override).
The count of 11 still in asm includes the `fake_func_800FA248` padding.

## Matched (9 new)
| function | insns | notes |
|---|---|---|
| dispatchEffectByActorType | 41 | plain switch on unk112 |
| spawnNpcAnchoredEffectSlot | 54 | local `struct UnkSlotEvent5` (u16 x4 + s32) for the slot-5 event |
| load_model_animation | 59 | needs `extern u8 gModelAnimationCacheNames[]`. The asm uses that symbol, not `D_8010C4A0+4`. The slot is `(void **)(D_..._8010C4A4 - 4 + off)`, and `load_asset` goes into a temp before the store |
| syncType1ActorFrameToAnchorIfZeroGate | 80 | 0.5f is a C literal now, so I deleted `INCLUDE_RODATA(D_mission_overlay_800A8F64)`. The 2 trailing garbage/padding words after it (0xAFBF002C, 0xAFBE0028) are kept by a small top-level `__asm__(".section .rodata ...")` at the end of the file. `ang *= 57.29578f; f->unkE4 = ang;` (reusing the variable) was needed |
| initActorAsType1WithAnchor | 82 | `s->unk104 = 0;` must sit between `s->unk2C = ...` and `s->unk30 = arg3 * s->unk2C;`. That store between them is what produces the target's early swc1 + mov.s reload copy |
| initActorAsType1 | 133 | same trick as above |
| initActorAsType4 | 205 | same mov.s pattern: `s->unkE0.f = item->unk1C; s->unkD4.f[0] = ...; ... - s->unkE0.f * 0.5f` (re-read the field after another store) |
| pickObstacleAvoidanceDirection | 462 | 3x3 grid search. Keys: four separate `f32 mN[3]` arrays, not `f32 m[4][4]`; separate temps v0/v2 for the column values; use `(6 - i)` inline, not an `opp` variable (otherwise gcc hoists 6 into an s-reg); `best < threshold` comparisons |
| fillObstacleGridFromPitchedHit | 529 | f32 -> u8 stores into `struct UnkEffectGrid` cells. The averages must be `((f32)a + (f32)b) * 0.5f` |

## Drafts (`#if 0 // NON_MATCHING`, all compile when enabled)
- **resolveScriptedNameTokenList, score 31**: regalloc swaps arg1/str (s1/s2), and case 3 `idx <= 0` becomes blezl instead of blez plus a separate tok++ block. If it ever matches, the jump table and the 180.0f literal come from the compiler, so check .rodata order.
- **runActorEffectCommand, score 26**: only the shared `slotDispatcherIter(arg0->unk198, 9, &ev)` tail differs. In the target, cases 0x1A and 0x20 set a0/a1 themselves and jump straight to the jal; my `goto dispatch` lands before the argument setup, and direct calls per case either don't merge or merge too much. Learned along the way:
  - the header conditions read through a user-variable copy `c = cmd` (that copy is s1);
  - cases 0x1B and 0x1C read p[2] through a pointer copy inside a static inline (`applyRampCmd`, `applyScaleCmd`);
  - case 0x22 uses copy `c2` for everything after the first test.
- **executeActorType2Effect, score 19**: regalloc only. f0/f2 are swapped in `d[] = vel + pos - target->pos` and in the `fabsf(((f32)(rand() & 0x7F) - 64) / (64 / x))` spread expressions. Tried an inline helper for d[] and for the spread (worse), operand-order swaps (helped a little), and a ternary/if for the sign (`r = (rand() & 1) ? ang : -ang` with ang reused fixed one part).
- **executeActorType3Effect, score 17**: same regalloc issue as Type2. The box-side switch uses cases written as `1, 2, 1|4, 2|4, 4, 8, 1|8, 2|8` (source order, confirmed by literal order). The turn block is shared through a `goto turn` (only one 180.0f literal). The a[2]/a[0] store order per case matters.
- **computeRandomizedOrientationFrame, score 38**: remaining problems:
  - the `target = s->unk64` copy (mov.s) is missing;
  - f0/f2 regalloc around the fabsf spreads;
  - in the unkA0 block the 10.0f literal must come after 120.0f in rodata and be held in fs0 across both branches. I used `ang = 10.0f;` before the if; literals inside both branches are worse.

  Write the `x == y` blocks as `if (x != y) {...} else {...}` (that gives the bc1tl layout) and put the reset path at the end via `goto reset`.

## Not attempted
- checkObjectiveHandles (89): an old hand-worked `#if 0` exists, not in NON_MATCHING format. Skipped per the brief.
- Over 600, skipped per the brief: probeActorObstacleGrid (743), fillObstacleGridFromHit (819), executeActorType1Effect (888), executeActorType4Effect (1119).

## Local structs, externs and prototypes added (all in the .c)
- Structs: UnkSlotEvent5, UnkScriptToken/Block/Owner/LevelItem/Actor, UnkType1Src, UnkType1Anim (type-1 view of actor+8), UnkType1Frame, UnkType4Item, UnkType4Sub, UnkVec3f, UnkVec4f, UnkNpcFrame (pos/fwd/up/vel, which is what getNpcFrame returns), UnkType2Target, UnkType2Sub, UnkOrientState, UnkEffectGrid (scale/threshold + `u8 cells[7][3]` at +0x10; the same layout is the `arg3` of fillObstacleGridFromHit/B and actor+0x50 in pickObstacleAvoidanceDirection), UnkEffectCmd/Event/Actor, UnkScriptCursor, union UnkWord.
- I moved the existing `struct UnkType1RampTarget/UnkType1Ramp` definitions up the file. They are unchanged, just defined before first use.
- Prototypes are declared locally to match the asm:
  - `u8 returnZero_800F3258(owner*, s32)`. The header `mission_overlay/npc_actor_helpers.h` declares it `(void)`, but callers pass two args and use the result as u8. The header is not included here, so there is no conflict.
  - `u16 findNpcHitAlongVelocityExcluding(void *, u16, f32, u16, u16, s32)`.
  - `sampleTerrainHeightAtWorldXz(f32, f32, void *, s32)`; `rand` returns u16.
- Externs: `gModelAnimationCacheNames` (u8[]), `gActorType4NameMsg` (cursor struct), `D_main_bss_80138058`, `gNpcCategoryHeadCollidables`.

## Reusable tricks
- A **mov.s copy after a store** (`swc1 fX, off(s)` then `mov.s fY, fX` then an op) comes from re-reading a just-stored field with *another store in between*. For example `s->a = expr; s->b = 0; s->c = k * s->a;` reproduces it.
- **Literal sharing across branches** suggests a hoisted variable, but for 10.0f in computeRandomizedOrientationFrame I could not reproduce the exact order.
- **Pointer copies in a register** (`move v1,s0` in a delay slot) are user-variable copies such as `struct X *c = cmd;`, or a static-inline parameter that is read late.
- **Separate induction registers per row** mean separate 1-D arrays, not one 2-D array.
- **Unsigned float -> u8 stores** produce the 2^31 compare/subtract/or sequence; one 2^31 literal per conversion.

## Needs from the orchestrator
None. No Makefile, yaml or header changes are required.

## Depth pass

Final state: `32 matched in C, 6 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2). The file now
defines the standard `fabsfAsm` helper (worker brief form) right after the includes.

### executeActorType3Effect (425) and executeActorType2Effect (326): MATCHED
Two fixes, the same in both functions:
- The rand()/fabsf spreads use `fabsfAsm`, written base first: `s->unk18 = s->unk24 + fabsfAsm(...)` and
  `ang = s->unk1C + fabsfAsm(...)`. fabsfAsm alone went from score 17 to 9; the operand order fixed the add.s.
- d[] needs a dedicated temporary for vel, so that vel is loaded first while pos+vel stays in f0:
  `t = ctx->vel.v[0]; d[0] = ctx->pos.v[0] + t - s->target->pos.v[0];` (one new `f32 t`, reused for all three
  components). Writing `pos + vel` gives the right registers but the wrong load order. A stored temporary
  (`d[0] = vel; d[0] = pos + d[0] ...`) adds a store. Reusing `r` or `ang` as the temporary breaks other registers.

### runActorEffectCommand (279): MATCHED
Drop the `goto dispatch` and write `slotDispatcherIter(arg0->unk198, 9, &ev)` in each of cases 0x1A, 0x20 and 0x22.
Cases 0x1A and 0x20 end with `return 0;`, and case 0x22 ends with `break;`. The break makes 0x22's copy the one
cross-jumping keeps, which gives the target's "set a0/a1, jump to the jal". Measured: all three `return 0` scored 34,
all three `break` matched, and 0x1A/0x20 `break` with 0x22 `return 0` scored 31.

### resolveScriptedNameTokenList (147): MATCHED
- `tok++` belongs at the end of the loop body (`for (i = 0; i < 8; i++) { ...; tok++; }`), and the old
  `continue`s become `break`s out of the switch. In the old form the `idx <= 0` branch targeted the
  LOOP_CONT label, so reorg predicted it taken and used blezl. The body-end `tok++` is the separate block the target
  has. Score 31 -> 22.
- The s1/s2 swap went away with a parameter copy: the parameter is named `actor`, and the first line is
  `struct UnkScriptActor *arg1 = actor;`. Things that did not help: `(char *)(tok->strOffset + (s32)arg1->unk24)`,
  `register char *str`, `&arg1->unk24[tok->strOffset]`.

### computeRandomizedOrientationFrame (501): MATCHED
Starting from the breadth draft (38), in order:
- `if (s->unk64 != 0.0f) target = s->unk64; else target = s->unk60;` (an if/else or a ternary) gives the
  `mov.s` copy and the redundant-load skip at the top (-4).
- `s->unk90 = s->unk84 - s->unk94;`: re-reading the just-stored unk94 orders the unk80/unk84 loads correctly.
- `diff = fabsfAsm(s->unk9C - s->unkAC);` and `t = floatModulo(s->unkAC + diff, 360.0f);`: reading unkAC (just
  stored from unk98) keeps unk98 in f12 with no copy.
- The `t < 90` block has no variable. The expression is written out twice:
  `if (s->unk14 * (s->unk7C * (s->unk48 * 0.25f)) < 90.0f) off.v[1] *= cosf(<same> * 0.017453292f);`. CSE
  shares it, and it stays in f2.
- First spread: a block with two fresh locals,
  `{ f32 x = (... rand ...) / 160.0f; f32 k = 0.1f; r = fabsfAsm(x) + k; }`. This loads 0.1f before the
  abs.s (the asm is a scheduling barrier) and keeps r in f2, so the add.s lands in the bc1f delay slot. Using
  function-wide variables for x/k pulls in callee-saved registers. `r = 0.1f; r += ...` before rand() crosses the
  call.
- unkA0 block: a block-local `{ f32 k = 10.0f; s->unkA0 = 120.0f; if (...) ang = fabsf(...) + k; else
  ang = -(fabsf(...) + k); }`. With `ang = 10.0f` itself as the base, the scheduler always put the 10.0f load
  first, whatever the statement order. With a separate k it comes after the 120.0f load, matching the target.
  These two spreads keep the builtin fabsf.
One permuter run (score 15 base) was started and then stopped when the hand version matched.

### probeActorObstacleGrid (743 in the queue, 721 in check_func): NEW DRAFT
Full draft at score 51, under the INCLUDE_ASM line. Its local `struct UnkProcEffectSub` / `UnkProcEffectActor` and
the prototypes for `raycastTerrainAndNpcs`, `buildMat34FromFrame`, `mat3x3InverseInto`, `rotateVec3ByMat3x3`,
`quatMultiply` and `fillObstacleGridFromHit` sit just above that line. Instruction count, frame (0x1B0),
stack layout, rodata and everything after the loop already match. What still differs is regalloc inside the
`for (i = 0; i < 3; i++)` loop: the target has normals giv s0, i s3, flags giv s4 (shared with `mode`), dist giv
s5, &dir s6, &axis s7, &q3 s8. Ours ranks the hoisted &dir/&axis above the flags/dist givs.
What got it there:
- The NPC frame is copied whole (`fr = &f; *fr = *ctx;`) after the call, and is read only through `fr`. That is
  the s2 base. Assigning `fr` before getNpcFrame moves the s2 setup.
- The loop indexes the arrays (`flags[i]`, `normals[i]`, `dist[i]`), including `&dist[i]` in all three cases.
  CSE folds i = 0 in case 0, which makes case 0 use the spilled giv base registers, as in the target. Explicit
  pointer variables do not.
- The flags argument is a `u8 mode = 1` that all six loop-part calls share (this gives the andi + spill).
  `default: continue;` is better than having no default.
Tried with no gain: declaration order, `i <= 2`, `*(flags + i)`, an inline helper for the `init` block (it takes
`&init`, which changes the frame), an inline helper for rotate+raycast (adds 20 insns), and a literal 1 in the
first call. One 900 s permuter run (-j 1) got 535 -> 290 on its own scale. Its candidate (`nv = &normals[i]`
used in case 1) scores 54 in check_func and changes an instruction, so I did not keep it.

### Needs from the orchestrator
None.

## Port from build-check

Final state: `35 matched in C, 3 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2).
All three tier A functions matched. No new inline asm, headers or externs.

- **checkObjectiveHandles (89)**: their body unchanged. `for (i = 0, e = simpleCheckHandles; i < 0x30; i++, e++)`
  gives the target's separate counter, base pointer and `base+0xD` pointer (the "negative offsets" the old draft
  note described). Indexing `simpleCheckHandles[i]` scored 50. The `unk07 == 1` test reads the count at
  `objectiveCountIndex - 1` (offset 6); the old draft used `unk07 - 1`. The old non-standard draft is deleted.
- **fillObstacleGridFromHit (776)**: their body, translated by offset onto `struct UnkEffectGrid`
  (`o[N]` -> `cells[(N-0x10)/3][(N-0x10)%3]`) in the style of our matched ...GeometryB: one `f32 v[8]`
  (their `a[4]` = v[0..3], `b[4]` = v[4..7]), their `(u32)` casts on the f32 -> u8 stores dropped. First try.
- **probeActorObstacleGrid (721)**: our score-51 draft plus one idea from theirs. The
  `if (flags[i] & 1) { rotate; fillObstacleGridFromPitchedHit; }` block, previously shared after the inner switch,
  is written in each of cases 0, 1 and 2 before the `break`. The emitted code is the same size (cross-jumping).

Reusable trick: for a pure register-order mismatch, `cc1n64 -dl -dg` (run in a scratch directory on the
preprocessed file) prints each pseudo's reference count, live length and hard register. Global-alloc priority is
about `floor_log2(refs) * refs / length`, with refs weighted by loop depth. Code that cross-jumping later merges
still counts once per source copy, so duplicating a shared tail into each `case` raises the priority of the
registers it uses.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Depth pass: giants

Final state: `36 matched in C, 2 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2). The two
left in asm are `executeActorType4Effect` (a complete draft that is blocked only by a stray label, below) and the
`fake_func_800FA248` padding.

### executeActorType1Effect (858 in check_func, 888 in the queue): MATCHED
The build-check fork has it as `executeActorType1EffectS` (an `__asm__("executeActorType1Effect")` alias, between
`runActorEffectCommand` and `executeActorType2Effect`). Ported its body onto this tree's types:
- `struct UnkType1Src` and `struct UnkType1Anim` moved above the function (they were defined after it) and filled
  in: `UnkType1Src` gains `unk40`..`unk50` and `unkD8`, and `unk2C` is now a `struct UnkType1Event *`
  (`{ f32 time; u16 unk4; u16 cmdIdx; }`, stride 8). `UnkType1Anim` gains `unk4C`, `unk54`..`unk5C`, `unkE4`,
  `unkEC`, `unkF0`, `unkFD`, `unk100`; `unk18` becomes a `struct UnkVec3f` (the ground normal), `unk28` a
  `struct UnkType1Src *` (next source), `unk34`/`unk3C` `s32`, `unk104` `f32`, `unkD0` a `struct UnkVec3f`.
  `initActorAsType1` and `initActorAsType1WithAnchor` were adjusted to the new field types (same code, still MATCH).
- `struct UnkSlotEvent5` moved up; `UnkType1Actor` gains `unk1A4`. New local `struct UnkType1CmdRef` and a
  `struct UnkType1LevelDat *gLevelDat` view (type-7 table at +0x3C).
- The `INCLUDE_RODATA(D_mission_overlay_800A8BB8)` line is gone: it is the `{0, 1, 0}` initializer of the local
  `up` vector, which the compiler now emits.
- The return type is `s32` (the in-file prototype before `dispatchEffectByActorType` was changed to match).
- The only non-trivial step: the command table address must be written `(u8 *)p + (p->unkD8 + 0xD4)`.
  `(s32)p + (...)` folds into `(p + 0xD4) + unkD8` (score 5).
- `(u8)` cast on the `resolveScriptedNameTokenList` result (the target masks it with `andi 0xFF`), with a comment.

### executeActorType4Effect (1079 in total): NEW DRAFT, code identical, BLOCKED on a stray label
The fork has no C for it. A full draft is under the `INCLUDE_ASM` line. Its local structs (`UnkType4Event`,
`UnkType4Cam` + `gPrimaryViewCamera`, `UnkType4Npc`) sit just above that line. `UnkType4Sub` was filled in
(the `union UnkType4Vec` fields `unk00`/`unk0C`/`unk70`, `unk40`/`unk44`, `unk7C`..`unk96`, `unkE0.a[3]`, `unkF0`,
`unkF4`..`unk100` as `f32`; `unkEC` is `s16`, read with `lh`). `initActorAsType4` still matches. The file now
includes `main/craft_npc_spawning.h` and `main/matrix_frame_math.h`.

Why it is still a draft: the target `.s` has `alabel D_mission_overlay_800F93B0` 0x1018 bytes into the function.
`check_func.py` therefore splits the target into `executeActorType4Effect` (1030) and `D_mission_overlay_800F93B0`
(49), and the draft scores 50 with that symbol MISSING. With the label folded back in (a scratch wrapper around
`check_func`), the function MATCHES and the object is `OBJECT MATCH`, rodata included.
The label comes from padding, not from code: `fake_func_80103D08` in
`mission_overlay/level_objective_handling/lv_4.c` (ROM 0x104908) holds the words `3C058010 24A593B0`, which read as
`lui a1,0x8010; addiu a1,a1,-0x6C50` = 0x800F93B0. splat takes that as a reference and puts a label inside
executeActorType4Effect (it is also listed in `undefined_syms_auto.txt`). No other ROM word refers to 0x800F93B0.

What decided the match (score 220 at first compile, then in order):
- `probeActorObstacleGrid(arg0, dt)` and `pickObstacleAvoidanceDirection(arg0, dt, &a, &b)`. In the
  target both get `dt` in `a1` via `mfc1`, so the original callers saw an `f32` second parameter. Both are called
  through a cast function pointer, with a comment (a direct `jal` is still emitted).
- `dir` (the pickObstacleAvoidanceDirection result) is `u32` (`sltiu 8`).
- `vel = &s->unk98` goes in the else branch, not before the `if` (it is the `addiu s8` in the bnez delay slot).
- The shape dispatch is `if (s->unkEC != 0) switch (s->unkEC) { case 2: ...; case 1: ...; }`. That gives the
  target's `beqz` / `beq 1` / `bne 2` chain with case 2 laid out first. A plain switch with `case 0` gives a
  balanced tree.
- Case 2: `if (lvl < r) { s->unkF2 = 0; } else { s->unk0C.v = s->unkD4.v; }` written out. A `goto snap` there
  cross-jumped with case 1's tail (score -10).
- `s->unk2C = 0.0f` is ONE store after the inner `if (s->unk96) {...} else {...}`. With a store in each arm, CSE
  stores the compare's zero register (`swc1 $f4`) instead of `sw zero` (score 51 -> 20).
- Speed ramp: `s->unk3C > s->unk20` (not `s->unk20 < s->unk3C`), `s->unk3C != s->unk18`, and
  `s->unk3C = s->unk18; if (s->unk3C < 1.0f)` (it reads the just-stored field). These fixed the f0/f2 choice, and
  through it an unwanted cross-jump of `s->unk20 = s->unk3C` (72 -> 51).
- The max of unk30/unk2C is the ternary `lvl = (s->unk30 < s->unk2C) ? s->unk2C : s->unk30;`. It reloads both
  fields as the target does.
- The final roll clamp: `if (fabsfAsm(ang) > s->unk24 * dt) { f32 lim = s->unk24 * dt; if (ang < 0.0f) lim = -lim;
  ang = lim; }`.
- Statement orders found by enumeration: the ground block is `unk0C.f[0], unk0C.f[1], unk0C.f[2], unk24` (10 of 24
  orders tried), and the prologue is `s = ...; grid = ...; ctx = getNpcFrame(...)` (6 orders).
- 0.5f is a literal in each use (CSE keeps it in fs2); a `half` variable hoisted its load above the call.

### Needs from the orchestrator
- Remove the stray label `D_mission_overlay_800F93B0` (it comes from the padding words of `fake_func_80103D08`,
  ROM 0x104908/0x10490C). For example, add `D_mission_overlay_800F93B0 = 0x800F93B0; // ignore:true` to
  `symbol_files/ignored_symbols.txt`, or a reloc override for rom 0x104908/0x10490C, then re-split and check that
  `executeActorType4Effect.s` no longer has the `alabel`. Then enable the draft (delete the `INCLUDE_ASM` line and
  the `#if 0` / comment / `#endif`); it should be an exact match.

Lesson for giants: when check_func shows a `D_*` symbol MISSING inside your function (an `alabel` in the `.s`),
fold it in with a small wrapper around `check_func.Elf.functions` to score the real function, and trace the
reference with a ROM scan for `lui X,hi; addiu/lw X,lo`. Here it was a `fake_func` padding word pair.

**Orchestrator (2026-11-30):** `D_mission_overlay_800F93B0 = 0x800F93B0; // ignore:true segment:mission_overlay` in `symbol_files/ignored_symbols.txt` removed the stray label; after the re-split the draft matched unchanged and `executeActorType4Effect` (1079) MATCHES.

## Data and bss

Defined in C: bss `gActorType4NameMsg`, `gModelAnimationCache[16]`, `simpleCheckHandles[0x30]`.
`include/level_objectives.h` already declares `simpleCheckHandles` with `extern`, and gcc emits common symbols in
order of first declaration, so the header's declaration put it first in `.bss`. The two structs
(`UnkScriptCursor`, `UnkModelAnimation`) and the two other definitions therefore sit before
`#include "level_objectives.h"`; `simpleCheckHandles` is defined next to `checkObjectiveHandles`.

## Aliases

- `gModelAnimationCacheNames` is `gModelAnimationCache[0].name`, the bytes at +4 of the 0x240-byte cache. In
  `load_model_animation` it is now `gModelAnimationCache[freeSlot].name`, and the slot pointer is
  `&gModelAnimationCache[freeSlot].anim`. Still MATCH.

`OBJECT MATCH`.
