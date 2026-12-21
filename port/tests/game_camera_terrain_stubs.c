#include <string.h>

#include "PR/ultratypes.h"

u8 gCinematicActive;
u8 gGameSettings[0x200];
u32 gMissionFlags;
u8 gDebugFreeCameraActive;
s32 gSceneViSetFlags;
s32 gSceneViClearFlags;
void *gGridLitColorBufs[2];
s32 gGridLitColorBufCount;
s32 gGridLitColorBufsLeft;
u8 (*gGridLitColorBufsFrame)[100];
u32 gFrameCounter;

static u8 cells[64][0x100] __attribute__((aligned(16)));

void *rs64t_terrain_cell(int i) {
    return cells[i];
}

void *getGridCellValueAt(s32 x, s32 z, s32 create) {
    (void)create;
    if (x < 0 || z < 0 || x >= 8 || z >= 8) {
        return NULL;
    }
    return cells[z * 8 + x];
}
