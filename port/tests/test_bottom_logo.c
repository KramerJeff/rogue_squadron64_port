#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bottom/art.h"
#include "../src/bottom/snapshot.h"
#include "../src/gfx/hd_pack.h"
#include "../src/quads.h"

#include "logo_asset.h"
#include "rs64_test.h"

static int have_asset;
static int have_pack;
static int pack_supported;
static int wide_art_only;

void rs64_gfx_texture_epoch_bump(void) {
}

int rs64_bottom_rom_asset(const char *path, u8 **data, u32 *size) {
    *data = NULL;
    *size = 0;
    if (!have_asset || strcmp(path, "backdrop/logo") != 0) {
        return 0;
    }
    *data = malloc(sizeof(logo_asset));
    memcpy(*data, logo_asset, sizeof(logo_asset));
    *size = sizeof(logo_asset);
    return 1;
}

u32 rs64_hd_pack_find(const char *key) {
    return have_pack && strcmp(key, "data/backdrop/logo") == 0 ? 7 : 0;
}

int rs64_hd_pack_meta(u32 id, Rs64HdPackMeta *out) {
    memset(out, 0, sizeof(*out));
    out->vk_format = RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    out->gpu_width = RS64_LOGO_W * 4;
    out->gpu_height = RS64_LOGO_H * 4;
    out->key = "data/backdrop/logo";
    return id == 7;
}

int rs64_hd_pack_format_supported(u32 vk_format) {
    return pack_supported && vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
}

int rs64_hd_pack_wide_art_only(void) {
    return wide_art_only;
}

u32 rs64_hd_pack_generation(void) {
    return 3;
}

static Rs64GfxFrame frame;

static const Rs64GfxTexture *logo_texture(void) {
    Rs64Quads b;
    int at;

    rs64_quads_begin(&b, &frame, 1240, 1080, 1.0f);
    at = rs64_bottom_logo_texture(&frame);
    return at < 0 ? NULL : &frame.textures[at];
}

TEST(decodes_the_palette_and_the_clear_pixels) {
    u32 *rgba;

    make_logo_asset();
    rgba = rs64_bottom_logo_decode(logo_asset, sizeof(logo_asset));
    if (!check(rgba != NULL, "a whole logo decodes")) {
        return;
    }
    check(rgba[0] == 0, "a palette entry without alpha is clear");
    check(rgba[8 * RS64_LOGO_W] == RS64_RGBA(200, 30, 40, 255), "row 8 starts with colour 1, red first");
    check(rgba[RS64_LOGO_W * RS64_LOGO_H - 1] == RS64_RGBA(250, 200, 20, 255), "any alpha counts as solid");
    free(rgba);
}

TEST(refuses_an_image_that_is_not_the_logo) {
    make_logo_asset();
    check(rs64_bottom_logo_decode(NULL, 0) == NULL, "no data");
    check(rs64_bottom_logo_decode(logo_asset, 11) == NULL, "a cut header");
    check(rs64_bottom_logo_decode(logo_asset, sizeof(logo_asset) - 1) == NULL, "one byte short");
    logo_asset[1] = 2;
    check(rs64_bottom_logo_decode(logo_asset, sizeof(logo_asset)) == NULL, "another format");
    make_logo_asset();
    logo_asset[0] = 0;
    check(rs64_bottom_logo_decode(logo_asset, sizeof(logo_asset)) == NULL, "a palette without alpha");
    make_logo_asset();
    logo_asset[4] = 0xFF;
    check(rs64_bottom_logo_decode(logo_asset, sizeof(logo_asset)) == NULL, "another width");
    make_logo_asset();
    logo_asset[7] = 0;
    check(rs64_bottom_logo_decode(logo_asset, sizeof(logo_asset)) == NULL, "no height");
}

TEST(neither_source_gives_no_texture) {
    have_asset = have_pack = 0;
    rs64_bottom_logo_load();
    check(logo_texture() == NULL, "no ROM image and no pack: no texture");
}

TEST(the_pack_alone_never_falls_back_to_white) {
    const Rs64GfxTexture *t;
    int i, solid = 0;

    have_asset = 0;
    have_pack = pack_supported = 1;
    rs64_bottom_logo_load();
    t = logo_texture();
    if (check(t != NULL && t->rgba != NULL, "the pack's logo works without the ROM's")) {
        for (i = 0; i < RS64_LOGO_W * RS64_LOGO_H; i++) {
            solid += t->rgba[i] != 0;
        }
        check(solid == 0, "its fallback is clear");
    }
    have_pack = 0;
}

TEST(the_pack_logo_stays_off_with_hd_textures_off) {
    const Rs64GfxTexture *t;

    make_logo_asset();
    have_asset = have_pack = pack_supported = wide_art_only = 1;
    rs64_bottom_logo_load();
    t = logo_texture();
    check(t != NULL && t->hd_key[0] == '\0', "the ROM's logo is drawn");
    have_pack = wide_art_only = 0;
}

TEST(the_rom_logo_is_drawn_sharp_from_its_own_copy) {
    const Rs64GfxTexture *t;
    u64 key;
    u32 *first;

    make_logo_asset();
    have_asset = 1;
    have_pack = 0;
    rs64_bottom_logo_load();
    t = logo_texture();
    if (!check(t != NULL, "the ROM logo is a texture")) {
        return;
    }
    check(t->width == RS64_LOGO_W && t->height == RS64_LOGO_H, "384x96");
    check(t->nearest == 1 && t->hd_key[0] == '\0', "nearest, no pack key");
    check(t->clamp_s && t->clamp_t, "it does not wrap");
    check(t->rgba[8 * RS64_LOGO_W] == RS64_RGBA(200, 30, 40, 255), "its pixels");
    key = t->key;
    first = t->rgba;
    first[0] = 0x12345678;
    t = logo_texture();
    check(t != NULL && t->rgba[0] == 0 && t->key == key, "the next frame gets a fresh copy with the same key");
}

TEST(the_pack_logo_wins_with_the_rom_logo_behind_it) {
    const Rs64GfxTexture *t;
    u64 rom_key;

    make_logo_asset();
    have_asset = 1;
    have_pack = 0;
    rs64_bottom_logo_load();
    t = logo_texture();
    if (!check(t != NULL, "the ROM logo is a texture")) {
        return;
    }
    rom_key = t->key;
    have_pack = pack_supported = 1;
    t = logo_texture();
    check(t != NULL && strcmp(t->hd_key, "data/backdrop/logo") == 0, "the pack's logo is asked for");
    check(t != NULL && t->nearest == 0, "it is smoothed, being drawn below its own size");
    check(t != NULL && t->key != rom_key, "it has its own key");
    check(t != NULL && t->width == RS64_LOGO_W && t->rgba[8 * RS64_LOGO_W] == RS64_RGBA(200, 30, 40, 255),
          "the ROM logo is there as the fallback");
    pack_supported = 0;
    t = logo_texture();
    check(t != NULL && t->hd_key[0] == '\0' && t->nearest == 1 && t->key == rom_key,
          "a pack format the GPU cannot read leaves the ROM logo");
    have_pack = 0;
}
