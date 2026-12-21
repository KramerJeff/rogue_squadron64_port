#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rs64_native.h"

#include "rs64_test.h"

static void be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static uint32_t h32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static uint16_t h16(const uint8_t *p) {
    uint16_t v;
    memcpy(&v, p, 2);
    return v;
}

TEST(proj_groups) {
    static uint8_t f[0x200];
    uint8_t *g0 = f;
    uint8_t *g1 = f + 0x80;
    memset(f, 0xEE, sizeof(f));
    be32(g0 + 0, 0x80);
    be16(g0 + 4, 0x24);
    be16(g0 + 6, 1);
    be32(g0 + 8, 0x30 - 8);
    be32(g0 + 0xC, 0x30 - 8);
    be32(g0 + 0x10, 0x30 - 8);
    be32(g0 + 0x14, 0x30 - 8);
    be32(g0 + 0x18, 0x30 - 8);
    be32(g0 + 0x1C, 0x40 - 8);
    be16(g0 + 0x30, 0x0102);
    be16(g0 + 0x32, 0xFFFF);
    be16(g0 + 0x40, 1);
    be16(g0 + 0x44, 0x0A0B);
    be16(g0 + 0x46, 0x0C0D);
    g0[0x48] = 7;
    g0[0x49] = 8;

    be32(g1 + 0, 0x100 - 0x80);
    be16(g1 + 4, 0x25);
    be16(g1 + 6, 0);
    be32(g1 + 8, (uint32_t)(0x30 - 0x80 - 8));
    be32(g1 + 0xC, (uint32_t)(0x30 - 0x80 - 8));
    be32(g1 + 0x10, (uint32_t)(0x30 - 0x80 - 8));
    be32(g1 + 0x14, (uint32_t)(0x30 - 0x80 - 8));
    be32(g1 + 0x18, (uint32_t)(0x30 - 0x80 - 8));
    be32(g1 + 0x1C, 0x30 - 8);
    be32(g1 + 0x20, 0x40 - 8);
    be32(g1 + 0x24, 0x50 - 8);
    be16(g1 + 0x30, 0x1111);
    g1[0x32] = 3;
    g1[0x33] = 4;
    g1[0x34] = 5;
    g1[0x35] = 6;
    memset(g1 + 0x38, 0xFF, 8);
    be16(g1 + 0x40, 0x2222);
    g1[0x45] = 9;
    memset(g1 + 0x48, 0xFF, 8);
    be16(g1 + 0x50, 0x0042);
    g1[0x54] = 0x33;
    be16(g1 + 0x50 + 0x84, 0xFFFF);
    be32(f + 0x100, 0xFFFFFFFF);

    check(rs64_snd_convert_proj(f, sizeof(f)) == 0, "proj converts");
    check(h32(g0) == 0x80 && h16(g0 + 4) == 0x24 && h16(g0 + 6) == 1, "proj group header");
    check(h32(g0 + 0x1C) == 0x40 - 8, "proj fx offset");
    check(h16(g0 + 0x30) == 0x0102 && h16(g0 + 0x32) == 0xFFFF, "proj shared id list swapped once");
    check(h16(g0 + 0x40) == 1 && h16(g0 + 0x44) == 0x0A0B && h16(g0 + 0x46) == 0x0C0D, "proj fx entry");
    check(g0[0x48] == 7 && g0[0x49] == 8, "proj fx bytes untouched");
    check((int32_t)h32(g1 + 8) == 0x30 - 0x80 - 8, "proj negative list offset");
    check(h16(g1 + 0x30) == 0x1111 && g1[0x32] == 3 && g1[0x35] == 6, "proj norm page");
    check(h16(g1 + 0x40) == 0x2222 && g1[0x45] == 9, "proj drum page");
    check(h16(g1 + 0x50) == 0x42 && g1[0x54] == 0x33 && h16(g1 + 0x50 + 0x84) == 0xFFFF, "proj midi setup");
    check(h32(f + 0x100) == 0xFFFFFFFF, "proj end marker");
    check(f[0x1FF] == 0xEE, "proj leaves the rest alone");
}

TEST(proj_past_end) {
    static uint8_t f[0x80];
    memset(f, 0, sizeof(f));
    be32(f, 0x40);
    be32(f + 0x40, 0x1000);
    be16(f + 0x40 + 6, 1);
    be32(f + 0x40 + 8, 0x7FFFFFF0);
    check(rs64_snd_convert_proj(f, 0x60) != 0, "proj past the buffer fails");
    check(f[0x60] == 0 && f[0x61] == 0, "proj past the buffer writes nothing beyond it");
}

TEST(pool_sections) {
    static uint8_t f[0x200];
    uint8_t *m = f + 0x10;
    uint8_t *c = f + 0x40;
    uint8_t *k = f + 0x80;
    uint8_t *l = f + 0x180;
    memset(f, 0, sizeof(f));
    be32(f + 0, 0x10);
    be32(f + 4, 0x40);
    be32(f + 8, 0x80);
    be32(f + 0xC, 0x180);
    be32(m, 0x18);
    be16(m + 4, 0x0005);
    be32(m + 8, 0x11223381);
    be32(m + 0xC, 0x44556677);
    be32(m + 0x10, 0x00000000);
    be32(m + 0x14, 0x01020304);
    be32(m + 0x18, 0xFFFFFFFF);
    be32(c, 0x18);
    be16(c + 4, 0xC001);
    c[8] = 0x12;
    c[9] = 0x34;
    be32(c + 0x18, 0xFFFFFFFF);
    be32(k, 0x8 + 8 * 2);
    be16(k + 4, 0x4001);
    be16(k + 8, 0x0123);
    k[0xA] = 0xFE;
    k[0xB] = 0x40;
    be16(k + 0xC, 0x8001);
    be32(k + 0x18, 0xFFFFFFFF);
    be32(l, 0xC + 0xC);
    be16(l + 4, 0x8002);
    be16(l + 0xA, 1);
    be16(l + 0xC, 0x0456);
    l[0xE] = 0x10;
    l[0x11] = 0x7F;
    be16(l + 0x12, 0xFFF0);
    l[0x14] = 0x40;
    be32(l + 0x18, 0xFFFFFFFF);

    check(rs64_snd_convert_pool(f, sizeof(f)) == 0, "pool converts");
    check(h32(f + 4) == 0x40 && h32(f + 0xC) == 0x180, "pool header");
    check(h32(m) == 0x18 && h16(m + 4) == 5, "pool chunk header");
    check(h32(m + 8) == 0x11223381 && h32(m + 0xC) == 0x44556677 && h32(m + 0x14) == 0x01020304, "pool macro steps as words");
    check(c[8] == 0x12 && c[9] == 0x34, "pool curve bytes untouched");
    check(h16(k + 8) == 0x0123 && k[0xA] == 0xFE && k[0xB] == 0x40 && h16(k + 0xC) == 0x8001, "pool keymap entry");
    check(h16(l + 0xA) == 1 && h16(l + 0xC) == 0x0456 && l[0xE] == 0x10 && l[0x11] == 0x7F, "pool layer entry");
    check(h16(l + 0x12) == 0xFFF0 && l[0x14] == 0x40, "pool layer priority");
    check(h32(l + 0x18) == 0xFFFFFFFF, "pool section end");
}

TEST(pool_chunk_past_end) {
    static uint8_t f[0x40];
    memset(f, 0, sizeof(f));
    be32(f + 0, 0x10);
    be32(f + 4, 0x10);
    be32(f + 8, 0x10);
    be32(f + 0xC, 0x10);
    be32(f + 0x10, 0x100);
    be16(f + 0x14, 1);
    check(rs64_snd_convert_pool(f, 0x20) != 0, "pool chunk past the buffer fails");
    check(f[0x20] == 0 && f[0x3F] == 0, "pool chunk past the buffer writes nothing beyond it");
}

TEST(sdir_entries) {
    static uint8_t f[0x60];
    memset(f, 0xAA, sizeof(f));
    be16(f + 0, 0x0007);
    be32(f + 4, 0x00001000);
    be32(f + 8, 0x3C005622);
    be32(f + 0xC, 0x01000400);
    be32(f + 0x10, 0x20);
    be32(f + 0x14, 0x40);
    be16(f + 0x18, 0xFFFF);
    check(rs64_snd_convert_sdir(f, sizeof(f)) == 0, "sdir converts");
    check(h16(f) == 7 && h32(f + 4) == 0x1000 && h32(f + 8) == 0x3C005622, "sdir entry");
    check(h32(f + 0xC) == 0x01000400 && h32(f + 0x10) == 0x20 && h32(f + 0x14) == 0x40, "sdir lengths");
    check(h16(f + 0x18) == 0xFFFF && f[0x1A] == 0xAA, "sdir stops at the end id");
}

TEST(sdir_no_end) {
    static uint8_t f[0x40];
    memset(f, 0, sizeof(f));
    be16(f + 0x18, 0x0001);
    check(rs64_snd_convert_sdir(f, 0x30) != 0, "sdir without an end id fails");
    check(f[0x30] == 0, "sdir without an end id writes nothing beyond the buffer");
}

TEST(sng_song) {
    static uint8_t f[0x400];
    uint8_t *tt = f + 0x20;
    uint8_t *tr = f + 0x200;
    uint8_t *pt = f + 0x280;
    uint8_t *pat = f + 0x300;
    uint8_t *mt = f + 0x120;
    memset(f, 0, sizeof(f));
    be32(f + 0, 0x20);
    be32(f + 4, 0x280);
    be32(f + 8, 0x140);
    be32(f + 0xC, 0x120);
    be32(f + 0x10, 120);
    be32(f + 0x14, 0x30);
    be32(tt + 0, 0x200);
    be32(tt + 4, 0x200);
    be32(mt + 0, 0);
    be32(mt + 4, 120);
    be32(mt + 8, 0xFFFFFFFF);
    f[0x140] = 9;
    be32(tr + 0, 0x10);
    tr[4] = 2;
    tr[5] = 0x7F;
    be16(tr + 8, 1);
    tr[0xA] = 0xF4;
    be32(tr + 0xC, 0x20);
    be16(tr + 0xC + 8, 0xFFFE);
    be16(tr + 0xC + 0xA, 0x0001);
    be32(pt + 0, 0);
    be32(pt + 4, 0x300);
    be32(pat + 0, 0xC);
    be32(pat + 4, 0x3F0);
    be32(pat + 8, 0);
    be32(pat + 0xC, 0x60);
    be16(pat + 0x10, 0x30);
    pat[0x12] = 0x3C;
    pat[0x13] = 0x64;
    pat[0x14 + 6] = 0xFF;
    pat[0x14 + 7] = 0xFF;
    f[0x3F0] = 0x81;
    f[0x3F1] = 0x23;

    check(rs64_snd_convert_sng(f, sizeof(f)) == 0, "sng converts");
    check(h32(f + 0) == 0x20 && h32(f + 0x10) == 120 && h32(f + 0x14) == 0x30, "sng header");
    check(h32(tt) == 0x200 && h32(tt + 4) == 0x200 && h32(tt + 8) == 0, "sng track table");
    check(h32(mt + 4) == 120 && h32(mt + 8) == 0xFFFFFFFF, "sng tempo track");
    check(f[0x140] == 9, "sng channel bytes untouched");
    check(h32(tr) == 0x10 && tr[4] == 2 && tr[5] == 0x7F && h16(tr + 8) == 1 && tr[0xA] == 0xF4, "sng shared track swapped once");
    check(h16(tr + 0xC + 8) == 0xFFFE && h16(tr + 0xC + 0xA) == 1, "sng loop entry");
    check(h32(pt + 4) == 0x300 && h32(pat + 4) == 0x3F0, "sng pattern table and header");
    check(h32(pat + 0xC) == 0x60 && h16(pat + 0x10) == 0x30 && pat[0x12] == 0x3C && pat[0x13] == 0x64, "sng note");
    check(f[0x3F0] == 0x81 && f[0x3F1] == 0x23, "sng pitch bend bytes untouched");
}

TEST(sng_track_past_end) {
    static uint8_t f[0x200];
    memset(f, 0, sizeof(f));
    be32(f + 0, 0x20);
    be32(f + 4, 0);
    be32(f + 8, 0);
    be32(f + 0xC, 0x18);
    be32(f + 0x18, 0xFFFFFFFF);
    be32(f + 0x20, 0x7FFFFF00);
    check(rs64_snd_convert_sng(f, 0x120) != 0, "sng track past the buffer fails");
    check(f[0x120] == 0 && f[0x1FF] == 0, "sng past the buffer writes nothing beyond it");
}
