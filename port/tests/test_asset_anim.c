#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/assets/anim_load.h"

static int frees;

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size);
}

void rs_free(void *p) {
    frees++;
    free(p);
}

#include "rs64_test.h"

static void put32(u8 *p, u32 v) {
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

static void put16(u8 *p, u16 v) {
    p[0] = v >> 8;
    p[1] = v;
}

#define KEYS 0x18
#define FILE_SIZE 0x70

static void build(u8 *f) {
    memset(f, 0, FILE_SIZE);
    put32(f, 1);
    put32(f + 4, 8);
    put32(f + 8, KEYS);
    put32(f + 0xC, 3);
    put16(f + 0x10, 1);
    put16(f + 0x12, (u16)-2);
    put16(f + 0x14, 3);
    put16(f + 0x16, 2);
    put32(f + KEYS, 2);
    put32(f + KEYS + 4, 1);
    put32(f + KEYS + 8, 0x50);
    put32(f + KEYS + 0xC, 0x54);
    put32(f + KEYS + 0x1C, 1);
    put32(f + KEYS + 0x1C + 8, 0x60);
    put32(f + KEYS + 0x1C + 0xC, 0x62);
    put32(f + KEYS + 0x1C + 0x14, 0x68);
    put16(f + 0x50, 0);
    put16(f + 0x52, 30);
    put16(f + 0x54, 256);
    put16(f + 0x56, (u16)-512);
    put16(f + 0x58, 768);
    put16(f + 0x5A, 1024);
    put16(f + 0x60, 7);
    put16(f + 0x62, 11);
    put16(f + 0x68, 4096);
    put16(f + 0x6E, (u16)-4096);
}

TEST(test_tracks) {
    u8 f[FILE_SIZE];
    struct Rs64AnimHeader *h;
    build(f);
    h = rs64_anim_load(f, FILE_SIZE, 0);
    check(h != NULL, "loaded");
    if (h == NULL) {
        return;
    }
    check(h->count == 1 && h->tracks != NULL, "header");
    check(h->tracks[0].flags == 3 && h->tracks[0].nodeCount == 2, "track");
    check(h->tracks[0].vec[0] == 1 && h->tracks[0].vec[1] == -2 && h->tracks[0].vec[2] == 3, "track vector");
}

TEST(test_keys) {
    u8 f[FILE_SIZE];
    struct Rs64AnimHeader *h;
    struct Rs64AnimKey *k;
    build(f);
    h = rs64_anim_load(f, FILE_SIZE, 0);
    if (h == NULL) {
        check(0, "keys loaded");
        return;
    }
    k = h->tracks[0].keys;
    check(k[0].count == 2 && k[0].flags == 1, "key 0");
    check(k[0].times[1] == 30 && k[0].pos[0] == 256 && k[0].pos[1] == -512 && k[0].pos[3] == 1024, "key 0 data");
    check(k[0].scl == NULL && k[0].rot == NULL && k[0].piv == NULL, "key 0 unused");
    check(k[1].count == 1 && k[1].times[0] == 7 && k[1].pos[0] == 11, "key 1");
    check(k[1].rot[0] == 4096 && k[1].rot[3] == -4096, "key 1 rotation");
}

TEST(test_bad_offset) {
    u8 f[FILE_SIZE];
    build(f);
    put32(f + 4, FILE_SIZE);
    check(rs64_anim_load(f, FILE_SIZE, 0) == NULL, "tracks past the end");
    build(f);
    put16(f + 0x16, 9);
    check(rs64_anim_load(f, FILE_SIZE, 0) == NULL, "keys past the end");
    build(f);
    put32(f + KEYS + 0xC, FILE_SIZE + 2);
    check(rs64_anim_load(f, FILE_SIZE, 0) == NULL, "data past the end");
}

TEST(test_replace) {
    u8 *f = malloc(FILE_SIZE);
    struct Rs64AnimHeader *h;
    build(f);
    frees = 0;
    h = rs64_anim_replace(f, FILE_SIZE, 0);
    check(h != (void *)f && frees == 1 && h->tracks[0].nodeCount == 2, "replace frees the file");
}
