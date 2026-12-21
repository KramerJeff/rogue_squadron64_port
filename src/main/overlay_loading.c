// gBootConfig, the game_config the boot code starts from (main loop entry, video mode, heap sizes), and
// loadOverlay, which DMAs one of the three overlays (0 mission, 1 menu, 2 cinematic) into the shared overlay region
// unless it is already loaded (gCurrentLoadedOverlay).
#include "common.h"

#include "game_config.h"
#include "menu_overlay/linker_variables.h"
#include "mission_overlay/linker_variables.h"
#include "cinematic_overlay/linker_variables.h"
#include "main/overlay_loading.h"
#include "main/overlay_dma_flags.h"
#include "main/main_game_loop.h"
#include "rs64_native.h"

struct game_config gBootConfig = {
    0x00000000,
    mainGameLoop,
    0x00000000,
    0x00000000,
    {
        0x0000,
        0x0140,
        0x00E0,
        0x0010,
        0x02,
        0x00,
    },
    {
        0x00005622,
        0x14,
        0x10,
        0x07,
        0x00,
        0x0000,
        0x0000,
        0x00000000,
    },
    {
        0x00000400,
        0x00057800,
        0x00010000,
        0x0007D000,
        0x0400,
        0x0200,
        0x0008,
        0x0008,
        0x00001800,
    },
    0x00000000,
    0x00000000,
};

s32 gCurrentLoadedOverlay = -1;

void loadOverlay(s32 overlay) {
    struct overlay_dma dma;

    if (overlay == gCurrentLoadedOverlay) return;

    switch (overlay) {
    case 0:
        dma.src_addrs[0]  = mission_overlay_BASEROM_START;
        dma.dest_addrs[0] = mission_overlay_VRAM;
        dma.dma_size[0]   = (u32)mission_overlay_ROM_SIZE;
        dma.transaction_count = 1;
        dma.bss_addr = (u32)mission_overlay_BSS_START;
        dma.bss_size = (u32)mission_overlay_BSS_SIZE;
        break;
    case 1:
        dma.src_addrs[0]  = menu_overlay_BASEROM_START;
        dma.dest_addrs[0] = menu_overlay_VRAM;
        dma.dma_size[0]   = (u32)menu_overlay_ROM_SIZE;
        dma.transaction_count = 1;
        dma.bss_addr = (u32)menu_overlay_BSS_START;
        dma.bss_size = (u32)menu_overlay_BSS_SIZE;
        break;
    case 2:
        dma.src_addrs[0]  = cinematic_overlay_BASEROM_START;
        dma.dest_addrs[0] = cinematic_overlay_VRAM;
        dma.dma_size[0]   = (u32)cinematic_overlay_ROM_SIZE;
        dma.transaction_count = 1;
        dma.bss_addr = (u32)cinematic_overlay_BSS_START;
        dma.bss_size = (u32)cinematic_overlay_BSS_SIZE;
        break;
    default:
        break;
    }
    rs64_overlay_restore(overlay);
    gCurrentLoadedOverlay = overlay;
}

struct game_config *getGameConfig(s32 unused UNUSED) {
    return &gBootConfig;
}

// DO NOT DELTE ME I AM REQUIRED FOR MATCHING
u32 data_pad_01720[] = {
    0x2542FFFF,
    0x48821800,
    0x488A1900,
};
