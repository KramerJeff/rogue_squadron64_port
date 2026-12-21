#include "main/grid_cell_cache.c"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "main/level_config.h"
#include "game_config.h"
#include "main/npc_slots.h"

#include "rs64_test.h"

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size + 16);
}

struct game_config gBootConfig;

u16 getScreenWidth(void);
u16 getScreenHeight(void);

TEST(normal_block_stack_starts_full) {
    allocAndInitGridCellArray(50);
    check(gGridNormalBlockCount == 100, "normal block count");
    check(gGridNormalBlockStackCount == 100, "normal block stack starts with every block");
}

TEST(texture_cache_tail_is_the_last_entry) {
    gTerrainTexCacheSize = 20;
    gTerrainTexCache = calloc(20, sizeof(struct TerrainTexCacheEntry));
    resetTerrainTextureCacheLists();
    check(gTerrainTexCache[4].prev == 19, "texture cache tail points at the last entry");
}

TEST(screen_size_is_the_video_mode_size) {
    gBootConfig.videoMode.width = 320;
    gBootConfig.videoMode.height = 240;
    check(getScreenWidth() == 320, "screen width");
    check(getScreenHeight() == 240, "screen height");
}
