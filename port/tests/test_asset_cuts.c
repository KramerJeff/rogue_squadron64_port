#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_types.h"
#include "cinematic_overlay/cutscene_player.h"
#include "../src/assets/cuts_load.h"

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

static void putf(u8 *p, f32 f) {
    union { f32 f; u32 u; } v;
    v.f = f;
    put32(p, v.u);
}

#define FIXED 0x25AC
#define FILE_SIZE (FIXED + 2 * 12)

static u8 file[FILE_SIZE];

static void build(void) {
    memset(file, 0, FILE_SIZE);
    memcpy(file, "intro.cut", 10);
    put32(file + 0x44, 900);
    put16(file + 0x48, 0x1111);
    put16(file + 0x4A, 3);
    put16(file + 0x4C, 0x2222);
    put16(file + 0x4E, 5);
    putf(file + 0x50, 30.0f);
    putf(file + 0x54, 30.0f);
    put32(file + 0x58 + 0x18 + 4, 120);
    put32(file + 0x1318 + 0x20 + 8, 77);
    memcpy(file + 0x13D8 + 0x4C, "pl_crafts/xwing", 16);
    put32(file + 0x13D8 + 0x4C + 0x1C, 0x80);
    putf(file + 0x13D8 + 0x4C + 0x20, 2.5f);
    put32(file + 0x25A8, 2);
    putf(file + FIXED, 1.0f);
    putf(file + FIXED + 12 + 8, -4.0f);
}

TEST(test_header) {
    struct cuts_file_constant *c = (struct cuts_file_constant *)file;
    build();
    check(rs64_cuts_swap(file, FILE_SIZE) == 0, "swap ok");
    check(strcmp(c->filename, "intro.cut") == 0, "filename kept");
    check(c->frameCount == 900 && c->unk0048 == 0x1111 && c->entryCount == 3, "counts");
    check(c->unk004C == 0x2222 && c->eventCount == 5, "event count");
    check(c->duration == 30.0f && c->framesPerSecond == 30.0f, "timing");
}

TEST(test_body) {
    struct cuts_file_constant *c = (struct cuts_file_constant *)file;
    f32 *keys = (f32 *)(file + FIXED);
    build();
    rs64_cuts_swap(file, FILE_SIZE);
    check(c->events[1].frame == 120, "event");
    check(c->cameras[1].tracks[2] == 77, "camera");
    check(strcmp(c->entries[1].name, "pl_crafts/xwing") == 0, "entry name kept");
    check(c->entries[1].flags == 0x80, "entry flags");
    check(*(f32 *)&c->entries[1].tracks[0] == 2.5f, "entry track");
    check(c->keyCount == 2 && keys[0] == 1.0f && keys[5] == -4.0f, "keys");
}

TEST(test_short) {
    build();
    check(rs64_cuts_swap(file, FIXED - 4) != 0, "file too short");
    build();
    put32(file + 0x25A8, 3);
    check(rs64_cuts_swap(file, FILE_SIZE) != 0, "keys past the end");
}
