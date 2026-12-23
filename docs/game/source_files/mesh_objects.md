# mesh_objects.c report

Compiler: default (gcc 2.8.1 -O2), no override. Final: `29 matched in C, 8 still asm, 0 not matching` / `OBJECT MATCH`.

## Matched (9)
processMeshTreeExcludingList (51), isHobObjectLoaded (67), getHobObjectByName (80), meshdef1_offset_convert (86),
releaseFlaggedMeshInstanceMeshes (117), releaseMeshInstance (119), instantiateNamedMeshInstance (132),
computeAttachPointTransform (135), computeNamedAttachPointTransform (157).

## Drafts (5, all `#if 0 // NON_MATCHING`, all compile when enabled)
- initMeshObjectTables, score 2: only scheduling. `li a0,24` comes before `move v1,v0` (the 0xFFFF copy) ahead of
  the hash-map clear loop. Already tried: separate loop vars, do-while, a u16 temp, reading the value back from
  hobObjectListTailNextIndex, `hobObjectListItems[0x5F].nextIndex` (wrong reloc symbol). Tricks that did help: `i = 0x5F; p = &arr[i]; for (; i >= 0; i--) *p-- = i;`
  and `i = 0x60; gMeshInstancePoolFreeCount = i;`.
- instantiateHobObjectByName, score 4: only the inner meshdef1 link loop. The target emits `m += 92` before the `*offs` load and
  puts the constant 4 in t2. What fixed the rest: reusing one var for the name sum, the compare index and the outer counter, and another for the
  hash index and the clear-loop counter. Also index `n0[i]`, not a walking pointer (a pointer caused a spill). Malloc size
  `c0*0x4C + 0xC + c1*0x5C`. Then `bshort++` followed straight away by `inst->object_entry = ...`.
- setMeshInstanceLodAndRebuildNodes, score 28. submitMeshInstanceIfVisible, score 28. selectMeshLodAndSubmitForRender, score 36.
  All three share one block: the meshdef1 node rebuild (selectMesh and addNpc inline it; the inline copy is
  `static inline rebuildMeshInstanceNodesInline`, kept active above submitMeshInstanceIfVisible and never emitted on its own).
  Key finding: the target hoists the `&m->unk08` induction pointer before the OUTER loop. That only happens when the inner
  loop is written with `goto` (not do/while), so loop.c treats the outer loop as innermost. With that the structure is
  right. What remains is register rotation (offs/count/i/n/prev) plus the same `m += 92` before `*offs` scheduling seen in
  instantiateHobObjectByName. Sharing one `void *tmp` for prelude and `next`, plus `s32 count`, got `next` into the right register.
  Everything else in selectMesh and addNpc matches: releaseMeshInstanceId inlined by hand, the two-call
  setMeshTreeFlags if/else, `lod = 0` after the transform call, and the bucket-assignment code duplicated
  per branch. A fix to the shared rebuild block probably matches all three. That is a good permuter target.

## Not attempted
- applyMeshdef1AnimColors (423, float): an older `#if 0 / #else INCLUDE_ASM` draft from an earlier pass is already there. Skipped per the brief.
- load_hmt_and_hob (594): out of time.

## Local declarations added (all in mesh_objects.c)
- `struct UnkMeshExcludeEntry {meshdef1 *mesh; u32 unk4, unk8;}` (12-byte exclusion list, used by
  processMeshTreeExcludingList and meshdef1_offset_convert arg4).
- `struct UnkHmtTexNode {u8 name[6]; u8 meshIndex; u8 count;}` (name-tree node at object_entry+0x30, i.e. unknown_offsets[2];
  entries are 36 bytes each).
- `struct UnkRenderCtx {meshdef0_inner *head; pad; f32 unk28;}` (render list for selectMesh/addNpc).
- externs: hobObjectListTailNextIndex (this is &hobObjectListItems[0x5F].nextIndex, referenced by its own symbol), gVisibilityBucketEvenCount/E4,
  gMeshInstancePoolFreeList[0x60], gMeshInstancePoolFreeCount (u8), gMeshInstancePoolUsedCount, gFrameCounter, gCinematicActive (u8).
  The externs for gMeshInstanceIdFreeTop / gMeshInstanceIdFreeList moved to the top of the file.
- Prototypes: processMeshdef1ForLod(meshdef1*, s32, s32), isSphereInViewFrustum (moved above its first user).
- Added `#include "main/192E0.h"` (zmemcpy, mat3x4Multiply, ...) and `"main/matrix_frame_math.h"` (buildMat34FromFrame).

## Type notes / header suggestions
- mesh_objects.h `isHobObjectLoaded(char*)` is fine. The real signatures I used are `instantiateNamedMeshInstance(u8*)` returning
  MeshInstance*, `instantiateHobObjectByName(u8*)` returning the same,
  `computeAttachPointTransform(MeshInstance*, u8*, s32, f32 *out[9], Mat4x3, s32)`, and
  `computeNamedAttachPointTransform(inst*, u8 *name or NULL, s32, s32 *index, f32 *out, Mat4x3, s32)`. Callers in world_devastator.c and debris_npcs.c
  declare these loosely.
- object_entry: 0x3C (`afloat_list[0]`) is really a u32 frame stamp, and 0x30 (`unknown_offsets[2]`) is the name-tree pointer.
- `MeshInstance.unk08` is a u16, but the code also reads it as a u32 together with unk0A/unk0B (`& 0x10010000`, `& 0x8FF00`).
- The meshdef1 prelude offsets are relocated pointers to meshdef1 at runtime.

## Reusable tricks
- Hash lookup by name (used 4x in this file): `while (i < 16 && name[i] && name[i] == e[i]) i++; if (name[i] == e[i]) break;`,
  with `u32 idx`. A `u16` idx adds `andi`.
- Loads that appear early need source order, not scheduling: read `oe = item->object_entry` right after zmemcpy.
- For inst-relative relocation `(u8*)inst + ((u8*)p - (u8*)src + 0x58)`, u8* arithmetic stops gcc folding `inst+0x58` into an existing reg.
- `if (a != NULL && b != 0) x = a; else {...}` gave the right block layout where `if (a == NULL || b == 0)` did not.
- A goto-based inner loop makes loop.c strength-reduce inner-loop addresses at the outer-loop level.

## Depth pass

Final: `32 matched in C, 5 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2). Three new matches,
three drafts improved 28/28/36 -> 23/23/23.

### Matched
- initMeshObjectTables (67). The `li a0,24` / `move v1,v0` order came from loop reversal: write the hash-map
  clear as a plain counting-up loop, `for (i = 0; i < 25; i++) hobObjectHashMap[i] = 0xFFFF;`. loop.c's
  check_dbra_loop turns it into the 24..0 `bgez` loop and puts the new counter init after the hoisted 0xFFFF copy.
  The last loop is also a plain `for (i = 0; i < 0x60; i++) gMeshInstancePoolFreeList[i] = i;` then `= 0x60`.
  Lesson: a count-down `bgez` loop in the target can be a forward loop in the source.
- instantiateHobObjectByName (290). Two fixes in the inner meshdef1 loop: (1) `m->unk08 = *offs; m->unk0C = 4; m++; offs++;`
  (m++ before offs++ gives `addiu s3,s3,92` ahead of the `*offs` load); (2) the 4 in t2: `four = 4;` set just before
  the outer `for (i ...)` loop and `m->unk0C = four;` inside. That pseudo crosses the zmemcpy call, gets no callee-saved
  register, and reload rematerialises it from its REG_EQUIV constant into the spill register t2 (`Spilling reg 10` in
  the .greg dump, from the `% 25`) at the use. Lesson: a constant loaded into an odd t register inside a loop that
  contains a call can be a hoisted constant that global alloc gave up on.
- applyMeshdef1AnimColors (421, float). The old hand draft was score 25; the only difference was the `lw v0; beqz v0;
  move t1,v0` copies. Fix: test the loaded field before assigning the loop variable:
  `if (arg0->facegroup_pointer != NULL) { var_t1 = arg0->facegroup_pointer; do {...} while (var_t1 != NULL); }` and
  `if (var_t1->face_offset != NULL) { var_t0 = var_t1->face_offset; ... }`. Its rodata (256.0f, 2^31) now comes from
  the compiler with no PROBLEM lines. The `#if 0 / #else INCLUDE_ASM` wrapper is gone.

### Drafts (shared LOD rebuild block)
- setMeshInstanceLodAndRebuildNodes, submitMeshInstanceIfVisible, selectMeshLodAndSubmitForRender: all score 23 and now
  all use the one `static inline rebuildMeshInstanceNodesInline` (the setMesh draft is just a call to it; it gives
  the same code as writing it out). The only difference in all three is the register rotation inside that block.
- Fixed: scheduling (`m->unk08 = *offs; m++; offs++;`), 28 -> 26; `count = arg1; arg0->unk0A = count;` (found by
  the permuter) raises count's priority, 26 -> 23. That also cleared selectMesh's extra `lod` register difference.
- What is left: target order is count(v1) > offs > prev > giv(&m->unk08) > n > i; ours is offs(v1) > giv > n >
  count > prev > i. The `-dl -dg` dumps (check_func.py `--cflags='-dl -dg' --keep`) show the priorities: offs 17 refs/38
  insns, m 14/29, giv 9/26, n 9/27, count 9/37, prev 6/17. Count cannot outrank offs on refs/length alone, so the
  target probably has a preference or conflict effect that we have not reproduced.
- Tried with no change: offs computed before the meshdef1_count check (worse, offs gets a3), offs set before the
  NULL check (worse), a separate inner pointer `p` (coalesced, same), `nv = offs` copy, index form
  `arg0->meshdef0[i]`, increments moved out of the `for` header, `void *prev`, prev = NULL inside the if,
  declaration order, u16/cast count (u16 adds an insn), count reused for the meshdef1_count compare (breaks the
  prologue, slt instead of sltu), i reused for arg1, a separate loop bound copy, a separate `next` variable,
  reading the bound from memory (reloaded every iteration), continue-style else.
- Permuter: two 10-15 minute runs on setMeshInstanceLodAndRebuildNodes in this pass (best was the `count = arg1`
  edit, permuter 170 -> 140; the second run from that base found nothing better).

### Notes
- `--cflags='-dl -dg' --keep` on check_func.py writes `a.i.lreg` / `a.i.greg` into the kept temp dir. The lreg
  header has refs and live length per pseudo, and the greg header has the allocation order and conflicts.
  That makes regalloc questions much faster to work on than guessing.

## Depth pass, wave 3

Final: `36 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH` (default gcc 2.8.1 -O2). All four assigned
functions matched; the only `INCLUDE_ASM` line left is the fake_func_80059B4C padding.

### Matched: setMeshInstanceLodAndRebuildNodes (53), submitMeshInstanceIfVisible (247), selectMeshLodAndSubmitForRender (190)
All three now use the one `static inline rebuildMeshInstanceNodesInline`, and the fix was entirely in that inline.
Worked out with the `-dl -dg` dumps (check_func.py `--cflags='-dl -dg' --keep`): global alloc ranks pseudos by
`floor_log2(refs) * refs / live_length`, and flow weights each reference by its loop depth, so a `do { } while (0)`
around a statement adds 1 per level to every reference inside it. The target order in setMesh is
tmp(a2) > count(v1) > m(a3) > offs(t0) > prev(t1) > giv &m->unk08(t2) > n(t3) > i(t4).
- count load in 3 nested `do {} while (0)`; `m = &arg0->meshdef0[count]` in 2 levels (a third level gives the
  caller's arg1 4 more refs, and in selectMesh arg1 must stay below `e`, 21 refs over 306 insns at most).
- `prev = NULL` in 2 levels (prev must sit between offs and the giv).
- The loop test as `do { do { do { more = i < count; } while (0); } ... } while (more);` to give count its last
  refs without touching the caller's lod (in addNpc, lod must stay below arg1; a nest around `count = arg1`
  works for setMesh and selectMesh but breaks addNpc).
- The loop nests are scheduling barriers (sched1 does not move insns across loop notes). With a `for` loop,
  combine merges `i = 0` into the duplicated exit test and puts it after the m nest, so the loop is written
  `i = 0;` between the two nests, then `if (count != 0) { do { ... i++; n++; offs++; ... } while (more); }`.
- What did not work (on the way): nesting all of count/m/i together (i too heavy), `for (; i < count; ...)` with
  a separate `i = 0` (blez instead of beqz).

### Matched: load_hmt_and_hob (594), new
Local declarations added above it: `struct HmtTextureSection`, `struct HmtFile`, `struct HobFile` and prototypes for
the asset/texture callees; `#include "textures.h"` at the top. Its rodata strings now come from the compiler.
**Header workaround:** the third parameter is `u16`, not `u32` as in `include/main/mesh_objects.h`. The file renames the
header's prototype with `#define load_hmt_and_hob load_hmt_and_hob_hdr` around `#include "main/mesh_objects.h"`.
With `u32` the score stays at 6 (the first block's schedule: `sw s4; move s4,a2` before `move s6,zero` and
`sw a3,204(sp)` before `sb t0,143(sp)`); `s32` is the same, `u8` is worse, `u16` matches.
What mattered, roughly in order of score:
- Variables reused like the original: one `j` for the pixel loop, the meshdef0-count loops and the name sum; one
  `k` for the meshdef0-prelude index, the meshdef1 offset index, the name index and the hash index; a separate
  `l` for the exclude-list search (it is a0 in the target). This alone took the score from 263 to 85.
- Declaration order hob, orig, slash, remap, i, variant, base, origBase, copyMode gives the target's spill slot
  order (0x68 ... 0x8F).
- Materials: an if/else with the `registerHmtTextureInTable` call in both arms (cross-jumping merges the tails).
- `for (lod = 0; lod < 4; lod++)` with no explicit `lod = 0` beforehand (dbr puts the init in two delay slots).
- Inner offset loops as `while (pre1->meshdef1_offsets_mostly[k] != 0) { ...; k++; }`, not `if` + `do while`:
  with the `if`, loop.c reduces only `4k` and adds pre1 each time; the `while` gives the `pre1 + 4k` giv (48 -> 27).
- Hash insert: `j %= 25; k = numHobObjectsLoaded; numHobObjectsLoaded = hobObjectListItems[k].nextIndex;
  hobObjectListItems[k].nextIndex = hobObjectHashMap[j]; hobObjectHashMap[j] = k;` and `if (i == 0) hob_file = hob;
  else NULL`.
- `base = origBase = hob;` (origBase is stored first). In the copy block, `origBase = (u8 *)orig;` after the
  rs_malloc call and `base = (u8 *)hob;` after the zmemcpy call: sched1 moves the pseudo copies back above the calls
  into the load-delay slots, which is what gives the target's `lw a1,108(sp)` and one instruction fewer.
- `for (i = 0, slash = path; path[i] != 0; i++)` (i = 0 before slash = path).
- `tex = NULL; variant = ...; copyMode = flags & 1;` is the best of the six statement orders.
- Then `u16 flags` (above). A 900 s permuter run from the score-6 u32 version, run before the u16 finding, also got
  to permuter score 0 by copying the parameter into a local first (`u32 f = flags;` before `variant = ...`, then
  `f & 1`, `f & 2`, `f & 4`), which has the same effect as the u16 conversion. Not checked with check_func; kept
  the u16 version because it is the plainer code. Use the copy instead if the header cannot change.

### For the orchestrator
- `include/main/mesh_objects.h`: `void load_hmt_and_hob(char*, Vec3f, u16, u32);`. Then drop the `#define` /
  `#undef` pair around the include in mesh_objects.c. Callers declare their own local prototypes (cinematic_overlay/cutscene_player.c
  twice, main/npc_cues_emitters.c, main/debris_npcs.c, main/explosion_effects.c, menu_overlay/bridge_level_select.c, menu_overlay/menu_screens.c,
  mission_overlay/mission_flow.c); they pass constants or `(x >> 6) & 1`, so changing them to u16 should not change their
  code, but run check_all.sh.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

## Audit fixes, 2026-11-29

Items U3 and B1 from `docs/ISSUES.md`. Both are real reads in the original game. The code is unchanged
apart from comments at both sites; the file is still `OBJECT MATCH`.

**U3, `computeNamedAttachPointTransform`, `i` unset after `goto found`.** In the target, the `name == NULL` path
(walk `*arg3` nodes, then `j` into the shared tail) never writes `$s2`, the register for `i`, so the matrix chain
loop starts from the caller's `$s2`. Only `i & 1` is used, to alternate between `buf[0]` and `buf[1]`, and `in` is
always the previous output, so the result does not depend on the start value. Setting `i = 0` in that branch
(or at the top) is correct C but costs an instruction: score 2, a `move s2,zero` lands in two delay slots that are
`nop` in the target. The `i = 0` at the top variant is worse (`.text` 0x10 larger). Moving the function to a draft
needs `asm/nonmatchings/main/mesh_objects/computeNamedAttachPointTransform.s`, which only a re-split creates, so it is left
in C for the orchestrator. Draft fix: add `i = 0;` just before `goto found;`.

**B1, LOD walk reads `meshdef1_prelude_offsets[4]`.** In `submitMeshInstanceIfVisible` and
`selectMeshLodAndSubmitForRender` the target loop loads `lw 24(e + 4 * (lod + 1))` while `lod < 4`, so at
`lod == 3` it reads offset 0x28 (`unknown_offsets[0]`). `load_hmt_and_hob` always adds the file base to that word,
so it is non-null: with all four LODs present and `dist >= lods[3]` (200.0 by default), `lod` becomes 4 and
`rebuildMeshInstanceNodesInline(arg1, 4)` reads the same word as a `meshdef1_prelude` (it usually bails out on the
`meshdef1_count` check). The read is in the original, so the C keeps it.

gcc 2.8.1 rejects anonymous struct members in a union ("structure has no member"), so no declaration-only fix
exists. A named union in `include/hob.h` does match (tested on a scratch copy; every function except U3 matches):

```c
    union {
        struct {
            struct meshdef1_prelude *meshdef1_prelude_offsets[4]; /* 0x18 */
            u32 unknown_offsets[3];                               /* 0x28 */
        } hdr;
        struct meshdef1_prelude *lod_scan[5]; /* 0x18: the LOD walk reads one past the four preludes */
    } offs;
```

with `e->offs.hdr.meshdef1_prelude_offsets` / `offs.hdr.unknown_offsets` at every use, and `offs.lod_scan[lod + 1]`
in both loops and `offs.lod_scan[arg1]` in `rebuildMeshInstanceNodesInline`. Only `src/main/mesh_objects.c` uses these
fields, but `hob.h` is included by seven other headers, so the change is left to the orchestrator.

## computeNamedAttachPointTransform, second look

Still a score-2 draft. The `name == NULL` path leaves `$s2` (`i`) as the caller's value; every legal initialisation (`i = 0` before the goto, in the for-init, at the top) costs a `move s2,zero` that fills the two `nop` delay slots, or adds an instruction on the shared path. No defined C reaches score 0, so it is left as a draft rather than reading an uninitialised variable.

## Original-bug reproduction (2026-12-01)

`computeNamedAttachPointTransform`: **MATCH**. The `i = 0` before `goto found` is gone: on the `name == NULL` path the original never sets `i` (only its parity is read).

## Phase 4 trick cleanup, 2026-12-06

- `rebuildMeshInstanceNodesInline`: the four `do { } while (0)` nests (10 levels) are **kept**, now marked
  "Matching trick, no legitimate form found yet". Tried without nests (scores in setMesh / addNpc / selectMesh):
  a plain nested `for` + inner `do/while` 21/21/21 (loop.c reduces `&m->unk08` in the inner loop, so its init
  sits inside the outer loop, and count loses v1 to t3); the `goto` inner loop with a `for` outer loop
  23/23/23, with `do/while` 23/34/23 or 27, with `while` 32; `m = (struct meshdef1 *)(n + count)` 32. The goto
  inner loop is needed in any form (the target's `&m->unk08` giv belongs to the outer loop).
- `setMeshTreeFlags`: the frustration comment is now a neutral note.
- Final: `36 matched in C, 1 still asm, 0 not matching` / `OBJECT MATCH`.

## Trick investigation, 2026-12-06

Function: `rebuildMeshInstanceNodesInline` (the four `do { } while (0)` nests). Outcome: **kept**; no legitimate form
matches. The comment above the inline has one more line on what this attempt ruled out.

**Mechanism.** The trick-free code is already right instruction for instruction: with the `goto` inner loop and
`for (i = 0; i < count; i++, n++, offs++)` every insn, branch and delay slot matches, and only registers differ.
In that form (`-dl -dg` dumps) flow gives offs 17 weighted refs over 38 insns, m 14/29, giv `&m->unk08` 9/26, n 9/27,
i 8/36, prev 6/17 and count 7/37. Global alloc ranks by `floor_log2(refs) * refs / live_length`, so count comes
last; the target needs it first (v1). With the live lengths fixed by the code, the target order needs m >= 16
refs (to pass offs), count >= 21 (to pass m), and prev >= 8 (to pass the giv), which is what the nests give
(count's load in three levels, the loop test in three, `m =` in two, `prev = NULL` in two). Plain C gives count 7
refs: its def, three uses in the x76 multiply, the zero test and the loop test at depth 2. Nothing in the C a
programmer would write adds the other 14 weighted refs. A hard-register preference for v1 could stand in for
priority, but nothing in this code copies count to or from a v1 register, and m would still have to outrank offs.
The `goto` inner loop stays: any real inner loop (with loop notes) lets loop.c reduce `&m->unk08` in the inner loop, so
the giv init moves inside the outer loop.

Forms tried (scores setMesh / addNpc / selectMesh):
- goto inner, `for` outer with the increments in the header, `arg0->unk0A = arg1`: 26/26/34. With
  `count = arg1; arg0->unk0A = count;` at the end: 23/23/23 (best trick-free; regalloc only). Increments in the
  body (`n++; offs++;` at the end): 26. `do/while (i < count)` outer with the nests removed: 23/23/34.
- Outer loop owning the pointers (`for (i = 0, n = arg0->meshdef0; ...; i++, n++)`): 26. `while (i < count)`: 26.
  `continue`-style else (`if (*offs == 0) { n->... = NULL; continue; }`): 33/39/46.
- n as an index (`arg0->meshdef0[i].meshdef1_pointer`, loop.c giv): 26, and it addresses `28(t1)`, not `0(t3)`.
- A `pre = arg0->object_entry->meshdef0_prelude_offset` local: 26 (CSE already shares it).
- count reused for the `meshdef1_count` compare: s32 33 (count still late, plus the slt/sltu change), u32 33 (the
  loop test turns into sltu), u16 30/36/43 and s16 32/38/45 (one insn more).
- A separate `next` pointer instead of reusing `tmp`: 29/29/37.
- Macro-style: the whole body in one `do { } while (0)` (returns become `break`): 31/73/59. Uniform extra depth
  raises offs and m as much as count.
- Real inner loops: `do/while` inner with a `for` outer 20/20/28, with a `do/while` outer 17/17/28 (structural:
  the giv init is in the outer loop); ternary store + `while` inner 29/35/42 (+1 insn, re-tests `*offs`).
- Permuter (hand-built dir `~/rs64_work/invMesh/perm`, target = this function compiled with the trick, base = the
  for/goto form; 25 min, -j 4, 38k iterations): base 170, best 140. The three 140 candidates add `count++; count--;`
  inside the inner loop, write `count = tmp == 0; if (count) return;`, or test `else if (count)`. All three only add
  references to count, so they confirm the mechanism; none is legitimate.

## Data and bss in C (2026-12-12)

bss 0x540 defined: `hobObjectListItems[0x60]`, filler `D_main_bss_80139488[8]` (hobObjectHashMap must start at +0x490; nothing labelled between), `hobObjectHashMap`, `gVisibilityBucketEvenCount/OddCount`, `gMeshInstancePool`, `gMeshInstancePoolFreeList`, `gMeshInstancePoolFreeCount`, `gMeshInstancePoolUsedCount`. `gMeshInstanceIdFreeTop/List` stay extern (speech_playback owns them).

`extern struct MeshInstance *gMeshInstancePool;` was deleted from `include/main/mesh_objects.h` (only this file used it): gcc orders commons by first declaration, and that extern put the pool at +0. OBJECT MATCH.

## Aliases

- `hobObjectListTailNextIndex` = `hobObjectListItems[0x5F].nextIndex`
