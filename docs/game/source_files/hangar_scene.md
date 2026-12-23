# src/menu_overlay/hangar_scene.c

Final state: 14 functions matched in C, 5 still INCLUDE_ASM (one is `fake_func_800AEC54`), `OBJECT MATCH` (default gcc 2.8.1 -O2).

## Matched this pass
- addHangarBayToDrawList (61)
- hangarLoadShadows (56): the old `#if 0` draft was already right for .text. I enabled it and load `"pl_crafts/shadows_TM"` through `extern char strMenuShadowsTM[]`. Its INCLUDE_RODATA line stays.
- hangarGenerateSecondaryWeaponString (135): this was the old "rodata problem child". It is solved by defining file-scope consts in rodata order:
  `const struct BridgeSecWeaponTextIds bridgeSecondaryWeaponTextIds` (a struct of `u16[10]`, copied into a local by struct assignment, which gives the lwl/lwr copy), then `const char strMenuFmtThreeStrings[] = "%s%s%s"`, then `const char strMenuFmtTwoStrings[20] = "%s%s\0" + 15 junk bytes` (the junk at the end of the file's .rodata).
  The empty string goes through `extern strMenuEmpty`. The asm refers to the unlock flags by the symbol `gGameSettingsFlags0`, so I declared that as a local `extern u32` (it is `gGameSettings.unlockAndSettingsFlags[0]`) and do not use the header macro.
- updateHangarVoiceLines (98)
- composeInterpolatedNodeMatrices (115): same code as `rotateWingNodes` in cinematic_overlay/cutscene_player.c, copied with its `HmtNodeTransform` struct.
- hangarInitializeShipShadowHob (119): uses local `ShadowHob`/`ShadowFace` structs. The face and vertex loops must walk pointers (`face++`, `vert++`, with `vert = hob->unk70` loaded once).
- runHangarSelectionFrame (274): matched on the first try.
- updateHangarBays (336). What it needed:
  - Index-form access `gHangarBayDescriptorArrayPtr[i].f` (macro `BAY(i)`) everywhere except the buildPosition call, which needs a block-local `d1 = &BAY(i)`.
  - In the timer reset, read `BAY(i).period` from memory rather than the cached local (this produces the target's mov.s copies).
  - Direction step as `d2->pos.x += 2.0f * (dir ? -dt : dt)`.
  - Velocity and audio update through `static inline hangarUpdateBayAudio(struct HangarBayDescriptor *d)` called with `&BAY(i)`. This was the only way to get the offset-first `addu s0,v0`.

## Drafts
- extractTextBeforeFmtChar, score 11: regalloc only. The loop counter and the char are swapped (target i=v1, c=a1). Branch structure and instructions are otherwise identical.
- updateHangarShadows, score 67. Remaining differences:
  - the float pair sx/sz gets f20/f22 swapped (target sx=f22);
  - the two fabs in loop 2 are interleaved in mine but sequential in the target;
  - the target hoists `&gHangarView` into fp, while mine hoists the D_800CC52C base instead.
  The struct layout and control flow are right.

## Not attempted
- hangarInitialize (1703 insns, jump table) and updateHangarBayScene (2472 insns, float, jump table): both over 600 instructions.

## Local declarations and changes in the file
- `HangarBayDescriptor` (size 0x278) is now laid out broadly. Notable offsets: pos 0x0C, rot 0x18, vel 0x24, prevPos 0x30, scale 0x3C, flags 0x40 (a union of u16 and u32: the code reads both `lhu` and `lw` there), node 0x48 (link plus Mat4x3 at +0x1C), UnkByteList 0xF0, anchor 0x210, timer, period, audio 0x228, soundId 0x26C, direction 0x26E, visible 0x271. Also added `HangarModel`, `HangarModelLink`, `HangarNode` and `HangarVec3`.
- `gHangarView` is declared `struct HangarModelLink *` (the list head). Its 0x0 and 0x8 fields are used as a struct through `#define HANGAR_DRAW_LIST (*(struct HangarDrawList *)&gHangarView)`. Declaring it as a real struct broke addHangarBayToDrawList (extra reload).
- `D_menu_overlay_800CD6D0` is renamed to `gHangarControllerIndex`, the name the asm uses.
- `gHangarCraftTextAlpha` is now `f32`, and `updateTextCrossFade` is prototyped `(s32, f32, f32)`. It is passed in a GPR either way, and hangarUpdateSecWeaponIfChanged still matches.
- I moved some file-local externs and structs (the voice-line globals, UnkByteList) to the top. Local prototypes replace the header ones for resetMeshFrameStamp, zmemcpy, setupCameraMatrices and others, to avoid including headers whose types conflict.
- Added `#include "main/math_vec_trig.h"`.

## Reusable tricks
- When a function's .s holds strings followed by junk ROM padding, define them as sized file-scope `const char[]` in rodata order, and pass struct initializers from a named const struct (struct assignment) rather than a local array initializer.
- Offset-first `addu (off, base)` inside a loop where the index is strength-reduced comes from `base[i].field` expressions, or from an inline helper called with `&base[i]`. `&base[i]` assigned to a pointer variable comes out base-first.
- A CSE'd memory re-read (`BAY(i).period` instead of a local) recreates mov.s copies.

## Depth pass

Final: `check_func.py src/menu_overlay/hangar_scene.c` -> 16 matched in C, 3 still asm (hangarInitialize,
updateHangarBayScene, the fake_func padding), OBJECT MATCH. Both assigned drafts matched.

- extractTextBeforeFmtChar (25): MATCH. The function returns the buffer: `char *extractTextBeforeFmtChar(char *s)`
  ending in `return (char *)gExtractedNameBuffer;`. The caller in menu_overlay/bridge_level_select.c already declares it that
  way (`instantiateHobObjectByName(extractTextBeforeFmtChar(scene->name))`). The return keeps &D in v0 at the end, so the final
  `D[i] = 0` address is computed into i's register, and that is what gave i = v1 and the char = a1. About 30
  declaration, type, loop-shape and expression variants did not move the swap, and neither did one 900 s permuter run
  (best 65 -> 55 on its scale, with broken semantics). The body is now the natural
  `while (s[j] != 0 && s[j] != '#' && s[j] != '*') D[i++] = s[j++];` with `i = 0, j = 1`. The old if/while(1)
  draft shape matches too once it returns the buffer.
  - The header `include/menu_overlay/hangar_scene.h` declares it `void extractTextBeforeFmtChar(char*)`. The .c works
    around this with `#define extractTextBeforeFmtChar extractTextBeforeFmtChar_hdr` around the include. **The
    orchestrator should change the header to `char *extractTextBeforeFmtChar(char *);`** and then drop the
    #define/#undef pair.
- updateHangarShadows (292): MATCH (67 -> 59 -> 0). What it took, in order of effect:
  - `fabsfAsm` (the worker brief helper, now defined just above the function) for the two loop-2 abs: 67 -> 59.
  - Load sx (`[i][0]`) before sz (`[i][2]`). The draft loaded sz first to force the regs, which swapped f20/f22:
    59 -> 40.
  - Loop 1 reads pos/node through a block-local pointer `{ struct HangarBayDescriptor *d = &ptr[bay]; ... }`, not the
    function-level `desc`. Sharing the pseudo with loop 2's desc swapped s1/s2 in loop 2.
  - Loop 2 needs the target's offset-first `addu s2,s1,v0` for desc. `&ptr[i]`, `i + ptr`, `&ptr[i].unk0` and an
    identity inline all came out base-first (or CSE'd away the ptr reload). An integer sum keeps the operand order:
    `desc = (struct HangarBayDescriptor *)(i * sizeof(struct HangarBayDescriptor) + (u32)gHangarBayDescriptorArrayPtr);`.
    An inline helper holding the whole loop-2 body also gives offset-first, but its sx/sz become new pseudos in
    caller-saved FPRs.
  - The `scale` ternary goes inside the call: `isSphereInViewFrustum(&D_670, 0, &pos, (sz < sx) ? sx : sz,
    sp28)`. With the ?: in an argument, gcc precomputes the earlier args into pseudos. `&gHangarView`
    then becomes a movable loop invariant and is hoisted into fp, and `&D_800CC52C` loses its hoisted register (it is
    rematerialized with lui/addiu in t1). 23 -> 3.
  - In the projectModelBoundsToScreen call, write `gHangarBayDescriptorArrayPtr[i].model->unk0 + 0x5C` and `+ 0x68`
    instead of reusing `bounds`. The target loads the pointer straight into a3. 3 -> 0.
- Trick worth reusing: when the target hoists a constant address that is only used as a call argument, look for a
  conditional expression (`?:`) among that call's arguments.

## Legitimacy fixes

Declarations of the shared functions called here now agree with their definitions (owning header where it can be included, else one matching local prototype); pointer arguments that no longer convert implicitly have explicit casts. Object match.

Wrong or implicit shared declarations replaced by the owning header or a matching prototype (pointer arguments cast). Object match.

## Depth pass: hangarInitialize (giant, 1678 insns)

Result: NEW DRAFT, `check_func` score 11 when enabled. The file is back to `INCLUDE_ASM` with the draft beneath it
and ends in OBJECT MATCH (16 matched in C, 3 still asm). There was no lead in the build-check fork (it has the
function as `INCLUDE_ASM` too).

What is left:
- 7 points are relocation-only: the switch cases 0, 1, 3, 4, 5, 6 and 8 load `gHangarBayDescriptorArrayPtr` as
  `lw a2,-0x25A4(s3)` with no `%lo` relocation in the target .s (only case 2 at 0x111C1C is paired with the
  `lui s3` at 0x111B58). The code bytes are identical. Lines for `reloc_addrs.txt`:
  ```
  rom:0x111C34 reloc:MIPS_LO16 symbol:gHangarBayDescriptorArrayPtr
  rom:0x111C44 reloc:MIPS_LO16 symbol:gHangarBayDescriptorArrayPtr
  rom:0x111C54 reloc:MIPS_LO16 symbol:gHangarBayDescriptorArrayPtr
  rom:0x111C64 reloc:MIPS_LO16 symbol:gHangarBayDescriptorArrayPtr
  rom:0x111C74 reloc:MIPS_LO16 symbol:gHangarBayDescriptorArrayPtr
  rom:0x111C84 reloc:MIPS_LO16 symbol:gHangarBayDescriptorArrayPtr
  rom:0x111C94 reloc:MIPS_LO16 symbol:gHangarBayDescriptorArrayPtr
  ```
- 4 points are the one-pass `gHangarLights` list-init loop. The target computes the base into v1 and
  copies it into the giv (`addiu v1; move a0,v1`) and tests `beqz s2` (i), and its back edge is threaded to the
  `prev = NULL` arm. Written with `if (i != 0)` the test and the threading match, but loop.c/combine fold the base
  into the giv init (`addiu a0,v1,lo`, one instruction short, which shifts every later branch offset: about 17
  points). The draft uses `if (cam != gHangarLights)`, which brings back the `move` and the instruction
  count but compares pointers. Tried and no better: a base variable before/after the calls, `&cam[i]`, pointer
  bivs, `&D[i - 1]` (a second giv), index-first and integer-sum addresses, an inline helper taking the list, the
  base kept live past the loop.

What decided the rest (scores are the whole function):
- The bay table (48 entries, ~670 insns) is the hard part. The target reads the count from memory for each entry
  (`zero_extend (mem:HI)`): CSE never folds that into the stored `subreg:HI` value, so the `andi a0,a0,0xffff`
  between entries comes from reload_cse after register allocation, and the five reloads (before hangar, snow, falcon,
  koelsch, stars) are the places where RA reused the count register for the next name's `lui`.
- The entries are `idx = hangarAddBay(flags, name);` with `static inline u16 hangarAddBay(u16 flags, char *name)`
  storing name then flags and returning `++count`. Inline arguments are evaluated before the body, which puts the
  name address before the index load as in the target. Every macro form (about 60 orders, pointer/local/struct-count
  variants, do-while wrappers) stayed at 500-1300.
- The decisive problem was outside the table: sched1 hoisted the `allocAnimationPhasePool(0x10)` argument
  (`li a0,16`) from after the table to its top, which takes a0 away from RA for the whole table and shifts every
  register (score ~1290). Making the argument depend on the count (diagnostic only) dropped the table to 23. The fix
  kept in the draft: the last (planet) entry is written out with a `do { } while (0);` scheduling barrier between the
  `planet = hangarLevelPlanetNames[level]` load and the entry, and an `s32 n` index with the order flags, count,
  name (all six orders were tried; only this one gets the delay slot). Total 1270 -> 13.
- `hangarInitialize` takes a `u8` first parameter (the header says `s32`): with `s32` the two incoming arguments
  swap s0/s1. Worked around with `#define hangarInitialize hangarInitialize_hdr` around the header include.
- `getAvailablePlayerCraftFlagsConsiderUnlocks()` is shifted unsigned (`srl`): cast the result to `u32`.
- `rs_malloc(0x38 * sizeof(struct HangarBayDescriptor), 0)` (0x8A40, room for 56 bays; 48 are used).
- `load_hmt_and_hob(..., 0x8000, 0)` passes the third argument unextended (`ori`): a local prototype with `u32`
  instead of the defining file's `s16`.
- In the per-bay loop: the dat-item pointer is `item = (struct HangarDatItem *)(P[i].unk8 = getDatItemByName(...))`
  (stores the call result from v0); then `pos`, `rot` (struct copies), `scale`, `vel` in that order (found by an
  order sweep); `pos.x = !hangarLevelPlanetSide[level] ? -18.0f : 18.0f` (rodata order 18, -18 and `bnez`); the
  strlen line uses `d = (struct HangarBayDescriptor *)(i * 0x278 + (u32)P)` for the offset-first `addu`;
  `base = 0` after the `setPoolEntryPhaseAndMarkActive` call (a2 then feeds `move s5,a2`).
- The prologue stores `gHangarCurrentBayCraft = 0` before `gHangarFocusedBay = 0`.
- The camroute loop uses a block-local `struct HangarDatItem *r` (a shared `route` swaps `move a0,s1` /
  `move s0,v0`).

Types (reusable for updateHangarBayScene): `HangarBayDescriptor.rot` is now a `struct HangarVec3` (the other
functions use `.rot.x/.y/.z` and still match), `HangarModel.unk4`, `struct HangarDatItem` (dat item: pos 0x10,
rot 0x1C, scale 0x28, 0x40, 0x44), `struct HangarCamRoute` (0x24-byte camroute slots at 800CD890),
`struct HangarCamState` (0x58, list at 800CD610), `struct HangarView` (the full 800CD670 view: viewport ints at
0x10-0x1C, floats at 0x20-0x28, matrix at 0x2C). The bay-index globals 800CDA46..58 receive the index of the bay
that follows each entry (DA50 hangar, DA58 xwing, DA52 tie, DA56 koelsch, DA48 roof, DA4A/DA4C transports,
DA4E stars, DA54 planet; DA46 is overwritten by most entries).

Method notes: `check_func`'s whole-function diff is useless for this function (the matcher aligns the 48 similar
entries wrongly). A script that splits both sides at every `jal` and diffs each segment separately made every
change measurable, and the statement-order and macro-form sweeps were run as scripts against it. One permuter run
(15 min, 2 threads) on the score-11 draft found nothing.

## Reloc fix applied (2026-12-01)

The seven `MIPS_LO16` lines for `gHangarBayDescriptorArrayPtr` are in `reloc_addrs.txt`. The `hangarInitialize` draft
went from score 11 to **4**: only the camera-list loop init is left.

## Depth pass: updateHangarBayScene (2026-12-03)

New draft, **score 38**, size 2374 = target, in `#if 0` under the `INCLUDE_ASM` line. It went from a first draft
at several thousand, through 270 (structure and rodata right), to 38. File stays `OBJECT MATCH`.

What is left:

- **Relocations (16 points).** The target addresses two dlabels, `D_menu_overlay_800CD920` and
  `D_menu_overlay_800CD824`, which the C reaches as `gHangarCamRoutes[4]` and `gHangarCameraAngles[1]`.
  Referencing the dlabels directly made the code worse (score 104). These `reloc_addrs.txt` lines are needed:
  ```
  rom:0x113604 reloc:MIPS_HI16 symbol:gHangarCamRoutes addend:+0x90
  rom:0x113608 reloc:MIPS_LO16 symbol:gHangarCamRoutes addend:+0x90
  rom:0x113838 reloc:MIPS_HI16 symbol:gHangarCamRoutes addend:+0x90
  rom:0x11383C reloc:MIPS_LO16 symbol:gHangarCamRoutes addend:+0x90
  rom:0x1144F4 reloc:MIPS_HI16 symbol:gHangarCameraAngles addend:+0x4
  rom:0x1144F8 reloc:MIPS_LO16 symbol:gHangarCameraAngles addend:+0x4
  rom:0x114540 reloc:MIPS_HI16 symbol:gHangarCameraAngles addend:+0x4
  rom:0x114548 reloc:MIPS_LO16 symbol:gHangarCameraAngles addend:+0x4
  rom:0x114590 reloc:MIPS_HI16 symbol:gHangarCameraAngles addend:+0x4
  rom:0x114594 reloc:MIPS_LO16 symbol:gHangarCameraAngles addend:+0x4
  ```
- **Case 5, the `t == 1.0f` anchor copy (about 20 lines).** The target computes `&D_CC5E8[level]` and the
  `D_CD890` base early, then `HBAY(cur)`, and loads the index byte last. The draft loads the index first and
  builds the base late. The registers already match.
  - About 20 forms failed: a base pointer variable, `k` inside the subscript, integer sums, a function-level
    `k`, `r += k`, and `do { } while (0)` between the statements.
  - The permuter (20 min) only improved the block with `gHangarCurrentBayCraft += 0;`, which is a semantic
    hack. It also scores 66 on the whole function.
- **Case 4 (3 lines).** `mov.s $f20,$f0` lands before `addiu s1` (the D_CD920 low half). The target has it
  after `move a0,s1`.

Lessons (also worth putting in the worker brief):

- **A clamp whose constant is reloaded from its own rodata entry.** The target has
  `step = min(|a-b|*0.5, 0.004)` with 0.004 reloaded rather than reused. It matches only as
  `if (!(ABSDIFF(a,b) > 0.004f)) step = ABSDIFF(a,b) * 0.5f; else step = 0.004f;`, with no assignment inside the
  condition.
  - gcc's fold distributes the compare over the ABSDIFF ternary, so the clamp label gets two jumps. With
    LABEL_NUSES 2, CSE's follow-jumps does not carry the constant across.
  - `if ((step = ABSDIFF(..)) > c)` and the other forms that assign inside the condition reuse the register
    (`mov.s`), which shifts every later rodata entry: a cost of about 150 points per entry.
  - To diagnose a case like this, compile with `--cflags=-fno-cse-follow-jumps` or `-fno-rerun-cse-after-loop`
    and see which flag changes the code.
- `x = flag ? 0.0f : expr;` computes the store's base address once, before the branch. An if/else computes it
  in each arm.
- `x * -1.0f` keeps a separate `neg.s` in its arm; `-x` folds into a `sub.s`.
- Writing `HBAY(i).field` directly, rather than through a `d = &HBAY(i)` pointer, gives the target's offset-first
  `addu` and its reloads after each call.
- A u8 store `hangarCameraState = 1;` placed before `firstFrame = 1;` gives the target's `move v0,s7; sb v0`.
  Making `firstFrame` a u16 adds an `andi 0xffff`.
- A call argument that itself contains a call (the `2.0f * quadraticEaseInOut(..)` in case 7) is evaluated
  first. Pass the fields straight through, with no pointer local.
- In the tail, putting `gHangarFocusedBay = 0;` in both inner arms lets cross-jumping share the store,
  as the target does.

Scratch: `~/rs64_work/giant_updateHangarBayScene/` (WSL). The live score-38 file is `hangar_scene.final38.c` and the
scripts are `m.sh` / `multi.py`. `hangarInitialize` (score 4) was not attempted in this pass.

## Depth pass (2026-12-03, second worker)

Final: file ends in `OBJECT MATCH` (16 matched in C, 3 still asm). Both giants stay drafts.

### updateHangarBayScene: score 28 -> 13

- **Case 5 anchor copy (28 -> 13).** The struct copy now goes through
  `static inline void hangarCopyVec3(void *dst, void *src)` (defined just above the `INCLUDE_ASM` line; unused, so
  it emits nothing while the draft is off):
  `k = hangarLevelPlanetSide[level] + 2; hangarCopyVec3(HBAY(cur).anchor, (r = &gHangarCamRoutes[k])->anchor);`
  Inline arguments are evaluated in order, so the `HBAY(cur)` address is now built before the route address,
  as in the target. The `HDAT(cur)->pos = *r->pos;` line stays a plain struct assignment.
- **What is left in case 5 (2 lines).** The target builds `&D_CC5E8[level]` and the `D_CD890` base right after the
  `sw D_CD714`, but loads the index byte only after the HBAY address. In ours the `lbu` and its address are
  together. In the `-dS` dump the address insn gets the 0x7f000001 "birthing insn" priority boost
  when its `lbu` is scheduled, so it lands right before the load. The target behaves as if that insn were not
  boosted. A test with a second live set of the pointer variable (not natural code) did stop the boost, but then
  everything moved too early. Other forms tried:
  - a pointer `lv = &D_CC5E8[level]` set at various points, or a `rb = D_CD890` base pointer: 17-55;
  - a separate `dst` pointer instead of the inline: 30;
  - `k` assigned inside the subscript;
  - the index expression written directly in the inline argument: 60-64.
- **Case 4 `mov.s $f20,$f0` (2 lines).** In sched1 the result copy `t = $f0` (2763) and `a0 = &D_CD890[4]`
  (2770) tie at priority 2. The copy is data-dependent on the last scheduled insn (the `a1` move), so
  `rank_for_schedule` puts it in a lower class and 2770 wins. These did not change it: the call inside the argument
  list, a block-local route pointer, and a `hangarEvalRoute` inline doing the evalCubic plus three adds (105).
- One permuter run (15 min, -j 2) on the new structure: the base was 985 on its scale and it found nothing better.

### hangarInitialize: score 4 (unchanged)

The 4 points are the one-pass camera-list loop. The target needs two things at once:
1. The base `addiu v1; move a0,v1` copy, which survives combine.
2. The loop's back edge threaded to the `prev = NULL` arm, while the top `beqz s2` test stays.

What the RTL dumps show (`-dsLtjfc`; helpers are in `~/rs64_work/depth_110410/`):
- **Threading.** `thread_jumps` runs once after cse1 and once after loop/cse2. With `cam = &D[i]` before the `if`,
  the mult chain's first insn (`i << 1`) is left dead at the loop top until flow, so neither pass can thread. With
  the address only inside the arms (`D[i].prev = ...`), the cse1 pass threads early. cse2 then folds the top test
  and deletes the non-NULL arm (score 94).
- **Threading that matches the target.** Put a loop-invariant user-variable assignment at the top of the body
  (`struct HangarCamState *list = gHangarLights;` inside the loop) and write the arms through `list[i]`.
  The assignment blocks the cse1 thread, and loop hoists it out, so the post-loop thread works. This is c4:
  `if (i != 0) list[i].prev = &list[i] - 1; else list[i].prev = NULL; cam = &list[i];`.
  The back edge and the top test then match. But cse turns the else arm's `&list[0]` into `list`, which leaves `list`
  live in the loop and adds a `move v1,a0` in that arm (score 26). Writing `i > 0` or `i >= 1` instead did not stop
  this, because cse canonicalises both to `!= 0`.
- **The base copy.** Combine merges `base = lo_sum; giv = base` whenever `base` dies there. That held for every form
  where `base` is not used again: a user variable before the loop, an inline parameter, and a pointer biv. The copy
  only survives when the base stays live (the draft's `cam != D` compare, `&D[i-1]` as a second giv, or the base
  used after the loop), and each of those adds or changes code elsewhere.
- A 210-form sweep found nothing below 4: the condition (`i != 0`, `i`, `i > 0`, `i >= 1`, `cam != D`, `&D[i] != D`),
  `prev` (`cam - 1`, `&D[i-1]`, `&cam[-1]`, `D + i - 1`), `cam` (`&D[i]`, `D + i`) and if/else/ternary/reversed
  shapes. The `cam != D` forms give 4; everything else gives 6-24. An inline helper taking `(list, n)` gave 80.

### Reusable lessons
- **The `-dS` dump shows the birthing boost.** In gcc 2.8.1 sched1, when a consumer is scheduled, its producer gets
  priority 0x7f000001 if it sets a pseudo that is set only once (`birthing_insn_p`). That is what keeps
  address/load chains glued together. When the target separates an address computation from its load, look for
  why the original's insn was not boosted.
- **The ready-list tie-break after priority** is "independent of the last scheduled insn" before "data-dependent on
  it", and only then luid. A call-result copy feeding the next argument move loses ties for this reason.
- **A struct-copy destination that the target evaluates first**: pass both addresses to a
  `static inline copy(void *dst, void *src)`. Inline arguments are evaluated in order, where a plain `*a = *b` with
  an index computed in an earlier statement loads the index first.
- **Threading a back edge in a one-pass loop** needs the loop-top test to be the first insn after the
  post-loop/cse2 pass, but not after cse1. A user-variable invariant assigned at the top of the body does this:
  it blocks the cse1 thread, and loop hoists it out before the second thread.
- **Permuter lead (not applied):** a 15-minute permute_func run on the score-13 form found only one gain (985 -> 690
  on its scale): declaring the parameter `unsigned int level` instead of `u8 level`. That conflicts with the
  `u8` prototype in the header, so it needs a header and caller check by the orchestrator before it can be tried.

## Depth pass (wave 16, 2026-12-03)

Final: file ends in `OBJECT MATCH` (16 matched in C, 3 still asm). Both giants stay drafts.

### updateHangarBayScene: score 13 -> 11

- **Case 4 fixed (2 points).** `t = quadraticEaseInOut(D_CD6FC)` now goes into a block-local
  `f32 e = quadraticEaseInOut(...)` used by the two `evalCubicSplineAtTime` calls (`t` is not read again in that
  case). The function-level `t` is set many times; a pseudo set once gets sched1's birthing boost, which puts the
  `mov.s $f20,$f0` after `move a0,s1` as in the target.
- **Case 5 (the 11 left).** Target: `&D_CC5E8[level]` (a1) and the `D_CD890` base (a2) at the top of the block,
  then the HBAY address, then `lbu idx`, `lbu cur` (for HDAT), the `k * 36 + base`. Ours: idx `lbu` right after
  its address, base in v0 built just before the `addu`. The `.sched2` dump shows the final order comes from
  sched2 on hard registers: our base lands in v0, which is reused all over the block, so sched2 cannot lift it;
  the target's base is in a2. So the difference is already in sched1's order plus local-alloc (sched1 gives the
  base insn the birthing boost and puts it next to its `addu`, which makes its life short).
  Tried, none below 11:
  - `unsigned int level` (definition and both in-file prototypes): 50, one instruction short (the permuter lead
    from the last pass does not hold up once the prototypes agree; with only the definition changed gcc rejects
    the conflicting types).
  - a base variable set twice (`r = D_CD890; ... r += k` / `r = &r[k]`, in and out of the inline argument,
    16 statement orders with an integer-sum `d` for HBAY): 66-71, all one instruction short: the second
    `lbu gHangarCurrentBayCraft` (for HDAT) is CSE'd away whenever the route address is built in its own
    statement or before the HBAY address.
  - a block-local `rb` base (several orders): 51-56, base early in a2 but the HBAY/idx chain moves above the
    `sw CD714` and a float literal load is hoisted (rodata order changes).
  - `i`/`vi`/`back` reused for the index (13, 19, 70); the full index expression in the inline argument or in both
    statements (11, 58, 62); inline helpers taking `(dst, routes, k)` or `(dst, &D_CC5E8[level])` (46-81).
- One permuter run (15 min, -j 2) on the score-11 form (base 925 on its scale): nothing better than the base.

### hangarInitialize: score 4 (unchanged)

New finding about the missing `addiu v1; move a0,v1` (target) versus our `addiu a0,v1,lo`:
- In our RTL the copy is gone before combine: **cse2 swaps it** (`fn.cse2`: the hoisted `239 = lo_sum` becomes
  `3711 = lo_sum`, and `239 = 3711` is then dead). cse only does this swap when the copy's destination is the
  quantity's canonical register, i.e. when the giv (3711, live through the loop) has a later last use than the base
  (239). So in the original, at cse2 time, the base pseudo had a use after the loop, **and** at combine time it was
  still not dead at the copy (or combine would have merged the pair, as it does when a dead use after the loop is
  added: tested, `list = ...; ... cam = list;` after the loop gives 21).
- Rematerialisation does not give the pattern either: a base pointer forced unallocated (used at the end of the
  function, diagnostic only) is reloaded straight into a0 (`lui a0; addiu a0`), not through v1.
- Tried and no better than 4: base before / after the `allocateSlotTable` call (before: s0, score 6; after: 21),
  block-local `list` at the top of the body with `cam = &list[i]` (21) or arms through `list[i]` (96), a pointer
  biv `cam++` with `i != 0` (49), `cam != D` with a pointer biv (21), `&D[i - 1]` / `&cam[-1]` (9 and 21: the
  `&D[i-1]` form brings the `move a0,v1` back but adds a second reduced giv), a dead store or reassignment of the
  base after the loop (21, 72).

### Reusable lessons
- **sched2 decides the final order on hard registers.** When a value the target computes early is ours late, look
  at which register it got: a value in v0 (reused throughout the block) cannot be lifted by sched2, one in an
  otherwise unused argument register can. The difference then sits in sched1's order and local-alloc, not sched2.
- **cse swaps `R1 = expr; R2 = R1`** into `R2 = expr` when R2 is the canonical register of the quantity (lives
  longer). A target that keeps `addiu v1; move a0,v1` had R1 live past R2's last use at cse2 time.
- A function-level float reused across cases loses sched1's birthing boost; a block-local set once gets it back.

## Depth pass 17

**hangarInitialize: MATCHED (score 4 -> 0, 1678 bytes).** The template was the sibling loop that already matches in
menu_overlay/bridge_level_select (`initLevelSelectScreen`'s light-list init uses the same 0x58 struct). Two changes were needed,
and each one alone made the score worse (9 and 22):
- `cam->prev = &gHangarLights[i - 1]` in the `i != 0` arm (it was `cam - 1`). This gives P (`&D[i]`) a
  second giv init, so P is still live at the copy when combine runs and the `addiu v1; move a0,v1` pair survives.
- The zeroing stores are written in index form (`gHangarLights[i].unkN = 0`) instead of through `cam`.
  loop.c then combines the givs and threads the back edge the way the target does (`beqz s2`).

Also tried, none better: a dead `next` arm (`if (i < 0)`, folded away), `i + 1 < 1`, `(s32)i < 0`, a list variable
used after the loop or set inside it or before the call, `cam` used after the loop (36), and `D[i].prev` arms (94).

**updateHangarBayScene: unchanged at score 11.** `-fsched-verbose=4` confirms the cause: the `lo_sum &D_CD890`
base insn gets sched1's birthing boost (REG_N_SETS==1) and lands next to its addu. The target schedules it as if
unboosted, early in a2. Attempts to drop the boost, none better than 11:
- A function-level route base (`rb`, typed, `void *` or `u32`) at several positions, with a second set in case 4 or
  in the cases 0-2 region. Scores 49-97: case 4 changes, cur2 gets CSE'd, or the -180.0f literal load is hoisted.
- `r = D; r += k` (2373 bytes, the cur loads merge).
- Two generated sweeps (about 75 forms): base literal / rb typed / void* / u32 / integer sum, k as a statement
  or as the full index expression, V3 struct copy vs `hangarCopyVec3`, every statement order. The best is the
  current draft form (11).
Next idea: a second real set of the base register in a path that the case-5 block dominates. This needs a real
reason in the code, not a dummy store.

## Depth pass 17b

**updateHangarBayScene: MATCHED (score 11 -> 0, 2374 insns).** Every function in the file is now C. The case-5 block
needed three locals, each set once:
- `tbl = hangarLevelPlanetSide; lp = &tbl[level];`. The pointer local emits the CC5E8 hi/lo before the
  `level` zero-extend, so the `andi a1,s4,0xff` lands after the lui/addiu as in the target.
- `d` uses integer address arithmetic, `(struct HangarBayDescriptor *)(cur * sizeof(struct HangarBayDescriptor) + (u32)P)`. With
  `&HBAY(cur)` the base comes first in the addu and gets the wrong tie, while the integer sum puts the scaled index
  first (`addu v1,v1,v0`).
- `rb = gHangarCamRoutes;` as a local, then `k = *lp + 2; r = &rb[k];`, with the copy and HDAT unchanged.

How it was found:
- The earlier sweeps never combined these three.
- An empty `do { } while (0);` barrier after `rb` reached 12, and 10 once `tbl` was added. With the barrier, only the
  cur2 load and its x79 chain were misplaced, after the copy instead of in the `lbu idx` stall.
- One permuter run restricted with `PERM_RANDOMIZE` to the block found score 0 by deleting the barrier. The final
  form has no barrier and needs no trick beyond the commented integer address arithmetic.

Lessons:
- Permuter base.c: pycparser misreads `x * sizeof(struct T) + y` as the cast `(struct T)(+y)` ("conversion to
  non-scalar type requested"), so every candidate fails to compile. Write `(sizeof(struct T))`.
- For a giant, wrap the target block in `PERM_RANDOMIZE( ... )` in base.c. It reached 0 in 847 iterations.
- A barrier that brings a form close is worth trying again without the barrier once the other pieces (here `tbl`)
  are in place.
- sched1 detail: the cur2 x79 chain (single-set pseudos) is boosted and goes ahead of the BLK copy. The copy has a
  priority of 3 and no birthing boost. The P2 load does not depend on the mem/s BLK store (varying struct versus
  fixed scalar).

## Vec3f cleanup, 2026-12-06

Retyped `struct HangarVec3` as `{ f32 v[3]; }` and rewrote all member uses as `.v[n]`; `&dir.x` etc. became `dir.v`. Kept: line 1046 `lerpVec3(... (f32 *)&((struct HangarVec3 *)&gHangarLaunchProgress)[craft] ...)` (reads the table that starts at 0x800CD714; rewriting it as `gHangarCamStartPositions[craft - 1].v` gives OBJECT DIFFERS), and line 382 `setMat34Identity(HANGAR_VIEW.unk2C)`: HANGAR_VIEW is a cast over the pointer `gHangarView` and spans several globals, so it needs a data layout change. OBJECT MATCH.

## B11 fix, 2026-12-07

One declaration per object; no casts of a neighbouring global. Code is byte-identical; `check_func` says
`OBJECT DIFFERS` (updateHangarBayScene DIFF score=6) only because three `%hi/%lo` pairs name a different symbol
until the symbol-file / `reloc_addrs.txt` change below is applied and the refs are re-snapshotted.

- `gHangarView` is now `extern struct HangarView gHangarView;` (0x5C: list head, viewport, fov, view matrix at 0x2C).
  The `HANGAR_VIEW` / `HANGAR_DRAW_LIST` casts and `struct HangarDrawList` are gone; the code writes
  `gHangarView.width`, `.head`, `.late`, `setMat34Identity(gHangarView.mtx)`. `gHangarViewMatrix` (0x800CD69C) is
  `gHangarView.mtx`, so its extern is gone. The callees get `(struct BoundsView *)` / `(struct CameraSetup *)` /
  `(struct TextOverlayDims *)&gHangarView`, their views of the same object.
- The draw-list pushes (addHangarBayToDrawList, both in updateHangarShadows) read and write the head through a
  block-local `struct HangarModelLink **head = &gHangarView.head;`. With `gHangarView.head` directly, the head is
  an in-struct mem and gcc reloads it after the `link.next` store (DIFF 5 and 14); through the pointer it is a
  scalar mem at a fixed address, as when the head was a lone pointer global, and both match.
- `lerpVec3(..., gHangarCamStartPositions[craft - 1].v, ...)` replaces the `gHangarLaunchProgress` cast, and
  `gHangarCamWatchPositions[craft - 1].v, gHangarCamWatchPositions[8].v` replace the `D_menu_overlay_800CD774`
  extern (that auto label is `gHangarCamStartPositions[7]`; the code uses it as the watch table's -0xC base).
- Casts to the callee's view type on the right member: `sndUpdateEmitter((struct SndEmitterUpdateView *)d->audio,
  (struct Unk3DVec *)d->pos.v, (struct Unk3DVec *)d->vel.v, ...)`, `(struct UnkAnchorTransform *)BAY(i).rot.v`.
- Needed outside the file: `gHangarView` `size:0x5C`, delete `gHangarViewMatrix`, and six `reloc_addrs.txt` lines
  (0x112FE4/8 `gHangarCamStartPositions -0xC`, 0x113B98/C `gHangarCamWatchPositions -0xC`, 0x1149BC/C0
  `gHangarView +0x2C`).
- GCC `-Warray-bounds` / `-Wstringop-overflow` reports for the file: all gone. Left (clang): the
  `model->unk0 + 0x5C` byte pointer passed as `f32 *` to projectModelBoundsToScreen (3 sites, not B11).

## Data and bss

All data and bss defined; planet name strings are literals in hangarLevelPlanetNames (their INCLUDE_RODATA lines removed, strMenuEmpty became ""). D_menu_overlay_800A5130 INCLUDE_RODATA kept. Fillers: D_menu_overlay_800CD718, 800CD978 (8-byte gaps). The alignment-only fillers 800CD601, 800CD6D1, 800CD6EA, 800CD969, 800CDA12 and 800CDA5A are gone: modern-asn64 now aligns 2-byte objects to 2 and 3- or 4-byte objects to 4. hangarActiveSecondaryWeaponString is now struct { u8 index; u8 pad[7]; }. check_func now resolves the negative-addend relocations in updateHangarBayScene (`gHangarCamStartPositions-12`); OBJECT MATCH.

## Aliases

- gHangarViewMatrix = gHangarView.mtx
- D_menu_overlay_800CD774 = gHangarCamStartPositions[7]
- D_menu_overlay_800CD824 = gHangarCameraAngles+4
- D_menu_overlay_800CD920 = gHangarCamRoutes[4]
- gHangarCraftList = gHangarCameraPos[1]; D_800CC3F1_133591 = gHangarCameraPos[1]+1
- D_800CC3E5_133585 (pad after hangarCameraState)
- D_menu_overlay_800CC525 = hangarBayShadowTextureIndex[5]
- D_800CC6E9_133889 = hangarActiveSecondaryWeaponString.pad[0]

## Naming wave 9 (2026-12-13)

Tag `HangarCamState` is `HangarLight` (the 0x58-byte light layout of `BridgeLight`). The eight voice-clip lists behind
`gCraftVoiceLineLists` are `hangar<Craft>VoiceClips`, in bay order. `ShadowHob`, `ShadowFace`, `HangarModel`,
`HangarBayDescriptor` and the material structs have named fields; no `unkXX` is left in the file.
