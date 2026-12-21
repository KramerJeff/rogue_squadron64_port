#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/assets/dat_load.h"

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size);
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

static void putf(u8 *p, f32 f) {
    union { f32 f; u32 u; } v;
    v.f = f;
    put32(p, v.u);
}

static u32 rd32(const u8 *p) {
    u32 v;
    memcpy(&v, p, 4);
    return v;
}

static u16 rd16(const u8 *p) {
    u16 v;
    memcpy(&v, p, 2);
    return v;
}

static f32 rdf(const u8 *p) {
    f32 v;
    memcpy(&v, p, 4);
    return v;
}

#define LIST0 0x48
#define ITEM0 0x50
#define ITEM0_SIZE 0x78
#define LIST3 (ITEM0 + ITEM0_SIZE)
#define ITEM3 (LIST3 + 4)
#define ITEM3_SIZE 0x40
#define LIST7 (ITEM3 + ITEM3_SIZE)
#define ITEM7 (LIST7 + 4)
#define ITEM7_SIZE 0x70
#define HASH (ITEM7 + ITEM7_SIZE)
#define BUCKET (HASH + 0x400)
#define FILE_SIZE (BUCKET + 0x18)

static void build(u8 *f) {
    memset(f, 0, FILE_SIZE);
    put32(f + 0x00, 1);
    put32(f + 0x04, LIST0);
    put32(f + 0x18, 1);
    put32(f + 0x1C, LIST3);
    put32(f + 0x38, 1);
    put32(f + 0x3C, LIST7);
    put32(f + 0x40, 0x418);
    put32(f + 0x44, HASH);
    put32(f + LIST0, ITEM0 - LIST0);
    put16(f + ITEM0, 0x26);
    f[ITEM0 + 2] = 0;
    f[ITEM0 + 3] = 1;
    put16(f + ITEM0 + 4, 0x1234);
    put16(f + ITEM0 + 6, 0x5678);
    put32(f + ITEM0 + 8, ITEM0_SIZE);
    put32(f + ITEM0 + 0xC, 0x60);
    putf(f + ITEM0 + 0x10, 1.5f);
    putf(f + ITEM0 + 0x18, -2.0f);
    put32(f + ITEM0 + 0x4C, 4);
    put32(f + ITEM0 + 0x5C, 0x6C);
    memcpy(f + ITEM0 + 0x60, "camera_01", 10);
    memcpy(f + ITEM0 + 0x6C, "mesh_ab", 8);
    put32(f + LIST3, ITEM3 - LIST3);
    put16(f + ITEM3, 3);
    put32(f + ITEM3 + 8, ITEM3_SIZE);
    put32(f + ITEM3 + 0xC, 0x30);
    put32(f + ITEM3 + 0x20, 0x38);
    memcpy(f + ITEM3 + 0x30, "path", 5);
    putf(f + ITEM3 + 0x38, 7.25f);
    putf(f + ITEM3 + 0x3C, 8.5f);
    put32(f + LIST7, ITEM7 - LIST7);
    put16(f + ITEM7, 0x18);
    put32(f + ITEM7 + 8, ITEM7_SIZE);
    putf(f + ITEM7 + 0x1C, 30.0f);
    put32(f + ITEM7 + 0x58, 0x60);
    memcpy(f + ITEM7 + 0x60, "a|ply", 6);
    put32(f + ITEM7 + 0x68, 0xAABBCCDD);
    put32(f + HASH + 4 * 0x2A, BUCKET - HASH);
    put32(f + BUCKET, 0);
    put32(f + BUCKET + 4, 0);
    put32(f + BUCKET + 8, 7);
    put32(f + BUCKET + 0xC, 0);
    put32(f + BUCKET + 0x10, 0xFFFFFFFF);
    put32(f + BUCKET + 0x14, 0xFFFFFFFF);
}

#define ONE_LIST 0x48
#define ONE_ITEM 0x4C
#define ONE_MAX 0x200

static void one(u8 *f, int type, u16 sub, u32 size) {
    memset(f, 0, ONE_MAX);
    put32(f + type * 8, 1);
    put32(f + type * 8 + 4, ONE_LIST);
    put32(f + ONE_LIST, ONE_ITEM - ONE_LIST);
    put16(f + ONE_ITEM, sub);
    f[ONE_ITEM + 2] = (u8)type;
    put32(f + ONE_ITEM + 8, size);
}

static int one_swap(u8 *f, u32 size) {
    return rs64_dat_swap(f, ONE_ITEM + size);
}

static void check_string_field(int type, u16 sub, u32 size, u32 field, const char *what) {
    u8 f[ONE_MAX];
    one(f, type, sub, size);
    put32(f + ONE_ITEM + 0x4C, 2);
    put32(f + ONE_ITEM + field, size - 0x10);
    memcpy(f + ONE_ITEM + size - 0x10, "\x01" "ab|cd_ef", 9);
    check(one_swap(f, size) == 0, what);
    check(rd32(f + ONE_ITEM + field) == size - 0x10, what);
    check(memcmp(f + ONE_ITEM + size - 0x10, "\x01" "ab|cd_ef", 9) == 0, what);
}

TEST(test_arena_string) {
    char src[] = "tie_fighter";
    char *copy = rs64_arena_string(src);
    check(copy != NULL && copy != src && strcmp(copy, "tie_fighter") == 0, "arena string");
    check(rs64_arena_string(NULL) == NULL, "arena string of NULL");
}

TEST(test_header) {
    u8 f[FILE_SIZE];
    build(f);
    check(rs64_dat_swap(f, FILE_SIZE) == 0, "swap ok");
    check(rd32(f) == 1 && rd32(f + 4) == LIST0 && rd32(f + 0x3C) == LIST7 && rd32(f + 0x44) == HASH, "header");
    check(rd32(f + LIST0) == ITEM0 - LIST0 && rd32(f + LIST7) == ITEM7 - LIST7, "offset lists");
}

TEST(test_item_header) {
    u8 f[FILE_SIZE];
    build(f);
    rs64_dat_swap(f, FILE_SIZE);
    check(rd16(f + ITEM0) == 0x26 && f[ITEM0 + 2] == 0 && f[ITEM0 + 3] == 1, "subtype and type bytes");
    check(rd16(f + ITEM0 + 4) == 0x1234 && rd16(f + ITEM0 + 6) == 0x5678, "item halves");
    check(rd32(f + ITEM0 + 8) == ITEM0_SIZE && rd32(f + ITEM0 + 0xC) == 0x60, "item size and name");
}

TEST(test_item_body) {
    u8 f[FILE_SIZE];
    build(f);
    rs64_dat_swap(f, FILE_SIZE);
    check(rdf(f + ITEM0 + 0x10) == 1.5f && rdf(f + ITEM0 + 0x18) == -2.0f, "position");
    check(rd32(f + ITEM0 + 0x4C) == 4 && rd32(f + ITEM0 + 0x5C) == 0x6C, "flags and mesh name");
    check(strcmp((char *)f + ITEM0 + 0x60, "camera_01") == 0, "name kept");
    check(strcmp((char *)f + ITEM0 + 0x6C, "mesh_ab") == 0, "mesh name kept");
}

TEST(test_data_after_strings) {
    u8 f[FILE_SIZE];
    build(f);
    rs64_dat_swap(f, FILE_SIZE);
    check(strcmp((char *)f + ITEM3 + 0x30, "path") == 0, "spline name kept");
    check(rd32(f + ITEM3 + 0x20) == 0x38, "spline offset");
    check(rdf(f + ITEM3 + 0x38) == 7.25f && rdf(f + ITEM3 + 0x3C) == 8.5f, "spline data");
    check(strcmp((char *)f + ITEM7 + 0x60, "a|ply") == 0, "trigger targets kept");
    check(rdf(f + ITEM7 + 0x1C) == 30.0f && rd32(f + ITEM7 + 0x68) == 0xAABBCCDD, "trigger data");
}

TEST(test_hash) {
    u8 f[FILE_SIZE];
    build(f);
    rs64_dat_swap(f, FILE_SIZE);
    check(rd32(f + HASH + 4 * 0x2A) == BUCKET - HASH && rd32(f + HASH) == 0, "hash list");
    check(rd32(f + BUCKET + 8) == 7 && rd32(f + BUCKET + 0x10) == 0xFFFFFFFF, "bucket entries");
}

TEST(test_bad_offset) {
    u8 f[FILE_SIZE];
    build(f);
    put32(f + 0x04, FILE_SIZE);
    check(rs64_dat_swap(f, FILE_SIZE) != 0, "list past the end");
    build(f);
    put32(f + LIST0, FILE_SIZE);
    check(rs64_dat_swap(f, FILE_SIZE) != 0, "item past the end");
    build(f);
    put32(f + ITEM0 + 8, FILE_SIZE);
    check(rs64_dat_swap(f, FILE_SIZE) != 0, "item size past the end");
    build(f);
    put32(f + BUCKET + 0x10, 0);
    put32(f + BUCKET + 0x14, 0);
    check(rs64_dat_swap(f, FILE_SIZE) != 0, "bucket without an end");
}

TEST(test_unknown_item_type) {
    u8 f[ONE_MAX];
    one(f, 0, 0x50, 0x60);
    check(one_swap(f, 0x60) != 0, "type 0 item 0x50 is unknown");
    one(f, 7, 0x03, 0x60);
    check(one_swap(f, 0x60) != 0, "a spline in the type 7 list is unknown");
    one(f, 6, 0x10, 0xB0);
    check(one_swap(f, 0xB0) == 0, "a music zone is known");
}

TEST(test_zone_list_halfwords) {
    static const u16 subs[] = {0x0E, 0x13, 0x14, 0x27, 0x3B, 0x3D, 0x46, 0x4B, 0x01, 0x02, 0x26};
    u8 f[ONE_MAX];
    u32 k;
    int i;
    for (k = 0; k < sizeof(subs) / sizeof(subs[0]); k++) {
        one(f, 0, subs[k], 0xA0);
        for (i = 0; i < 12; i++) {
            put16(f + ONE_ITEM + 0x34 + i * 2, (u16)(0x100 * i + 1));
        }
        put32(f + ONE_ITEM + 0x4C, 2);
        check(one_swap(f, 0xA0) == 0, "zone list item");
        check(rd16(f + ONE_ITEM + 0x34) == 1 && rd16(f + ONE_ITEM + 0x36) == 0x101, "zone list starts in order");
        check(rd16(f + ONE_ITEM + 0x4A) == 0xB01, "zone list ends in order");
        check(rd32(f + ONE_ITEM + 0x4C) == 2, "flags after the zone list");
    }
}

TEST(test_hangar_floats) {
    u8 f[ONE_MAX];
    one(f, 0, 0x07, 0x60);
    putf(f + ONE_ITEM + 0x40, 2.5f);
    putf(f + ONE_ITEM + 0x44, -4.0f);
    check(one_swap(f, 0x60) == 0, "hangar item");
    check(rdf(f + ONE_ITEM + 0x40) == 2.5f && rdf(f + ONE_ITEM + 0x44) == -4.0f, "hangar floats stay words");
}

TEST(test_phased_variant) {
    u8 f[ONE_MAX];
    one(f, 0, 0x46, 0xA8);
    put16(f + ONE_ITEM + 0x8E, 3);
    put32(f + ONE_ITEM + 0x90, 0x98);
    memcpy(f + ONE_ITEM + 0x98, "phase_ab", 9);
    check(one_swap(f, 0xA8) == 0, "phased item");
    check(rd16(f + ONE_ITEM + 0x8E) == 3, "phased variant halfword");
    check(rd32(f + ONE_ITEM + 0x90) == 0x98 && strcmp((char *)f + ONE_ITEM + 0x98, "phase_ab") == 0, "phased name kept");
}

TEST(test_string_fields) {
    check_string_field(0, 0x0E, 0xB0, 0x8C, "probe droid name");
    check_string_field(0, 0x13, 0xB0, 0x8C, "TIE bomber name");
    check_string_field(0, 0x3B, 0xB0, 0x8C, "trooper name");
    check_string_field(0, 0x3D, 0xB0, 0x8C, "civilian name");
    check_string_field(0, 0x27, 0xB0, 0x94, "wingman name");
    check_string_field(0, 0x26, 0xB0, 0x64, "camera target");
    check_string_field(0, 0x26, 0xB0, 0x68, "camera name");
    check_string_field(0, 0x01, 0xB0, 0x90, "player start script");
    check_string_field(7, 0x19, 0xD0, 0x78, "spawner names");
    check_string_field(7, 0x20, 0x70, 0x4C, "forced target name");
    check_string_field(7, 0x3A, 0x60, 0x2C, "radar marker item");
}

TEST(test_spline_events) {
    u8 f[ONE_MAX];
    one(f, 3, 0x03, 0x1A0);
    put32(f + ONE_ITEM + 0x28, 2);
    put32(f + ONE_ITEM + 0x2C, 0x180);
    put32(f + ONE_ITEM + 0xD8, 8);
    put16(f + ONE_ITEM + 0xDC, 7);
    put16(f + ONE_ITEM + 0xDE, 0x1D);
    put16(f + ONE_ITEM + 0xE0, 7);
    put16(f + ONE_ITEM + 0xE2, 0x1F);
    putf(f + ONE_ITEM + 0x180, 0.25f);
    put16(f + ONE_ITEM + 0x186, 1);
    putf(f + ONE_ITEM + 0x188, 0.75f);
    put16(f + ONE_ITEM + 0x18E, 0);
    check(one_swap(f, 0x1A0) == 0, "spline item");
    check(rdf(f + ONE_ITEM + 0x180) == 0.25f && rd16(f + ONE_ITEM + 0x184) == 0 && rd16(f + ONE_ITEM + 0x186) == 1,
          "first event");
    check(rdf(f + ONE_ITEM + 0x188) == 0.75f && rd16(f + ONE_ITEM + 0x18E) == 0, "second event");
    check(rd16(f + ONE_ITEM + 0xDC) == 7 && rd16(f + ONE_ITEM + 0xDE) == 0x1D, "first command");
    check(rd16(f + ONE_ITEM + 0xE0) == 7 && rd16(f + ONE_ITEM + 0xE2) == 0x1F, "second command");
}

TEST(test_spline_tokens) {
    u8 f[ONE_MAX];
    one(f, 3, 0x08, 0x1A0);
    put32(f + ONE_ITEM + 0x54, 5);
    putf(f + ONE_ITEM + 0x58, 1.5f);
    put32(f + ONE_ITEM + 0x60, 0x150);
    put32(f + ONE_ITEM + 0x64, 7);
    put32(f + ONE_ITEM + 0x70, 0x160);
    memcpy(f + ONE_ITEM + 0x150, "path_b|path_c", 14);
    memcpy(f + ONE_ITEM + 0x160, "wait_d", 7);
    check(one_swap(f, 0x1A0) == 0, "spline with name tokens");
    check(rd32(f + ONE_ITEM + 0x54) == 5 && rdf(f + ONE_ITEM + 0x58) == 1.5f && rd32(f + ONE_ITEM + 0x60) == 0x150,
          "spline token fields are words");
    check(strcmp((char *)f + ONE_ITEM + 0x150, "path_b|path_c") == 0, "spline token name kept");
    check(strcmp((char *)f + ONE_ITEM + 0x160, "wait_d") == 0, "second spline token name kept");
}
