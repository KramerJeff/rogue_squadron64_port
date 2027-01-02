// The game's outer loop (mainGameLoop, the main-loop service worker): title and menus in the menu overlay,
// cinematics in the cinematic overlay, and each mission in the mission overlay (applyVideoConfig, initMission,
// runMissionLoop, endMissionCleanup). After a mission it switches on gMissionState.missionResult:
// 0 quit from the pause menu, 1 complete, 2 failed, 3 game over, 4/5 demo ended.
#include "common.h"

#include "PR/os.h"
#include "PR/ultratypes.h"
#include "mission_state.h"

struct MissionState gMissionState;
u8 gEndingCutsceneActive;
u8 gCinematicActive;
u8 gMenuOverlayActive;

#include "game_settings.h"

struct GameSettings gGameSettings;

#include "levels.h"

enum Level gCurrentLevel;

#include "mission_stats.h"

struct mission_stats missionStats;
OSContPad gPolledControllerPads[4];
u8 gCutsceneIsExtro;
u16 gTerrainRenderNpcSlot;
f32 gMissionElapsedTime;

#include "common_variables.h"

#include "main/main_game_loop.h"

#include "game_config.h"

#include "cinematic_overlay/cutscene_player.h"
#include "main/overlay_loading.h"
#include "main/controller_si_polling.h"
#include "main/random_numbers.h"
#include "main/asset_dma_manifest.h"
#include "main/render_mode_profiler.h"
#include "main/font_and_player_anim.h"
#include "main/level_config.h"
#include "main/game_settings_save.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/grid_layer.h"
#include "main/dat_file_loading.h"
#include "menu_overlay/menu_init_and_unlocks.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/mission_flow.h"
#include "main/boot_threads.h"
#include "main/cheat_codes_crc.h"
#include "cheat_codes.h"

// Interim BSS externs
extern u8 gMissionFirstAttempt;

static void rs64BootMission(struct game_config_0x10 *videoMode) {
    struct MissionState *ms = &gMissionState;
    s32 level = rs64_mission_level();
    s32 i;
    u8 saveable;
    u8 result;
    s32 armed;

    if (level >= 0) {
        gGameSettings.unlockAndSettingsFlags[1] &= ~(0x20 | 0x200 | 0x400);
        gGameSettings.cheatCodeFlags[0] &= ~0x20;
        gGameSettings.eliteRogueRank = 0;
        ms->showLegalScreen = 0;
        ms->unk22 = 0;
        ms->unk23 = 0;
    }
    if (rs64_cheat_count() > 0) {
        gDataManifestSlot = loadDataBlockManifest("data");
        for (i = 0; i < rs64_cheat_count(); i++) {
            armed = CHEAT_IS_ACTIVE(gGameSettings.cheatCodeFlags[0], CHEAT_BIT_HALIFAX);
            result = applyCheatCodeFromInput((char *)rs64_cheat_code(i), 0, &saveable);
            rs64_cheat_note(rs64_cheat_code(i), result != 0 || armed ||
                                                    CHEAT_IS_ACTIVE(gGameSettings.cheatCodeFlags[0], CHEAT_BIT_HALIFAX));
        }
        freeManifestSegmentAssets(gDataManifestSlot);
        rs64_naboo_key_note(gGameSettings.nabooStarfighterCheatHash);
    }
    if (level < 0) {
        return;
    }
    gMissionFirstAttempt = 1;
    initializeNumLives();
    gGameSettings.currentLevel = level;
    gGameSettings.vehicleId = rs64_mission_craft(level < NUM_LEVELS ? dDefaultCraftForLevel[level] : 0);
    if (!rs64_mission_craft_ready(gGameSettings.vehicleId, gGameSettings.nabooStarfighterCheatHash)) {
        rs64_exit(1);
    }
    gGameSettings.secondaryWeapon = getSecondaryWeaponForLevelAndCraft(level, gGameSettings.vehicleId, 0);
    if (rs64_cutscene()) {
        loadOverlay(2);
        cinematicLoopBody(level, 0, 0);
    }
    loadOverlay(0);
    saveSettingsForDemoMission();
    applyLevelScreenAndCameraSettings();
    applyVideoConfig(videoMode, &gBootConfig.memoryConfig, &gBootConfig.soundConfig);
    gDataManifestSlot = loadDataBlockManifest("data");
    rs64_mission_note(level, gGameSettings.vehicleId);
    initMission();
    runMissionLoop();
    rs64_mission_result_note(ms->missionResult);
    rs64_milestone("mission_end");
    endMissionCleanup();
    freeManifestSegmentAssets(gDataManifestSlot);
    ms->pilotLoaded = 0;
    ms->missionResult = 0;
    gGameSettings.currentLevel = 0;
}

static void rs64BootScreen(void) {
    const Rs64Screen *screen = rs64_screen_boot();
    struct GameSettings *gs = &gGameSettings;

    if (screen == NULL) {
        return;
    }
    gs->unlockAndSettingsFlags[1] &= ~(0x20 | 0x200 | 0x400);
    gMissionState.showLegalScreen = 0;
    gs->currentLevel = screen->level;
    gs->vehicleId = screen->level < NUM_LEVELS ? dDefaultCraftForLevel[screen->level] : 0;
    if (screen->cutscene) {
        loadOverlay(2);
        cinematicLoopBody(screen->level, screen->type, 0);
    } else {
        loadOverlay(1);
        menuOverlayInit(gs, screen->screen, 0);
    }
    rs64_screen_end();
}

void mainGameLoop(s32 *self) {
    u8 i;
    u8 prevMaxUnlockedLevel;
    u32 menuArg;
    s32 menuMode;
    u32 settingsFlags;
    struct game_config_0x10 *videoMode;
    struct GameSettings *gs;
    struct MissionState *ms;
    s32 m20;
    s32 m800;

    rs64_milestone("main_loop");
    gMainLoopWorkerId = *self;
    setProfilerBarsEnabled(0);
    bindControllerPadBuffer(1, gPolledControllerPads);
    initFonts();
    setRngSeed(1);
    loadOverlay(1);
    runIdleFramesAndLoadSaveData();
    gHighResTextureVariant = gHudHighResVariant = gGameSettings.unlockAndSettingsFlags[1] % 2;
    rs64BootMission(&gBootConfig.videoMode);
    rs64BootScreen();
    for (;;) {
        ms = &gMissionState;
        gs = &gGameSettings;
        videoMode = &gBootConfig.videoMode;
        m20 = ~0x20;
        gs->unlockAndSettingsFlags[1] &= m20;
        gs->unlockAndSettingsFlags[1] &= ~0x200;
        gs->unlockAndSettingsFlags[1] &= ~0x400;
        gs->cheatCodeFlags[0] &= m20;
        loadOverlay(1);
        if (ms->showLegalScreen != 0) {
            menuOverlayInit(gs, 9, 0);
            if ((u8)isViModeTypePal() != 0 && (u8)isUnlockBitSet(5) == 0) {
                loadOverlay(1);
                menuOverlayInit(gs, 2, 0xB);
                setUnlockBitAndPersist(5);
            }
        }
        if (ms->pilotLoaded == 0 && ms->missionResult != 5 && ms->missionResult != 3) {
            loadOverlay(2);
            cinematicLoopBody(0x13, 2, 0);
        }
    menuLoop:
        menuArg = (ms->unk22 != 0) * 4;
        loadOverlay(1);
        menuMode = 1;
        if (ms->pilotLoaded != menuMode) {
            menuMode = 2;
        }
        menuOverlayInit(gs, menuMode, menuArg);
        settingsFlags = gs->unlockAndSettingsFlags[1];
        gHighResTextureVariant = gHudHighResVariant = settingsFlags & 1;
        if (settingsFlags & 0x400) {
            gs->unlockAndSettingsFlags[1] = settingsFlags & ~0x800;
            loadOverlay(2);
            for (i = 0; i < 0x10; i++) {
                gs->vehicleId = dDefaultCraftForLevel[i];
                cinematicLoopBody(i, 0, 0);
                if (gs->unlockAndSettingsFlags[1] & 0x800) {
                    break;
                }
                gs->vehicleId = dDefaultCraftForLevel[i];
                cinematicLoopBody(i, 1, 0);
                if (gs->unlockAndSettingsFlags[1] & 0x800) {
                    break;
                }
            }
            gGameSettings.currentLevel = 0;
            ms->pilotLoaded = 0;
            gs->unlockAndSettingsFlags[1] &= ~0x800;
            gs->unlockAndSettingsFlags[1] &= ~0x400;
            goto menuLoop;
        }
        goto checkCheat;
    case0Continue:
        loadOverlay(1);
        menuOverlayInit(&gGameSettings, 3, 2);
        continue;
    idleCycle:
        m800 = ~0x800;
        gs->unlockAndSettingsFlags[1] = settingsFlags & m800 & m20;
        ms->pilotLoaded = 0;
        cycleIdleDemoId();
        goto menuLoop;
    checkCheat:
        if (gs->cheatCodeFlags[0] & 0x2000000) {
            gs->cheatCodeFlags[0] &= ~0x2000000;
            loadOverlay(0);
            gs->vehicleId = 0;
            gGameSettings.currentLevel = 0x14;
            gs->difficulty = 0;
            {
                s32 one = 1;
                gMissionState.numLives[0] = one;
            }
            applyLevelScreenAndCameraSettings();
            applyVideoConfig(videoMode, &gBootConfig.memoryConfig, &gBootConfig.soundConfig);
            gDataManifestSlot = loadDataBlockManifest("data");
            initMission();
            runMissionLoop();
            rs64_mission_result_note(ms->missionResult);
            rs64_milestone("mission_end");
            endMissionCleanup();
            freeManifestSegmentAssets(gDataManifestSlot);
            ms->pilotLoaded = 0;
            gGameSettings.currentLevel = 0;
            goto menuLoop;
        }
        gMissionFirstAttempt = 1;
        for (;;) {
            if (!(gs->unlockAndSettingsFlags[1] & 0x100)) {
                loadOverlay(2);
                cinematicLoopBody(gGameSettings.currentLevel, 0, 0);
                settingsFlags = gs->unlockAndSettingsFlags[1];
                if ((settingsFlags & 0x820) == 0x820) {
                    goto idleCycle;
                }
            }
            loadOverlay(0);
            saveSettingsForDemoMission();
            applyLevelScreenAndCameraSettings();
            applyVideoConfig(videoMode, &gBootConfig.memoryConfig, &gBootConfig.soundConfig);
            gDataManifestSlot = loadDataBlockManifest("data");
            initMission();
            runMissionLoop();
            rs64_mission_result_note(ms->missionResult);
            rs64_milestone("mission_end");
            endMissionCleanup();
            freeManifestSegmentAssets(gDataManifestSlot);
            if (ms->missionResult != 4 && ms->missionResult != 5 && ms->missionResult != 1) {
                syncMissionUnlockBitsToSettings();
            }
            // the mission result: 1 complete, 2 failed (retry), 0 quit, 3 game over, 4/5 demo ended
            switch (ms->missionResult) {
            case 1:
                loadOverlay(2);
                cinematicLoopBody(gGameSettings.currentLevel, 1, 0);
                prevMaxUnlockedLevel = ms->maxUnlockedLevel;
                initializeNumLives();
                {
                    s32 n = gGameSettings.currentLevel + 1;
                    s32 lv = ms->maxUnlockedLevel;
                    if (lv < n) {
                        lv = n;
                    }
                    ms->maxUnlockedLevel = lv;
                }
                loadOverlay(1);
                menuOverlayInit(gs, 3, 0);
                if (gGameSettings.currentLevel < 0x10) {
                    if ((gGameSettings.currentLevel == 0xF && prevMaxUnlockedLevel < 0x10) || ms->anyExtraLevelsUnlocked != 0) {
                        loadOverlay(2);
                        {
                            // Integer address arithmetic, needed to match: medals = gMissionState.medalPerLevel.
                            // Two consecutive sets keep loop.c from folding the address into a0 (it does
                            // that to a single-set, single-use pseudo), so it is hoisted after the jump table.
                            u8 *medals = (u8 *)&gMissionState;
                            medals += 0xC;
                            playEndingCutscene(medals, 0);
                        }
                        loadOverlay(1);
                        menuOverlayInit(&gGameSettings, 8, 0);
                        ms->unk22 = 1;
                        ms->pilotLoaded = 0;
                        ms->missionResult = 3;
                    } else {
                        gGameSettings.currentLevel = gGameSettings.currentLevel + 1;
                    }
                }
                goto nextOuter;
            case 2:
                gMissionFirstAttempt = 0;
                if ((s8)--gMissionState.numLives[0] > 0) {
                    loadOverlay(1);
                    menuOverlayInit(&gGameSettings, 3, 1);
                    continue;
                }
                goto case3;
            case 0:
                if ((s8)--gMissionState.numLives[0] > 0) {
                    goto case0Continue;
                }
            case 3:
            case3:
                ms->pilotLoaded = 0;
                ms->missionResult = 3;
                loadOverlay(1);
                menuOverlayInit(&gGameSettings, 3, 3);
                ms->unk22 = 1;
                goto nextOuter;
            case 4:
            case 5:
                restoreSettingsAfterDemo();
                ms->pilotLoaded = 0;
                cycleIdleDemoId();
                goto nextOuter;
            }
        }
    nextOuter:;
    }
}

INCLUDE_ASM("asm/nonmatchings/main/main_game_loop", fake_func_8003E55C);
