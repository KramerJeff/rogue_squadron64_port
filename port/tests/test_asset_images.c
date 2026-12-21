#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "textures.h"
#include "../src/assets/images.h"

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size);
}

void rs_free(void *p) {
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

static void header(u8 *rec, u32 image_size, u16 w, u16 h, u16 flags) {
    put32(rec, image_size);
    put16(rec + 4 + 0x28, w);
    put16(rec + 4 + 0x2A, h);
    rec[4 + 0x2C] = 1;
    rec[4 + 0x2D] = 4;
    put16(rec + 4 + 0x2E, flags);
    rec[4 + 0x30] = 9;
}

TEST(test_last_record_unpadded) {
    u8 *file = calloc(1, 0xA6);
    u32 native_size = 0;
    u8 *n;
    struct full_image_header *a;
    struct full_image_header *b;
    header(file, 0x64, 8, 8, 0x0002);
    put32(file + 4, 0x34);
    header(file + 0x68, 0x3A, 4, 2, 0x0003);
    put32(file + 0x68 + 4, 0x34);
    memset(file + 0x68 + 0x38, 0xF0, 6);
    n = rs64_image_file_native(file, 0xA6, &native_size);
    check(n != NULL, "unpadded_converted");
    if (n != NULL) {
        a = (struct full_image_header *)n;
        b = (struct full_image_header *)(n + ((a->image_size + 7) & ~3));
        check(b->ent.width == 4 && b->ent.flags_type == 3, "unpadded_second_dims");
        check(((u8 *)b->ent.pixel_offsets[0])[5] == 0xF0, "unpadded_second_pixels");
    }
    free(file);
}

TEST(test_single) {
    u8 *file = rs_malloc(0x40, 0);
    struct full_image_header *h;
    header(file, 0x39, 4, 4, 0x0005);
    put32(file + 4, 0x34);
    put32(file + 4 + 0x24, 0x3C - 4);
    memset(file + 0x38, 0xE0, 4);
    memcpy(file + 0x3C, "xy", 3);
    h = rs64_image_single_replace(file);
    check(h != NULL && h->ent.width == 4 && h->ent.flags_type == 5, "single_dims");
    check(h != NULL && ((u8 *)h->ent.pixel_offsets[0])[0] == 0xE0, "single_pixels");
    check(h != NULL && h->ent.texture_name_offset != NULL && strcmp(h->ent.texture_name_offset, "xy") == 0,
          "single_name");
    free(h);
}

TEST(test_partial) {
    u8 img[16] = {0x12, 0x34, 0, 8, 0, 32, 0, 16, 1, 2, 3, 4, 0xEE, 0xEE, 0xEE, 0xEE};
    struct partial_image_header *p = (struct partial_image_header *)img;
    rs64_image_fix_partial(p);
    check(p->flags_type.as_u16 == 0x1234, "partial_flags");
    check(p->image_pixel_width == 32 && p->image_pixel_height == 16, "partial_size");
    check(p->bit_depth == 8 && p->transparency_color.r == 1 && p->transparency_color.a == 4, "partial_bytes");
    check(img[12] == 0xEE, "partial_pixels_untouched");
}

TEST(test_full_file) {
    u8 *file = calloc(1, 0xB8);
    u32 native_size = 0;
    u32 off = 0;
    int count = 0;
    u8 *n;
    struct full_image_header *a;
    struct full_image_header *b;
    header(file, 0x61, 32, 16, 0x1234);
    put32(file + 4 + 0x00, 0x34);
    put32(file + 4 + 0x04, 0x44);
    put32(file + 4 + 0x20, 0x54);
    put32(file + 4 + 0x24, 0x5C);
    memset(file + 0x38, 0xA0, 0x10);
    memset(file + 0x48, 0xB0, 0x10);
    memset(file + 0x58, 0xC0, 0x8);
    memcpy(file + 0x60, "abc", 4);
    header(file + 0x68, 0x39, 8, 2, 0x0002);
    put32(file + 0x68 + 4, 0x34);
    memset(file + 0x68 + 0x38, 0xD0, 8);
    n = rs64_image_file_native(file, 0xB8, &native_size);
    check(n != NULL, "full_converted");
    if (n == NULL) {
        return;
    }
    while (off < native_size - 0x10) {
        count++;
        off += (((struct full_image_header *)(n + off))->image_size + 7) & ~3;
    }
    check(count == 2, "full_walk_count");
    a = (struct full_image_header *)n;
    b = (struct full_image_header *)(n + ((a->image_size + 7) & ~3));
    check(a->ent.width == 32 && a->ent.height == 16 && a->ent.bit_depth == 4 && a->ent.one == 1, "full_dims");
    check(a->ent.flags_type == 0x1234 && a->ent.transparency_color.r == 9, "full_flags");
    check(((u8 *)a->ent.pixel_offsets[0])[0] == 0xA0 && ((u8 *)a->ent.pixel_offsets[0])[15] == 0xA0, "full_mip0");
    check(((u8 *)a->ent.pixel_offsets[1])[0] == 0xB0, "full_mip1");
    check(a->ent.pixel_offsets[2] == NULL, "full_unused_mip_null");
    check(((u8 *)a->ent.plte_offset)[0] == 0xC0, "full_palette");
    check(a->ent.texture_name_offset != NULL && strcmp(a->ent.texture_name_offset, "abc") == 0, "full_name");
    check(b->ent.width == 8 && ((u8 *)b->ent.pixel_offsets[0])[0] == 0xD0, "full_second_image");
    check(b->ent.plte_offset == NULL && b->ent.texture_name_offset == NULL, "full_second_no_palette");
    free(file);
}
