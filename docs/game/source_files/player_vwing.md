# mission_overlay/player_vwing (V-wing)

Compiler: default (gcc 2.8.1 -O2) is right; `--try-compilers` was not needed because the first draft of
`playerVwingUpdate` came out instruction-for-instruction identical.

## Result

- `playerVwingUpdate` (297): C written, same instructions as the target. `check_func.py` still shows `DIFF score=10`
  because of relocation names only (see "reloc_addrs lines"). It is a functional match.
- `playerVwingInit` (140): draft, score 12 (see below).
- `playerVwingFireBlaster` (220): draft, score 83.
- `playerVwingUpdateWeapons` (383), `playerVwingUpdateFlight` (620): not attempted (time, and the brief says skip the 638).

## playerVwingUpdate

Built from `playerFalconUpdate` in player_falcon. Differences from the falcon one:
- `rs_malloc(0x30, 0)`, mesh name `"vwing"`, animation list `gVwingCraftAnimList`.
- NPC context: `if (gGameSettingsCheatCodeFlags & 2) ctx = alloc(0.13f, 0.26f, 0xB); else ctx = alloc(0.2f, 0.15f, 1);` then
  `p->unk0BC = ctx;` after the branch. Storing inside each branch puts the `sw` one slot too early.
- Case 4 has an extra block: `if (gGameSettingsCheatCodeFlags & 2) { buildScaleMat34(sp18, 1.4f, 1.4f, 1.4f);
  mat3x4Multiply(obj + 0x28, sp18, obj + 0x28); }` with `f32 sp18[12]` declared inside that block.
- `playerVwingUpdateFlight` and `playerVwingUpdateWeapons` take `*(f32 *)arg2` (a plain `*arg2` converts u32 to float).
- `buildScaleMat34` / `mat3x4Multiply` are declared locally with `void *` (header math_vec_trig.h / 192E0.h use Mat4x3,
  and including math_vec_trig.h clashes with the local orient prototypes). The float args must be a prototype of `f32`;
  without any prototype they are promoted to double.
- Header drift while I worked: `allocateCraftAnimationStateForSlot` now has `(u8 *, u8, struct CraftAnimList *)` in
  craft_animation_slots.h, `releaseMeshInstanceId`, `submitMeshInstanceIfVisible`, `updateCraftShadow` have struct pointer
  parameters in mesh_objects.h / craft_npc_spawning.h. The C uses casts to those types.
- `gSceneViewSlots` is typed locally as `VwingNodeMeta[]` (stride 0x144, `unk4->unk4` is the u16 at +4 of the
  pointed-to struct). This is the same extern player_falcon types as `FalconUpdCam`; both are local views of one symbol, so
  a shared header type would be better.

### reloc_addrs lines needed (check_func shows a name-only DIFF until they exist)

```
rom:0xB9620 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xB9624 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBAC04 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBAC08 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBAD9C reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBADA0 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBAE08 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBAE0C reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBAE90 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBAE94 reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
rom:0xBAED8 reloc:MIPS_HI16 symbol:gPlayers addend:+0x4
rom:0xBAEDC reloc:MIPS_LO16 symbol:gPlayers addend:+0x4
```
(The first two pairs are for `playerVwingInit` / `playerVwingFireBlaster` once they are in C; orient's are at
ROM 0xBA244/0xBA248 in the asm, Init's at 0xB9620/0xB9624.) Add `rom:0xBA244`/`0xBA248` as well when orient matches.

## playerVwingInit (draft, score 12)

All stores and the literal pool (order, rounding: the 0.15 literal is `0.14999999f`, 1/3 is `0.33333334f`) match.
Only a register choice differs: the target keeps `0.2f` (stored to `unk160[1]` and `unk170[1]`) in `$f10`
(allocated before the single-use constants, which then share `$f12`), we put the `20.0f`/`50.0f`/`0.2f`
trio in `$f8/$f10/$f6`. Chaining the two 0.2 stores (`p->unk170[1] = p->unk160[1] = 0.2f;`, placed right after
the 0.15 store) took the score from 29-43 down to 12. Tried: moving the 0.2 stores before/after the 0.25 stores,
a `f32 c2 = 0.2f` local (moves the literal in rodata), moving the 20.0/50.0 stores next to their first use,
splitting vs chaining. Looks like a permuter candidate (statement order of the constant stores).

## playerVwingFireBlaster (draft, score 83)

Structure is right (all calls and branches in order, 217 vs 220 insns). Notes:
- `sp20` is a `Mat4x3` (pos, then two direction vectors at +0x0C, +0x18) filled by `computeAttachPointTransform`; the
  two later quaternion rotations rotate `m[1]` and `m[2]` in place via the temp at `sp70`.
- `sp70` and `sp80` are 16-byte objects in the target frame (use `struct { VwingVec v; f32 w; }`) to get the same
  frame offsets (0x70, 0x80, `u8` at 0x90).
- The target spills the `u8` copy of `arg3` to the stack (`sb a3,0x90(sp)`, `lbu` before the dispatch call) and
  caches `&sp80` in `s2`, `&sp60` in `s0/s1`, `&sp70` in `s0`. Ours keeps arg3 in `s8` and does not cache the
  addresses, which shifts every callee-saved register and the frame (0xC0 vs 0xC8). Declaring pointer locals for
  the three addresses hoists them to the top of the function (worse, score 91).
- Uses the typed header prototype of `computeAttachPointTransform` with casts; the other calls use local `void *`
  prototypes.

## Header fixes

None required for this file. Drafts rely on local prototypes only.

## Depth pass

- `playerVwingInit` (140): MATCH. The chained `unk170[1] = unk160[1] = 0.2f` is split: `unk160[1] = 0.2f` goes
  between the `unk0CC[26]` and `unk0CC[30]` stores, `unk170[1] = 0.2f` right after `unk170[0] = 0.0f`. A grid over
  both positions found the match (earlier spots hoist the last store or give 0.2 the wrong FP register).
- `playerVwingFireBlaster` (220): MATCH. What it took:
  - scale branch: `if (!= 3) { ang *= 0.4f; } else { scale = 0.6f; if (fire_mode != 1) scale = 0.8f; ang *= scale; }`.
    A plain `scale = 0.4f` arm gets turned into `scale = 0.4; if (==3) ...` by jump optimisation.
  - `char *name = "a_b"` temporary (the string address goes through v0, as in player_ywing's playerYwingFireBlaster).
  - `VwingVec *axis = &sp80.v` set just before vec3Cross, so &sp80 lives in s2 across the branches; that fills the
    callee-saved registers and pushes the `u8 arg3` copy to the stack (frame 0xC8).
  - duplicated branch code around `quatFromAxisAngleSafe` (`if (arg0) call; else call;`), found by the permuter.
    The join label stops CSE from reusing the &sp60 pseudo for the two rotations.
- `playerVwingUpdateWeapons` (383): MATCH. Modelled on playerTieInterceptorUpdateWeapons (player_tie_interceptor). VwingState gained
  fields: node[2] at 0x04, obj[2] at 0x0C, angle 0x14, heat 0x18, u8 0x1C/0x1D, counter 0x1E. The second
  `counter++` has to come before `angle += dt * 800.0f`.
- `playerVwingUpdateFlight` (620): draft (see its NON_MATCHING line). Pose blocks are a `poseVwingNode` inline
  (like poseYwingNode in player_ywing, Slot0 rotation only). `0.375f` is passed through a `union { f32 f; u32 i; }`
  local: only that makes gcc build the constant with `lui a1,0x3ec0` (no rodata literal), like the target. The
  `m = &gPlayerCraftMatrices[slot]` load has to come before the sp38 stores. 10.8 is `10.799999f` (0x412CCCCC).
  Left: the `gPlayers[p->unk0B8].inner.unk250[0/3/6]` reads use base gPlayers+0x254 folded into one register
  (a1+0x250, offsets 0/0xC/0x18), but ours uses gPlayers + displacement. Several access forms tried (casts, (u8*)
  offsets, Mat4x3 views, &...->), all identical. The 1.0f/slot load order in the boot-config call is also swapped.
  One permuter run (900 s, about 430 iterations) found nothing better than the base. The inline helper, the
  VW_* macros and the extra externs stay outside the `#if 0`.
- `playerVwingUpdate` now casts `state` to `struct VwingState *` for the update/tick calls (no codegen change).

No header, symbol or reloc changes needed.

## Depth pass (2026-11-30)

### playerVwingUpdateFlight (620): draft, score 9 -> 5; matches after a player.h change

- Fixed in the draft: `v = p->unk0CC[8];` moves above the first `unk250` read (the target loads it between that
  read and its store), and `one = 1.0f;` is assigned before `updatePlayerCraftPhysics(p, dt)` instead of inside
  the boot-config block (the 1.0 load then comes before the `st->slot` load, as in the target).
- Left (score 5): the three `unk250[0/3/6]` reads. The target address is `(idx*0x2A0) + (gPlayers+0x254)` with
  `gPlayers+0x254` derived by CSE from the `gPlayers+4` register (`addiu a1,a1,0x250` in the delay slot, then
  offsets 0/0xC/0x18). That is the RTL of a field reference through an INDIRECT_REF of `&gPlayers[i].inner.unk250`
  whose type is a struct: the whole address sum is expanded in EXPAND_SUM mode (constant `gPlayers+0x254` last),
  and the row offset stays outside, added by get_inner_reference. Every legal spelling with today's
  `f32 unk250[15]` folds the row offset into the constant (`*(unk250 + 3)`, `(*&...unk250)[3]`: c-typeck turns
  an array index on an INDIRECT_REF into pointer arithmetic) or goes through `(gPlayers + reg) + 0x254`
  (`gPlayers[i].inner.unk250[k]`, `(&gPlayers[i])->...`, `(gPlayers + i)->...`, an `f32 *` or `player_struct *`
  local, an extern with a bound). Also tried: `q`-free flags test (needed in the matching form, but worse while
  the reads stay as they are).
- Verified with a scratch copy of include/player.h (not in the repo): with
  `struct PlayerMtx { f32 m[4][3]; } unk250; /* 0x250 */  f32 unk280[3]; /* 0x280 */`
  in place of `f32 unk250[(0x28C - 0x250) / 4];`, the function MATCHES (object match) written as
  ```c
  p = &gPlayers[st->slot].inner;
  if (gPlayers[p->unk0B8].inner.unk180.flags & 1) {
      v = p->unk0CC[8];
      sp48.x = (&gPlayers[p->unk0B8].inner.unk250)->m[0][0];
      sp48.y = (&gPlayers[p->unk0B8].inner.unk250)->m[1][0];
      sp48.z = (&gPlayers[p->unk0B8].inner.unk250)->m[2][0];
  ```
  (no `q` local; the rest as in the draft). The only other users of `unk250` are main/effect_objects.c and
  mission_overlay/mission_flow.c; with these edits both stay `OBJECT MATCH` under the scratch header:
  `inner.unk250[9]/[10]/[11]` -> `inner.unk250.m[3][0]/[1]/[2]` (effect_objects and the mission_flow sprintf),
  `*(struct UnkEffectMtx *)pl->unk250` -> `*(struct UnkEffectMtx *)&pl->unk250`, and
  `startSceneNodeTransitionInline(i, cur, obj, pl->unk250, ...)` -> `(..., &pl->unk250, ...)` (the last two are in
  the handleCameraViewButtons draft). The struct type could also be effect_objects's `UnkEffectMtx` moved to a header.
- A cast of the address to a local 4x3 struct type also matches, but that is a type pun and is not used.
- Not permuted (the remaining difference is a type question).

Orchestrator follow-up (2026-11-30): `player.h` now types `unk250` as `struct PlayerMtx { f32 m[4][3]; }` and
`unk280` as `struct Struct3f`, and `playerVwingUpdateFlight` is enabled (the file is all C).

## Data and bss

Defined: gVwingShotScale, gVwingCraftAnimEntries[4], gVwingCraftAnimList, gVwingCockpitBlasterOffsets VwingVec[2] (typedef moved to the top), D_mission_overlay_8010998C (pad word). No aliases. INCLUDE_RODATA removed: strVwingGlwa, strVwingTrl. Strings in the craft anim table are literals now; their INCLUDE_RODATA lines are gone. check_func.py prints a .data first-difference PROBLEM and 'symbol str...: other objects reference it' because the target relocation names the string symbol while ours names .rodata+offset (tool gap, not a code difference). Checked by hand: rodata size and bytes match, and every string reloc offset equals the original symbol's offset in build/ref.
