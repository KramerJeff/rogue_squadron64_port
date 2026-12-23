# main/voice_decode

## Port from build-check

All three tier A functions match exactly with `check_func.py --cc 272` (gcc 2.7.2 -O2, `OBJECT MATCH`), and none match
under the current setting (gcc 2.8.1 -O2), so they are left as drafts: `filterGsmShortTermSynthesis` score 48,
`decodeGsmFrame` 24, `unpackAndDecodeGsmFrame` 244. Under 2.8.1 the epilogue puts `addiu sp` in the
`jr` delay slot, where the target has `addiu sp; jr ra; nop`. No function in this file was in C before, so adding
`build/src/main/voice_decode.s: N64CC = $(GCC272SN0001)` to the Makefile does not risk any existing match. After pinning,
enable all three drafts together (replace each `INCLUDE_ASM` plus `#if 0` wrapper with the draft); this was checked
and gives `OBJECT MATCH`. `decodeAndFillVoiceBlock` (still asm) has not been tested against either compiler.

- One difference from build-check: no duplicate `static inline` helper. `decodeGsmFrame` is a non-static
  `inline` that `unpackAndDecodeGsmFrame` inlines. Its pointer increments must be in the `for` header.
- `Nc[j] = (p = c + j * 7)[5] >> 1;` is needed: a separate `p = ...;` statement scores 2 under 2.7.2.
- The code is a GSM 06.10 style frame unpack (LARc, Nc, bc, Mc, xmaxc, xmc).
- Local types added: `VoicePanBlock`, `VoicePanState`.

## Depth pass

`decodeAndFillVoiceBlock` (946 insns) matches; the file is `OBJECT MATCH` under its 2.7.2 pin.

- It is the frame unpacker in front of the GSM decoder: an LSB-first bit reader over the 0x400-word ring buffer at
  `+0x1A0` (bit position at `+0x11C8`), a 1-bit flag that starts either a silence run (4-bit count at `+0x18C`,
  frames filled with `bzero(out, 0x140)`) or a coded run (7-bit count at `+0x18A`), then LARc (6,6,5,5,4,4,3,3
  bits) and per sub-frame Nc 7, bc 2, Mc 2, xmaxc 6, 13 x xmc 3, and finally the inlined
  `decodeGsmFrame`. Local struct: `VoiceDecodeState`.
- The bit read is one macro, `GET_BITS(dst, n)`, expanded 74 times; `dst` is written in the refill path before the
  next word is loaded and then or-ed, which gives the target's double `sh`.
- First compile was score 587 (35 insns short). Two locals fixed it to score 2: `u32 *buf = S->buf;` (the
  `addiu a3, s8, 0x1A0` in the entry block) and `s32 mask = 0x3FF;` (the `li t1, 0x3FF` held for the whole
  function; the first read still combines to `sra 3; andi 0xFFC`).
- Last 2 points: the tail `S->pos = (pos & ~0x1F) + 32 - bits` folds into `- (bits - 32)`; computing
  `(pos & ~0x1F) + 32` into a fresh local first matches (assigning it back to `pos` gives a saved register instead).
- `bzero` is declared locally with the libultra prototype.
