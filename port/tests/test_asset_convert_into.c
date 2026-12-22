#include "PR/ultratypes.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/assets/convert.h"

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

struct Item {
    u8 *data[2];
    u32 word;
    u16 half[2];
    u8 tag[3];
};

static const Rs64Field item_fields[] = {
    {RS64_F_OFFSET, 0, offsetof(struct Item, data), 2, NULL},
    {RS64_F_U32, 8, offsetof(struct Item, word), 1, NULL},
    {RS64_F_U16, 12, offsetof(struct Item, half), 2, NULL},
    {RS64_F_BYTES, 16, offsetof(struct Item, tag), 3, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct item_struct = {"Item", 20, sizeof(struct Item), item_fields};

struct InPlace {
    u32 a;
    u8 keep[4];
    u16 b;
};

static const Rs64Field in_place_fields[] = {
    {RS64_F_U32, 0, 0, 1, NULL},
    {RS64_F_U16, 8, 8, 1, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct in_place_struct = {"InPlace", 12, 12, in_place_fields};

static u8 file[64];

static void build(void) {
    memset(file, 0, sizeof(file));
    put32(file + 0, 40);
    put32(file + 4, 0);
    put32(file + 8, 0xDEADBEEF);
    put16(file + 12, 0x1234);
    put16(file + 14, 0x5678);
    memcpy(file + 16, "abc", 3);
    put32(file + 20, 0);
    put32(file + 24, 44);
    put32(file + 28, 7);
    file[40] = 0x55;
    file[44] = 0x66;
}

TEST(test_into_converts_each_element) {
    struct Item out[2];
    build();
    memset(out, 0xEE, sizeof(out));
    CHECK(rs64_convert_into(&item_struct, 2, file, out, file, sizeof(file)) == 0);
    CHECK(out[0].data[0] == file + 40 && out[0].data[0][0] == 0x55);
    CHECK(out[0].data[1] == NULL);
    CHECK(out[0].word == 0xDEADBEEFu && out[0].half[0] == 0x1234 && out[0].half[1] == 0x5678);
    CHECK(memcmp(out[0].tag, "abc", 3) == 0);
    CHECK(out[1].data[0] == NULL && out[1].data[1] == file + 44 && out[1].word == 7);
}

static int quiet_failure(int *rc) {
    struct Item out;
    FILE *f = tmpfile();
    int saved = dup(fileno(stderr));
    long n;
    build();
    put32(file + 4, sizeof(file));
    fflush(stderr);
    dup2(fileno(f), fileno(stderr));
    *rc = rs64_convert_into(&item_struct, 1, file, &out, file, sizeof(file));
    fflush(stderr);
    dup2(saved, fileno(stderr));
    close(saved);
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fclose(f);
    return n == 0 && out.data[1] == NULL && out.data[0] == file + 40;
}

TEST(test_into_offset_past_end_fails_quietly) {
    int rc = 0;
    CHECK(quiet_failure(&rc));
    CHECK(rc != 0);
}

TEST(test_into_in_place) {
    u8 buf[24];
    u32 a;
    u16 b;
    memset(buf, 0, sizeof(buf));
    put32(buf, 0x01020304);
    memcpy(buf + 4, "keep", 4);
    put16(buf + 8, 0xA0B0);
    put32(buf + 12, 0x0A0B0C0D);
    put16(buf + 20, 0x1122);
    CHECK(rs64_convert_into(&in_place_struct, 2, buf, buf, NULL, 0) == 0);
    memcpy(&a, buf, 4);
    memcpy(&b, buf + 8, 2);
    CHECK(a == 0x01020304u && b == 0xA0B0 && memcmp(buf + 4, "keep", 4) == 0);
    memcpy(&a, buf + 12, 4);
    memcpy(&b, buf + 20, 2);
    CHECK(a == 0x0A0B0C0Du && b == 0x1122);
}
