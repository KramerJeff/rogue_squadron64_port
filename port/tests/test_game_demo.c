#include "mission_overlay/input_and_demo_playback.c"

#include <stdio.h>

#define DEMO_ENTRIES 3
#define BUFFER_ENTRIES 0x384

#include "rs64_test.h"

static u8 demo_buffer[BUFFER_ENTRIES * 8];
static u8 demo_original[BUFFER_ENTRIES * 8];

struct GameSettings gGameSettings;
OSContPad gPolledControllerPads[4];
s32 gDataManifestSlot;

void applyVolumeSettingsToMixer(void) {
}

void setRngSeed(u32 seed) {
}

void *load_asset(char *path) {
    return demo_buffer;
}

s32 get_asset_size_extra(s32 slot, char *path) {
    return DEMO_ENTRIES * 8;
}

static int same_after(u32 from) {
    u32 k;
    for (k = from; k < sizeof(demo_buffer); k++) {
        if (demo_buffer[k] != demo_original[k]) {
            return 0;
        }
    }
    return 1;
}

TEST(demo_swap_stops_at_the_asset_end) {
    u32 k;
    const u8 *e = demo_buffer + 8;
    const u8 *o = demo_original + 8;

    for (k = 0; k < sizeof(demo_buffer); k++) {
        demo_buffer[k] = (u8)(k * 7 + 1);
    }
    for (k = 0; k < sizeof(demo_buffer); k++) {
        demo_original[k] = demo_buffer[k];
    }
    loadDemoPlayback(0);
    check(e[0] == o[3] && e[1] == o[2] && e[2] == o[1] && e[3] == o[0] && e[4] == o[5] && e[5] == o[4],
          "demo_swap_stops_at_the_asset_end: an entry inside the asset is swapped");
    check(same_after(DEMO_ENTRIES * 8), "demo_swap_stops_at_the_asset_end: nothing past the asset is touched");
}
