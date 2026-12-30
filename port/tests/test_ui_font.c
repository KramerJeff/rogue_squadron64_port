#include <stdlib.h>
#include <string.h>

#include "../src/ui_font.h"

#include "rs64_test.h"

static Rs64GfxFrame frame;

void rs64_gfx_texture_epoch_bump(void) {
}

static const Rs64GfxTexture *texture(const int sizes[RS64_UI_FONT_SIZES], Rs64Quads *b) {
    rs64_quads_begin(b, &frame, 800, 600, 1.0f);
    check(rs64_ui_font_texture(&frame, sizes) == 0, "one texture");
    return &frame.textures[0];
}

static int ink(const Rs64GfxTexture *t, const Rs64GfxDraw *d, int quad) {
    const Rs64GfxVertex *a = &frame.vertices[d->first_vertex + (u32)quad * 6];
    const Rs64GfxVertex *c = a + 2;
    int sum = 0;
    int s, y;
    for (y = (int)a->t; y < (int)c->t; y++) {
        for (s = (int)a->s; s < (int)c->s; s++) {
            sum += (int)(t->rgba[y * t->width + s] >> 24);
        }
    }
    return sum / 255;
}

TEST(every_letter_has_a_picture_at_every_size) {
    static const int sizes[RS64_UI_FONT_SIZES] = {41, 35, 30, 27, 24};
    Rs64Quads b;
    const Rs64GfxTexture *t = texture(sizes, &b);
    int size, c;
    for (size = 0; size < RS64_UI_FONT_SIZES; size++) {
        for (c = 33; c < 127; c++) {
            char s[2] = {(char)c, '\0'};
            Rs64GfxDraw *d = rs64_quads_draw(&b, 0);
            rs64_ui_font_draw(&b, d, size, s, 1, 10, 50, 0xFFFFFFFFu);
            checkf(d->vertex_count == 6 && ink(t, d, 0) > 1, "'%c' at size %d", c, sizes[size]);
        }
    }
}

TEST(letters_are_drawn_one_texel_a_pixel) {
    static const int sizes[RS64_UI_FONT_SIZES] = {41, 35, 30, 27, 24};
    Rs64Quads b;
    Rs64GfxDraw *d;
    u32 i;
    texture(sizes, &b);
    d = rs64_quads_draw(&b, 0);
    rs64_ui_font_draw(&b, d, 1, "Water shine", 11, 10.3f, 50.6f, 0xFFFFFFFFu);
    check(d->vertex_count == 6 * 10, "a space draws nothing");
    for (i = d->first_vertex; i < d->first_vertex + d->vertex_count; i += 6) {
        const Rs64GfxVertex *a = &frame.vertices[i];
        const Rs64GfxVertex *c = a + 2;
        check(a->x == (float)(int)a->x && a->y == (float)(int)a->y, "on whole pixels");
        check(c->x - a->x == c->s - a->s && c->y - a->y == c->t - a->t, "at its own size");
    }
}

TEST(widths_add_up_and_scale) {
    static const int sizes[RS64_UI_FONT_SIZES] = {40, 20, 30, 27, 24};
    Rs64Quads b;
    float ab, two;
    texture(sizes, &b);
    ab = rs64_ui_font_width(0, "AB", 2);
    check(ab == rs64_ui_font_width(0, "A", 1) + rs64_ui_font_width(0, "B", 1), "a sum of letters");
    check(rs64_ui_font_width(0, "ABC", 2) == ab, "up to the length given");
    two = rs64_ui_font_width(1, "AB", 2) * 2.0f;
    check(two > ab - 0.01f && two < ab + 0.01f, "half the size is half the width");
}

TEST(a_character_outside_the_font_is_a_space) {
    static const int sizes[RS64_UI_FONT_SIZES] = {40, 20, 30, 27, 24};
    Rs64Quads b;
    Rs64GfxDraw *d;
    texture(sizes, &b);
    d = rs64_quads_draw(&b, 0);
    rs64_ui_font_draw(&b, d, 0, "\x80\x01", 2, 0, 0, 0xFFFFFFFFu);
    check(d->vertex_count == 0, "nothing is drawn");
}

TEST(the_same_sizes_keep_the_same_key) {
    static const int sizes[RS64_UI_FONT_SIZES] = {40, 20, 30, 27, 24};
    static const int others[RS64_UI_FONT_SIZES] = {41, 20, 30, 27, 24};
    Rs64Quads b;
    u64 key = texture(sizes, &b)->key;
    check(texture(sizes, &b)->key == key, "no new upload");
    check(texture(others, &b)->key != key, "another size is another texture");
}

TEST(two_sets_of_sizes_do_not_mix) {
    static const int drawer[RS64_UI_FONT_SIZES] = {40, 20, 30, 27, 24};
    static const int page[RS64_UI_FONT_SIZES] = {128, 48, 40, 32, 28};
    Rs64Quads b;
    float narrow, wide;
    texture(drawer, &b);
    narrow = rs64_ui_font_width(0, "60", 2);
    texture(page, &b);
    wide = rs64_ui_font_width(0, "60", 2);
    check(wide > narrow * 3.1f && wide < narrow * 3.3f, "the page's own size");
    texture(drawer, &b);
    check(rs64_ui_font_width(0, "60", 2) == narrow, "and the drawer's again");
}

TEST(letters_larger_than_the_font_have_smooth_edges) {
    static const int sizes[RS64_UI_FONT_SIZES] = {128, 48, 40, 32, 28};
    Rs64Quads b;
    const Rs64GfxTexture *t = texture(sizes, &b);
    Rs64GfxDraw *d = rs64_quads_draw(&b, 0);
    const Rs64GfxVertex *a;
    int same = 0;
    int y, x;
    rs64_ui_font_draw(&b, d, 0, "/", 1, 10, 200, 0xFFFFFFFFu);
    a = &frame.vertices[d->first_vertex];
    for (y = (int)a[0].t + 20; y < (int)a[2].t - 20; y++) {
        int differs = 0;
        for (x = (int)a[0].s; x < (int)a[2].s; x++) {
            differs |= t->rgba[y * t->width + x] != t->rgba[(y + 1) * t->width + x];
        }
        same += !differs;
    }
    checkf(same == 0, "a slanted line changes on every row, %d rows are repeated", same);
}
