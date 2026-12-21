#include <stdint.h>
#include <string.h>

#include "PR/ultratypes.h"
#include "../src/audio/musyx_frame.h"
#include "../src/audio/swap.h"

#include "rs64_test.h"

static u32 seed = 777;

static u32 next(void) {
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static u32 be32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

static u16 be16(const u8 *p) {
    return (u16)((p[0] << 8) | p[1]);
}

static u8 logical(const u16 *dmem, u32 a) {
    return ((const u8 *)dmem)[(a & 0xFFF) ^ 1];
}

TEST(block_fields_become_big_endian) {
    static RS64TaskBlock block;
    static u8 be[sizeof(RS64TaskBlock)];
    RS64VoiceRecord *a = &block.records[0];
    RS64VoiceRecord *b = &block.records[1];
    memset(&block, 0, sizeof(block));
    block.count = 0x1234;
    block.echoPos = -2;
    block.mask = 0xA1B2C3D4;
    block.state = 0x80123456;
    a->vol[0] = 0x11223344;
    a->frac = 0xBEEF;
    a->pitch = 0x0102;
    a->blocksA = 3;
    a->blocksB = 4;
    a->offA = 5;
    a->offB = 6;
    a->source.addr = 0x80654321;
    a->out = 0x80ABCDEF;
    a->skip = 0x7788;
    b->blocksA = 0;
    b->source.len[0] = 0x0A0B;
    b->source.len[1] = 0x0C0D;
    rs64_swap_to_be(be, (const u8 *)&block, sizeof(block), RS64_SWAP_BLOCKS);
    CHECK(be16(be) == 0x1234);
    CHECK(be16(be + 2) == 0xFFFE);
    CHECK(be32(be + 4) == 0xA1B2C3D4);
    CHECK(be32(be + 8) == 0x80123456);
    CHECK(be32(be + 0x10) == 0x11223344);
    CHECK(be16(be + 0x10 + 0x20) == 0xBEEF);
    CHECK(be16(be + 0x10 + 0x22) == 0x0102);
    CHECK(be[0x10 + 0x3C] == 3 && be[0x10 + 0x3D] == 4 && be[0x10 + 0x3E] == 5 && be[0x10 + 0x3F] == 6);
    CHECK(be32(be + 0x10 + 0x40) == 0x80654321);
    CHECK(be32(be + 0x10 + 0x44) == 0x80ABCDEF);
    CHECK(be16(be + 0x10 + 0x4E) == 0x7788);
    CHECK(be16(be + 0x60 + 0x40) == 0x0A0B);
    CHECK(be16(be + 0x60 + 0x42) == 0x0C0D);
}

TEST(echo_fields_become_big_endian) {
    RS64Echo echo;
    u8 be[sizeof(RS64Echo)];
    memset(&echo, 0, sizeof(echo));
    echo.buf = 0x80001234;
    echo.taps = 0x0203;
    echo.delay[7] = 0x01020304;
    echo.gain[0] = 0x7FFE;
    echo.filter[3] = 0x8001;
    rs64_swap_to_be(be, (const u8 *)&echo, sizeof(echo), RS64_SWAP_ECHO);
    CHECK(be32(be) == 0x80001234);
    CHECK(be16(be + 8) == 0x0203);
    CHECK(be32(be + 0x28) == 0x01020304);
    CHECK(be16(be + 0x2C) == 0x7FFE);
    CHECK(be16(be + 0x46) == 0x8001);
}

TEST(halves_keep_a_trailing_odd_byte) {
    u16 h[2] = {0x1122, 0x3344};
    u8 be[3];
    rs64_swap_to_be(be, (const u8 *)h, 3, RS64_SWAP_HALVES);
    CHECK(be[0] == 0x11 && be[1] == 0x22 && be[2] == ((const u8 *)h)[2]);
}

TEST(raw_is_copied) {
    u8 src[6] = {1, 2, 3, 4, 5, 6};
    u8 be[6];
    rs64_swap_to_be(be, src, 6, RS64_SWAP_RAW);
    CHECK(memcmp(be, src, 6) == 0);
}

static void random_region(u8 *p, u32 size, int kind) {
    u32 i;
    for (i = 0; i < size; i++) {
        p[i] = (u8)next();
    }
    if (kind == RS64_SWAP_BLOCKS) {
        for (i = 0x10 + 0x3C; i < size; i += 0x50) {
            if (next() & 1) {
                p[i] = 0;
            }
        }
    }
}

TEST(dmem_holds_big_endian_halfwords) {
    static u8 region[RS64_TASK_BLOCK_SIZE * 2];
    static u8 copy[RS64_TASK_BLOCK_SIZE * 2];
    static u8 be[RS64_TASK_BLOCK_SIZE * 2];
    static const u32 sizes[4] = {0x600, 0x298, RS64_TASK_BLOCK_SIZE * 2, 0x48};
    u16 dmem[RS64_DMEM_BYTES / 2];
    int kind;
    int round;
    int bad_in = 0;
    int bad_out = 0;
    for (kind = RS64_SWAP_RAW; kind <= RS64_SWAP_ECHO; kind++) {
        u32 size = sizes[kind];
        for (round = 0; round < 300; round++) {
            u32 off = next() % size;
            u32 n = 1 + next() % (size - off < 0xFF0 ? size - off : 0xFF0);
            u32 mem = next() & 0xFFF;
            u32 i;
            if (round & 1) {
                off &= ~7u;
                mem &= ~7u;
                n = size - off < 0x1000 ? size - off : 0x1000;
            }
            random_region(region, size, kind);
            memcpy(copy, region, size);
            rs64_swap_to_be(be, region, size, kind);
            memset(dmem, 0xA5, sizeof(dmem));
            rs64_swap_to_dmem(dmem, mem, region, size, off, n, kind);
            for (i = 0; i < n; i++) {
                bad_in += logical(dmem, mem + i) != be[off + i];
            }
            for (i = 0; i < n; i++) {
                region[rs64_swap_byte(kind, copy, size, off + i)] = 0;
            }
            if (kind == RS64_SWAP_BLOCKS) {
                for (i = 0x10 + 0x3C; i < size; i += 0x50) {
                    region[i] = copy[i];
                }
            }
            rs64_swap_from_dmem(region, size, off, dmem, mem, n, kind);
            bad_out += memcmp(region, copy, size) != 0;
        }
    }
    CHECK(bad_in == 0);
    CHECK(bad_out == 0);
}
