#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../byte_order.h"
#include "../gfx/hd_pack.h"
#include "../hash.h"
#include "../quads.h"
#include "art.h"
#include "logo.h"
#include "snapshot.h"

#define PIXELS (RS64_LOGO_W * RS64_LOGO_H)
#define HEADER 12
#define COLOURS 256
#define FORMAT_CI8_RGBA 0x8001

static u32 *rom_logo;
static u64 rom_key;

u32 *rs64_bottom_logo_decode(const u8 *data, u32 size) {
    const u8 *palette, *index;
    u32 *rgba;
    int i;

    if (data == NULL || size < HEADER + COLOURS * 4 + PIXELS || be16(data) != FORMAT_CI8_RGBA ||
        be16(data + 4) != RS64_LOGO_W || be16(data + 6) != RS64_LOGO_H) {
        return NULL;
    }
    rgba = malloc(PIXELS * sizeof(*rgba));
    if (rgba == NULL) {
        return NULL;
    }
    palette = data + HEADER;
    index = palette + COLOURS * 4;
    for (i = 0; i < PIXELS; i++) {
        const u8 *c = palette + index[i] * 4;
        rgba[i] = c[3] != 0 ? RS64_RGBA(c[0], c[1], c[2], 0xFF) : 0;
    }
    return rgba;
}

void rs64_bottom_logo_load(void) {
    u8 *data = NULL;
    u32 size = 0;

    free(rom_logo);
    rom_logo = NULL;
    if (rs64_bottom_rom_asset("backdrop/logo", &data, &size)) {
        rom_logo = rs64_bottom_logo_decode(data, size);
        free(data);
    }
    if (rom_logo == NULL) {
        fprintf(stderr, "rs64: no logo in the ROM for the bottom screen\n");
        return;
    }
    rom_key = rs64_quads_key(rom_logo, RS64_LOGO_W, RS64_LOGO_H);
}

int rs64_bottom_logo_texture(Rs64GfxFrame *f) {
    u32 id = rs64_hd_pack_wide_art_only() ? 0 : rs64_hd_pack_find("data/backdrop/logo");
    Rs64HdPackMeta meta;
    int pack = id != 0 && rs64_hd_pack_meta(id, &meta) && rs64_hd_pack_format_supported(meta.vk_format);
    u64 key = rom_key;
    u32 *rgba;
    int at;

    if (rom_logo == NULL && !pack) {
        return -1;
    }
    rgba = calloc(PIXELS, sizeof(*rgba));
    if (rgba == NULL) {
        return -1;
    }
    if (rom_logo != NULL) {
        memcpy(rgba, rom_logo, PIXELS * sizeof(*rgba));
    }
    if (pack) {
        key = rs64_hash_combine(key, ((u64)rs64_hd_pack_generation() << 32) | id);
    }
    at = rs64_quads_texture(f, rgba, RS64_LOGO_W, RS64_LOGO_H, 0, key);
    if (pack) {
        f->textures[at].nearest = 0;
        snprintf(f->textures[at].hd_key, sizeof(f->textures[at].hd_key), "%s", meta.key);
    }
    return at;
}
