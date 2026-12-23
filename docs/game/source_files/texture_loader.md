
## Port from build-check

Source: MikeSemicolonD/rogue_squadron64, branch build-check, b470215. Final state: `OBJECT MATCH`.

- `freeTextureDataSlot` (106): matched, old score-6 draft removed. The copy loop uses byte pointers with `*(u32 *)`
  accesses, and the length `n` is copied into the shared loop counter `i`.
- Original bug, kept: after the second search loop ends without a hit, `gTextureDataSlots[i].unk00` is read with
  `i == gTextureSlotCount`, one entry past the table (it is the format argument of freeTextureTlutBlock).

## Legitimacy fixes

- `freeTextureDataSlot` is back to `INCLUDE_ASM`, with a bug-free draft (score 87). The read described above is out
  of bounds of the real array, not only past an in-use count: both allocators size `gTextureDataSlots` for exactly
  `gTextureSlotCount` entries of 0x24 bytes, and every loop treats that value as the capacity (unused slots have
  `unk00 == 0`).
- The original game does this. At ROM 0x1F53C-0x1F554 it reloads the table, indexes it with `a1` (the counter of the
  loop just finished, equal to the count) and passes `lhu a1,0(v0)` to `freeTextureTlutBlock`. The path is the normal
  one: it runs whenever no other used slot shares the TLUT.
- `rs_malloc` rounds sizes up to 16, so the read hits either unset padding or whatever follows the block.
  `freeTextureTlutBlock` then frees 0x10 palette entries if `(value & 0x3F) == 1` and 0x100 otherwise.
- The draft saves the freed slot's `unk00` before clearing it and passes that. `unk00 & 0x3F` is 1 exactly for the
  16-entry format (`imageTypeToTextureFormat` maps format 0 to 1). No legitimate C can reproduce the original read.

## Audit fixes, 2026-11-29

U6 (`textureFormatToImageType` / `imageTypeToTextureFormat` leave `ret` unset for an unlisted value): not a bug with game data,
code unchanged apart from a comment. The target asm jumps past the table to the flag ORs with `$v1` untouched, so the
original ORs into whatever the caller left in `$v1`. `u32 ret = 0;` costs one instruction (score 7 each, `.rodata`
jump table shifts), so it cannot match. The size decoder's only input is an HMT texture's `flags_type`; its type
nibble is 0-5 (`docs/game/image_files`), all listed. Its output (1-6 plus flag bits) is the format decoder's only input
(`unk00 & 0x3F` is 1-6), so the default path is never taken. Object match.

## Depth pass

`parseImageFile` (908 insns, giant): **matched**, file `OBJECT MATCH`. No fork lead (the fork has it as
`INCLUDE_ASM` too); written from the `.s` in one pass (score 402 on the first compile, frame and size already
right), then structure and allocation fixes, no permuter. Prototype unchanged (`u8 *pixels`, `void *trans`, cast
at the uses); `swizzleTextureRowsToTmem` (asm in `main/25480.s`) gets a local prototype.

- Shape: `switch (fmt & 0xF)` with the cases in the source order 4, 0, 5, 1, 2, 3 (the same odd order as
  `imageTypeToTextureFormat`); cases 4 and 5 test 0x8000/0x4000 outside the level loop, cases 2 and 3 inside it.
- 402 -> 285: the row swap `(y & 1) << N` as a block local declared at the top of each row loop instead of one
  function-level `swap`; that also put `x = 0` before the `andi`/`sll` as in the target.
- 285 -> 267: use the `pixels`/`trans` parameters directly (casts at each use) instead of local copies (trans to `s6`).
- 267 -> 197: `px` is `u16`; the padding value after the keyed 16-bit loop is `px = (px != key16) ? px | 1 : px;`,
  and the in-loop flag goes through a variable (`alpha = px != key16; ... = px | alpha;`). `px | (px != key16)`
  written directly is folded into a COND_EXPR and becomes a branch with two stores, whatever the casts.
- 197 -> 88: 16/32-bit texels are written as byte stores into `dst[((x ^ swap) << N) + k]` with no pointer local.
- 88 -> 74: `<< 1` / `<< 2` instead of `* 2` / `* 4` in the index. With a multiply, the address is
  `(plus (mult) dst)` and `addu` prints the index first; a shift is expanded into a register first, so `dst` comes first.
- 74 -> 49 -> 46: 4-bit keyed case stores `v | ((v != key) ? 0xF : 0)` (gives the `andi 0xff` + `bnel`/`ori`).
- 46 -> 42: the non-swizzled 4-bit copy in case 4 has `u8 swap` (the `andi 0xff` in each loop preheader, and
  `x = 0` in the delay slot); case 0's identical-looking loop has `s32 swap`.
- 42 -> 28: `s32 alpha` (a `u8` flag added RTL insns and kept loop.c from hoisting `h`).
- 28 -> 0: the three 16-bit loops of case 2 advance the source in the for increment, `for (x = 0; x < w; x++,
  src += 2)`. sched1 breaks priority ties by insn order; with `src += 2` after `x++` the loads are picked
  after the index `xor` and `x++`, as in the target.

Original behaviour kept: in case 3 (32-bit) with flag 0x4000, the alpha byte compares the key against
`src[0..2]` after `src` has already moved past the pixel, so it tests the next pixel's RGB (and for the very last
pixel reads up to 3 bytes past that level's data). The target does exactly this (`lbu 0/1/2(t1)` after three
increments), commented in the code. Unlike `freeTextureDataSlot`, this is a read within the loaded file buffer,
not past a C array, but the orchestrator may want to look at it under the legitimacy rules.

Nothing needed outside the file.

## Original-bug reproduction (2026-12-01)

`freeTextureDataSlot`: **MATCH**. Owner decision: reproduce the original bug. The `format` local is gone; the TLUT format is read as `gTextureDataSlots[i].unk00` with `i == gTextureSlotCount`, one entry past the table, as the target does.

## Depth pass: loadTextureTile (2026-12-03)

`loadTextureTile` (1770 insns, giant, no draft and no fork lead): **matched**. The file is `OBJECT MATCH` with every
function in C. It was written from the `.s`. The first compile scored about 370. One permuter run (15 min) found
nothing.

- Shape: two mask loops (`tile` is reused as their temporary), then `if (first)` gotos into case 5 or case 6 for
  flags 0x800/0x400. Then `switch (unk00 & 0x3F)`, with the cases in the source order 1, 5, 2, 6, 3, 4. Each DL
  command is preceded by the `CHECK_DL_SPACE` macro, which now sits above the function together with the externs.
- `LOAD_BLOCK` macro: this is `gDPLoadBlock` with the lrs clamp written as `if (_l > 0x7FF) _l = 0x7FF` between the
  w0 and w1 stores. gbi.h's `MIN` nested in the macro gave a doubled clamp, and a ternary gave split stores.
- 370 -> 218: `s32 size` is block-local at the top of each level loop, not function-level, which fixes the
  allocation priorities.
- Case 1: `w` is assigned after `stride` and `h`. The level updates are ordered `data, tmem, stride, w, h`
  (sched2 then puts the stride update before the `data` spill store).
- `cms = (tex->unk00 >> 7) & 1`. With `(u8)tex->unk00 >> 7`, combine knows the value fits in 1 bit and drops the
  `andi 3` of `_SHIFTL(cms, 8, 2)`.
- Case 1 only: the `SetTile` passes `(u8)cmt, (u8)maskt, (u8)masks`. The target hoists the cms term out of every level
  loop except case 1's. The casts add RTL insns that combine removes later, but at loop.c time they push the
  case-1 loop past the hoisting threshold for that 3-insn chain, so `cms` is spilled (`sb/lbu 71(sp)`) as in the
  target. All three casts are needed. Two casts, or `u16` casts on the `SetTileSize` arguments, do not work.
- The last fix was the `t1`/`t2` swaps after cases 5 and 6. Cases 5, 6 and 3 each end with their own
  `if (loadTlut) { SetTextureLUT(NONE) } break;`. jump2 cross-jumps them into one tail after reload. Each copy still
  takes a reload register first, which changes the round-robin spill-register choice. A shared `goto tlutOff`
  tail gave the right code layout, but every later reload used the other register.

Original bug kept: in case 6 with flag 0xC000, the level loop has no `lod++`. It is commented in the code and listed
in `docs/ISSUES.md` section 4.

## Data and bss

Defined in `.data` (`38460.data.s`): `gMaterialCombineModes` (`Gfx[512]`, written as `{ { w0, w1 } }` pairs) and `gMaterialCycleTypes` (`u8[0x80]`).
No fillers, no aliases. No INCLUDE_RODATA removed.
