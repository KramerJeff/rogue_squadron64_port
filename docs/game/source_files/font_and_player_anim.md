# src/main/font_and_player_anim.c - worker report

Final state: `OBJECT MATCH` (31 matched in C, 9 still asm incl. fake_func_80064294).

## Matched this pass (5)
- getGlyphWidthByTextureId (60): returns **s16**, not u16 (ends in `lh`/`lb` with no `andi`). Two
  separate u16 loop counters were needed (a2 / a0).
- setFontText (76)
- startTypewriterText (101)
- createTextCrossFade (164)
- loadFontIcons (123): old draft said "needs rodata"; it does not. The template struct and strings are named
  rodata symbols, so `sp50 = gFontGlyphMaterialTemplate;` (extern struct copy), `extern char strFontGlyphTexName[]` ("___") and
  `extern char D_main_8003B730[]` ("fonts/%s") give byte-identical code and relocs.

## Drafts (NON_MATCHING blocks)
Most remaining functions are blocked by **rodata ownership, not code**. Their float literals are loaded with
`lui $at` / `lwc1`, which is the compiler's constant-pool form. An `extern f32` produces `lui $v0` instead, so
these functions only match if this C file emits its own `.rodata`. The yaml currently has
`[0x3C010, rodata, "main/3C010"] # font_and_player_anim.c` (an asm rodata segment).

| function | insns | score | what differs |
|---|---|---|---|
| loadFont | 434 | 2 | .text identical; only the 1.0f literal reloc (D_main_8003B72C) |
| createTypewriterText | 152 | 2 | .text identical; only the 1.0f literal (D_main_8003B768) |
| createBlankGlyphElement | 105 | 2 | .text identical; only the 1.0f literal (D_main_8003B828). Rewritten from the old draft to use extern struct copies of gBlankGlyphMaterialTemplate / gBlankGlyphTextureTemplate |
| crossFadeToText | 172 | 4 | .text identical; only 255.0f literals (D_main_8003B744/748) |
| updateTextCrossFade | 94 | 12 | .text identical; only literals (30, 255 x3, and two 2^31 constants from the compiler's float->unsigned conversion) |
| scaleFontTextAboutCenter | 117 | 56 | literals 0.5/1.0, plus FP regalloc (midx in f6 instead of f4) and a temp in v0 instead of a1. Old draft re-ordered: 0.5 is emitted before 1.0, and midy = (1-t) * h, then * 0.5 at the store |
| layoutFontText | 303 | 73 | no floats. Switch layout, cases and the tail alignment loop all match. Regalloc differs: font s0 vs s1, str s2 vs s0, x a1 vs a2. The glyph path has a raw lbu plus an `andi` copy (target indexes unk018 with the raw value and the tables with the andi'd one) |

All 7 drafts compile together when enabled (checked by enabling all at once).

## Not attempted
- updateTypewriterText (533): uses floats heavily (about 23 float literals), so it is blocked by
  rodata anyway, and its control flow is gnarly (gotos into the middle of the loop). Its m2c output is a usable
  starting point. Field layout is struct TypewriterText below (0x30/0x34/0x38 f32, 0x3E u16, 0x44 u16,
  0x46/0x47/0x48, 0x4A+ an xy_offset array).

## Orchestrator / yaml
- To unblock 6 drafts (5 of them already text-identical): make font_and_player_anim.c own its rodata
  (`[0x3C010, .rodata, "main/font_and_player_anim"]`). But the matched C references the rodata's named symbols
  (gFontGlyphMaterialTemplate, strFontGlyphTexName, gFontGlyphTextureTemplate, D_main_8003B718, D_main_8003B720, D_main_8003B730,
  strEmptyText, gBlankGlyphMaterialTemplate, gBlankGlyphTextureTemplate) as externs. A migration therefore needs all of 3C010
  emitted from C in order: the struct initializers, the strings and the literals in function order. Or it needs
  INCLUDE_RODATA-style pieces between compiler-emitted literals, which is hard to interleave. The draft
  functions plus Looping are the only users of those literals.

## Local declarations added in font_and_player_anim.c
- `#define getGlyphWidthByTextureId resolvePlayerAnimChannelKeyValue_hdr` around `#include "main/font_and_player_anim.h"`,
  then `s16 getGlyphWidthByTextureId(u16, u16);`. **The header is wrong**: it should return s16.
- Added includes: main/asset_dma_manifest.h, main/192E0.h, main/bss_80130BD0.h. Local `int sprintf(char *, const char *, ...);`.
- Externs: fontIconAdvances (s8[]), fontIconOffsets (struct xy_offset[]), fontIconTextureNames, the rodata symbols above.
- `layoutFontText(u16, struct ui_element_mk2 *, u16, char *, s16, s16)` prototype (not in any header).
- `static inline setPlayerSlotAnimationFlagInline(...)`: an exact copy of setFontText's body.
  The original inlines it into all the crossFadeToText* functions and initFull, but it is defined
  later in the file, so a static inline copy placed earlier was needed.
- `static inline buildCharLookupTable(u8)`: the char->glyph table build, inlined in loadFont. It takes
  `(u8)arg1`, which explains the `lbu 0xE1(sp)` read of the spilled u16 argument.
- `struct TextCrossFade` (0x18, from Ext) and `struct TypewriterText` (0x458, from initFull; starts with a
  struct ui_element). They overlap the existing UnkInitOnceStruct / UnkAnimChannelCount / UnkAnimChannelRef
  structs in the file, which describe the same objects.

## Header field notes (font.h Font)
- unk014 is read as a byte (`lbu 0x14`): a u8 flag, not a pointer.
- unk0E8 is read and written as u16 (`lhu`/`sh 0xE8`), not u32. unk100 is read as s16 (`lh`).
- unk01C is used as s8 (space advance).
- unk002/unk004/unk006 are often loaded with lhu (u16 semantics in unsigned divisions).
- I worked around all of these with casts.

## Reusable tricks seen here
- u16/s16 parameters under register pressure get spilled to the frame (`sh aN,off(sp)`) and narrower reads come
  back as `lbu off+1`. This shows up naturally from plain u16 params, so it needs no special source. Declaring
  the 4th param as u16 rather than s32 fixed the frame layout in Ext.
- An `(a * 4) * b` vs `b * (a * 4)` operand swap flips the `mult` operand order and the load order (loadFont tail).
- `v = 0xFF; if (c - 1 < 6) v = 0; else {search}` gives the target branch layout. The if/else form with the
  0xFF assignment inside the else does not.
- Hoisting order of loop invariants follows first appearance: putting `div = 1U << k;` first in the loop moved
  `li s8,1` ahead of the `&tex`/`&bufs` address hoists.
- Unsigned `divu` needs `1U << k` (a plain `1 << k` is int, which gives signed div and its trap checks).
- Text-identical drafts that differ only in `.rodata+N` vs `D_main_...` relocs are effectively done once the
  rodata is migrated.

## Depth pass

### createBlankGlyphElement (105): MATCHED
- The draft's text was already identical. Its rodata (the two template structs gBlankGlyphMaterialTemplate /
  gBlankGlyphTextureTemplate and the "ZA_fnt" strings) comes before the function's own 1.0f literal, so the four
  `INCLUDE_RODATA` lines for 7C8, strZAFnt, 7EC and 7F4 now sit directly above the function (they were at the
  end of the file, which put the compiler's 1.0f before them). The `D_main_8003B828` line is gone (the
  compiler emits that 1.0f), and its trailing padding word 0x19C00016 is emitted by a small `__asm__` block at
  the very end of the file.

### updateTypewriterText (533): MATCHED (new)
- `u8 updateTypewriterText(struct TypewriterText *, f32 dt)`: the typewriter/scroll update
  of a text channel. With `unk454` set it scrolls the first line away every 0.05 s (returns 3/4, 5 when done);
  otherwise it reveals `unk30 * unk46` glyphs (returns 1, then 2 once all are shown), copies the visible glyph
  positions into `unk4A[]` scaled by `unk38`, tints the channel (x1.2) and the cursor `unk44C` (x1.8), and
  blinks the cursor `unk47` times every 1/30 s.
- `struct TypewriterText` fields are now typed: unk30/unk34 f32 timers, unk3E u16 (revealed count), unk44 s16
  (it is read with `lh`), unk46/47/48 u8, `struct xy_offset unk4A[256]` at 0x4A. Flagged and initFull still match.
- What it took: `static inline u8 clampColor255(u8 c, f32 scale)` (multiply inside the inline; passing the
  product in gave an extra `mov.s` and a float ternary), `if (!(255.0f < f))` with a `u8 v = 255` default;
  `goto end` instead of `return ret` (otherwise the `ret == 0` exit returns a constant); the `e = &arg0->elem`
  copy at the end of each branch, before the `if (unk47 < n)` in the second one; `n = src->texture_count =
  arg0->unk3E;`; `texture_count == i` operand order; `arg0->unk3E > arg0->unk44` (load order); 0.5f written in
  place four times (it is deduplicated); the texture_id_pointer ternary.
- The last register difference (the loop-invariant copy of the first glyph's y in the second line-count loop)
  was found by the permuter: a `do { } while (0);` before the `goto end` inside that loop. It is commented.

### scaleFontTextAboutCenter (117): draft, 56 -> 36
- The literals are fine now that the file owns its rodata. Integer registers match since the permuter's
  rewrite: `midx` is assigned (and dead) before `temp_ft1`, and xpos uses `(var_s3 - var_s4) * 0.5f` in place.
  The dead assignment keeps 0.5f ahead of 1.0f in `.rodata`. `ypos = midy * 0.5f + base.y` fixed the (1 - t)
  register.
- Left: three float registers rotated (target midx f4 / midy f0 / minx f2, ours f2 / f4 / f0). Tried: h as an
  int variable, midy without the (1 - t) factor, declaration orders, store order of the scales, xpos operand
  orders, `1.0f; -= arg2`. Two permuter runs (900 s each, the second from this version) found nothing past it.

### layoutFontText (303): draft, 73 -> 64
- The printable-glyph path is an inline: `static inline s32 placeFontGlyph(font, u16 *ids, pos, s16 x, s16 y,
  u8 c)` (kept above the INCLUDE_ASM). Its `s16 x` parameter gives the target's `sll/sra a1` and the
  `addu a2,a1,v0` return; returning `x + (w + unk008)` (not `(x + w) + unk008`) fixed the add order.
  `gTextWrapWidth < x` became `x > gTextWrapWidth` (load order).
- Left: (1) the target zero-extends the glyph index into a new register (`andi a1,a0,0xff`) *before* the 0xFF
  test and copies `ids` into a3 (`*ids++` in the inline gives that copy but costs an instruction elsewhere);
  that a1 is why x lives in a2 there and in a1 here. (2) font/str/pos are s1/s0/s2 in the target, s0/s2/s1
  here. (3) the target reloads `font->unk020` inside the word-wrap back-off loop, ours hoists it (a `goto` loop
  stops the hoist but loses the 0xFF constant in s8 and changes the frame).
- Tried without effect: separate u8/s32/u16/u32 glyph variables, c as char/s8/u16/u32/s32, lookup through an
  s8 or u8 cast, a lookup inline returning s32 or u8, the 0xFF test inside the inline with x by pointer (adds a
  frame slot), `*ids++`, `ids[0]`, the str/font/pos declaration orders, a local copy of arg3, `c = *--arg3`,
  `while (1)`/`for` forms of the back-off loop. Not permuted (score is above the permuter's useful range).

### Orchestrator
- Nothing is blocked. Optional: `src/menu_overlay/bridge_level_select.c` declares `s32 updateTypewriterText(void *, f32)`;
  the function returns u8 (its caller already masks with 0xFF), and `include/main/font_and_player_anim.h` has no prototype for it.

## Legitimacy fixes

`getGlyphWidth` returns `s16` (its caller sign-extends from 16 bits). Object match.

## Later pass
- scaleFontTextAboutCenter stays at score 36 (FP regalloc only). A 600 s permuter run gave no real gain; storing xpos
  before ypos (69), reusing midx in xpos (44) and reordering midy's operands (36) did not help.
- layoutFontText not improved (64).

## Permuter batch (2026-12-01)

`scaleFontTextAboutCenter`: **MATCH**. Only change: the `ypos` sum is written `unk098[arg1].y + midy * 0.5f`. The
candidate also added a no-op `(double)` cast, which is not needed.

## Depth pass 2 (2026-12-03)

### layoutFontText (303): draft, 64 -> 37
No fork lead (`build-check-fork` still has it as `INCLUDE_ASM`). Worked from the RTL dumps (cpp + cc1n64
`-dsLtjflgcSR`). Every instruction, every non-`s` register and the whole tail now match; the only difference left is
the global allocation of three loop pseudos: str/font/pos are s0/s1/s2 in the target, s2/s0/s1 here.

What fixed each block:
- **Glyph lookup** (`lbu a0; andi a1,a0,0xff; beq a1,fp` and raw `a0` for `unk018`): reuse the switch variable,
  `c = font->unk020[c];`, then `g = c;` into an `s32` and test `g == 0xFF`. The table index is `g` (passed to an
  inline whose parameter is `s32`), so the compare's zero-extend is used twice and combine cannot fold it; the width
  lookup uses `c` (u8, set from memory), whose fresh zero-extend combine folds into a `subreg` and puts first in the
  `addu` (that is where the index-first `addu v0,a0,v0` comes from, not from operand order in the source).
- **`move a3,s4`** (ids copy) comes from `*ids++ = tbl[c];` inside the inline (a modified inline parameter is copied).
- **x sign-extended before the pos stores and `addu a2,a1,v0` into x directly**: a second inline
  `glyphAdvance(font, s32 x, u8 c)` whose `s32 x` parameter is the sign-extension, with the width put in a local
  (`s32 w = (...) + unk008; return x + w;`). `return x + (cond ? a : b)` makes fold distribute the add into both arms
  and leaves a `move` at the join.
- **0xFF path** jumps to the shared `advance:` block with `goto` (layout only).
- **Back-off loop reloads `font->unk020`**: the `'\n'` store belongs inside the loop:
  `while (1) { ...; if (c == ' ') { *arg3 = '\n'; break; } }`. The store makes loop.c treat the `unk020` load as
  possibly aliased, so it is not hoisted, while the loop stays a real loop (0xFF stays hoisted into fp). A `goto`
  loop also stops the hoist but loses 0xFF's loop-depth weight, so idsBase takes fp instead.
- **Tail s5/s6**: `d = gTextAlignWidth - w;` as its own statement before the `(gTextLayoutFlags & 2) ? d / 2 : d`
  reverses the two hoisted `lui`s, which flips the near-tied priorities (132 vs 130 insns of life).

What is left: global-alloc priorities from `.lreg` are font 40 refs/159 insns (12578), pos 19/146 (5205),
str 18/171 (4210); the tail's `(s16)j` (20000) takes s0 first, then font s0, pos s1, str s2. The target needs str
before font, about 2.5x its present priority; no preference or pass-0 rule in `find_reg` explains it (checked against
gcc 2.8.1 `global.c`). Tried without effect: loading font after the first call, a `goto` back-off loop, `u8 *`
string. Stacking `do { } while (0)` around `arg3--` only to measure: six levels raised str to 7017, still below
font, so the weights are not the answer either.

Stopped when the owner paused the wave. The draft is back under `INCLUDE_ASM` at score 37; the file is `OBJECT MATCH`.
One 900 s permuter run (started from the score-41 version, before the tail fix) was stopped early. Its best
candidate (210 on the permuter scale) changed only the tail, which the `d` local already fixes, so nothing was taken
from it. `placeFontGlyph` and `glyphAdvance` above the draft are `static inline` and used only by the draft.

## Depth pass 3 (wave 16, 2026-12-03)

### layoutFontText (303): draft, unchanged at 37
Worked from gcc 2.8.1's own `global.c` / `local-alloc.c` / `flow.c` (fetched into
`~/rs64_work/depth16_61FC0/gcc/`) and the `.lreg`/`.greg` dumps. Result: the target's s0/s1/s2 layout needs the
global-alloc **priority order str > font > pos**, and the code as it stands cannot give that order with legal C.

Why nothing else explains it:
- `find_reg` pass 0 takes only registers already used and not preferred by a lower-priority conflicting allocno; pass
  1 takes the first free one. Font (allocated before str) can only miss s0 if s0 is in its conflicts or in
  `regs_someone_prefers`. Preferences come only from hard registers in the RTL (or local-alloc'd pseudos), and no
  s-register appears there. A conflict in s0 would need a loop pseudo in s0 allocated before font; in the target the
  only s0 user in the loop is str. Font living into the tail does not help either: it would then also conflict with
  `i` (s1), since every path into the tail passes `i = 0`.
- So str (or a piece of it) must outrank font. A separate back-off pointer (`char *s = arg3; ...; arg3 = s;`) is a
  high-priority piece, but it crosses no call and gets a3 (score 52, one extra instruction).
- Ref counts are fixed by the code: font is used 18 times at loop depth 2 and once at depth 3 (40 weighted refs,
  live 159), str 19 refs (live 171), pos 19 (live 146). str only has an advantage in the back-off loop (4 refs per
  pass against font's 1), so it needs that loop about 9 levels deeper than it is.
- Check of the theory: wrapping the back-off loop in 9 `do { } while (0)` levels (measurement only, not an allowed
  trick) gives str 16082 > font 15409 > pos 12671 and exactly the target's str/font/pos = s0/s1/s2, but count and
  the frame then shift (score 103). Fewer levels leave font first.
- No REG_EQUIV halving (`update_equiv_regs` doubles the live length of a pseudo set once from a constant or a
  single-block MEM) applies to font. `register` has no effect at -O2 (`obey_regdecls` is 0).
- Identical-arms no-op branches could add str references in the back-off loop, but +25 weighted refs would take
  several duplicated `arg3--; c = *arg3;` arms, which is ref pumping and not the approved shape. Not done.

Permuter: one 900 s run (-j 2) from the score-37 version; best candidate 170 (base 210) only redirects the
control-glyph stores from `pos` to `posBase` (wrong behaviour, it just drops pos refs). Nothing taken.

Unless the original's loop structure is something nobody has guessed (the back-off scan inside much deeper loops), this
draft is at its floor under the current trick policy.

## Depth pass 17 (wave 17, 2026-12-03)

### layoutFontText (303): **MATCHED** (37 -> 0, file `OBJECT MATCH`)
The fix is one plain-C change: the loop walks a local cursor `char *str`, and the copy `str = arg3;` comes **after**
the first `getTextLineStartX(0)` call (all loop uses of `arg3` renamed to `str`). No dead code, no
trick. The unused `u16 *tbl` local of the draft was dropped (it lives in `placeFontGlyph`).

Why it works (checked in the `.lreg`/`.greg` dumps): the two earlier depth passes only looked at the global-alloc
priority order, which no legal C could flip (str needed about 2.5x its priority). The order does not have to change.
With the copy after the call, the parameter's pseudo lives only from the entry copy (`addu s0,a3,zero`) to `str = arg3`,
all inside basic block 0 (a call does not end a block in gcc 2.8.1), and it crosses the call. So **local-alloc**
allocates it, to the first call-saved register, s0. Font is live across that call, so s0 becomes a hard conflict of
font, and global alloc gives font s1 although font still has the highest priority. `i` then shares s1 in the tail, `j`
takes s2, pos gets s2 (s0 is in its `regs_someone_prefers` through str's copy preference), and str takes s0 last; the
copy `s0 = s0` is a no-op that reload deletes. Every other register is unchanged.

A local copy of `arg3` was tried in depth pass 1, but at the top of the function, where it is simply coalesced.

Lesson for the worker brief (orchestrator): when a high-priority pseudo takes s0 that the target gives to a
lower-priority one, look for a value that can be made block-local across a call: local-alloc places it in a
call-saved register before global alloc runs, and that is a hard conflict for everything live across the same call.
Copying a parameter into a working local after the first call is the natural C shape for it.

## Phase 4 trick cleanup, 2026-12-06

- `D_main_8003B730` ("fonts/%s"), defined in an `__asm__` `.rodata` block and read through an `extern`, is now the
  literal `"fonts/%s"` in `loadFontIcons`'s `sprintf`. The string is emitted while that function is compiled, which
  is exactly its old slot (0x320 in the file's `.rodata`). OBJECT MATCH.
- `updateTypewriterText`: the permuter's `do { } while (0);` before `goto end` in the second
  line-count loop is gone. `return ret;` in its place (the `end:` label only does `return ret;`) gives the same
  register choice and matches. Without either, the loop-invariant copy of y0 is lost (score 22). Also tried, no
  match: a `for` loop, swapped compare, `while (1)` with `break`, a goto loop, a do-while with a guard (score 11).
- The trailing padding word 0x19C00016 is now a C array, `const u32 rodata_padding_font_and_player_anim[]`, in
  place of the `__asm__` block (unique name: `rodata_junk` already exists as a global in vec3_matrix_utils.c).

## Data and bss

Defined `fontIconTextureNames`, `fontIconAdvances`, `fontIconOffsets`, 12 font descriptors as `struct Font gFontItalic35/EEE4/F020/F124/F260/F364/F4D0/F608/F740/F878/F9B0/FB0C` (positional initialisers), the glyph-width tables `gFontItalic35GlyphWidths/EFE8/F228/F468/F5D4/F70C/F844/F97C/FAB4` as `u8[]`, and `gFonts` (`&D_main_...`). Deleted the `INCLUDE_RODATA` lines for strR..strCreditsChars (the font strings are now literals in the tables); the three glyph-template lines stay (used by functions). The extern lines for the three `fontIcon*` symbols were removed.

Difference left in check_func: three table words (`+0x500`, `+0x604`, `+0x9E0`) point at `"normal11"` (0x8003B4D0, twice) and at a font name inside `strSubtitleChars` (0x8003B5C8). splat has no symbol there (they sit inside `strNormal10Chars`/`strSubtitleChars`), so the target word is an absolute number with no relocation, while ours is a relocation to `.rodata+0xC0` / `.rodata+0x1B8`. A scratch copy of check_func that accepts `0x8003B410 + rodata offset` for such words reported no other difference and no PROBLEM line (rodata size matches). Fix for the orchestrator: add `strNormal11 = 0x8003B4D0;` and a symbol at `0x8003B5C8` to symbol_files and re-split (or accept at the flip, the link places both strings at the same addresses).
