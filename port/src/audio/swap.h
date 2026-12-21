#ifndef RS64_AUDIO_SWAP_H
#define RS64_AUDIO_SWAP_H

#include "PR/ultratypes.h"

#define RS64_DMEM_BYTES 0x1000

enum { RS64_SWAP_RAW, RS64_SWAP_HALVES, RS64_SWAP_BLOCKS, RS64_SWAP_ECHO };

enum { RS64_WORD_RAW, RS64_WORD_HALVES, RS64_WORD_WORD };

int rs64_swap_word(int kind, const u8 *region, u32 off);
u32 rs64_swap_byte(int kind, const u8 *region, u32 size, u32 off);
void rs64_swap_to_be(u8 *dst, const u8 *region, u32 size, int kind);
void rs64_swap_to_dmem(u16 *dmem, u32 mem, const u8 *region, u32 size, u32 off, u32 n, int kind);
void rs64_swap_from_dmem(u8 *region, u32 size, u32 off, const u16 *dmem, u32 mem, u32 n, int kind);

#endif
