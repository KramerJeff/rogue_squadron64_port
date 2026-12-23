#ifndef RS64_TEST_LOGO_ASSET_H
#define RS64_TEST_LOGO_ASSET_H

#include <string.h>

#include "../src/bottom/logo.h"

#define LOGO_ASSET_BYTES (12 + 256 * 4 + RS64_LOGO_W * RS64_LOGO_H)

static u8 logo_asset[LOGO_ASSET_BYTES];

static void make_logo_asset(void) {
    static const u8 header[12] = {0x80, 0x01, 0, 0, RS64_LOGO_W >> 8, RS64_LOGO_W & 0xFF, RS64_LOGO_H >> 8,
                                  RS64_LOGO_H & 0xFF};
    static const u8 palette[3][4] = {{9, 9, 9, 0}, {200, 30, 40, 255}, {250, 200, 20, 1}};
    u8 *texels = logo_asset + 12 + 256 * 4;
    int x, y;

    memset(logo_asset, 0, sizeof(logo_asset));
    memcpy(logo_asset, header, sizeof(header));
    memcpy(logo_asset + 12, palette, sizeof(palette));
    for (y = 0; y < RS64_LOGO_H; y++) {
        for (x = 0; x < RS64_LOGO_W; x++) {
            texels[y * RS64_LOGO_W + x] = (u8)(y < 8 ? 0 : x < RS64_LOGO_W / 2 ? 1 : 2);
        }
    }
}

#endif
