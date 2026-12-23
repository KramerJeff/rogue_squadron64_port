# src/menu_overlay/bridge_level_select.c

Final state: `OBJECT MATCH` (12 matched in C, 6 still asm). Compiler: default (gcc 2.8.1 -O2).

## Matched
- tickBridgeHologramFade (64): if/else-if on bridgeHologramFadeDir (s8). Function-local float rodata comes out right from literals.
- handleLevelSelectBackButton (105): `u8 var_s0 = 0;` plus one combined `&&` condition.
- updateBriefingTextAndVoice (127): the key was the initialized local `u16 sp10[2] = { 0, 0xFFFF };`. Explicit stores scheduled the prologue differently. The return value is taken as `s32 ... & 0xFF`.
- tickLevelSelectScreen (187): list push of the 4 scene meshes via the `BRIDGE_LIST_PUSH` macro. The test has to be `if ((node.next = head) != NULL)` (assignment inside the condition) so the head is not reloaded. It needs prototypes for the functions defined later in the file. Without them `updateBriefingTextAndVoice` is implicitly declared and gets a cvt.d.s.
- layoutBridgeShipBlueprints (120): the old draft (score 5) indexed the screen-position table with the loop index. The original uses a separate counter `k++` that only advances for available craft. The old draft was functionally wrong; it is now fixed and matching, and the old `#if 0/#else` block is removed.

## Drafts
- updateBridgeBlueLightHobs (322): score 59. Local initialized arrays replace the INCLUDE_RODATA lines D_menu_overlay_800A5994, bridgeOuterBlueLightPositions and D_menu_overlay_800A59C4. Those 3 INCLUDE_RODATA lines were restored above the INCLUDE_ASM, so **they must be deleted when the draft is enabled**. The rodata layout then matches. What is left is in loop 3: the target hoists `positions - 4` (sp-0x10) as a loop invariant spilled to the stack (frame 200 vs 192), and indexes it with i for the negation but with (i-4) for translateMat34. The `static inline vec3NegateCopy` helper got closest (84 -> 59).
- updateLevelArrowsAndMedals (372): score 70, regalloc. arg0 ends up in s0 where the target has s2, and first/last are in s1/s2 where the target has s0/s1. Also, the target computes `arg0+1` after the `arg0 != 0` sltu. In alpha key 5 the target converts `(u8)conv` to float after the sinf call; mine converts before it (or the mul.s operands swap). Rodata-blocked as well: the final 2^31 conversion constant is D_menu_overlay_800A5C18, which sits in the trailing INCLUDE_RODATA together with an extra word (C4229840). That blob would need splitting before this function can match fully.

## Not attempted
- initLevelSelectScreen (472): skipped for budget. It needs struct layouts for bridgeLights (4 x 0x58 camera/light entries), bridgeSceneObjects (4 x 0x20 scene entries: name, mesh, dat item, ...) and bridgeCameraSetup (render ctx: fields at 0x10..0x2C). Its strings and floats are all in the INCLUDE_RODATA lines 58BC..58F8 plus rodata inside its own .s, so all of those would have to be emitted by the compiler.
- handleLevelSelectInput (713, jump table), updateBridgeHologram (775): over 600 instructions.

## Locals added to the file (no headers touched)
- `struct MeshListNode`, `struct MeshListObj`. `struct UnkBridgeScene` is extended to unk4/unk24/unk44/unk64 (MeshListObj*) and moved to the top of the file. `struct BridgeRenderCtx` plus the macro `gBridgeRenderCtx` to view the `u8 bridgeCameraSetup[0x5C]` array (head at 0, unk8 at 8).
- Many externs and prototypes. `isTypewriterIdle` is declared returning u8 (the real one returns s32 but callers mask it with 0xFF). bridgeBriefingTextShown is u8.
- Added `#include` for main/192E0.h, main/math_vec_trig.h, main/model_projection_helpers.h and mission_state.h.
- `getGlyphTextureIdA`: the header (main/font_and_player_anim.h) declares the second parameter as u8, but the target passes -1 (li a1,-1). The file now wraps the include in `#define getGlyphTextureIdA findCharEntryAltValueByKey_hdr` and declares the function locally as `(u16, s32)`, which the updateLevelArrowsAndMedals draft uses. The header's prototype is probably wrong (s32 or s8 param).
- `getCrossFadeCurrentElement` is called here with 2 args `(void *, s32)`; the C definition in font_and_player_anim.c takes 1 arg.

## Reusable tricks
- Linked-list push with `if ((x->next = head) != NULL)` avoids reloading the head global.
- Initialized local arrays reproduce the "rodata copy to stack" prologues; the named rodata symbols are only local labels, so relocations compare as .rodata+off.

## Depth pass

Final state: `OBJECT MATCH`. updateBridgeBlueLightHobs, initLevelSelectScreen and handleLevelSelectInput are
matched; updateLevelArrowsAndMedals is still a draft (see below). updateBridgeHologram was not
assigned and is still asm.

### updateBridgeBlueLightHobs (322) - MATCHED
- The draft's last problem (target keeps `positions - 4` in a stack slot, frame 200 vs 192) was a real local: the
  original has a pointer `Vec3f *pbase = positions - 4` set in the loop-3 init (`for (i = 4, pbase = positions - 4;
  ...)`), and the negation goes through a second local `f32 *src = pbase[i]; dir[k] = -src[k];`. The
  `vec3NegateCopy` inline is gone: it was never in the original. `translateMat34` still indexes `positions[i - 4]`.
- Its 3 INCLUDE_RODATA lines (800A5994, bridgeOuterBlueLightPositions, 800A59C4) are deleted: the initialized local
  arrays emit them.

### initLevelSelectScreen (472) - MATCHED
- Local structs added in the file: `struct BridgeLight` (0x58: next/prev list, u8 type, Vec3f dir @0xC, f32 @0x18,
  @0x1C, @0x20, Vec3f color @0x24, f32 @0x30, @0x34), `struct BridgeSceneEntry` (0x20: name, mesh, dat item,
  12-byte `struct BridgeVec3` pos copied by value, pointer, f32), `struct BridgeDatItem`, and
  `struct BridgeRenderCtxFull` (full 0x5C view of bridgeCameraSetup: head, lights, unk8, unkC, four s32
  viewport values, three floats, Mat4x3 at 0x2C) with `gBridgeRenderCtxFull` / `gBridgeScenes` cast macros.
  `bridgeLights` is `struct BridgeLight[4]`.
- What mattered: `f32 one = 1.0f;` (fs0 is a variable used for CDB04 and the loop's 1.0 fields);
  `D_CDB14 = D_CDB18 = 0.0f;` chained (mtc1 zero + two swc1); `gBridgeRenderCtxFull.lights` stored right after
  `gFrameCounter = 0`; `if (i != 0) prev = &l[i-1]; else prev = NULL;` (beql orientation); a `dat` local for
  the getDatItemByName result (otherwise reloaded after the struct copy); first loop stores chained as
  `bridgeMenuPreviousLevel = bridgeMenuDisplayLevel = bridgeMenuDesiredLevel = i;` (only this one of the 6 chain
  orders and 6 statement orders gave the hoisted lui order + registers).
- One counter `u32 i` is used for both the level loop and the scene loop (it is s1 in both).
- Calls that pass more args than the matched definitions take: `printLevelSelectUpgradeText(0, 0)` and
  `initLevelArrowsAndMedals(bridgeMenuDesiredLevel)` are written as calls through a cast function pointer
  (`((void (*)(u8, u8)) printLevelSelectUpgradeText)(...)`); gcc still emits a direct jal.
- Rodata: the 15 INCLUDE_RODATA lines 800A58BC..800A58F8 are deleted (literals). `extern const f32` for them does
  NOT work here (gives `lui vN` instead of `lui at`). "level%d" (800A58BC) is shared with handleLevelSelectInput, so
  initLevelSelectScreen could only be matched together with handleLevelSelectInput (gcc merges the two literals).

### handleLevelSelectInput (679) - MATCHED
- m2c draft was close. Changes that mattered: the level-changed check is written once inside the "left" branch after
  a label, and the "right" branch does `goto levelChanged;` (gives the target layout; an inline helper called twice
  is not cross-jumped because CSE differs); `D_CDAF0 = t = quadraticEaseInOut(...)` chained; `D_CDAE4 = ... * -300`
  before `D_CDAFC = t`; `(1 << next) & D_CDAD0` operand order; and for the right branch
  `next = bridgeMenuPreviousLevel = bridgeMenuDesiredLevel; next++;` with `s32 next` (the andi comes from the QImode
  value of the assignment).
- Jump table and the 0 padding word before it come out from a plain `switch`.

### updateLevelArrowsAndMedals (372) - draft, score 70 -> 22
- No longer rodata-blocked: with the draft enabled, the trailing INCLUDE_RODATA (800A5C18) is replaced by the
  compiler's 2^31 literal plus the garbage padding word `.word 0xC4229840`, emitted at the end of the file in an
  `__asm__` rodata block as the worker brief describes. Verified: with that swap the rodata matches and only the
  function's .text differs. While the function is in assembly, the INCLUDE_RODATA line stays.
- Big wins: each of the two halves has its own `first/last/elem/tex/texIds/conv/alpha` variables (`first2`...):
  with one variable assigned twice, `first - 0x20` could not reuse first's register. `entry` and `x`/`y` are shared
  between halves. The conversion `(a < 0xFF) ? (u32)(a * t) : (u32)(t * 254.0f)` is a `static inline u32
  calcEntryAlpha(entry, t)`: its return value gives the extra `move s1,v1` the target has. 70 -> 22.
- Still different: conv/alpha get s2/s1 instead of s1/s2 (and the copy from the inline's return is at the join
  instead of in each arm); in the second pulse product the target has `mul.s f0,f2(conv),f0(pulse)` with the
  `(u8)conv` andi after sinf - writing `(u8)conv * (...)` puts the conversion before the call (f22, frame +8),
  `(...) * (u8)conv` gives the operands swapped, a comma temp `pulse = ...` gives the right operand order but swapped
  float registers; prologue has `addiu a1,s2,1` too early. Tried: showRight/showLeft order (worse), `first -= 0x20`
  with u16/s32, a pointer local for the slot xy, conv u32, no alpha variable, `conv & 0xFF`.
- Permuter: two runs of about 15 min each at -j 2. The first started from a worse ordering (and from before the rodata was fixed), so it is not useful. The second started from the final draft: its best (permuter 895 -> 630) adds `arg1++; arg1--;` (fixes only the prologue `addiu a1` placement) and an `if (1) { ... }` around the middle block. That is noise, so it is not taken into the draft.
- To enable the draft: delete the INCLUDE_ASM line and the `#if 0`/comment/`#endif` wrapper, and replace the trailing `INCLUDE_RODATA(... D_menu_overlay_800A5C18)` with `__asm__(".section .rodata
" ".word 0xC4229840
" ".section .text
");`. `calcEntryAlpha` already sits above the INCLUDE_ASM line.

### Needs orchestrator
- `include/menu_overlay/hangar_scene.h` declares `void extractTextBeforeFmtChar(char *)`; it returns the buffer
  (`gExtractedNameBuffer`) in v0 and initLevelSelectScreen uses it. This file declares it locally as `char *`.
- `printLevelSelectUpgradeText` and `initLevelArrowsAndMedals` are called with one more argument than their
  definitions take (both callers here, in initLevelSelectScreen and handleLevelSelectInput); worked around with casts.
- `createTypewriterText` is declared here as `(u16, s8, u16, s16, s16, s16, f32)`: the caller passes
  -0x94/-0x5F/0x96 sign-extended, which does not fit the u16/s8 types of the definition in main/font_and_player_anim.c.

## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, commit b470215.

- updateLevelArrowsAndMedals (372): MATCH (was a score 22 draft). Their shape: one macro expanded twice
  (SLOT_CHANNEL_BLOCK) with p/q/first/last/a/m scoped per copy; e/x/y shared; the alpha is a plain if/else into a
  `u8 a`; the second pulse is a statement expression with an `f32 t`. Our types are kept: struct ui_element_mk2,
  with `(u16)` casts on the first/last x loads (lhu), and gMissionState.medalPerLevel. Not needed from theirs: the
  gMissionState symbol alias, an `s32 arg1` plus copy (u8 arg1 matches), and a dead `last += 0x1A`.
- getCrossFadeCurrentElement is now declared with one argument, matching its definition in font_and_player_anim.c.
- The trailing INCLUDE_RODATA D_menu_overlay_800A5C18 is replaced by the compiler literal plus
  `const u32 D_menu_overlay_800A5C1C = 0xC4229840;`.
- updateBridgeHologram (tier B) was not attempted.

## Audit fixes, 2026-11-29

B4 (`updateBridgeBlueLightHobs`, `pbase = positions - 4`): the target really does hoist the address of
`positions[-4]` (sp-0x10) as a spilled loop invariant and adds `i * 12` for the negation. Tried and not matching:
`positions[i - 4]` (64), `(f32 *)positions + (i - 4) * 3` (20), `(f32 *)positions + (i * 3 - 12)` (64),
`(u8 *)positions + (i - 4) * sizeof(Vec3f)` (20), `positions[i - 4U]` (64), `pbase = positions; pbase[i - 4]` (15;
the -48 stays in the loop). Matching form: `pbase` is now a `u32` holding `(u32)positions - 4 * sizeof(Vec3f)`, and
`src = (f32 *)(pbase + i * sizeof(Vec3f))`. No pointer outside the array is formed; the integer-to-pointer
conversion is implementation-defined and assumes 32-bit pointers (commented in the source). Object match.

## Depth pass 2 (updateBridgeHologram)

### updateBridgeHologram (719 insns) - draft, score 2, relocation-blocked
- Ported from the build-check fork (no `__asm__`, no register variables there). Mapped onto this tree's types:
  `bridgeLights[2].f2C/f24/f28` are `.color[2]/[0]/[1]` and `[3].f10` is `.dir[1]` of `struct BridgeLight`;
  the fork's `csModels[i].mesh` is `gBridgeScenes[i].mesh`; `setLookupEntryActive` takes a
  `(struct ui_element_mk2 *)` cast; `rand()` (u16 in `main/random_numbers.h`) is cast `(s16)` before `% 63` (target has the
  sll/sra sign extension).
- First compile: 719/719 instructions, rodata layout right (no PROBLEM lines), frame right.
- The fork's dead block `{ f32 x = bridgeLevelImageFade; if (x < b04) x = b04; }` after `b04 = bridgeHologramBrightness;`
  is required: gcc deletes it but the block boundary keeps the `lui %hi(CDB04)` / `lwc1` / `lbu DAC7` order. Without
  it score 9; reusing `t` for the same max gives 5. Kept with a comment.
- What is left: two `swc1 ..., %lo(bridgeLevelImageFade)($v0)` in the `bridgeLevelImageFade += dt` clamp (target
  rom 0x118188 and 0x118198) where `$v0` holds `%hi(bridgeHologramBrightness)` (same high half). splat left them as raw
  `-0x24F8` with no relocation. Instructions are otherwise identical, so the draft matches once these lines are added to
  `reloc_addrs.txt` and the overlay is re-split:
  ```
  rom:0x118188 reloc:MIPS_LO16 symbol:bridgeLevelImageFade
  rom:0x118198 reloc:MIPS_LO16 symbol:bridgeLevelImageFade
  ```
- To enable: delete the INCLUDE_ASM line and the `#if 0` / comment / `#endif` wrapper. No INCLUDE_RODATA lines to touch
  (the function's floats are in its own `.s` and the compiler emits them in the same order).

## Object declarations (B12/B13), 2026-12-06

`bridgeSceneObjects` is now `extern struct BridgeSceneEntry bridgeSceneObjects[4]` (4 x 0x20, the whole
0x80 object; symbol file size 0x80), with `#define gBridgeScenes bridgeSceneObjects`. The old 0x68
`struct UnkBridgeScene` was the same object (its `unk4/unk24/unk44/unk64` are the four entries' `mesh`), so it is
deleted and those uses are `gBridgeScenes[0..3].mesh` (bridge render-list setup, the two mesh releases). GCC
`-Warray-bounds` for this file: 3 -> 0. Every function still MATCHes with unchanged relocations; `OBJECT MATCH`.
Nothing outside the file needed.

## Data and bss

All bss defined in address order. Filler: D_menu_overlay_800CDFB8 u8[8] (an 8-byte gap). modern-asn64 now aligns `bridgeSelectResult` to 4 itself, so the earlier `D_menu_overlay_800CDAC9[3]` filler is gone. bridgeShipBlueprintTextureIds is u16[16] to fill its 0x20 bytes. OBJECT MATCH.
