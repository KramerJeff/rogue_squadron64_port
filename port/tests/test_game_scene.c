#include "main/grid_cell_cache.c"

#include <setjmp.h>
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

static jmp_buf worker_done;
static struct TerrainTexLoadRequest tile_request;
static int tiles_to_load;
static u8 tile_slot[0x820];
static u32 tile_palette[8];
static u32 named_addr;
static u32 named_index;
static int names;
static int loads;

OSMesg recvServiceMessage(OSId id) {
    if (tiles_to_load == 0) {
        longjmp(worker_done, 1);
    }
    tiles_to_load--;
    tile_request.index = tiles_to_load == 0 ? 9 : 4;
    tile_request.texture->isLoaded = 0;
    return &tile_request;
}

u8 *getTextureDataByMaterialId(u16 id) {
    return tile_slot;
}

u16 *getTextureTlutEntry(u16 slot) {
    return (u16 *)tile_palette;
}

s32 returnOne_80023334(u16 id, void *data) {
    return 1;
}

s32 returnOne_8002335C(u16 id, void *data) {
    return 1;
}

u8 setupAssetDma(OSId id, struct ServiceMessage *msg, void *asset, u32 offset, u32 size, void *dest) {
    loads++;
    memset(dest, (int)(offset / 0x820), size);
    return 1;
}

void rs64_gfx_name_level_tile(unsigned int rdram_addr, unsigned int index) {
    names++;
    named_addr = rdram_addr;
    named_index = index;
    check(names == loads && tile_slot[0] == index, "the tile is named once its pixels are in the slot");
    check(!tile_request.texture->isLoaded, "the tile is named before the game may draw it");
}

TEST(level_tiles_are_named_between_the_load_and_the_first_draw) {
    static struct TerrainTexCacheRef entry;
    OSId id = 0;

    tile_request.texture = &entry;
    tiles_to_load = 2;
    if (setjmp(worker_done) == 0) {
        terrainTextureLoaderWorker(&id);
    }
    check(names == 2, "each load names its tile");
    check(named_addr == (u32)(uintptr_t)tile_slot && named_index == 9, "a reused slot takes the new tile's name");
    check(entry.isLoaded, "the slot is loaded at the end");
}

TEST(screen_size_is_the_video_mode_size) {
    gBootConfig.videoMode.width = 320;
    gBootConfig.videoMode.height = 240;
    check(getScreenWidth() == 320, "screen width");
    check(getScreenHeight() == 240, "screen height");
}
