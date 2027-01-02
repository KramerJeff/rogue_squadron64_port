#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"
#include "../src/gfx/hd_pack.h"
#include "../src/widescreen.h"

#include "rs64_test.h"
#include "fixtures.h"

#define TILE_W 64
#define TILE_H 32
#define PICTURE_W 512
#define PICTURE_H 448
#define COLUMNS 8

FX_ARENA(0x800000, 0x2000)

static Rs64GfxFrame frame;

static void le(u8 *p, u64 v, int bytes) {
    int i;
    for (i = 0; i < bytes; i++) {
        p[i] = (u8)(v >> (8 * i));
    }
}

static void open_pack_as(const char *key, u16 n64_w, u16 n64_h, u32 format) {
    static const char name[] = "index.bin";
    u8 index[256] = {0};
    u8 lfh[30] = {0};
    u8 cd[46] = {0};
    u8 eocd[22] = {0};
    u32 key_len = (u32)strlen(key);
    u32 size = 16 + 32 + key_len + 1;
    char path[256];
    FILE *f;

    make_temp_dir(path, sizeof(path), "rs64_backdrop");
    strcat(path, "/pack.zip");
    memcpy(index, "RS64HDI1", 8);
    le(index + 8, 1, 4);
    le(index + 12, key_len + 1, 4);
    le(index + 24, 4, 4);
    le(index + 32, key_len, 4);
    le(index + 36, format, 4);
    le(index + 40, n64_w * 2, 2);
    le(index + 42, n64_h * 2, 2);
    le(index + 44, n64_w, 2);
    le(index + 46, n64_h, 2);
    memcpy(index + 48, key, key_len);
    le(lfh, 0x04034B50, 4);
    le(lfh + 26, sizeof(name) - 1, 2);
    le(cd, 0x02014B50, 4);
    le(cd + 20, size, 4);
    le(cd + 24, size, 4);
    le(cd + 28, sizeof(name) - 1, 2);
    le(eocd, 0x06054B50, 4);
    le(eocd + 10, 1, 2);
    le(eocd + 12, sizeof(cd) + sizeof(name) - 1, 4);
    le(eocd + 16, sizeof(lfh) + sizeof(name) - 1 + size, 4);
    f = fopen(path, "wb");
    fwrite(lfh, 1, sizeof(lfh), f);
    fwrite(name, 1, sizeof(name) - 1, f);
    fwrite(index, 1, size, f);
    fwrite(cd, 1, sizeof(cd), f);
    fwrite(name, 1, sizeof(name) - 1, f);
    fwrite(eocd, 1, sizeof(eocd), f);
    fclose(f);
    check(rs64_hd_pack_open(path), "the test pack opens");
    remove(path);
    *strrchr(path, '/') = '\0';
    rmdir(path);
    rs64_gfx_texture_tags_enable(1);
}

static void open_pack(const char *key, u16 n64_w, u16 n64_h) {
    open_pack_as(key, n64_w, n64_h, RS64_VK_FORMAT_R8G8B8A8_UNORM);
}

static Gfx *load_tile(Gfx *p, const char *name, u32 index) {
    u8 *img = arena(0);

    rs64_gfx_clear_texture_tags();
    rs64_gfx_set_pending_backdrop_tile(name, index, TILE_W, TILE_H, PICTURE_W, PICTURE_H);
    rs64_gfx_commit_pending_asset_tag(addr32(img), TILE_W, TILE_H);
    gDPSetColorImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, PICTURE_W, 0x10200000);
    gDPSetCycleType(p++, G_CYC_1CYCLE);
    gDPSetPrimColor(p++, 0x80, 0, 1, 2, 3, 77);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(img));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, TILE_W * TILE_H - 1, 0);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, TILE_W / 4, 0, G_TX_RENDERTILE, 0, 0, 5, 0, 0, 6, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, (TILE_W - 1) << 2, (TILE_H - 1) << 2);
    return p;
}

static void run(Gfx *list) {
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret(addr32(list), &frame);
}

static void draw_tile(const char *name, u32 index, int x, int y, float scale) {
    Gfx *list = (Gfx *)arena(1);
    Gfx *p = load_tile(list + 1, name, index);
    u32 step = (u32)(1024 / scale);
    int x0 = x > 0 ? x : 0;
    int cut = (int)((x0 - x) / scale) << 5;

    gDPTextureRectangle(p, x0 << 2, y << 2, (int)(x + TILE_W * scale) << 2, (int)(y + TILE_H * scale) << 2,
                        G_TX_RENDERTILE, cut, 0, step, step);
    p += 2;
    gSPEndDisplayList(p++);
    run(list);
}

static void cmd(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static Gfx *begin_mesh(Gfx *p) {
    u32 *m = (u32 *)arena(2);
    s16 *v = (s16 *)arena(3);
    int i;

    m[0] = 0x00010000;
    m[2] = 0x00000001;
    m[5] = 0x00010000;
    m[7] = 0x00000001;
    for (i = 0; i < 3; i++) {
        v[i * 4] = (s16)((i & 1) * 100);
        v[i * 4 + 1] = (s16)((i & 2) * 50);
    }
    memset(arena(4), 0xFF, 64);
    cmd(&p, 0x01000040 | ((G_MTX_PROJECTION | G_MTX_LOAD) << 16), addr32(m));
    cmd(&p, 0x01000040 | (G_MTX_LOAD << 16), addr32(m));
    cmd(&p, 0x02000000 | 0x3F, addr32(arena(4)));
    cmd(&p, 0x04000000 | (3u << 10) | (3 * 8 - 1), addr32(v));
    gSPTexture(p++, 0x8000, 0x8000, 0, G_TX_RENDERTILE, G_ON);
    return p;
}

static void triangle(Gfx **p) {
    cmd(p, 0xBF000002, (0u << 16) | (5u << 8) | 10u);
    cmd(p, 0, 0);
    cmd(p, 0x00000000, 0x10000000);
    cmd(p, 0x00000800, 0);
}

static int is_pack_picture(void) {
    return frame.draw_count == 1 && frame.draws[0].texture[0] >= 0 &&
           frame.textures[frame.draws[0].texture[0]].hd_key[0] != '\0';
}

static void expect_rect(const char *what, float x0, float x1, float s0, float s1, float t0) {
    const Rs64GfxVertex *a = &frame.vertices[0];
    const Rs64GfxVertex *b = &frame.vertices[2];
    checkf(near(a->x, x0, 0.05) && near(b->x, x1, 0.05), "%s: x %.2f..%.2f, not %.2f..%.2f", what, a->x, b->x, x0, x1);
    float s = frame.draws[0].picture_s[0];
    float t = frame.draws[0].picture_t[0];
    checkf(near(a->s + s, s0, 0.05) && near(b->s + s, s1, 0.05), "%s: s %.2f..%.2f, not %.2f..%.2f", what, a->s + s,
           b->s + s, s0, s1);
    checkf(near(a->t + t, t0, 0.05), "%s: t %.2f, not %.2f", what, a->t + t, t0);
}

static void close_pack(void) {
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_clear_texture_tags();
    rs64_hd_pack_close();
    rs64_hd_pack_set_wide_art_only(0);
    rs64_gfx_texture_tags_enable(0);
    rs64_widescreen_set_original_art(0);
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(tile_draws_its_part_of_the_pack_picture) {
    const Rs64GfxTexture *t;

    open_pack("data/backdrop/title", PICTURE_W, PICTURE_H);
    draw_tile("title", 2 * COLUMNS + 3, 192, 64, 1.0f);
    check(is_pack_picture(), "the tile binds the pack's picture");
    if (is_pack_picture()) {
        t = &frame.textures[frame.draws[0].texture[0]];
        check(strcmp(t->hd_key, "data/backdrop/title") == 0, "it is the picture with the tile's name");
        check(t->n64_width == PICTURE_W && t->n64_height == PICTURE_H, "the coordinates count the whole picture");
        check(t->clamp_s && t->clamp_t && !t->mirror_s && !t->mirror_t, "the picture does not wrap");
        check(frame.draws[0].prim_color == 0x0102034D, "the fade colour carries over");
        check(!frame.draws[0].wide, "a picture of the original's width stays inside the original");
    }
    expect_rect("middle tile", 192, 256, 192, 256, 64);
    rs64_widescreen_set_current(16.0f / 9.0f);
    draw_tile("title", 0, 0, 0, 1.0f);
    expect_rect("a picture of the original's width at 16:9", 0, 64, 0, 64, 0);
    check(frame.draws[0].wide, "at 16:9 the scissor does not cut the picture's last column");
    close_pack();
}

TEST(missing_or_unfit_picture_keeps_the_original) {
    open_pack("data/backdrop/back1", PICTURE_W, PICTURE_H);
    draw_tile("title", 3, 192, 0, 1.0f);
    check(!is_pack_picture(), "a picture that is not in the pack");
    expect_rect("missing", 192, 256, 0, 64, 0);
    close_pack();
    open_pack("data/backdrop/title", PICTURE_W - 2, PICTURE_H);
    draw_tile("title", 3, 192, 0, 1.0f);
    check(!is_pack_picture(), "a picture narrower than the original");
    close_pack();
    open_pack("data/backdrop/title", PICTURE_W, PICTURE_H * 2);
    draw_tile("title", 3, 192, 0, 1.0f);
    check(!is_pack_picture(), "a picture of another height");
    close_pack();
    open_pack("data/backdrop/level1", PICTURE_W, PICTURE_H);
    draw_tile("level1", 3, 192, 0, 1.0f);
    check(!is_pack_picture(), "a picture that is not a full backdrop");
    close_pack();
}

TEST(wider_picture_shows_its_centre_at_off) {
    open_pack("data/backdrop/title", 800, PICTURE_H);
    draw_tile("title", 0, 0, 0, 1.0f);
    check(is_pack_picture(), "off: binds the wider picture");
    expect_rect("off, first column", 0, 64, 144, 208, 0);
    draw_tile("title", COLUMNS - 1, 448, 0, 1.0f);
    expect_rect("off, last column", 448, 512, 592, 656, 0);
    check(!frame.draws[0].wide, "off: stays inside the N64 picture");
    close_pack();
}

TEST(wider_picture_fills_the_sides_when_wide) {
    open_pack("data/backdrop/title", 800, PICTURE_H);
    rs64_widescreen_set_current(16.0f / 9.0f);
    draw_tile("title", COLUMNS, 0, 32, 1.0f);
    expect_rect("16:9, first column", -85.33f, 64, 58.67f, 208, 32);
    check(frame.draws[0].wide, "16:9: may use the sides");
    draw_tile("title", 3, 192, 0, 1.0f);
    expect_rect("16:9, middle", 192, 256, 336, 400, 0);
    draw_tile("title", COLUMNS - 1, 448, 0, 1.0f);
    expect_rect("16:9, last column", 448, 597.33f, 592, 741.33f, 0);
    rs64_widescreen_set_current(2400.0f / 1080.0f);
    draw_tile("title", 0, 0, 0, 1.0f);
    expect_rect("fill, first column", -144, 64, 0, 208, 0);
    draw_tile("title", COLUMNS - 1, 448, 0, 1.0f);
    expect_rect("fill, last column", 448, 656, 592, 800, 0);
    close_pack();
}

TEST(only_columns_at_the_screen_edge_grow_sides) {
    open_pack("data/backdrop/title", 800, PICTURE_H);
    rs64_widescreen_set_current(2400.0f / 1080.0f);
    draw_tile("title", 0, -16, 0, 1.0f);
    expect_rect("cut at the left edge", -160, 48, 0, 208, 0);
    draw_tile("title", 0, 40, 0, 1.0f);
    expect_rect("first column away from the edge", 40, 104, 144, 208, 0);
    draw_tile("title", COLUMNS - 1, 300, 0, 1.0f);
    expect_rect("last column away from the edge", 300, 364, 592, 656, 0);
    close_pack();
}

static void expect_offset(const char *what, u32 draw, float s, float t) {
    const Rs64GfxDraw *d = &frame.draws[draw];
    checkf(near(d->picture_s[0], s, 0.05) && near(d->picture_t[0], t, 0.05), "%s: starts at %.2f, %.2f, not %.2f, %.2f",
           what, d->picture_s[0], d->picture_t[0], s, t);
}

static void expect_fit(const char *what, float s, float t) {
    const Rs64GfxDraw *d = &frame.draws[0];
    checkf(near(d->picture_fit_s[0], s, 1e-5) && near(d->picture_fit_t[0], t, 1e-5), "%s: fitted by %.5f, %.5f, not %.5f, %.5f",
           what, d->picture_fit_s[0], d->picture_fit_t[0], s, t);
}

TEST(triangles_draw_their_part_of_the_pack_picture) {
    Gfx *list = (Gfx *)arena(1);
    Gfx *p;

    open_pack("data/backdrop/title", 800, PICTURE_H);
    p = load_tile(list + 1, "title", 2 * COLUMNS + 3);
    p = begin_mesh(p);
    triangle(&p);
    gSPEndDisplayList(p++);
    run(list);
    check(is_pack_picture(), "a triangle binds the pack's picture");
    expect_offset("triangle", 0, 144 + 192, 64);
    checkf(frame.vertices[1].s == 0x1000, "triangle: the vertex keeps its own s, not %.2f", frame.vertices[1].s);
    expect_fit("triangle", 64.0f / 63.0f, 32.0f / 31.0f);
    close_pack();
}

TEST(triangles_without_a_pack_picture_start_at_zero) {
    int wide;

    for (wide = 0; wide < 2; wide++) {
        Gfx *list = (Gfx *)arena(1);
        Gfx *p;

        open_pack("data/backdrop/back1", PICTURE_W, PICTURE_H);
        rs64_widescreen_set_current(wide ? 16.0f / 9.0f : 4.0f / 3.0f);
        p = load_tile(list + 1, "title", 2 * COLUMNS + 3);
        p = begin_mesh(p);
        triangle(&p);
        gSPEndDisplayList(p++);
        run(list);
        check(frame.draw_count == 1 && !is_pack_picture(), "the original tile is drawn");
        expect_offset("original tile", 0, 0, 0);
        expect_fit(wide ? "original tile at 16:9" : "original tile at 4:3", wide ? 64.0f / 63.0f : 0, wide ? 32.0f / 31.0f : 0);
        close_pack();
    }
}

TEST(sprites_and_plain_fills_after_a_picture) {
    Gfx *list = (Gfx *)arena(1);
    Gfx *p;

    open_pack("data/backdrop/title", PICTURE_W, PICTURE_H);
    p = load_tile(list + 1, "title", COLUMNS + 1);
    p = begin_mesh(p);
    cmd(&p, 0xBD000000, 0xFFFFFFFF);
    cmd(&p, 0, (4u << 16) | 4u);
    cmd(&p, (2048u << 16) | 1024u, 0);
    gDPPipeSync(p++);
    gDPSetCycleType(p++, G_CYC_FILL);
    gDPSetFillColor(p++, 0);
    gDPFillRectangle(p++, 0, 0, 10, 10);
    gSPEndDisplayList(p++);
    run(list);
    checkf(frame.draw_count == 2, "a sprite and a fill are two draws, not %u", (unsigned)frame.draw_count);
    expect_offset("sprite", 0, 64, 32);
    expect_offset("fill", 1, 0, 0);
    close_pack();
}

static void check_cut(const char *what, int crop_x, int width, int n64_width) {
    const Rs64GfxTexture *t = &frame.textures[frame.draws[0].texture[0]];
    checkf(t->crop_x == crop_x && t->width == width && t->n64_width == n64_width,
           "%s: %d columns from %d for %d, not %d from %d for %d", what, t->width, t->crop_x, t->n64_width, width, crop_x,
           n64_width);
}

TEST(original_art_shows_only_the_middle) {
    static const float shapes[] = {16.0f / 9.0f, 2400.0f / 1080.0f};
    u64 wide_key;
    int i;

    for (i = 0; i < 2; i++) {
        open_pack("data/backdrop/title", 800, PICTURE_H);
        rs64_widescreen_set_current(shapes[i]);
        draw_tile("title", 0, 0, 0, 1.0f);
        check_cut("wide", 0, 1600, 800);
        wide_key = frame.textures[0].key;
        rs64_widescreen_set_original_art(1);
        draw_tile("title", 0, 0, 0, 1.0f);
        check(is_pack_picture(), "original: still the pack's picture");
        check_cut("original", 288, 1024, PICTURE_W);
        check(frame.textures[0].key != wide_key, "original: the renderer keeps it apart from the wide one");
        expect_rect("original, first column", 0, 64, 0, 64, 0);
        check(frame.draws[0].wide, "original: the scissor is that of a picture with no wide art");
        draw_tile("title", COLUMNS - 1, 448, 0, 1.0f);
        expect_rect("original, last column", 448, 512, 448, 512, 0);
        rs64_widescreen_set_original_art(0);
        draw_tile("title", 0, 0, 0, 1.0f);
        check(frame.textures[0].key == wide_key, "wide again: the first picture comes back");
        close_pack();
    }
}

TEST(original_art_changes_nothing_at_off) {
    open_pack("data/backdrop/title", 800, PICTURE_H);
    rs64_widescreen_set_original_art(1);
    draw_tile("title", 0, 0, 0, 1.0f);
    check_cut("off", 0, 1600, 800);
    expect_rect("off, first column", 0, 64, 144, 208, 0);
    close_pack();
}

TEST(original_art_changes_nothing_without_wide_art) {
    u64 key;

    open_pack("data/backdrop/title", PICTURE_W, PICTURE_H);
    rs64_widescreen_set_current(16.0f / 9.0f);
    draw_tile("title", 0, 0, 0, 1.0f);
    key = frame.textures[0].key;
    rs64_widescreen_set_original_art(1);
    draw_tile("title", 0, 0, 0, 1.0f);
    check(frame.textures[0].key == key, "a picture of the original's width is the same texture");
    check_cut("not wide", 0, 1024, PICTURE_W);
    close_pack();
}

TEST(original_art_that_cannot_be_cut_still_has_no_sides) {
    open_pack_as("data/backdrop/title", PICTURE_W + 2, PICTURE_H, RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK);
    rs64_widescreen_set_current(16.0f / 9.0f);
    rs64_widescreen_set_original_art(1);
    draw_tile("title", 0, 0, 0, 1.0f);
    check_cut("side inside a block", 0, 1028, PICTURE_W + 2);
    expect_rect("side inside a block, first column", 0, 64, 1, 65, 0);
    draw_tile("title", COLUMNS - 1, 448, 0, 1.0f);
    expect_rect("side inside a block, last column", 448, 512, 449, 513, 0);
    close_pack();
    open_pack_as("data/backdrop/title", PICTURE_W + 4, PICTURE_H, RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK);
    rs64_widescreen_set_current(16.0f / 9.0f);
    rs64_widescreen_set_original_art(1);
    draw_tile("title", 0, 0, 0, 1.0f);
    check_cut("side of one block", 4, 1024, PICTURE_W);
    close_pack();
}

static int pack_picture_without_hd(const char *key, u16 n64_w, u16 n64_h, float aspect, int original) {
    int shown;

    open_pack(key, n64_w, n64_h);
    rs64_hd_pack_set_wide_art_only(1);
    rs64_widescreen_set_current(aspect);
    rs64_widescreen_set_original_art(original);
    draw_tile("title", 0, 0, 0, 1.0f);
    shown = is_pack_picture();
    close_pack();
    return shown;
}

TEST(wide_art_shows_with_hd_textures_off) {
    const float wide = 16.0f / 9.0f;

    check(pack_picture_without_hd("data/backdrop/title", 800, PICTURE_H, wide, 0), "wide art on a wide display shows");
    check(!pack_picture_without_hd("data/backdrop/title", 800, PICTURE_H, wide, 1), "ORIGINAL keeps the game's picture");
    check(!pack_picture_without_hd("data/backdrop/title", 800, PICTURE_H, 4.0f / 3.0f, 0),
          "WIDESCREEN off keeps the game's picture");
    check(!pack_picture_without_hd("data/backdrop/title", PICTURE_W, PICTURE_H, wide, 0),
          "a sharper picture that is no wider stays off");
}

TEST(other_pack_textures_stay_off_with_hd_textures_off) {
    int only;

    for (only = 0; only < 2; only++) {
        Gfx *list = (Gfx *)arena(1);
        Gfx *p;

        open_pack("data/level/tex/0001", TILE_W, TILE_H);
        rs64_hd_pack_set_wide_art_only(only);
        rs64_widescreen_set_current(16.0f / 9.0f);
        p = load_tile(list + 1, "title", 0);
        rs64_gfx_clear_texture_tags();
        rs64_gfx_set_pending_asset_key("data/level/tex/0001");
        rs64_gfx_commit_pending_asset_tag(addr32(arena(0)), TILE_W, TILE_H);
        gDPTextureRectangle(p, 0, 0, TILE_W << 2, TILE_H << 2, G_TX_RENDERTILE, 0, 0, 1024, 1024);
        p += 2;
        gSPEndDisplayList(p++);
        run(list);
        check(is_pack_picture() == !only, only ? "off: the game's texture" : "on: the pack's texture");
        close_pack();
    }
}

#define ICON_W 52
#define ICON_H 64
#define DIGIT_W 10
#define DIGIT_H 20
#define STRIP_H 200

static u32 hud_format = G_IM_FMT_RGBA;

static void draw_hud(u16 width, u16 height) {
    Gfx *list = (Gfx *)arena(1);
    Gfx *p = list + 1;
    u8 *img = arena(0);
    u32 line = (width + 3) / 4;

    rs64_gfx_commit_pending_asset_tag(addr32(img), width, height);
    gDPSetColorImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, PICTURE_W, 0x10200000);
    gDPSetCycleType(p++, G_CYC_1CYCLE);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr32(img));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, line * 4 * height > 2048 ? 2047 : line * 4 * height - 1, 0);
    gDPSetTile(p++, hud_format, hud_format == G_IM_FMT_I ? G_IM_SIZ_8b : G_IM_SIZ_16b, line, 0, G_TX_RENDERTILE, 0,
               G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, (width - 1) << 2, (height - 1) << 2);
    gDPTextureRectangle(p, 0, 0, width << 2, height << 2, G_TX_RENDERTILE, 0, 0, 1024, 1024);
    p += 2;
    gSPEndDisplayList(p++);
    run(list);
}

TEST(a_hud_picture_comes_from_the_pack) {
    open_pack("data/ov/1v_xwing/00_ov_xwing_512", ICON_W, ICON_H);
    rs64_widescreen_set_current(16.0f / 9.0f);
    rs64_gfx_set_pending_hud_key("ov/1v_xwing", 0, "ov_xwing_512");
    draw_hud(ICON_W, ICON_H);
    check(is_pack_picture(), "the craft icon is the pack's");
    expect_rect("craft icon", 0, ICON_W, 0, ICON_W, 0);
    rs64_gfx_set_pending_hud_key("ov/1v_ywing", 0, "ov_ywing_512");
    draw_hud(ICON_W, ICON_H);
    check(!is_pack_picture(), "an icon the pack lacks stays the game's");
    rs64_hd_pack_set_wide_art_only(1);
    rs64_gfx_set_pending_hud_key("ov/1v_xwing", 0, "ov_xwing_512");
    draw_hud(ICON_W, ICON_H);
    check(!is_pack_picture(), "HD TEXTURES off keeps the game's icon");
    close_pack();
}

TEST(dark_is_clear_in_a_hud_picture_with_no_alpha) {
    const Rs64GfxTexture *t;
    u64 key;

    open_pack("data/ov/ov_target/00_target", 32, 32);
    rs64_gfx_set_pending_hud_key("ov/ov_target", 0, "target");
    draw_hud(32, 32);
    t = &frame.textures[frame.draws[0].texture[0]];
    key = t->key;
    check(is_pack_picture() && !t->alpha_is_red, "a picture with its own alpha keeps it");
    hud_format = G_IM_FMT_I;
    rs64_gfx_set_pending_hud_key("ov/ov_target", 0, "target");
    draw_hud(32, 32);
    t = &frame.textures[frame.draws[0].texture[0]];
    check(is_pack_picture() && t->alpha_is_red && t->key != key, "an intensity picture is as clear as it is dark");
    check(t->strength == RS64_CROSSHAIR_STRENGTH, "the crosshair's outer ring is drawn at the original's strength");
    close_pack();
    open_pack("data/ov/ov_track/00_track", 16, 16);
    rs64_gfx_set_pending_hud_key("ov/ov_track", 0, "track");
    draw_hud(16, 16);
    t = &frame.textures[frame.draws[0].texture[0]];
    check(is_pack_picture() && t->strength == RS64_CROSSHAIR_STRENGTH, "so is its inner ring");
    close_pack();
    open_pack("data/ov/ov_lockc/00_lckarw_c", 16, 16);
    rs64_gfx_set_pending_hud_key("ov/ov_lockc", 0, "lckarw_c");
    draw_hud(16, 16);
    t = &frame.textures[frame.draws[0].texture[0]];
    check(is_pack_picture() && t->strength == 0, "a lock mark keeps its own strength");
    close_pack();
    open_pack("data/level/tex/0001", 32, 32);
    rs64_gfx_set_pending_asset_key("data/level/tex/0001");
    draw_hud(32, 32);
    check(is_pack_picture() && !frame.textures[frame.draws[0].texture[0]].alpha_is_red, "other pack pictures stay as they were");
    hud_format = G_IM_FMT_RGBA;
    close_pack();
}

TEST(only_hud_files_are_named) {
    open_pack("data/explo2_IMGS/00_explo", ICON_W, ICON_H);
    rs64_gfx_set_pending_hud_key("explo2_IMGS", 0, "explo");
    draw_hud(ICON_W, ICON_H);
    check(!is_pack_picture(), "explosions keep the game's pictures");
    close_pack();
}

TEST(a_hud_digit_is_its_part_of_the_strip) {
    int wide;

    for (wide = 0; wide < 2; wide++) {
        open_pack("data/ov/1v_font/00_ov_font_512", DIGIT_W, STRIP_H);
        rs64_widescreen_set_current(wide ? 16.0f / 9.0f : 4.0f / 3.0f);
        rs64_gfx_set_pending_hud_frame("ov/1v_font", "ov_font_512", 7, DIGIT_W, DIGIT_H, STRIP_H);
        draw_hud(DIGIT_W, DIGIT_H);
        check(is_pack_picture(), "the digit is the pack's");
        expect_rect("digit 7", 0, DIGIT_W, 0, DIGIT_W, 7 * DIGIT_H);
        check(!frame.draws[0].wide, "a digit is not spread like a backdrop");
        rs64_hd_pack_set_wide_art_only(1);
        rs64_gfx_set_pending_hud_frame("ov/1v_font", "ov_font_512", 7, DIGIT_W, DIGIT_H, STRIP_H);
        draw_hud(DIGIT_W, DIGIT_H);
        check(!is_pack_picture(), "HD TEXTURES off keeps the game's digit");
        close_pack();
    }
}

TEST(original_art_in_the_wipe_matches_a_picture_with_no_wide_art) {
    Rs64GfxDraw draws[2];
    int i;

    for (i = 0; i < 2; i++) {
        Gfx *list = (Gfx *)arena(1);
        Gfx *p;

        open_pack("data/backdrop/title", i ? PICTURE_W : 800, PICTURE_H);
        rs64_widescreen_set_current(16.0f / 9.0f);
        rs64_widescreen_set_original_art(!i);
        p = load_tile(list + 1, "title", 2 * COLUMNS + 3);
        p = begin_mesh(p);
        triangle(&p);
        gSPEndDisplayList(p++);
        run(list);
        check(is_pack_picture(), "the wipe's triangle binds the pack's picture");
        expect_offset("wipe", 0, 192, 64);
        expect_fit("wipe", 64.0f / 63.0f, 32.0f / 31.0f);
        draws[i] = frame.draws[0];
        close_pack();
    }
    check(draws[0].wide == draws[1].wide && draws[0].picture_s[0] == draws[1].picture_s[0] &&
              draws[0].picture_fit_s[0] == draws[1].picture_fit_s[0],
          "both wipes draw the same part the same way");
}
