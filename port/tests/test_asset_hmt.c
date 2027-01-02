#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "textures.h"
#include "../src/assets/hmt.h"

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size);
}

#include "rs64_test.h"
#include "fixtures.h"

static void material(u8 *m, u16 type, u16 index, const char *name) {
    put16(m, type);
    put16(m + 2, index);
    putf(m + 4, 0.2f);
    putf(m + 8, 1.0f);
    m[0x10] = 0x0A;
    strcpy((char *)m + 0x14, name);
}

static u8 *build(u32 *size) {
    u8 *f = calloc(1, 0xB0);
    u8 *t = f + 0x54;
    put16(f, 2);
    put32(f + 4, 0x50);
    material(f + 8, 1, 0, "mat0");
    material(f + 8 + 0x24, 2, 0, "mat1");
    put16(f + 0x50, 1);
    put32(t + 0x00, 0x88);
    put32(t + 0x04, 0x98);
    put32(t + 0x20, 0xA0);
    put32(t + 0x24, 0xA8);
    put16(t + 0x28, 16);
    put16(t + 0x2A, 8);
    t[0x2C] = 1;
    t[0x2D] = 4;
    put16(t + 0x2E, 0x0004);
    t[0x30] = 7;
    memset(f + 0x88, 0xA1, 0x10);
    memset(f + 0x98, 0xB1, 0x8);
    memset(f + 0xA0, 0xC1, 0x8);
    strcpy((char *)f + 0xA8, "tex0");
    *size = 0xB0;
    return f;
}

TEST(test_hmt) {
    u32 size;
    u8 *f = build(&size);
    struct Rs64HmtFile *h = rs64_hmt_load(f, size, 0);
    struct texture_entry *e;
    check(h != NULL, "hmt_loaded");
    if (h == NULL) {
        return;
    }
    check(h->material_count == 2, "hmt_material_count");
    check(h->materials[0].material_type == 1 && h->materials[0].texture_index == 0, "hmt_material0");
    check(h->materials[0].misc_float == 0.2f && h->materials[0].one == 1.0f && h->materials[0].alwaysa == 0x0A,
          "hmt_material0_floats");
    check(strcmp(h->materials[0].material_name, "mat0") == 0, "hmt_material0_name");
    check(h->materials[1].material_type == 2 && strcmp(h->materials[1].material_name, "mat1") == 0, "hmt_material1");
    check(h->textures != NULL && h->textures->count == 1, "hmt_texture_count");
    e = &h->textures->ents[0];
    check(e->width == 16 && e->height == 8 && e->one == 1 && e->bit_depth == 4 && e->flags_type == 4, "hmt_tex_dims");
    check(e->transparency_color.r == 7, "hmt_tex_colour");
    check(e->pixel_offsets[0] != NULL && ((u8 *)e->pixel_offsets[0])[0] == 0xA1, "hmt_tex_mip0");
    check(e->pixel_offsets[1] != NULL && ((u8 *)e->pixel_offsets[1])[7] == 0xB1, "hmt_tex_mip1");
    check(e->pixel_offsets[2] == NULL, "hmt_tex_unused_mip");
    check(e->plte_offset != NULL && ((u8 *)e->plte_offset)[0] == 0xC1, "hmt_tex_palette");
    check(e->texture_name_offset != NULL && strcmp(e->texture_name_offset, "tex0") == 0, "hmt_tex_name");
    free(h);
    free(f);
}

TEST(test_no_textures) {
    u8 f[0x2C] = {0};
    struct Rs64HmtFile *h;
    put16(f, 1);
    material(f + 8, 2, 0, "only");
    h = rs64_hmt_load(f, sizeof(f), 0);
    check(h != NULL && h->textures == NULL && h->material_count == 1, "hmt_no_textures");
    free(h);
}

TEST(test_bad_offset) {
    u32 size;
    u8 *f = build(&size);
    put32(f + 4, 0x400);
    check(rs64_hmt_load(f, size, 0) == NULL, "hmt_texture_offset_past_end");
    free(f);
}

void decrypt_ns_hmt(u8 *buf, s32 size, u32 key);

static void encrypt(u8 *buf, u32 size, u32 key) {
    u32 i;
    for (i = 0; i < size; i++) {
        u8 c = buf[i] ^ (u8)key;
        buf[i] = c;
        key = ((key >> 8) | (key << 24)) + c;
    }
}

static u8 *build_naboo(u32 count, u32 *size) {
    u32 n = count == 0 ? 1 : count;
    u32 data = 0x50 + n * 0x34 + 4;
    u32 total = data + 0x10;
    u8 *f = calloc(1, total);
    u32 i;
    put16(f, 0);
    put32(f + 4, 0x50);
    put16(f + 0x50, (u16)count);
    for (i = 0; i < n; i++) {
        u8 *t = f + 0x54 + i * 0x34;
        put32(t + 0x00, data);
        put32(t + 0x24, data + 8);
    }
    strcpy((char *)f + data + 8, "tex");
    *size = total;
    return f;
}

TEST(test_naboo_check) {
    u32 size;
    u8 *f = build(&size);
    u8 *g;
    u32 gsize;

    check(rs64_hmt_naboo_check(f, size) == 1, "naboo_plain_passes");
    encrypt(f, size, 0x12345678);
    g = malloc(size);
    memcpy(g, f, size);
    decrypt_ns_hmt(f, (s32)size, 0x12345678);
    check(rs64_hmt_naboo_check(f, size) == 1, "naboo_right_key_passes");
    decrypt_ns_hmt(g, (s32)size, 0x12345679);
    check(rs64_hmt_naboo_check(g, size) == 0, "naboo_wrong_key_fails");
    free(g);
    free(f);

    f = build_naboo(40, &size);
    check(rs64_hmt_naboo_check(f, size) == 1, "naboo_count_40_passes");
    free(f);
    f = build_naboo(41, &size);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_count_41_fails");
    free(f);
    f = build_naboo(0, &size);
    check(rs64_hmt_naboo_check(f, size) == 1, "naboo_count_0_passes");
    free(f);

    f = build(&size);
    put32(f + 4, 0x52);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_misaligned_offset_word_fails");
    put32(f + 4, size + 4);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_offset_word_past_end_fails");
    put32(f + 4, size);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_offset_word_at_end_reads_nothing");
    free(f);

    f = build(&size);
    put32(f + 0x54 + 0x24, 0);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_zero_name_fails");
    put32(f + 0x54 + 0x24, 0xA6);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_misaligned_name_fails");
    put32(f + 0x54 + 0x24, size + 4);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_name_past_end_fails");
    put32(f + 0x54 + 0x24, size);
    check(rs64_hmt_naboo_check(f, size) == 1, "naboo_name_at_end_passes");
    put32(f + 0x54, 0);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_zero_pixels_fails");
    put32(f + 0x54, 0x8A);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_misaligned_pixels_fails");
    put32(f + 0x54, size + 4);
    check(rs64_hmt_naboo_check(f, size) == 0, "naboo_pixels_past_end_fails");
    free(f);

    f = build_naboo(1, &gsize);
    put32(f + 0x54, 8);
    put32(f + 0x54 + 0x24, 8);
    put16(f + 0x50, 2);
    check(rs64_hmt_naboo_check(f, 0x84) == 0, "naboo_entries_past_size_stop");
    put16(f + 0x50, 1);
    check(rs64_hmt_naboo_check(f, 0x84) == 1, "naboo_one_entry_fits");
    check(rs64_hmt_naboo_check(f, 0x70) == 0, "naboo_entry_cut_by_size_reads_nothing");
    check(rs64_hmt_naboo_check(f, 4) == 0, "naboo_too_small_fails");
    free(f);
}

TEST(one_name_for_two_pictures_in_a_file_is_told_apart) {
    static u8 pixels[3][4];
    static char name[] = "f_calamaribuild";
    static char other[] = "roof";
    struct {
        struct Rs64HmtTextureSection s;
        struct texture_entry more[4];
    } t;
    char first[17];
    char second[17];
    char third[17];
    int i;

    memset(&t, 0, sizeof(t));
    t.s.count = 5;
    for (i = 0; i < 5; i++) {
        t.s.ents[i].texture_name_offset = i == 3 ? other : name;
        t.s.ents[i].pixel_offsets[0] = pixels[i < 3 ? i : 1];
    }
    strcpy(first, rs64_hmt_own_texture(&t.s, 0)->texture_name_offset);
    strcpy(second, rs64_hmt_own_texture(&t.s, 1)->texture_name_offset);
    strcpy(third, rs64_hmt_own_texture(&t.s, 2)->texture_name_offset);
    check(strcmp(first, name) == 0, "the first picture keeps its name");
    check(strcmp(second, first) != 0 && strcmp(third, first) != 0 && strcmp(second, third) != 0, "the others get names of their own");
    check(strlen(second) <= 16 && strlen(third) <= 16, "the new names fit the game's 16 letters");
    check(strcmp(rs64_hmt_own_texture(&t.s, 3)->texture_name_offset, other) == 0, "a name used once stays");
    check(strcmp(rs64_hmt_own_texture(&t.s, 4)->texture_name_offset, second) == 0, "one picture listed twice has one name");
    check(strcmp(t.s.ents[1].texture_name_offset, name) == 0, "the file itself is not changed");
    check(rs64_hmt_own_texture(&t.s, 2)->pixel_offsets[0] == pixels[2], "the picture is its own");
}
