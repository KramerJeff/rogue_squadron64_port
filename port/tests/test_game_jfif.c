#include "menu_overlay/jfif_handling.c"

#include <stdio.h>

#include "rs64_test.h"

static s32 zero_tab[256];
static u8 identity[512];
static u8 luma[64];
static u8 chroma[64];
static JfifState state;
static const void *freed[32];
static int frees;

void rs_free(void *p) {
    if (frees < 32) {
        freed[frees++] = p;
    }
}

static int was_freed(const void *p) {
    int count = 0;
    int i;

    for (i = 0; i < frees; i++) {
        count += freed[i] == p;
    }
    return count;
}

static void fill(void *p, u8 v, u32 n) {
    u32 i;
    for (i = 0; i < n; i++) {
        ((u8 *)p)[i] = v;
    }
}

static void setup(u32 mode, u16 flags) {
    int i;
    fill(&state, 0, sizeof(state));
    for (i = 0; i < 512; i++) {
        identity[i] = (u8)i;
    }
    fill(luma, 0, sizeof(luma));
    luma[0] = 1;
    luma[1] = 2;
    fill(chroma, 128, sizeof(chroma));
    state.mode = mode;
    state.flags = flags;
    state.width = 2;
    state.height = 1;
    state.tileWidth = 2;
    state.tileHeight = 1;
    state.srcTileWidth = 2;
    state.srcTileHeight = 1;
    state.rowsDecoded = 1;
    state.maxH = 1;
    state.maxV = 1;
    state.ncomps = 3;
    state.rangeLimit = identity;
    state.rangeLimit5 = identity;
    state.crRTab = zero_tab;
    state.cbBTab = zero_tab;
    state.crGTab = zero_tab;
    state.cbGTab = zero_tab;
    for (i = 0; i < 3; i++) {
        state.comp[i].h = 1;
        state.comp[i].v = 1;
        state.comp[i].width = 2;
        state.comp[i].buf = i == 0 ? luma : chroma;
    }
}

TEST(rgba5551_tile_in_n64_order) {
    u8 out[4];
    setup(2, 8);
    check(jfifReadTile(&state, out) == 1, "rgba5551_tile_in_n64_order: reads a tile");
    check(out[0] == 0x04 && out[1] == 0x21, "rgba5551_tile_in_n64_order: first pixel is 04 21");
    check(out[2] == 0x08 && out[3] == 0x42, "rgba5551_tile_in_n64_order: second pixel is 08 42");
}

TEST(rgb_bytes_unchanged) {
    u8 out[6];
    setup(3, 0);
    check(jfifReadTile(&state, out) == 1, "rgb_bytes_unchanged: reads a tile");
    check(out[0] == 1 && out[1] == 1 && out[2] == 1 && out[3] == 2 && out[4] == 2 && out[5] == 2,
          "rgb_bytes_unchanged: bytes stay in order");
}

TEST(ending_a_picture_frees_both_range_tables) {
    static u8 first[0x580];
    static u8 second[0x580];

    setup(2, 8);
    state.allocFlags = 0;
    state.rangeLimit = first + 0x100;
    state.rangeLimit5 = second + 0x100;
    frees = 0;
    freeJfifDecodeState(&state);
    check(was_freed(first) == 1, "the first range table is freed once");
    check(was_freed(second) == 1, "the second range table is freed once");
}
