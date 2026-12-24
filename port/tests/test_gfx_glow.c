#include <stdint.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

FX_ARENA(0x20000, 0x1000)

static Rs64GfxFrame frame;

static void picture(Gfx **p, int slot, const char *name) {
    u16 *img = (u16 *)arena(slot);
    int i;

    for (i = 0; i < 16; i++) {
        img[i] = (u16)(0x0101 * slot);
    }
    rs64_gfx_tag_texture_addr_sized(addr32(img), name, 4, 4);
    gDPSetTextureImage((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 4, addr32(img));
    gDPSetTile((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock((*p)++, G_TX_LOADTILE, 0, 0, 15, 0);
    gDPSetTile((*p)++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, 0, G_TX_RENDERTILE, 0, 0, 2, 0, 0, 2, 0);
    gDPSetTileSize((*p)++, G_TX_RENDERTILE, 0, 0, 3 << 2, 3 << 2);
}

static int light_of(int slot, const char *name) {
    static Rs64GfxState state;
    Gfx *list = (Gfx *)arena(0);
    Gfx *p = list + 1;

    picture(&p, slot, name);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret(addr32(list), &frame);
    state.texture_on = 1;
    state.draw.texture_scale_s = state.draw.texture_scale_t = 0x10000;
    rs64_gfx_bind_textures(&frame, &state);
    return state.draw.light;
}

TEST(engine_glow_pictures_are_marked) {
    rs64_gfx_texture_tags_enable(1);
    check(light_of(1, "data/pl_crafts/wmxwng_HMT/10_newx_glw_15") == 1, "a picture named glw is a light");
    check(light_of(2, "data/pl_crafts/wmxwng_HMT/03_hull") == 0, "another picture is not");
}

int main(void) {
    return rs64_test_run();
}
