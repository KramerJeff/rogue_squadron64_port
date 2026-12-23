#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/mips.h"

#include "rs64_test.h"

static Rs64GfxDraw one;
static Rs64GfxTexture textures[2];
static Rs64GfxFrame frame;
static u8 texel[4];
static u8 image[128 * 128 * 4];
static u8 mips[128 * 128 * 4];

static const Gfx both = gsDPSetCombineLERP(TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, COMBINED, 0, TEXEL1, 0, 0, 0, 0, COMBINED);

static Rs64GfxDraw *world(void) {
    int i;

    memset(&one, 0, sizeof(one));
    memset(&frame, 0, sizeof(frame));
    memset(textures, 0, sizeof(textures));
    frame.draws = &one;
    frame.draw_count = 1;
    frame.textures = textures;
    frame.texture_count = 2;
    for (i = 0; i < 2; i++) {
        textures[i].width = textures[i].height = 64;
        textures[i].rgba = (u32 *)texel;
    }
    one.othermode_h = G_CYC_2CYCLE | G_TF_BILERP;
    one.othermode_l = Z_CMP | Z_UPD;
    one.combine_hi = both.words.w0 & 0xFFFFFF;
    one.combine_lo = both.words.w1;
    one.texture_count = 2;
    one.texture[0] = 0;
    one.texture[1] = 1;
    return &one;
}

static Rs64GfxDraw *ground(void) {
    Rs64GfxDraw *d = world();

    d->othermode_l = 0;
    d->st_in_texels = d->terrain = 1;
    return d;
}

static void expect(int want, const char *what) {
    int got = rs64_gfx_mips_for(&frame, &one, 0);

    checkf(got == want, "%s: %d, want %d", what, got, want);
}

TEST(the_world_and_the_ground_get_mips) {
    world();
    expect(RS64_MIPS_WORLD, "a depth-tested bilinear triangle");
    check(rs64_gfx_mips_for(&frame, &one, 1) == RS64_MIPS_WORLD, "its second texture too");
    ground();
    expect(RS64_MIPS_GROUND, "ground without a depth test");
    one.othermode_l = Z_CMP;
    expect(RS64_MIPS_GROUND, "ground with a depth test");
}

static void left_out(Rs64GfxDraw *(*make)(void), const char *name) {
    char what[96];
    int rule;

    for (rule = 0; rule < 12; rule++) {
        static const char *const rules[] = {
            "a rectangle", "point sampling", "an alpha threshold", "an alpha dither", "fill mode", "copy mode",
            "a backdrop part", "a nearest texture", "a pack texture by name", "a pack texture in memory", "no texture",
            "the boot logos",
        };
        Rs64GfxDraw *d = make();

        switch (rule) {
            case 0: d->screen_space = 1; break;
            case 1: d->othermode_h = G_CYC_2CYCLE | G_TF_POINT; break;
            case 2: d->othermode_l |= G_AC_THRESHOLD; break;
            case 3: d->othermode_l |= G_AC_DITHER; break;
            case 4: d->othermode_h = G_CYC_FILL | G_TF_BILERP; break;
            case 5: d->othermode_h = G_CYC_COPY | G_TF_BILERP; break;
            case 6: d->picture_fit_s[0] = 1.0f; break;
            case 7: textures[0].nearest = 1; break;
            case 8: snprintf(textures[0].hd_key, sizeof(textures[0].hd_key), "pack/picture"); break;
            case 9: textures[0].ktx2 = texel; break;
            case 10: d->texture_count = 0; break;
            case 11: frame.boot_logos = 1; break;
        }
        snprintf(what, sizeof(what), "%s with %s", name, rules[rule]);
        expect(RS64_MIPS_NONE, what);
    }
}

static void blend(u32 how, Gfx cc) {
    one.othermode_l |= FORCE_BL | how;
    one.combine_hi = cc.words.w0 & 0xFFFFFF;
    one.combine_lo = cc.words.w1;
}

TEST(only_a_blend_by_the_texture_weighs_its_alpha) {
    const u32 over = GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA);
    const u32 add = GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1);
    const u32 add_all = GBL_c2(G_BL_CLR_IN, G_BL_0, G_BL_CLR_MEM, G_BL_1);
    const Gfx textured = gsDPSetCombineMode(G_CC_MODULATERGBA, G_CC_PASS2);
    const Gfx second = gsDPSetCombineLERP(0, 0, 0, TEXEL0, 0, 0, 0, SHADE, 0, 0, 0, COMBINED, COMBINED, 0, TEXEL1, 0);
    const Gfx plain = gsDPSetCombineMode(G_CC_MODULATERGB, G_CC_PASS2);

    world();
    blend(over, textured);
    expect(RS64_MIPS_WORLD | RS64_MIPS_BLENDED, "a blended triangle");
    world();
    blend(add, textured);
    expect(RS64_MIPS_WORLD | RS64_MIPS_BLENDED, "an additive triangle");
    world();
    blend(add_all, textured);
    expect(RS64_MIPS_WORLD, "an additive triangle whose colour is added whole");
    world();
    blend(over, second);
    expect(RS64_MIPS_WORLD, "alpha from the other texture");
    check(rs64_gfx_mips_for(&frame, &one, 1) == (RS64_MIPS_WORLD | RS64_MIPS_BLENDED), "the texture whose alpha the second cycle reads");
    world();
    blend(over, plain);
    expect(RS64_MIPS_WORLD, "blended by the vertex alpha only");
    world();
    blend(0, textured);
    expect(RS64_MIPS_WORLD, "not blended");
    ground();
    blend(over, textured);
    expect(RS64_MIPS_GROUND | RS64_MIPS_BLENDED, "blended ground");
}

TEST(each_rule_leaves_a_draw_as_it_was) {
    left_out(world, "a world triangle");
    left_out(ground, "ground");
    world()->othermode_l = Z_UPD;
    expect(RS64_MIPS_NONE, "a triangle that only writes depth");
    world()->othermode_l = 0;
    expect(RS64_MIPS_NONE, "the sky, which has no depth test");
    world()->st_in_texels = 1;
    one.othermode_l = 0;
    expect(RS64_MIPS_NONE, "a sprite without a depth test is not ground");
}

TEST(each_texture_is_judged_by_itself) {
    world();
    snprintf(textures[1].hd_key, sizeof(textures[1].hd_key), "pack/picture");
    expect(RS64_MIPS_WORLD, "the first texture");
    check(rs64_gfx_mips_for(&frame, &one, 1) == RS64_MIPS_NONE, "the second, from a pack, keeps its own");
    one.texture[1] = 7;
    check(rs64_gfx_mips_for(&frame, &one, 1) == RS64_MIPS_NONE, "a texture the frame does not have");
    one.texture[1] = -1;
    check(rs64_gfx_mips_for(&frame, &one, 1) == RS64_MIPS_NONE, "no second texture");
}

TEST(a_texture_the_colours_do_not_read_gets_none) {
    const Gfx first = gsDPSetCombineMode(G_CC_MODULATERGB, G_CC_PASS2);
    const Gfx second = gsDPSetCombineLERP(0, 0, 0, SHADE, 0, 0, 0, SHADE, COMBINED, 0, TEXEL1_ALPHA, 0, 0, 0, 0, COMBINED);

    world();
    blend(0, first);
    expect(RS64_MIPS_WORLD, "the texture that is read");
    check(rs64_gfx_mips_for(&frame, &one, 1) == RS64_MIPS_NONE, "a tile left over from another draw");
    world();
    blend(0, second);
    expect(RS64_MIPS_NONE, "only the second is read");
    check(rs64_gfx_mips_for(&frame, &one, 1) == RS64_MIPS_WORLD, "by its alpha, in the second cycle");
    one.othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    check(rs64_gfx_mips_for(&frame, &one, 1) == RS64_MIPS_NONE, "which one-cycle mode does not run");
}

static u32 world_levels(u32 width, u32 height) {
    return rs64_gfx_mip_levels(width, height, RS64_MIPS_WORLD);
}

static u32 all_texels(u32 width, u32 height) {
    return rs64_gfx_mip_texels(width, height, world_levels(width, height));
}

TEST(levels_go_down_to_one_texel) {
    check(world_levels(64, 64) == 7 && rs64_gfx_mip_texels(64, 64, 7) == 1365, "64x64");
    check(world_levels(1, 1) == 1 && rs64_gfx_mip_texels(1, 1, 1) == 0, "1x1 has no smaller copy");
    check(world_levels(1, 8) == 4 && rs64_gfx_mip_texels(1, 8, 4) == 7, "1x8");
    check(world_levels(5, 3) == 3 && rs64_gfx_mip_texels(5, 3, 3) == 3, "5x3: 2x1 and 1x1");
}

TEST(the_ground_stops_at_level_two) {
    check(rs64_gfx_mip_levels(64, 64, RS64_MIPS_GROUND) == 3, "64x64 ground has levels 0 to 2");
    check(rs64_gfx_mip_levels(64, 64, RS64_MIPS_GROUND | RS64_MIPS_BLENDED) == 3, "blended ground too");
    check(rs64_gfx_mip_levels(64, 64, RS64_MIPS_WORLD | RS64_MIPS_BLENDED) == 7, "a blended model goes down to one texel");
    check(rs64_gfx_mip_levels(2, 1, RS64_MIPS_GROUND) == 2, "small ground has what it can");
    check(rs64_gfx_mip_texels(64, 64, 3) == 32 * 32 + 16 * 16, "two smaller copies");
    memset(image, 90, sizeof(image));
    memset(mips, 0xEE, sizeof(mips));
    rs64_gfx_build_mips((u32 *)image, 64, 64, 3, 1, 1, 0, (u32 *)mips);
    check(mips[(32 * 32 + 16 * 16) * 4 - 1] == 90 && mips[(32 * 32 + 16 * 16) * 4] == 0xEE, "only those are built");
}

static void put(u32 width, u32 x, u32 y, int r, int g, int b, int a) {
    u8 *p = &image[(y * width + x) * 4];

    p[0] = (u8)r;
    p[1] = (u8)g;
    p[2] = (u8)b;
    p[3] = (u8)a;
}

static void build_for(int by_alpha, u32 width, u32 height, int keep_s, int keep_t) {
    memset(mips, 0xEE, sizeof(mips));
    rs64_gfx_build_mips((u32 *)image, width, height, world_levels(width, height), keep_s, keep_t, by_alpha, (u32 *)mips);
    checkf(mips[all_texels(width, height) * 4] == 0xEE, "%ux%u: nothing is written past the last level",
           (unsigned)width, (unsigned)height);
}

static void build(u32 width, u32 height, int keep_s, int keep_t) {
    build_for(0, width, height, keep_s, keep_t);
}

static const u8 *mip(u32 width, u32 height, u32 level, u32 x, u32 y) {
    u32 at = 0;
    u32 i;

    for (i = 1; i < level; i++) {
        at += (width >> i ? width >> i : 1) * (height >> i ? height >> i : 1);
    }
    return &mips[(at + y * (width >> level ? width >> level : 1) + x) * 4];
}

static int is(const u8 *p, int r, int g, int b, int a) {
    int ok = p[0] == r && p[1] == g && p[2] == b && p[3] == a;

    if (!ok) {
        fprintf(stderr, "  texel is %d,%d,%d,%d, want %d,%d,%d,%d\n", p[0], p[1], p[2], p[3], r, g, b, a);
    }
    return ok;
}

TEST(a_solid_colour_stays_solid) {
    static const u8 sides[][2] = {{64, 64}, {5, 3}, {1, 9}, {7, 1}, {33, 12}};
    u32 i;
    u32 k;
    int keep;

    for (i = 0; i < sizeof(sides) / sizeof(sides[0]); i++) {
        for (keep = 0; keep < 2; keep++) {
            u32 w = sides[i][0];
            u32 h = sides[i][1];
            int same = 1;
            for (k = 0; k < w * h; k++) {
                put(w, k, 0, 200, 100, 3, 128);
            }
            build(w, h, keep, keep);
            for (k = 0; k < all_texels(w, h); k++) {
                same &= is(&mips[k * 4], 200, 100, 3, 128);
            }
            checkf(same, "%ux%u, keep %d", (unsigned)w, (unsigned)h, keep);
        }
    }
}

TEST(a_checker_becomes_grey) {
    u32 k;

    for (k = 0; k < 16; k++) {
        int v = (k + k / 4) % 2 ? 255 : 0;
        put(4, k, 0, v, v, v, 255);
    }
    build(4, 4, 0, 0);
    check(is(mip(4, 4, 1, 0, 0), 128, 128, 128, 255) && is(mip(4, 4, 1, 1, 1), 128, 128, 128, 255), "level 1");
    check(is(mip(4, 4, 2, 0, 0), 128, 128, 128, 255), "level 2");
}

TEST(transparent_texels_do_not_tint) {
    put(2, 0, 0, 200, 40, 10, 255);
    put(2, 1, 0, 0, 255, 0, 0);
    put(2, 0, 1, 200, 40, 10, 255);
    put(2, 1, 1, 0, 255, 0, 0);
    build_for(1, 2, 2, 0, 0);
    check(is(mip(2, 2, 1, 0, 0), 200, 40, 10, 128), "the hidden green does not show, and the alpha is averaged");
    put(2, 0, 0, 100, 0, 0, 0);
    put(2, 1, 0, 0, 100, 0, 0);
    put(2, 0, 1, 100, 0, 0, 0);
    put(2, 1, 1, 0, 100, 0, 0);
    build_for(1, 2, 2, 0, 0);
    check(is(mip(2, 2, 1, 0, 0), 50, 50, 0, 0), "with no alpha at all the plain average is kept");
}

TEST(an_opaque_draw_averages_the_colours_it_shows) {
    put(2, 0, 0, 240, 240, 240, 240);
    put(2, 1, 0, 0, 0, 0, 0);
    put(2, 0, 1, 80, 80, 80, 80);
    put(2, 1, 1, 0, 0, 0, 0);
    build(2, 2, 0, 0);
    check(is(mip(2, 2, 1, 0, 0), 80, 80, 80, 80), "an intensity texture, whose alpha is its brightness, keeps its brightness");
}

TEST(odd_sides_use_every_texel_evenly) {
    put(3, 0, 0, 30, 0, 0, 255);
    put(3, 1, 0, 60, 0, 0, 255);
    put(3, 2, 0, 90, 0, 0, 255);
    build(3, 1, 0, 0);
    check(is(mip(3, 1, 1, 0, 0), 60, 0, 0, 255), "3 to 1: a third each");
    put(5, 0, 0, 10, 0, 0, 255);
    put(5, 1, 0, 20, 0, 0, 255);
    put(5, 2, 0, 30, 0, 0, 255);
    put(5, 3, 0, 40, 0, 0, 255);
    put(5, 4, 0, 50, 0, 0, 255);
    build(5, 1, 0, 0);
    check(is(mip(5, 1, 1, 0, 0), 18, 0, 0, 255) && is(mip(5, 1, 1, 1, 0), 42, 0, 0, 255), "5 to 2: the middle is shared");
}

static int edge(int along) {
    return (along * 37) % 200;
}

static void tile(int inside, int left, int top) {
    int x;
    int y;

    for (y = 0; y < 64; y++) {
        for (x = 0; x < 64; x++) {
            int v = inside;
            if (left ? x == 0 : x == 63) {
                v = edge(y);
            } else if (top ? y == 0 : y == 63) {
                v = edge(x);
            }
            put(64, (u32)x, (u32)y, v, v, v, 255);
        }
    }
}

TEST(edges_two_tiles_share_match_at_every_level) {
    static u8 first[128 * 128 * 4];
    int keep;
    int level;

    for (keep = 0; keep < 2; keep++) {
        for (level = 1; level <= 5; level++) {
            int side = 64 >> level;
            int apart = 0;
            int i;

            tile(0, 0, 1);
            build(64, 64, keep, keep);
            memcpy(first, mips, sizeof(mips));
            tile(255, 1, 0);
            build(64, 64, keep, keep);
            for (i = 0; i < side; i++) {
                const u8 *b = mip(64, 64, (u32)level, 0, (u32)i);
                const u8 *a = first + (mip(64, 64, (u32)level, (u32)side - 1, (u32)i) - mips);
                int step = abs(a[0] - b[0]);
                apart = step > apart ? step : apart;
            }
            if (keep) {
                checkf(apart == 0, "level %d: tiles with one shared edge are %d apart along it", level, apart);
            } else {
                checkf(apart > 60, "level %d: a plain average pulls them %d apart", level, apart);
            }
        }
    }
}

TEST(only_the_asked_edges_are_kept) {
    u32 x;
    u32 y;

    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            put(8, x, y, x == 0 ? 240 : 0, y == 0 ? 240 : 0, 0, 255);
        }
    }
    build(8, 8, 1, 0);
    check(is(mip(8, 8, 1, 0, 2), 240, 0, 0, 255), "along s the edge column is kept");
    check(is(mip(8, 8, 1, 2, 0), 0, 120, 0, 255), "along t the edge row is averaged");
    build(8, 8, 0, 1);
    check(is(mip(8, 8, 1, 0, 2), 120, 0, 0, 255), "along s it is averaged");
    check(is(mip(8, 8, 1, 2, 0), 0, 240, 0, 255), "along t it is kept");
}
