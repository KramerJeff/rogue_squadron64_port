// Per-level settings: gLevelConfigTable holds one LevelConfig (include/main/level_config.h) per level, with the
// craft availability flags, three gBootConfig display values, the level mesh flags and the sky and horizon setup.
// Entry points: applyLevelScreenAndCameraSettings (fills gBootConfig for the current level), isCraftAvailableByIdx,
// the getLevel*/copyLevelConfig* accessors read by the terrain and sky code, getLevelExpansionMemoryBudget and
// getLevelTimeLimit.
#include "common.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "game_config.h"
#include "common_variables.h"

#include "crafts.h"
#include "levels.h"
#include "game_settings.h"

#include "main/level_config.h"


struct LevelConfig gLevelConfigTable[] = {
    {0x00000000,
    0x01D6,
    0x0226,
    0x0064,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0.0f,
    2.0f,
    {0xCE, 0xC0, 0xA4, 0xFF},
    {0xC8, 0xC0, 0xA0, 0xFF},
    0x0008,
    0x0000},

    {0x00000000,
    0x01C2,
    0x0230,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    1.0f,
    2.0f,
    {0x82, 0xB6, 0xD3, 0xFF},
    {0x80, 0xB8, 0xD0, 0xFF},
    0x0008,
    0x0000},

    {0x00000001,
    0x01C7,
    0x01B8,
    0x0040,
    0x0000,
    0x01000000,
    0x01000000,
    0x00000000,
    0x00000000,
    -2.0f,
    2.0f,
    {0x78, 0x80, 0x60, 0xFF},
    {0x78, 0x80, 0x60, 0xFF},
    0x0008,
    0x0000},

    {0x000000C1,
    0x01EF,
    0x01C0,
    0x0040,
    0x0000,
    0x01000000,
    0x01000000,
    0x00000000,
    0x01000000,
    0.0f,
    3.0f,
    {0x0D, 0x0F, 0x13, 0xFF},
    {0x10, 0x10, 0x10, 0xFF},
    0x0008,
    0x0000},

    {0x00000001,
    0x0190,
    0x01CC,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0.0f,
    2.0f,
    {0x9D, 0x6B, 0x63, 0xFF},
    {0xA0, 0x68, 0x60, 0xFF},
    0x0008,
    0x0000},

    {0x00000000,
    0x01D6,
    0x01F4,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00400000,
    0x00400000,
    4.0f,
    2.0f,
    {0x08, 0x08, 0x08, 0xFF},
    {0x08, 0x08, 0x08, 0xFF},
    0x0008,
    0x0000},

    {0x00000019,
    0x01EA,
    0x01E0,
    0x0038,
    0x0000,
    0x01000000,
    0x01000000,
    0x00000000,
    0x00000000,
    0.0f,
    1.5f,
    {0xA8, 0x98, 0x80, 0xFF},
    {0xA8, 0x98, 0x80, 0xFF},
    0x0000,
    0x0000},

    {0x00000001,
    0x01A9,
    0x01C2,
    0x0040,
    0x0000,
    0x00400000,
    0x00400000,
    0x00000000,
    0x00000000,
    0.0f,
    1.5f,
    {0x4A, 0x59, 0x72, 0xFF},
    {0x48, 0x58, 0x70, 0xFF},
    0x0008,
    0x0000},

    {0x00000001,
    0x01F4,
    0x0208,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0.0f,
    2.0f,
    {0x88, 0x30, 0x08, 0xFF},
    {0x88, 0x30, 0x08, 0xFF},
    0x0008,
    0x0000},

    {0x00000019,
    0x01C7,
    0x01CC,
    0x0038,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0.0f,
    1.2f,
    {0x88, 0x30, 0x08, 0xFF},
    {0x88, 0x30, 0x08, 0xFF},
    0x0008,
    0x0000},

    {0x00000000,
    0x0212,
    0x0226,
    0x0080,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0.0f,
    1.0f,
    {0xB3, 0x8A, 0x5C, 0xFF},
    {0xB0, 0x88, 0x58, 0xFF},
    0x0008,
    0x0000},

    {0x00000001,
    0x01C2,
    0x01DB,
    0x0040,
    0x0000,
    0x01000000,
    0x01000000,
    0x00000000,
    0x00000000,
    0.0f,
    1.8f,
    {0x60, 0x60, 0x68, 0xFF},
    {0x60, 0x60, 0x68, 0xFF},
    0x0008,
    0x0000},

    {0x00000001,
    0x01E0,
    0x01C2,
    0x0040,
    0x0000,
    0x01000000,
    0x01000000,
    0x00000000,
    0x00000000,
    0.0f,
    2.0f,
    {0x8F, 0xAF, 0xA5, 0xFF},
    {0x90, 0xB0, 0xA8, 0xFF},
    0x0008,
    0x0000},

    {0x00000099,
    0x01E5,
    0x01E0,
    0x0038,
    0x0000,
    0x00400000,
    0x00400000,
    0x01000000,
    0x01000000,
    0.0f,
    1.0f,
    {0x10, 0x08, 0x08, 0xFF},
    {0x10, 0x08, 0x08, 0xFF},
    0x0008,
    0x0000},

    {0x00000001,
    0x01C2,
    0x01E0,
    0x0040,
    0x0000,
    0x00400000,
    0x00400000,
    0x00000000,
    0x00000000,
    0.0f,
    2.0f,
    {0xC6, 0xCD, 0xD3, 0xFF},
    {0xC8, 0xD0, 0xD0, 0xFF},
    0x0008,
    0x0000},

    {0x00000081,
    0x01D6,
    0x0190,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    4.0f,
    3.0f,
    {0xAB, 0xE2, 0xF9, 0xFF},
    {0xA8, 0xE0, 0xF8, 0xFF},
    0x0008,
    0x0000},

    {0x00000000,
    0x015E,
    0x01F4,
    0x0080,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0.0f,
    2.0f,
    {0xCE, 0xC0, 0xA4, 0xFF},
    {0xC8, 0xC0, 0xA0, 0xFF},
    0x0008,
    0x0000},

    {0x00000000,
    0x0190,
    0x01CC,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00400000,
    0x00400000,
    10.0f,
    3.0f,
    {0x08, 0x08, 0x08, 0xFF},
    {0x08, 0x08, 0x08, 0xFF},
    0x0008,
    0x0000},

    {0x00000001,
    0x01E0,
    0x01F4,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0.0f,
    2.0f,
    {0xD1, 0xE7, 0xF5, 0xFF},
    {0xD0, 0xE0, 0xF0, 0xFF},
    0x0008,
    0x0000},

    {0x00000000,
    0x0226,
    0x0258,
    0x0040,
    0x0000,
    0x00400000,
    0x00400000,
    0x00000000,
    0x00000000,
    0.0f,
    1.0f,
    {0xDB, 0xDD, 0xF1, 0xFF},
    {0xD8, 0xE0, 0xF0, 0xFF},
    0x0008,
    0x0000},

    {0x00000000,
    0x0190,
    0x01C2,
    0x0040,
    0x0000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    1.0f,
    1.0f,
    {0x82, 0xB6, 0xD3, 0xFF},
    {0x80, 0xB8, 0xD0, 0xFF},
    0x0008,
    0x0000},
};

// transformObjectColliderCenter, intersectSegmentWithObjectSphere and decrypt_ns_hmt come before this file in ROM.
// They are hand-written assembly (the hasm segment main/6B8B0_hasm in roguesquadron.yaml).

void applyLevelScreenAndCameraSettings(void) {
    struct LevelConfig *level;

    gBootConfig.memoryConfig.dlPoolSize = gLevelConfigTable[gGameSettings.currentLevel].dlPoolSizeKb << 10;
    level = &gLevelConfigTable[gGameSettings.currentLevel]; // the entry pointer after the first store gives the target's register use
    gBootConfig.memoryConfig.textureArenaSize = level->textureArenaSizeKb << 10;
    gBootConfig.memoryConfig.outBufSize = level->outBufSizeKb << 10;
    gBootConfig.memoryConfig.flags = 0;
    if (gGameSettings.unlockAndSettingsFlags[1] & 1) {
        gBootConfig.videoMode.width = 0x200;
        gBootConfig.videoMode.height = 0x1C0;
        gBootConfig.memoryConfig.flags = 0x40;
        gBootConfig.videoMode.depth = 0x10; // stored at the end of both branches: jump.c merges the two copies and gcc no longer hoists &gBootConfig above the expansionPakPresent test
    } else {
        gBootConfig.videoMode.width = 0x140;
        gBootConfig.videoMode.height = 0xE0;
        gBootConfig.memoryConfig.flags = 0;
        if (gGameSettings.expansionPakPresent == 0) goto L_F4;
        gBootConfig.videoMode.depth = 0x10;
    }
    if (gGameSettings.expansionPakPresent != 0) {
        gBootConfig.memoryConfig.outBufSize = 0x40000;
        gBootConfig.memoryConfig.textureArenaSize = 0x100000;
        gBootConfig.soundConfig.initFlags = 0x40000;
        gBootConfig.memoryConfig.materialCount = 0x7D0;
        gBootConfig.memoryConfig.lutSize = 0x7D0;
        gBootConfig.memoryConfig.dlPoolSize += 0x4B000;
        return;
    }
L_F4:
    if (isCraftAvailableByIdx(5) == 0) {
        gBootConfig.memoryConfig.textureArenaSize -= 0xB400;
    }
    gBootConfig.soundConfig.initFlags = 0;
    switch (gGameSettings.currentLevel) {
    case 3:
    case 6:
    case 9:
    case 12:
        gBootConfig.soundConfig.initFlags = 0x80000;
        break;
    }
}

s32 isCraftAvailableByIdx(s32 craftId) {
    switch (craftId) {
    case CRAFT_XWING:
        if ((gGameSettings.expansionPakPresent == 0) && (gCinematicActive == 0)) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_XWING);
        }
        return 0;
    case CRAFT_YWING:
        if ((gGameSettings.expansionPakPresent == 0) && (gCinematicActive == 0)) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_YWING);
        }
        return 1;
    case CRAFT_AWING:
        if (gGameSettings.expansionPakPresent == 0) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_AWING);
        }
        return 1;
    case CRAFT_FALCON:
        if ((gGameSettings.expansionPakPresent == 0) && (gCinematicActive == 0)) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_FALCON);
        }
        return 1;
    case CRAFT_TIEINTER:
        if ((gGameSettings.expansionPakPresent == 0) && (gCinematicActive == 0)) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_TIEINTER);
        }
        return 0;
    case CRAFT_T16:
        if ((gGameSettings.expansionPakPresent == 0) && (gCinematicActive == 0)) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_T16);
        }
        return 0;
    case CRAFT_VWING:
        if ((gGameSettings.expansionPakPresent == 0) && (gCinematicActive == 0)) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_VWING);
        }
        return 0;
    case CRAFT_SNOWSPEEDER:
        if ((gGameSettings.expansionPakPresent == 0) && (gCinematicActive == 0)) {
            return gLevelConfigTable[gGameSettings.currentLevel].craftAvailabilityFlags & CRAFT_FLAG(CRAFT_SNOWSPEEDER);
        }
        return 0;
    default:
        return 0;
    }
}

u16 getScreenWidth(void) {
    return gBootConfig.videoMode.width;
}

u16 getScreenHeight(void) {
    return gBootConfig.videoMode.height;
}

s32 getLevelMeshFlagsPrimary(void) {
    if ((gGameSettings.unlockAndSettingsFlags[1] & 1) &&
        ((gGameSettings.currentLevel == LEVEL_SULLUST) ||
         (gGameSettings.currentLevel == LEVEL_CONST_YARD) ||
         (gGameSettings.currentLevel == LEVEL_KILEII)
        )
    ) {
        return 0;
    }
    return gLevelConfigTable[gGameSettings.currentLevel].meshFlags;
}

s32 getLevelMeshFlagsSecondary(void) {
    if ((gGameSettings.unlockAndSettingsFlags[1] & 1) &&
        ((gGameSettings.currentLevel == LEVEL_SULLUST) ||
         (gGameSettings.currentLevel == LEVEL_CONST_YARD)
        )
    ) {
        return 0;
    }
    return gLevelConfigTable[gGameSettings.currentLevel].meshFlags;
}

s32 getLevelSkySectorMeshFlags(void) {
    return gLevelConfigTable[gGameSettings.currentLevel].skySectorMeshFlags;
}

s32 getLevelHorizonMeshFlags(void) {
    return gLevelConfigTable[gGameSettings.currentLevel].horizonMeshFlags;
}

f32 getLevelSkyHorizonY(void) {
    return gLevelConfigTable[gGameSettings.currentLevel].skyHorizonY;
}

f32 getLevelSkyPitchDivisor(void) {
    return gLevelConfigTable[gGameSettings.currentLevel].skyPitchDivisor;
}

void copyLevelClearColor(u8 *out) {
    out[0] = gLevelConfigTable[gGameSettings.currentLevel].clearColor.r;
    out[1] = gLevelConfigTable[gGameSettings.currentLevel].clearColor.g;
    out[2] = gLevelConfigTable[gGameSettings.currentLevel].clearColor.b;
}

void copyLevelHorizonColor(struct rgba *out) {
    *out = gLevelConfigTable[gGameSettings.currentLevel].horizonColor;
}

s16 getLevelHorizonBandHeight(void) {
    return gLevelConfigTable[gGameSettings.currentLevel].horizonBandHeight;
}

s32 getLevelExpansionMemoryBudget(void) {
    if (gGameSettings.expansionPakPresent != 0) return 0x800;
    if (gGameSettings.currentLevel == LEVEL_CORELLIA) {
        return 0x190;
    } else if (gGameSettings.currentLevel == LEVEL_KILEII) {
        return 0x271;
    } else if (gGameSettings.currentLevel == LEVEL_JADEMOON) {
        return 0x258;
    } else if (gGameSettings.currentLevel == LEVEL_THYFERRA) {
        return 0x258;
    } else {
        return 0x1F4;
    }
}

s32 getLevelTimeLimit(void) {
    if (gGameSettings.expansionPakPresent != 0) return 0x7D0;

    switch (gGameSettings.currentLevel) {
        case LEVEL_GERRARDV:
        case LEVEL_KESSEL_PRISON:
        case LEVEL_SULLUST:
            return 0x190;
        case LEVEL_KILEII:
            return 0x1F4;
        case LEVEL_THYFERRA:
            return 0x258;
        case LEVEL_TRENCH_RUN:
            return 0x3E8;
        default:
            return 0x12C;
    }
}

INCLUDE_ASM("asm/nonmatchings/main/level_config", fake_func_8006B704);

static const u32 padding_junk[] UNUSED = {0x46246081, 0x46281081};
