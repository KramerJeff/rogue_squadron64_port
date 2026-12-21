#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hmp.h"
#include "../src/assets/hmp_load.h"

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

#define LIGHT_AT 0x30
#define TILE_AT (LIGHT_AT + 0xC + 2 * 0x20)
#define FILE_SIZE (TILE_AT + 2 * 0x1E + 2)

static void build(u8 *f) {
    int i;
    memset(f, 0, FILE_SIZE);
    putf(f, 10.0f);
    putf(f + 4, 20.0f);
    putf(f + 8, 30.0f);
    putf(f + 0xC, 0.5f);
    putf(f + 0x10, 0.25f);
    putf(f + 0x14, 0.5f);
    put16(f + 0x18, 2);
    put16(f + 0x1A, 7);
    put32(f + 0x1C, TILE_AT);
    put32(f + 0x20, LIGHT_AT);
    put16(f + 0x24, 2);
    put16(f + 0x26, 2);
    for (i = 0; i < 4; i++) {
        put16(f + 0x28 + i * 2, (u16)(i & 1));
    }
    put32(f + LIGHT_AT, 2);
    f[LIGHT_AT + 4] = 0x11;
    f[LIGHT_AT + 7] = 0x44;
    f[LIGHT_AT + 8] = 0x55;
    putf(f + LIGHT_AT + 0xC, 1.5f);
    f[LIGHT_AT + 0xC + 0xC] = 0;
    putf(f + LIGHT_AT + 0xC + 0x10, -1.0f);
    putf(f + LIGHT_AT + 0xC + 0x1C, 3.0f);
    putf(f + LIGHT_AT + 0x2C, 200.0f);
    f[LIGHT_AT + 0x2C + 0xC] = 1;
    f[LIGHT_AT + 0x2C + 0xF] = 1;
    putf(f + LIGHT_AT + 0x2C + 0x18, 9.0f);
    putf(f + LIGHT_AT + 0x2C + 0x1C, 4.0f);
    put16(f + TILE_AT, 0x1234);
    f[TILE_AT + 2] = 3;
    f[TILE_AT + 3] = 0xFE;
    f[TILE_AT + 5 + 24] = 0x7F;
    put16(f + TILE_AT + 0x1E, 6);
}

TEST(test_header) {
    u8 f[FILE_SIZE];
    struct hmp_header *h;
    build(f);
    h = rs64_hmp_load(f, FILE_SIZE);
    check(h != NULL, "loaded");
    if (h == NULL) {
        return;
    }
    check(h->floats[0] == 10.0f && h->floats[2] == 30.0f, "origin");
    check(h->scales[1] == 0.25f, "height scale");
    check(h->tile_count == 2 && h->texture_count == 7, "counts");
    check(h->width == 2 && h->height == 2, "size");
    check(h->tile_indices[0] == 0 && h->tile_indices[1] == 1 && h->tile_indices[3] == 1, "tile indices");
}

TEST(test_tiles) {
    u8 f[FILE_SIZE];
    struct hmp_header *h;
    build(f);
    h = rs64_hmp_load(f, FILE_SIZE);
    if (h == NULL) {
        check(0, "tiles loaded");
        return;
    }
    check(h->tiles[0].texmap_idx == 0x1234, "tile texmap");
    check(h->tiles[0].flags == 3 && h->tiles[0].min_height == -2, "tile bytes");
    check(h->tiles[0].height_values[24] == 0x7F, "tile heights");
    check(h->tiles[1].texmap_idx == 6, "second tile");
}

TEST(test_lights) {
    u8 f[FILE_SIZE];
    struct hmp_header *h;
    build(f);
    h = rs64_hmp_load(f, FILE_SIZE);
    if (h == NULL) {
        check(0, "lights loaded");
        return;
    }
    check(h->light_data->light_object_count == 2, "light count");
    check(h->light_data->terrain_shadow_color.r == 0x11 && h->light_data->world_light_color.r == 0x55, "colours");
    check(h->light_data->terrain_shadow_color.a == 0x44, "colour alpha");
    check(h->light_data->glo.rgb_intensity[0] == 1.5f && h->light_data->glo.light_direction[0] == -1.0f, "global");
    check(h->light_data->glo.unk24 == 3.0f, "global tail");
    check(h->light_data->lights[0].rgb_intensity[0] == 200.0f && h->light_data->lights[0].active == 1, "light");
    check(h->light_data->lights[0].expansionPakOnly == 1, "light flags");
    check(h->light_data->lights[0].location[2] == 9.0f && h->light_data->lights[0].size_scale == 4.0f, "light floats");
}

TEST(test_bad_offset) {
    u8 f[FILE_SIZE];
    build(f);
    put32(f + 0x1C, FILE_SIZE - 4);
    check(rs64_hmp_load(f, FILE_SIZE) == NULL, "tiles past the end");
    build(f);
    put32(f + LIGHT_AT, 50);
    check(rs64_hmp_load(f, FILE_SIZE) == NULL, "lights past the end");
    build(f);
    put16(f + 0x24, 200);
    check(rs64_hmp_load(f, FILE_SIZE) == NULL, "grid past the end");
}

TEST(test_tex_swap) {
    u8 t[8] = {0x12, 0x34, 0xFF, 0xFF, 0x00, 0x05, 0xAB, 0xCD};
    u16 *w = (u16 *)t;
    rs64_hmp_tex_swap(t, sizeof(t));
    check(w[0] == 0x1234 && w[1] == 0xFFFF && w[2] == 5 && w[3] == 0xABCD, "tex swap");
}
