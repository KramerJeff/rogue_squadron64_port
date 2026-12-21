// Menu overlay entry and front-end rules. menuOverlayInit runs the front-end screen loop (gMenuOverlayScreen:
// hangar, level select, main menu, intro crawl, results, credits, debug choosers), reconfiguring video and
// MusyX from menuScreenBootConfigs for each screen and restoring gBootConfig on exit.
// Also: which crafts a level allows (getAvailablePlayerCraftFlags*), level and craft unlocks from medals,
// the secondary weapon of a craft, the level intro crawl ids, and advanceFrameAndGetDeltaTime (the menu frame dt).
#include "common.h"
#include "rs64_native.h"
#include "common_variables.h"

#include "cheat_codes.h"
#include "crafts.h"
#include "levels.h"
#include "secondary_weapons.h"
#include "medals.h"
#include "game_settings.h"
#include "mission_state.h"

#include "PR/ultratypes.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"

#include "main/display_list_builder.h"
#include "main/math_vec_trig.h"
#include "menu_overlay/hangar_scene.h"
#include "menu_overlay/bridge_level_select.h"
#include "menu_overlay/menu_init_and_unlocks.h"
#include "menu_overlay/intro_crawl.h"
#include "game_config.h"
#include "mission_stats.h"
#include "main/controller_si_polling.h"
#include "main/random_numbers.h"
#include "main/asset_dma_manifest.h"
#include "main/192E0.h"
#include "main/scene_bss_clear.h"
#include "main/text_files.h"
#include "main/audio_listener_snd_load.h"
#include "main/controller_input.h"
#include "main/musyx_synth.h"
#include "menu_overlay/format_text_elements.h"
#include "main/boot_threads.h"
#include "menu_overlay/menu_screens.h"

extern u8 gMenuOverlayActive;
extern s32 gDataManifestSlot;
int sprintf(char *, const char *, ...);
void registerSaveService(u8);
void stopSaveServiceWorker(void);





struct MenuModeEntry {
    u16 width;
    u16 height;
    u16 viTop;
    u16 viBottom;
    u8  voices;
    u8  maxMusicVoices;
    u8  maxSfxVoices;
    u8  padB;
    u16 mixFrq;
    u16 mixerParam;
    u16 textureArenaKb;
    u16 dlPoolKb;
    u16 outBufKb;
    u16 flags;
    u8  u18;
    u8  pad19;
};

struct MenuModeEntry menuScreenBootConfigs[13] = {
    { 0x200, 0x154, 0x46, 0x46, 0x12, 0xe, 8, 0, 0x5622, 0, 0x1a4, 0x186, 0x40, 0x140, 2, 0 },
    { 0x200, 0x154, 0x46, 0x46, 0x12, 0xe, 5, 0, 0x5622, 0, 0x14a, 0xf0, 0x80, 0x140, 2, 0 },
    { 0x200, 0x1c0, 0x10, 0x10, 0xf, 0xf, 2, 0, 0x5622, 0xa0, 0x41a, 0x12c, 0x50, 0x2c0, 1, 0 },
    { 0x200, 0x1c0, 0x10, 0x10, 0x11, 0x10, 1, 0, 0x5622, 0, 0x2d0, 0xa0, 0x80, 0x340, 2, 0 },
    { 0x140, 0xf0, 0, 0, 0x11, 0x10, 1, 0, 0x5622, 0, 0x64, 0x64, 0x20, 0, 1, 0 },
    { 0x140, 0xf0, 0, 0, 0x11, 0x10, 1, 0, 0x5622, 0, 0x64, 0x64, 0x20, 0, 1, 0 },
    { 0x280, 0x12c, 0x5a, 0x5a, 0x20, 0x20, 6, 0, 0x7d00, 0xa0, 0x23a, 0x118, 0x20, 0x140, 2, 0 },
    { 0x140, 0xf0, 0, 0, 0x11, 0x10, 1, 0, 0x5622, 0, 0x64, 0x64, 0x20, 0, 1, 0 },
    { 0x280, 0x12c, 0x5a, 0x5a, 0x20, 0x20, 1, 0, 0x7d00, 0xa0, 0x1f4, 0x64, 0x40, 0x340, 2, 0 },
    { 0x280, 0x1e0, 0, 0, 0x11, 0x10, 1, 0, 0x5622, 0, 0x64, 0x64, 0x10, 0x140, 1, 0 },
    { 0x200, 0x12c, 0x5a, 0x5a, 0x20, 0x20, 1, 0, 0xac44, 0xa0, 0x2ee, 0x78, 0x40, 0xc0, 1, 0 },
    { 0 },
    { 0 },
};

u8 dLevelByDemoId[8] = { 0x00, 0x05, 0x07, 0x0A, 0x0B, 0x11, 0x00, 0x00 };

struct DebugChooserCameraSetup {
    s32 pad00[4];
    s32 width;
    s32 height;
    s32 centerX;
    s32 centerY;
    f32 fov;
    f32 nearPlane;
    f32 farPlane;
};

struct DebugChooserCameraSetup debugChooserCameraSetup = { { 0, 0, 0, 0 }, 0x140, 0xF0, 0xA0, 0x78, 45.0f, 0.039062500f, 93.75f };

Mat4x3 debugChooserCameraMatrix = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } };

u32 D_menu_overlay_800CD468[2] = { 0xAFC60098, 0xA7C20020 };

u16 gMenuOverlayScreen;
u8 D_menu_overlay_800CFF58[8];
u8 gSavedBootConfig[sizeof(struct game_config)];

void menuOverlayInit(struct GameSettings *settings, u8 startScreen, s32 screenArg) {
    u16 mixerParam;
    struct MenuModeEntry *modeEntry;
    struct MenuModeEntry *modeTable;
    u32 flags;
    u32 outBufKb;

    gMenuOverlayScreen = startScreen;
    gMenuOverlayActive = 1;
    modeTable = menuScreenBootConfigs; // needed to match: hoisted modeTable gives the t0 table register
    zmemcpy(gSavedBootConfig, &gBootConfig, sizeof(gSavedBootConfig));
    initNewAndPreviousButtonsPressed();
    do {
        sndSilence();
        while (!sndIsIdle()) {
        }
        // needed to match: integer add keeps the offset as the first addu operand
        modeEntry = (struct MenuModeEntry *)(gMenuOverlayScreen * sizeof(struct MenuModeEntry) + (uintptr_t)modeTable);
        gBootConfig.videoMode.width = modeEntry->width;
        gBootConfig.videoMode.height = modeEntry->height;
        gBootConfig.videoMode.depth = 0x10;
        gBootConfig.memoryConfig.viTop = modeEntry->viTop;
        gBootConfig.memoryConfig.viBottom = modeEntry->viBottom;
        gBootConfig.memoryConfig.textureArenaSize = modeEntry->textureArenaKb << 10;
        gBootConfig.memoryConfig.dlPoolSize = modeEntry->dlPoolKb << 10;
        outBufKb = modeEntry->outBufKb;
        gBootConfig.memoryConfig.outBufSize = outBufKb << 10;
        gBootConfig.memoryConfig.flags = modeEntry->flags;
        gBootConfig.soundConfig.voices = modeEntry->voices;
        gBootConfig.soundConfig.maxMusicVoices = modeEntry->maxMusicVoices;
        gBootConfig.soundConfig.maxSfxVoices = modeEntry->maxSfxVoices;
        gBootConfig.soundConfig.mixFrq = modeEntry->mixFrq;
        gBootConfig.videoMode.minRetraces = modeEntry->u18;
        mixerParam = modeEntry->mixerParam; // needed to match: load mixerParam before the 0x400/0x200 stores
        gBootConfig.memoryConfig.materialCount = 0x400;
        gBootConfig.memoryConfig.lutSize = 0x200;
        gBootConfig.soundConfig.mixerParam = mixerParam;
        if (settings->expansionPakPresent == 1) {
            gBootConfig.memoryConfig.outBufSize = outBufKb << 11;
        }
        applyVideoConfig(&gBootConfig.videoMode, &gBootConfig.memoryConfig, &gBootConfig.soundConfig);
        addOverlayGapToHeap(1);
        gDataManifestSlot = loadDataBlockManifest("data");
        loadSndFiles();
        loadGameOrFrontTxtFile("front_TXT");
        registerSaveService(6);
        initScreenFadeSprite();
        switch (gMenuOverlayScreen) {
        case 0:
            if (!(u8)runHangarMenuFromOverlay(settings, 0, settings->currentLevel)) {
                gMenuOverlayScreen = 1;
                break;
            }
        crawl:
            if ((u8)getLevelIntroCrawlId(settings->currentLevel) != 0xFF) {
                gMenuOverlayScreen = 6;
            } else {
                gMenuOverlayScreen = 11;
            }
            break;
        case 1:
            if (!runLevelSelectScreen(settings, 0)) {
                gMenuOverlayScreen = 2;
            } else if (settings->currentLevel == 0x10) {
                gGameSettings.vehicleId = 7;
                goto crawl;
            } else {
                gMenuOverlayScreen = 0;
            }
            break;
        case 4:
            settings->difficulty = runDebugOptionChooser(3, "CHOOSE DIFFICULTY:");
            gMenuOverlayScreen = 5;
            break;
        case 5:
            settings->controllerSetting = runDebugOptionChooser(4, "CHOOSE CONTROLLER STYLE:");
            gMenuOverlayScreen = 0;
            break;
        case 2:
            runMainMenu(0, screenArg);
            gGameSettings.eliteRogueRank = 0;
            if (screenArg == 11) {
                gMenuOverlayScreen = 12;
            } else {
                flags = gGameSettings.unlockAndSettingsFlags[1];
                if (flags & 0x20) {
                    gGameSettings.demoId = rs64_first_demo(gGameSettings.demoId);
                    gGameSettings.currentLevel = dLevelByDemoId[gGameSettings.demoId];
                    gGameSettings.vehicleId = dDefaultCraftForLevel[gGameSettings.currentLevel];
                    gGameSettings.difficulty = 0;
                    gMissionState.showLegalScreen = 0;
                    gMenuOverlayScreen = 12;
                } else if (flags & 0x200) {
                    gGameSettings.unlockAndSettingsFlags[1] = flags & ~0x200;
                    gMissionState.showLegalScreen = 0;
                    gMenuOverlayScreen = 10;
                } else if (gGameSettings.cheatCodeFlags[0] & 0x200000) {
                    gMissionState.showLegalScreen = 0;
                    gMenuOverlayScreen = 8;
                } else if (gGameSettings.cheatCodeFlags[0] & 0x2000000) {
                    gMissionState.showLegalScreen = 0;
                    gMenuOverlayScreen = 12;
                } else {
                    gMissionState.showLegalScreen = 0;
                    gMissionState.unk22 = 0;
                    gMissionState.unk23 = 0;
                    gMenuOverlayScreen = 1;
                }
            }
            screenArg = 0;
            break;
        case 6:
            runIntroCrawl(0, getLevelIntroCrawlId(settings->currentLevel));
            gMenuOverlayScreen = 11;
            break;
        case 3:
            runMissionResultsScreen(0, &missionStats, settings->currentLevel, screenArg);
            gMenuOverlayScreen = 12;
            break;
        case 8:
            runCreditsScreen(0);
            gMenuOverlayScreen = 12;
            if (gGameSettings.cheatCodeFlags[0] & 0x200000) {
                gGameSettings.cheatCodeFlags[0] &= ~0x200000;
                gMenuOverlayScreen = 2;
            }
            break;
        case 9:
            runLegalScreen(0);
            gMenuOverlayScreen = 12;
            break;
        case 7:
            settings->pad2D[0] = runDebugOptionChooser(5, "CHOOSE CUTSCENE TYPE:");
            gMenuOverlayScreen = 11;
            break;
        case 10:
            runConcertHallScreen(0);
            gMenuOverlayScreen = 2;
            gGameSettings.cheatCodeFlags[0] &= ~0x20;
            if (gGameSettings.unlockAndSettingsFlags[1] & 0x400) {
                gMenuOverlayScreen = 12;
            }
            break;
        }
        bufferArbiterProducerScanWait();
        silenceAndFreeSndData();
        freeTxtFile();
        freeManifestSegmentAssets(gDataManifestSlot);
        stopSaveServiceWorker();
        releaseOverlayGapHeap();
    } while ((u32)(gMenuOverlayScreen - 11) >= 2);
    settings->secondaryWeapon = getSecondaryWeaponForLevelAndCraft(settings->currentLevel, settings->vehicleId, 0);
    zmemcpy(&gBootConfig, gSavedBootConfig, sizeof(gSavedBootConfig));
    gMenuOverlayActive = 0;
}

u8 runLevelSelectScreen(struct GameSettings *settings, s32 controllerIndex) {
    s32 result;
    u32 maxLevel;
    u32 startLevel;

    maxLevel = gMissionState.maxUnlockedLevel;
    if (maxLevel >= 0x10U) {
        maxLevel = 0xF;
    }
    if (gGameSettings.cheatCodeFlags[0] & CHEAT_MASK_GAMEFLO) {
        maxLevel = 0xF;
    }
    if (BEGGARS_CANYON_UNLOCKED || (gGameSettings.cheatCodeFlags[0] & 0x04000000)) {
        maxLevel = 0x10;
    }
    if (DEATH_STAR_UNLOCKED || (gGameSettings.cheatCodeFlags[0] & 0x08000000)) {
        maxLevel = 0x11;
    }
    if (HOTH_UNLOCKED || (gGameSettings.cheatCodeFlags[0] & 0x10000000)) {
        maxLevel = 0x12;
    }
    if (maxLevel >= settings->currentLevel) {
        startLevel = settings->currentLevel;
    } else {
        startLevel = maxLevel;
    }
    initLevelSelectScreen(controllerIndex, 1 << startLevel, (1 << (maxLevel + 1)) - 1);
    do {
        result = tickLevelSelectScreen();
    } while (result == 0xFFFFFF);
    shutdownLevelSelectScreen();
    if (result != 0xFFFFFE) {
        settings->currentLevel = result;
        settings->difficulty = 0;
        return 1;
    } else {
        return 0;
    }
}


s32 runDebugOptionChooser(u8 mode, char *title UNUSED) {
    char *texts[0x20];
    char line[0x80];
    char *controllerStyleNames[8] = { "ALPHA", "BETA", "GAMMA", "DELTA" };
    char *cutsceneTypeNames[3] = { "INTRO", "EXTRO", "SPECIAL" };
    char note[0x80];
    s32 selected;
    u32 lastIndex;
    u32 i;
    char *levelName;
    char *difficultyName;

    selected = lastIndex = 0;
    setMat34Identity(debugChooserCameraMatrix);
    switch (mode) {
    case 1:
        lastIndex = 0x12;
        for (i = 0; i <= lastIndex; i++) {
            texts[i] = getGameOrFrontText(i);
        }
        break;
    case 2:
        lastIndex = 8;
        for (i = 0; i <= lastIndex; i++) {
            texts[i] = getGameOrFrontText(i + 0x18);
        }
        break;
    case 3:
        lastIndex = 3;
        for (i = 0; i <= lastIndex; i++) {
            texts[i] = getGameOrFrontText(i + 0x14);
        }
        selected = getLevelHardwiredDifficulty(gGameSettings.currentLevel);
        break;
    case 4:
        lastIndex = 3;
        for (i = 0; i <= lastIndex; i++) {
            texts[i] = controllerStyleNames[i];
        }
        break;
    case 5:
        lastIndex = 2;
        for (i = 0; i <= lastIndex; i++) {
            texts[i] = cutsceneTypeNames[i];
        }
        break;
    }
    while (1) {
        rand();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        waitForPrevFrameDone();
        frameStartReset();
        for (i = 0; i <= lastIndex; i++) {
            sprintf(line, " %s", texts[i]);
            if (i == (u32)selected) {
                line[0] = 0x3E;
            }
        }
        if (mode == 3) {
            levelName = getGameOrFrontText(gGameSettings.currentLevel);
            difficultyName = getGameOrFrontText(getLevelHardwiredDifficulty(gGameSettings.currentLevel) + 0x14);
            sprintf(note, "\nNOTE: HARDWIRED DIFFICULTY FOR\n      %s\n      IS %s", levelName, difficultyName);
        }
        if (getControllerNewButtonsPressed(0) & 0x200800) {
            selected = (selected == 0) ? lastIndex : selected - 1;
        }
        if (getControllerNewButtonsPressed(0) & 0x100400) {
            selected = ((u32)selected == lastIndex) ? 0 : selected + 1;
        }
        if (getControllerNewButtonsPressed(0) & 0x5000) {
            break;
        }
        setupCameraMatrices((struct CameraSetup *)&debugChooserCameraSetup);
        drawFrameProfilerBars();
        submitGfxFrame();
    }
    bufferArbiterProducerScanWait();
    return selected;
}

s32 getAvailablePlayerCraftFlagsConsiderUnlocks(enum Level levelId) {
    s32 availableCraftFlags;

    availableCraftFlags = CRAFT_FLAG(dDefaultCraftForLevel[levelId]);
    if ((gMissionState.maxUnlockedLevel >= LEVEL_JADEMOON) && (levelId < gMissionState.maxUnlockedLevel) && (availableCraftFlags & 0xD)) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_AWING);
    }
    if ((gMissionState.maxUnlockedLevel >= LEVEL_TALORAAN) && (levelId < gMissionState.maxUnlockedLevel) && (availableCraftFlags & 0xD)) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_VWING);
    }
    if ((gMissionState.maxUnlockedLevel >= LEVEL_CALAMARI) && (levelId < gMissionState.maxUnlockedLevel) && (availableCraftFlags & 0xD)) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_XWING);
    }
    if (ALL_CRAFT_UNLOCKED) {
        availableCraftFlags |= 0x7F;
    }
    if ((gGameSettings.cheatCodeFlags[0] & 4) || MELLINIUM_FALCON_UNLOCKED) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_FALCON);
    }
    if ((gGameSettings.cheatCodeFlags[0] & 8) || TIE_INTERCEPTOR_UNLOCKED) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_TIEINTER);
    }
    if (levelId == LEVEL_TALORAAN) {
        availableCraftFlags &= ~CRAFT_FLAG(CRAFT_VWING);
        availableCraftFlags &= ~CRAFT_FLAG(CRAFT_SNOWSPEEDER);
    }
    if (levelId == LEVEL_TRENCH_RUN) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_XWING);
    }
    if (levelId == LEVEL_KESSEL_RESCUE) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_XWING) | CRAFT_FLAG(CRAFT_YWING);
    }
    if ((levelId == LEVEL_CORELLIA) || (levelId == LEVEL_CONST_YARD) || (levelId == LEVEL_FEST) || (levelId == LEVEL_HOTH)) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_SNOWSPEEDER);
    }
    if (levelId == LEVEL_BEGGARS_CANYON) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_T16);
    }
    return availableCraftFlags;
}

s32 getAvailablePlayerCraftFlagsIgnoreUnlocks(enum Level levelId) {
    s32 availableCraftFlags;

    availableCraftFlags = CRAFT_FLAG(dDefaultCraftForLevel[levelId]);
    if (availableCraftFlags & 0xD) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_XWING) | CRAFT_FLAG(CRAFT_AWING) | CRAFT_FLAG(CRAFT_VWING);
    }
    if (ALL_CRAFT_UNLOCKED) {
        availableCraftFlags |= 0x7F;
    }
    if ((gGameSettings.cheatCodeFlags[0] & 4) || MELLINIUM_FALCON_UNLOCKED) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_FALCON);
    }
    if ((gGameSettings.cheatCodeFlags[0] & 8) || TIE_INTERCEPTOR_UNLOCKED) {
        availableCraftFlags |= CRAFT_FLAG(CRAFT_TIEINTER);
    }
    if (levelId == LEVEL_TALORAAN) {
        availableCraftFlags &= ~CRAFT_FLAG(CRAFT_VWING);
        availableCraftFlags &= ~CRAFT_FLAG(CRAFT_SNOWSPEEDER);
    }
    if (levelId == LEVEL_TRENCH_RUN) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_XWING);
    }
    if (levelId == LEVEL_KESSEL_RESCUE) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_XWING) | CRAFT_FLAG(CRAFT_YWING);
    }
    if ((levelId == LEVEL_CORELLIA) || (levelId == LEVEL_CONST_YARD) || (levelId == LEVEL_FEST) || (levelId == LEVEL_HOTH)) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_SNOWSPEEDER);
    }
    if (levelId == LEVEL_BEGGARS_CANYON) {
        availableCraftFlags &= CRAFT_FLAG(CRAFT_T16);
    }
    return availableCraftFlags;
}

void unlockLevelsAndCraftsBasedOnMedalsEarned(u8 *medalsPerLevel) {
    u8 levelId;
    u8 normalAllBronze;
    u8 unlockableAllBronze;
    u8 normalAllSilver;
    u8 unlockableAllSilver;
    u8 normalAllGold;
    u8 unlockableAllGold;
    u8 anyLevelsUnlocked;
    u8 medal;
    anyLevelsUnlocked = 0;
    normalAllBronze = 1;
    normalAllSilver = 1;
    normalAllGold   = 1;
    // Check the medals for all "normal" levels
    for (levelId = 0; levelId < LEVEL_BEGGARS_CANYON; levelId++) {
        medal = medalsPerLevel[levelId];
        if (medal < MEDAL_GOLD) {
            normalAllGold = 0;
        }
        if (medal < MEDAL_SILVER) {
            normalAllSilver = 0;
        }
        if (medal < MEDAL_BRONZE) {
            normalAllBronze = 0;
        }
    }
    if (normalAllBronze == 1) {
        if (!BEGGARS_CANYON_UNLOCKED) {
            anyLevelsUnlocked = 1;
        }
        GAME_SETTING_SET(0, GAME_SETTINGS_BEGGARS_CANYON);
    }
    if (normalAllSilver == 1) {
        if (!DEATH_STAR_UNLOCKED) {
            anyLevelsUnlocked = 1;
        }
        GAME_SETTING_SET(0, GAME_SETTINGS_DEATH_STAR);
    }
    if (normalAllGold == 1) {
        if (!HOTH_UNLOCKED) {
            anyLevelsUnlocked = 1;
        }
        GAME_SETTING_SET(0, GAME_SETTINGS_HOTH);
    }
    gMissionState.anyExtraLevelsUnlocked = anyLevelsUnlocked;
    unlockableAllBronze = 1;
    unlockableAllSilver = 1;
    unlockableAllGold   = 1;
    // Check the medals for all unlockable levels
    for (levelId = LEVEL_BEGGARS_CANYON; levelId < NUM_LEVELS; levelId++) {
        medal = medalsPerLevel[levelId];
        if (medal < MEDAL_GOLD) {
            unlockableAllGold = 0;
        }
        if (medal < MEDAL_SILVER) {
            unlockableAllSilver = 0;
        }
        if (medal < MEDAL_BRONZE) {
            unlockableAllBronze = 0;
        }
    }
    if (unlockableAllBronze == 1) {
        GAME_SETTING_SET(0, GAME_SETTINGS_MELLINIUM_FALCON);
    }
    if (unlockableAllSilver == 1) {
        GAME_SETTING_SET(0, GAME_SETTINGS_TIE_INTERCEPTOR);
    }
    if (unlockableAllGold == 1) {
        GAME_SETTING_SET(0, GAME_SETTINGS_ALL_CRAFT);
    }
}

f32 advanceFrameAndGetDeltaTime(void) {
    struct timeSnapshotFiller_arg0 timing;
    f32 remainder;
    f32 dt;

    timeSnapshotFiller(&timing);
    dt = timing.frameDeltaSec;
    gFrameCounter += 1;
    remainder = floatModulo(dt, timing.viPeriodSec);
    if (remainder > 0.0f) {
        if ((remainder / timing.viPeriodSec) < 0.5f) {
            dt -= remainder;
        } else {
            dt = (dt + timing.viPeriodSec) - remainder;
        }
    }
    if (dt <= 0.0f) {
        dt = 0.016666668f;
    }
    if (dt > 0.16666667f) {
        dt = 0.16666667f;
    }
    return dt;
}

s32 getLevelHardwiredDifficulty(u8 levelId UNUSED) {
    return 0;
}

u8 getSecondaryWeaponForLevelAndCraft(u8 levelId, u8 craftId, u8 settingsWord) {
    s32 secondaryWeaponType;

    secondaryWeaponType = SECONDARY_WEAPON_NONE;
    switch (craftId) {
    case CRAFT_XWING:
        secondaryWeaponType = SECONDARY_WEAPON_PROTON_TORPEDOS;
        break;
    case CRAFT_YWING:
        secondaryWeaponType = SECONDARY_WEAPON_BOMBS;
        break;
    case CRAFT_AWING:
        secondaryWeaponType = SECONDARY_WEAPON_MISSLES;
        break;
    case CRAFT_VWING:
        secondaryWeaponType = SECONDARY_WEAPON_CLUSTER_MISSILES;
        break;
    case CRAFT_SNOWSPEEDER:
        secondaryWeaponType = SECONDARY_WEAPON_TOW_CABLE;
        break;
    case CRAFT_TIEINTER:
    case CRAFT_T16:
        secondaryWeaponType = SECONDARY_WEAPON_NONE;
        break;
    case CRAFT_FALCON:
    case CRAFT_KOELSCH:
        secondaryWeaponType = SECONDARY_WEAPON_SEEKER_TORPEDOS;
        break;
    }
    if (levelId == LEVEL_KESSEL_RESCUE) {
        if (craftId == CRAFT_XWING) {
            secondaryWeaponType = SECONDARY_WEAPON_ION_CANNON;
        }
    }
    if ((secondaryWeaponType == SECONDARY_WEAPON_MISSLES) && GAME_SETTING_IS_SET(settingsWord, GAME_SETTINGS_SEEKER_MISSILES)) {
        secondaryWeaponType = SECONDARY_WEAPON_SEEKER_MISSILES;
    }
    if ((secondaryWeaponType == SECONDARY_WEAPON_PROTON_TORPEDOS) && GAME_SETTING_IS_SET(settingsWord, GAME_SETTINGS_SEEKER_TORPEDOS)) {
        secondaryWeaponType = SECONDARY_WEAPON_SEEKER_TORPEDOS;
    }
    if ((secondaryWeaponType == SECONDARY_WEAPON_CLUSTER_MISSILES) && GAME_SETTING_IS_SET(settingsWord, GAME_SETTINGS_SEEKER_CLUSTER_MISSILES)) {
        secondaryWeaponType = SECONDARY_WEAPON_SEEKER_CLUSTER_MISSILES;
    }
    return secondaryWeaponType;
}

s32 hasKasanMoorDefected(u8 levelId) {
    return levelId < LEVEL_JADEMOON ? 4 : 5;
}

u8 runHangarMenuFromOverlay(struct GameSettings *settings, u8 hangarArg0, s32 levelId) {
    u8 craftId;
    s32 result;

    hangarInitialize(craftId = hangarArg0, dDefaultCraftForLevel[levelId], getAvailablePlayerCraftFlagsConsiderUnlocks(levelId), levelId);
    do {
        result = runHangarSelectionFrame(levelId);
    } while (result == 0xFFFFFF);
    gracefulMenuShutdown();
    if (result != 0xFFFFFE) {
        rs64_milestone("hangar_launch");
        craftId = result;
        settings->vehicleId = craftId;
        return 1;
    }
    return 0;
}

u8 getLevelIntroCrawlId(u8 levelId) {
    switch (levelId) {
        case LEVEL_MOSEISLEY:
            return 0;
            break;
        case LEVEL_JADEMOON:
            return 1;
            break;
        case LEVEL_TALORAAN:
            return 2;
            break;
        case LEVEL_CALAMARI:
            return 3;
            break;
        default:
            return 0xFF;
            break;
    }
}

INCLUDE_ASM("asm/nonmatchings/menu_overlay/menu_init_and_unlocks", fake_func_800C6968);

INCLUDE_RODATA("asm/nonmatchings/menu_overlay/menu_init_and_unlocks", junk_800A76D4);
