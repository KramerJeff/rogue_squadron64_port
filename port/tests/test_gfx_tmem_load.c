#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"

#include "rs64_test.h"
#include "fixtures.h"

#define PICTURES 0x600000
#define PICTURE_BYTES 0x10000
#define TMEM_BYTES 4096
#define HALF 2048
#define OP(x) ((u32)(u8)(x))
#define ROUNDS 20000

typedef struct {
    int tile;
    u32 siz, width, line, tmem;
    u32 uls, ult, lrs, lrt, dxt;
} Load;

static Rs64GfxFrame frame;
static u8 expected[TMEM_BYTES];
static u32 seed = 1;

static u32 pick(u32 below) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % below;
}

static u8 *pictures(void) {
    return rs64_rdram_base() + PICTURES;
}

static u32 bytes_of(u32 siz) {
    return siz == G_IM_SIZ_32b ? 4 : siz == G_IM_SIZ_16b ? 2 : 1;
}

static void set_byte(u32 at, u8 value) {
    if (at < TMEM_BYTES) {
        expected[at] = value;
    }
}

static void set_texel(u32 base, u32 i, u32 siz, const u8 *src, int odd) {
    u32 at = base + (siz == G_IM_SIZ_32b ? i / 2 : i);

    at ^= odd ? 4 : 0;
    if (siz != G_IM_SIZ_32b) {
        set_byte(at, src[0]);
    } else if (at + 2 <= HALF) {
        set_byte(at, src[0]);
        set_byte(at + 1, src[1]);
        set_byte(HALF + at, src[2]);
        set_byte(HALF + at + 1, src[3]);
    }
}

static void expect_load(const Load *l) {
    u32 bpt = bytes_of(l->siz);
    u32 step = l->siz == G_IM_SIZ_32b ? 4 : 1;
    u32 base = l->tmem * 8 % (l->siz == G_IM_SIZ_32b ? HALF : TMEM_BYTES);
    u32 r;
    u32 i;

    if (!l->tile) {
        const u8 *src = pictures() + (l->ult * l->width + l->uls) * bpt;
        u32 count = l->lrs - l->uls + 1;
        u32 size = l->siz == G_IM_SIZ_4b ? (count + 1) / 2 : count * bpt;
        u32 limit = l->siz == G_IM_SIZ_32b ? (HALF - base) * 2 : TMEM_BYTES - base;
        size = size > limit ? limit : size;
        for (i = 0; i < size; i += step) {
            u32 word = (l->siz == G_IM_SIZ_32b ? i / 2 : i) / 8;
            set_texel(base, i, l->siz, src + i, ((word * l->dxt) >> 11) & 1);
        }
        return;
    }
    for (r = 0; r <= l->lrt - l->ult; r++) {
        const u8 *src = pictures() + ((l->ult + r) * l->width + l->uls) * bpt;
        u32 row = base + r * l->line * 8;
        if (row >= (l->siz == G_IM_SIZ_32b ? HALF : TMEM_BYTES)) {
            break;
        }
        for (i = 0; i < (l->lrs - l->uls + 1) * bpt; i += step) {
            set_texel(row, i, l->siz, src + i, r & 1);
        }
    }
}

static void run_load(const Load *l) {
    rs64_gfx_texture_command(&frame, OP(G_SETTIMG), (l->siz << 19) | (l->width - 1), addr32(pictures()));
    rs64_gfx_texture_command(&frame, OP(G_SETTILE), (l->siz << 19) | (l->line << 9) | l->tmem, 7u << 24);
    if (l->tile) {
        rs64_gfx_texture_command(&frame, OP(G_LOADTILE), (l->uls << 14) | (l->ult << 2),
                                 (7u << 24) | (l->lrs << 14) | (l->lrt << 2));
    } else {
        rs64_gfx_texture_command(&frame, OP(G_LOADBLOCK), (l->uls << 12) | l->ult, (7u << 24) | (l->lrs << 12) | l->dxt);
    }
}

static void fill_pictures(void) {
    u32 i;

    for (i = 0; i < PICTURE_BYTES; i++) {
        pictures()[i] = (u8)pick(256);
    }
}

TEST(random_loads_match_a_plain_copy) {
    int bad = 0;
    int n;

    fill_pictures();
    memcpy(expected, rs64_gfx_tmem(), sizeof(expected));
    for (n = 0; n < ROUNDS && !bad; n++) {
        Load l;
        l.tile = (int)pick(2);
        l.siz = pick(4);
        l.width = 1 + pick(64);
        l.line = pick(20);
        l.tmem = pick(512);
        l.uls = pick(24);
        l.ult = pick(8);
        l.lrs = l.uls + pick(l.tile ? 64 : pick(2) ? 64 : 2048);
        l.lrt = l.ult + pick(48);
        l.dxt = pick(3) ? pick(2049) : 0;
        expect_load(&l);
        run_load(&l);
        bad = memcmp(expected, rs64_gfx_tmem(), sizeof(expected)) != 0;
        checkf(!bad, "load %d: tile %d siz %u width %u line %u tmem %u s %u-%u t %u-%u dxt %u", n, l.tile,
               (unsigned)l.siz, (unsigned)l.width, (unsigned)l.line, (unsigned)l.tmem, (unsigned)l.uls, (unsigned)l.lrs,
               (unsigned)l.ult, (unsigned)l.lrt, (unsigned)l.dxt);
    }
    check(rs64_gfx_tmem_guard_intact(), "random loads stay inside texture memory");
}

static u32 byte_writes_of(int tile, u32 siz, u32 texels) {
    Load l = {0};
    u32 before = rs64_gfx_tmem_byte_writes();

    l.tile = tile;
    l.siz = siz;
    l.width = 32;
    l.line = 8;
    l.lrs = texels - 1;
    l.lrt = tile ? 15 : 0;
    l.dxt = 256;
    run_load(&l);
    return rs64_gfx_tmem_byte_writes() - before;
}

TEST(whole_words_are_not_copied_byte_by_byte) {
    check(byte_writes_of(1, G_IM_SIZ_8b, 32) == 0, "tile, 8 bit");
    check(byte_writes_of(1, G_IM_SIZ_16b, 32) == 0, "tile, 16 bit");
    check(byte_writes_of(1, G_IM_SIZ_32b, 32) == 0, "tile, 32 bit");
    check(byte_writes_of(0, G_IM_SIZ_16b, 1024) == 0, "block, 16 bit");
    check(byte_writes_of(0, G_IM_SIZ_32b, 512) == 0, "block, 32 bit");
    check(byte_writes_of(1, G_IM_SIZ_8b, 35) == 3 * 16, "tile, 8 bit: only the three left over in each row");
}

TEST(only_words_with_a_label_are_cleared) {
    u32 before;

    rs64_gfx_texture_tags_enable(1);
    byte_writes_of(0, G_IM_SIZ_16b, 1024);
    before = rs64_gfx_tmem_tag_clears();
    byte_writes_of(0, G_IM_SIZ_16b, 1024);
    check(rs64_gfx_tmem_tag_clears() == before, "no labels: a full load clears none");
    rs64_gfx_tag_texture_addr(addr32(pictures()), "picture");
    byte_writes_of(0, G_IM_SIZ_16b, 16);
    check(rs64_gfx_tmem_tag(0) != NULL, "a labelled load leaves its label");
    rs64_gfx_on_texture_arena_free(addr32(pictures()), 0x4000, addr32(pictures()) + 0x4000);
    before = rs64_gfx_tmem_tag_clears();
    byte_writes_of(0, G_IM_SIZ_16b, 1024);
    check(rs64_gfx_tmem_tag_clears() == before + 1, "one label: a full load clears that one");
    check(rs64_gfx_tmem_tag(0) == NULL, "the label is gone");
    rs64_gfx_texture_tags_enable(0);
}
