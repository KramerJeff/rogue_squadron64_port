// Game settings and save data: boot-time loading of the save (runIdleFramesAndLoadSaveData), copying between
// gGameSettings / gMissionState and the saved body gSaveDataBody (struct SaveDataBody: settings, three pilot
// accounts, the Elite Rogues high-score table), unlock and cheat flags, and persisting the body through
// writeSaveRecord, inline or on the save service worker (gSaveServiceWorkerId, saveServiceWorker).
// Entry points: runIdleFramesAndLoadSaveData, applySaveSlotToMissionState, createAccountProfile,
// serializeSettingsToSaveAndPersist, persistSaveDataBody, highScoreBubbleSort, registerSaveService.
#include "common.h"
#include "PR/ultratypes.h"

struct account_data;
struct SaveDataBody;

extern struct account_data gAccountDataScratch;
u8 D_main_bss_8013A568[8];
char gUnlockString[0x40];
u8 gSaveReformatRequested;
u8 D_main_bss_8013A5B1;
u8 D_main_bss_8013A5B8[8];
extern struct SaveDataBody gSaveDataBody;
#include "main/main_heap.h"

#include "secondary_weapons.h"
#include "crafts.h"
#include "levels.h"
#include "game_settings.h"
#include "mission_state.h"
#include "medals.h"
#include "save.h"
#include "mission_stats.h"

#include "main/vi_mode_timing.h"
#include "main/string_utils.h"
#include "main/192E0.h"
#include "main/game_settings_save.h"
#include "main/fatal_error_halt.h"
#include "main/save_eeprom_pak.h"
#include "main/service_workers.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "main/cheat_codes_crc.h"
#include "main/controller_input.h"
#include "main/lookup_tables_asset_load.h"
#include "main/math_vec_trig.h"
#include "main/display_list_builder.h"
#include "main/asset_dma_manifest.h"
#include "main/controller_si_polling.h"
#include "main/text_files.h"
#include "main/musyx_synth.h"
#include "main/speech_playback.h"

struct account_data gAccountDataScratch;
struct SaveDataBody gSaveDataBody;

int sprintf(char *, const char *, ...);
struct account_data *loadAccountDataIntoStruct(u8);
void triggerSaveMessage(void);


s32 gSaveServiceWorkerId = -1;

/* Camera setup block passed to setupCameraMatrices while idling. */
struct IdleCameraArgs {
    struct SceneGraphNode *scene;
    struct SceneLight *lights;
    struct SubtitleNode *lateSubtitles;
    struct SubtitleNode *earlySubtitles;
    s32 width;
    s32 height;
    s32 centerX;
    s32 centerY;
    f32 fov;
    f32 nearPlane;
    f32 farPlane;
    Mat4x3 matrix;
}; // size 0x5C

u8 initSaveData(void *, s32 (*)(s32));
void rs_free(void *);
void resetGameSettingsAndMissionStats(void);
void resetSettingsClearSaveAndReload(void);
s32 loadSaveDataIfNotLoaded(void);

extern u8 gEndingCutsceneActive;
extern u8 gCinematicActive;
extern u8 gMenuOverlayActive;
extern u8 gCutsceneIsExtro;
extern s32 gDataManifestSlot;

void runIdleFramesAndLoadSaveData(void) {
    struct IdleCameraArgs camera;
    void *asset;
    u32 i;

    rs_memset(&camera, 0, sizeof(camera));
    camera.width = 0x140;
    camera.height = 0xE0;
    camera.centerX = 0xA0;
    camera.centerY = 0x70;
    camera.fov = 45.0f;
    camera.nearPlane = 0.5f;
    camera.farPlane = 10.0f;
    setMat34Identity(camera.matrix);
    setClearColor(0, 0, 0);
    i = 0;
    do {
        i++;
        copyPolledControllerPads();
        waitForPrevFrameDone();
        frameStartReset();
        setupCameraMatrices((struct CameraSetup *)&camera);
        drawFrameProfilerBars();
        submitGfxFrame();
        if (i == 1) {
            rs64_milestone("first_frame");
        }
    } while (i < 0x20);
    rs_memset(&gSaveDataBody, 0, 0xB0);
    resetGameSettingsAndMissionStats();
    gDataManifestSlot = loadDataBlockManifest("data");
    gSaveReformatRequested = 0;
    D_main_bss_8013A5B1 = 0;
    asset = load_asset("gamesave");
    if (!initSaveData(asset, handleSaveError)) {
        gGameSettings.saveFailed = 1;
    }
    rs_free(asset);
    rs64_milestone("save_loaded");
    /* The goto into the first branch reproduces the target's block layout. */
    if (gSaveReformatRequested == 1) {
    reset:
        resetSettingsClearSaveAndReload();
        gSaveReformatRequested = 0;
    } else if (!(u8)loadSaveDataIfNotLoaded() || (u8)isSaveMarkerMissing()) {
        goto reset;
    }
    i = 0;
    freeManifestSegmentAssets(gDataManifestSlot);
    gMenuOverlayActive = 0;
    gCinematicActive = 0;
    gCutsceneIsExtro = 0;
    gEndingCutsceneActive = 0;
    gMissionState.showLegalScreen = 1;
    gMissionState.pilotLoaded = 0;
    do {
        i++;
        copyPolledControllerPads();
        waitForPrevFrameDone();
        frameStartReset();
        setupCameraMatrices((struct CameraSetup *)&camera);
        drawFrameProfilerBars();
        submitGfxFrame();
    } while (i < 8);
    gGameSettings.noControllerAtBoot = !(u8)isControllerConnected(0);
    applyAccountUnlocksToSettings();
}

void applySaveSlotToMissionState(u8 accountIndex) {
    u8 medals[0x14];
    u8 i;
    u32 j;
    struct account_data *acct;
    struct MissionState *ms;

    for (i = 0; i < 1; i++) {
        gMissionState.numLives[i] = 3;
    }
    acct = &gSaveDataBody.accounts[accountIndex];
    j = 0;
    ms = &gMissionState;
    for (; j < 1; j++) {
        ((u8 *)ms)[1 + j] = acct->playerRank; /* playerRank */
        rs_strcpy((char *)&gGameSettings + 7 + j * 4, (char *)acct); /* name, 4 bytes with the terminator */
        gGameSettings.unlockAndSettingsFlags[j] =
            (gGameSettings.unlockAndSettingsFlags[j] & 0xFF8001FF) | (acct->unlockFlags & 0x7FFE00);
    }
    gMissionState.maxUnlockedLevel = acct->maxUnlockedLevel;
    gGameSettings.currentLevel = acct->maxUnlockedLevel;
    gMissionState.accountNumber = acct->accountNumber;
    gGameSettings.saveSlot = accountIndex;
    parseAccountDataBytes(acct, medals);
    zmemcpy(gMissionState.medalPerLevel, medals, 0x13);
    gMissionState.pilotLoaded = 1;
    if (gGameSettings.cheatCodeFlags[0] & 0x1000000) {
        gGameSettings.unlockAndSettingsFlags[0] |= 0x1FE00;
    }
    if (gSaveDataBody.lastAccountIndex != accountIndex) {
        gSaveDataBody.lastAccountIndex = accountIndex;
        persistSaveDataBody();
    }
}

void loadDefaultHighScores(void) {
    s8 i;

    for (i = 0; i < 10; i++) {
        gSaveDataBody.highscores[i].name[0] = defaultHighscoreNames[i][0];
        gSaveDataBody.highscores[i].name[1] = defaultHighscoreNames[i][1];
        gSaveDataBody.highscores[i].name[2] = defaultHighscoreNames[i][2];
        gSaveDataBody.highscores[i].medals.as_short = 9 - i;
        gSaveDataBody.highscores[i].current_level = 9 - i;
    }
}

// The placement of this array is EXTERMELY precise
// The short story is that, seemingly, the pointers of this array end up in the .text
// section of the output, even though small .data has (ostensibly) disabled via -G0
char *defaultHighscoreNames[0xA] = { "FLO", "HOL", "TOM", "JUE", "THG", "SIR", "MAR", "BST", "RFH", "CHR" };

void highScoreBubbleSort(u8 levelId) {
    u8 medalCounts[3];
    struct EliteRogueData swap;
    s32 existingRank;
    s32 j;
    s32 i;
    s32 medals;

    gGameSettings.eliteRogueRank = 0;
    medalCounts[2] = 0;
    medalCounts[1] = 0;
    medalCounts[0] = 0;
    for (i = 0; i < NUM_LEVELS; i++) {
        if (gMissionState.medalPerLevel[i] == MEDAL_NONE) continue;
        medalCounts[gMissionState.medalPerLevel[i] - 1]++;
    }
    medals = (medalCounts[0] | (medalCounts[1] << 5) | (medalCounts[2] << 10));

    existingRank = -1;
    for (i = 0; i < 10; i++) {
        if (gSaveDataBody.highscores[i].accountNumber == gMissionState.accountNumber) {
            existingRank = i;
            break;
        }
    }

    if (existingRank != -1) {
        setAccountHighscore(existingRank, medalCounts[0] | (medalCounts[1] << 5) | (medalCounts[2] << 10), levelId);
    } else {
        for (i = 0; i < 10; i++) {
            if (medals < getAccountHighscore(i)) continue;
            for (j = 8; j >= i; j--) {
                gSaveDataBody.highscores[j + 1] = gSaveDataBody.highscores[j];
            }
            setAccountHighscore(i, medalCounts[0] | (medalCounts[1] << 5) | (medalCounts[2] << 10), levelId);
            break;
        }
    }

    for (i = 0; i < 10; i++) {
        for (j = i + 1; j < 10; j++) {
            if (getAccountHighscore(i) < getAccountHighscore(j)) {
                swap = gSaveDataBody.highscores[i];
                gSaveDataBody.highscores[i] = gSaveDataBody.highscores[j];
                gSaveDataBody.highscores[j] = swap;
            }
        }
    }

    gGameSettings.eliteRogueRank = 0;
    for (i = 0; i < 10; i++) {
        if (gSaveDataBody.highscores[i].accountNumber == gMissionState.accountNumber) {
            gGameSettings.eliteRogueRank = i + 1;
            break;
        }
    }
}

void applyAccountUnlocksToSettings(void) {
    u32 i; /* u32 counter truncated with (u8) at each use: matching artifact */

    gGameSettings.unlockAndSettingsFlags[1] = gSaveDataBody.settingsFlags1;
    for (i = 0; (u8)i < 1; i++) {
        gGameSettings.unlockAndSettingsFlags[(u8)i] = (gGameSettings.unlockAndSettingsFlags[(u8)i] & ~0x8B) | (gSaveDataBody.controlOptionFlags & 0x8B);
    }
    gGameSettings.cheatCodeFlags[0] = 0;
    gGameSettings.cheatCodeFlags[1] = 0;
    gGameSettings.musicVolume = gSaveDataBody.musicVolume;
    gGameSettings.soundFxVolume = gSaveDataBody.soundFxVolume;
    gGameSettings.speechVolume = gSaveDataBody.speechVolume;
    gGameSettings.controllerSetting = gSaveDataBody.controllerSetting;
    gGameSettings.languageSelect = gSaveDataBody.unlockBits[5];
    i = 0;
    do {
        u8 idx = i;

        if ((gSaveDataBody.cheatCodeFlags[idx >> 5] & (1 << (i & 0x1F))) && isCheatCodeSaved(idx)) {
            gGameSettings.cheatCodeFlags[idx >> 5] = gGameSettings.cheatCodeFlags[idx >> 5] | (1 << (i & 0x1F));
        }
        i++;
    } while ((u8)i < 0x1D);
    if (gGameSettings.expansionPakPresent == 0) {
        gGameSettings.unlockAndSettingsFlags[1] &= ~1;
        if (gSaveDataBody.unlockBits[6] == 1) {
            serializeSettingsToSaveAndPersist();
        }
    } else {
        if (gSaveDataBody.unlockBits[6] == 0) {
            gGameSettings.unlockAndSettingsFlags[1] |= 1;
            serializeSettingsToSaveAndPersist();
        }
    }
}

void serializeSettingsToSaveAndPersist(void) {
    u8 buf[0x10];
    u32 i;

    gSaveDataBody.cheatCodeFlags[0] = 0;
    gSaveDataBody.cheatCodeFlags[1] = 0;
    gSaveDataBody.settingsFlags1 = gGameSettings.unlockAndSettingsFlags[1];
    gSaveDataBody.controlOptionFlags = gGameSettings.unlockAndSettingsFlags[0] & 0x8B;
    gSaveDataBody.musicVolume = gGameSettings.musicVolume;
    gSaveDataBody.soundFxVolume = gGameSettings.soundFxVolume;
    gSaveDataBody.speechVolume = gGameSettings.speechVolume;
    gSaveDataBody.controllerSetting = gGameSettings.controllerSetting;
    gSaveDataBody.unlockBits[5] = gGameSettings.languageSelect;
    i = 0;
    do {
        u8 idx = i;

        if ((gGameSettings.cheatCodeFlags[idx >> 5] & (1 << (i & 0x1F))) && isCheatCodeSaved(idx)) {
            gSaveDataBody.cheatCodeFlags[idx >> 5] |= 1 << (i & 0x1F);
        }
        i++;
    } while ((u8)i < 0x1D);
    gSaveDataBody.saveMarker = 0x3A;
    gSaveDataBody.unlockBits[6] = gGameSettings.expansionPakPresent;
    gSaveDataBody.nabooStarfighterCheatHash = gGameSettings.nabooStarfighterCheatHash;
    if (gSaveServiceWorkerId == -1) {
        if (!(u8)writeSaveRecord(1, 0, 0, buf, &gSaveDataBody, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
        if (!(u8)writeSaveRecord(1, 0, 1, buf, &gSaveDataBody, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
    } else {
        triggerSaveMessage();
    }
}

void setUnlockBitAndPersist(u8 idx) {
    u8 *byte;
    u8 buf[0x10];
    struct SaveDataBody *save = &gSaveDataBody;

    byte = &save->unlockBits[idx >> 3];
    if (!((*byte >> (idx & 7)) & 1)) {
        save->unlockBits[idx >> 3] |= 1 << (idx & 7);
        if (gSaveServiceWorkerId != -1) {
            unregisterServiceWorker(gSaveServiceWorkerId);
        }
        gSaveServiceWorkerId = -1;
        save->saveMarker = 0x3A;
        save->unlockBits[6] = gGameSettings.expansionPakPresent;
        save->nabooStarfighterCheatHash = gGameSettings.nabooStarfighterCheatHash;
        if (!(u8)writeSaveRecord(1, 0, 0, buf, save, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
        if (!(u8)writeSaveRecord(1, 0, 1, buf, save, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
    }
}


void applyVolumeSettingsToMixer(void) {
    struct GameSettings *gs = &gGameSettings;
    u8 music;
    u8 sfx;
    u8 speech;

    music = gs->musicVolume;
    sfx = gs->soundFxVolume;
    speech = gs->speechVolume;
    rs64_volumes(&music, &speech);
    gs->unlockAndSettingsFlags[1] &= ~2;
    gs->unlockAndSettingsFlags[1] &= ~4;
    gs->unlockAndSettingsFlags[1] &= ~8;
    if (music == 0) {
        gs->unlockAndSettingsFlags[1] |= 2;
    }
    if (sfx == 0) {
        gs->unlockAndSettingsFlags[1] |= 4;
    }
    if (speech == 0) {
        gs->unlockAndSettingsFlags[1] |= 8;
    }
    sndMasterVolume(music, 0, 1, 0);
    sndMasterVolume(sfx, 0, 0, 1);
    setSpeechVolume(speech);
    setMusyXMonoOutput(gs->unlockAndSettingsFlags[1] & 0x80);
}


void resetGameSettingsAndMissionStats(void) {
    u8 i;

    rs_memset(&gGameSettings, 0, 0x30);
    rs_memset(&gMissionState, 0, 0x28);
    rs_memset(&missionStats, 0, 0x10);
    gGameSettings.unlockAndSettingsFlags[1] = 0x10;
    gGameSettings.saveFailed = 0;
    for (i = 0; i < 1; i++) {
        gGameSettings.unlockAndSettingsFlags[i] = 0x19B;
    }
    gGameSettings.expansionPakPresent = (u32)getUsableRdramSize() > 0x400000;
    gGameSettings.unlockAndSettingsFlags[1] &= ~1;
    if (gGameSettings.expansionPakPresent) {
        gGameSettings.unlockAndSettingsFlags[1] |= 1;
    }
    gGameSettings.musicVolume   = 0x7F;
    gGameSettings.soundFxVolume = 0x7F;
    gGameSettings.speechVolume  = 0x7F;
    GAME_SETTING_UNSET(1, GAME_SETTINGS_MONO_STEREO);
    GAME_SETTING_UNSET(1, GAME_SETTINGS_MUTE_SFX);
    GAME_SETTING_UNSET(1, GAME_SETTINGS_MUTE_SPEECH);
    GAME_SETTING_SET(1, GAME_SETTINGS_DISABLE_SUBTITLES);
}

char *generateUnlockString(u8 levelId) {
    s32 flags;
    s32 isUpgradeLevel;
    char *head;

    isUpgradeLevel = 0;
    flags = gGameSettings.unlockAndSettingsFlags[0] & 0x7FFE00;
    flags &= ~gMissionState.activeUnlockFlags;
    if (levelId == 4 || levelId == 9) {
        isUpgradeLevel = 1;
    }
    head = getGameOrFrontText(isUpgradeLevel == 1 ? 0xD3 : 0xD2);
    if (flags & 0x200) {
        sprintf(gUnlockString, "%s %s%s", head, getGameOrFrontText(0x4B), getGameOrFrontText(0x4D));
    }
    if (flags & 0x400) {
        sprintf(gUnlockString, "%s %s%s", head, getGameOrFrontText(0x4B), getGameOrFrontText(0x50));
    }
    if (flags & 0x800) {
        sprintf(gUnlockString, "%s %s", head, getGameOrFrontText(0x51));
    }
    if (flags & 0x1000) {
        sprintf(gUnlockString, "%s %s%s", head, getGameOrFrontText(0x4B), getGameOrFrontText(0x53));
    }
    if (flags & 0x2000) {
        sprintf(gUnlockString, "%s %s", head, getGameOrFrontText(0x55));
    }
    if (flags & 0x4000) {
        sprintf(gUnlockString, "%s %s", head, getGameOrFrontText(0x56));
    }
    if (flags & 0x8000) {
        sprintf(gUnlockString, "%s %s%s", head, getGameOrFrontText(0x4B), getGameOrFrontText(0x52));
    }
    if (flags & 0x10000) {
        sprintf(gUnlockString, "%s %s%s", head, getGameOrFrontText(0x4B), getGameOrFrontText(0x4C));
    }
    if (flags == 0) {
        return NULL;
    }
    return gUnlockString;
}

s32 getActiveAccountsBitmask(void) {
    return gSaveDataBody.activeAccountsMask;
}

s32 getLastSelectedAccount(void) {
    return gSaveDataBody.lastAccountIndex;
}

void createAccountProfile(char *name, s32 id) {
    u32 i;
    struct MissionState *ms;

    initializeNumLives();
    i = 0;
    ms = &gMissionState;
    for (; i < 1; i++) {
        ((u8 *)ms)[1 + i] = 0; /* playerRank */
        rs_strcpy((char *)&gGameSettings + 7 + i * 4, name); /* name, 4 bytes with the terminator */
        gGameSettings.unlockAndSettingsFlags[i] &= 0xFF8001FF;
    }
    gMissionState.maxUnlockedLevel = 0;
    rs_memset(gMissionState.medalPerLevel, 0, 0x13);
    gGameSettings.currentLevel = 0;
    gGameSettings.saveSlot = id;
    gMissionState.pilotLoaded = 1;
    if (gGameSettings.cheatCodeFlags[0] & 0x1000000) {
        gGameSettings.unlockAndSettingsFlags[0] |= 0x1FE00;
    }
    gMissionState.accountNumber = findUnusedAccountId();
    loadAccountDataIntoStruct(id);
}

void initPlayerMissionStateFromSettings(void) {
    u32 i;
    u8 *state;

    for (i = 0; i < 1; i++) {
        state = (u8 *)&gMissionState + i;
        state[2] = gGameSettings.secondaryWeapon;
        state[3] = getSecondaryWeaponCount(gGameSettings.vehicleId, gGameSettings.secondaryWeapon);
    }
    gMissionState.completedObjectiveFlags = 0;
    gMissionState.hiddenObjectiveFlags = 0;
    gMissionState.numMissionObjectives = 0;
    rs_memset(&missionStats, 0, 0x10);
}

void initializeNumLives(void) {
    u8 i;

    for (i = 0; i < 1; i++) {
        gMissionState.numLives[i] = 3;
    }
}

struct account_data *loadAccountDataIntoStruct(u8 accountIndex) {
    struct account_data *acc = &gAccountDataScratch;

    rs_strcpy((char *)acc->name, (char *)gGameSettings.name);
    acc->playerRank = gMissionState.playerRank;
    acc->maxUnlockedLevel = gMissionState.maxUnlockedLevel;
    acc->unlockFlags = gGameSettings.unlockAndSettingsFlags[0] & 0x7FFE00;
    acc->accountNumber = gMissionState.accountNumber;
    packAccountProgressBits(acc, gMissionState.medalPerLevel);
    copyAccountRecordAndMarkActive(acc, accountIndex);
    return acc;
}

void parseAccountDataBytes(struct account_data *account, u8 *medals) {
    u8 i;

    for (i = 0; i < 0x13; i++) {
        medals[i] = (account->packedMedals[i >> 2] >> ((i & 3) * 2)) & 3;
    }
}

void packAccountProgressBits(struct account_data *account, u8 *medals) {
    u8 i;

    for (i = 0; i < 5; i++) {
        account->packedMedals[i] = 0;
    }
    for (i = 0; i < 0x13; i++) {
        account->packedMedals[i >> 2] |= (medals[i] & 3) << ((i & 3) * 2);
    }
}

struct EliteRogueData *getHighscoreTable(void) {
    return gSaveDataBody.highscores;
}

u8 findUnusedAccountId(void) {
    u8 id;
    u8 found;
    u8 i;

    for (id = 1; id < 0xFF; id++) {
        found = 0;
        for (i = 0; i < 10; i++) {
            if (gSaveDataBody.highscores[i].accountNumber == id) {
                found = 1;
                break;
            }
        }
        if (found == 0) break;
    }
    return id;
}

void resetGameSettingsAndMissionStats(void);

void resetSettingsClearSaveAndReload(void) {
    resetGameSettingsAndMissionStats();
    rs_memset(&gSaveDataBody, 0, 0xB0);
    loadDefaultHighScores();
    persistSaveDataBody();
    serializeSettingsToSaveAndPersist();
}


void initIdleDemoTimersAndSave(void) {
    u8 i;

    for (i = 0; i < 1; i++) {
        gGameSettings.unlockAndSettingsFlags[i] = 0x19B;
    }
    gGameSettings.expansionPakPresent = (u32)getUsableRdramSize() > 0x400000;
    gGameSettings.unlockAndSettingsFlags[1] &= ~1;
    if (gGameSettings.expansionPakPresent) {
        gGameSettings.unlockAndSettingsFlags[1] |= 1;
    }
}

void resetMixerVolumesAndFlags(void) {
    gGameSettings.musicVolume   = 0x7F;
    gGameSettings.soundFxVolume = 0x7F;
    gGameSettings.speechVolume  = 0x7F;
    GAME_SETTING_UNSET(1, GAME_SETTINGS_MONO_STEREO);
    GAME_SETTING_UNSET(1, GAME_SETTINGS_MUTE_SFX);
    GAME_SETTING_UNSET(1, GAME_SETTINGS_MUTE_SPEECH);
    GAME_SETTING_SET(1, GAME_SETTINGS_DISABLE_SUBTITLES);
}

s32 isUnlockBitSet(u8 bit) {
    u16 value;
    value = bit;
    value = gSaveDataBody.unlockBits[bit / 8] >> (value % 8);
    return value & 1;
}

void gatherActiveUnlockFlags(void) {
    gMissionState.activeUnlockFlags = gGameSettings.unlockAndSettingsFlags[0] & ~0xFF8001FF;
}

void syncMissionUnlockBitsToSettings(void) {
    u32 bitmask = ~0xFF8001FF;
    gGameSettings.unlockAndSettingsFlags[0] = (gGameSettings.unlockAndSettingsFlags[0] & bitmask & gMissionState.activeUnlockFlags) | (gGameSettings.unlockAndSettingsFlags[0] & ~bitmask);
}

void unlockMissleUpgradeOnLevelCompletion(u8 levelId) {
    if (levelId == LEVEL_GERRARDV) {
        gGameSettings.unlockAndSettingsFlags[0] |= GAME_SETTING_MASK(GAME_SETTINGS_ADVANCED_TORPEDOS);
    }
    if (levelId == LEVEL_KESSEL_PRISON) {
        gGameSettings.unlockAndSettingsFlags[0] |= GAME_SETTING_MASK(GAME_SETTINGS_ADVANCED_MISSILES);
    }
}

struct account_data *getAccountDataPtr(u8 accountIndex) {
    struct account_data *account;

    account = &gSaveDataBody.accounts[accountIndex];
    if (account->maxUnlockedLevel >= 0x11) {
        account->maxUnlockedLevel = 0x10;
    }
    return account;
}

void copyAccountRecordAndMarkActive(struct account_data *account, u8 accountIndex) {
    struct account_data *slot;

    if (account->maxUnlockedLevel >= 0x11) {
        account->maxUnlockedLevel = 0x10;
    }
    slot = &gSaveDataBody.accounts[accountIndex];
    if (account != slot) {
        zmemcpy(slot, account, sizeof(struct account_data));
    }
    gSaveDataBody.lastAccountIndex = accountIndex;
    gSaveDataBody.activeAccountsMask |= (1 << accountIndex);
    persistSaveDataBody();
}

void clearAccountRecordAndMarkInactive(u8 accountIndex) {
    rs_memset(&gSaveDataBody.accounts[accountIndex], 0, sizeof(struct account_data));
    gSaveDataBody.activeAccountsMask &= ~(1 << accountIndex);
    persistSaveDataBody();
}

void saveServiceWorker(OSId *);

void registerSaveService(u8 threadPriority) {
    gSaveServiceWorkerId = registerServiceWorker(4, 0x800, threadPriority, saveServiceWorker);
    startServiceWorker(gSaveServiceWorkerId);
    D_main_bss_8013A5B1 = 0;
}

void stopSaveServiceWorker(void) {
    if (gSaveServiceWorkerId != -1) {
        unregisterServiceWorker(gSaveServiceWorkerId);
    }
    gSaveServiceWorkerId = -1;
}

s32 isViModeTypePal(void) {
    return getViModeType() == 1;
}

void cycleIdleDemoId(void) {
    gGameSettings.demoId = (gGameSettings.demoId + 1) % 6;
    if (gGameSettings.demoId == 5) {
        if (gGameSettings.demoCycleCount < 4) {
            gGameSettings.demoCycleCount += 1;
            gGameSettings.demoId = 0;
        } else {
            gGameSettings.demoCycleCount = 0;
        }
    }
}

/* The save layer's error callback (initSaveData): 1 = retry, 2 = repair or format, 0 = give up. Code 8 (EEPROM
   header mismatch) asks for a fresh image and sets gSaveReformatRequested. */
s32 handleSaveError(s32 errorCode) {
    switch (errorCode) {
        case 6:
            return 1;
        case 8:
            gSaveReformatRequested = 1;
            return 2;
        case 9:
            return 1;
        default:
            return 0;
    }
}


s32 loadSaveDataIfNotLoaded(void) {
    struct GameSettings *gs = &gGameSettings;
    u8 result;

    if (*(u8 *)&gs->saveFailed != 0) {
        return 0;
    }
    result = readSaveRecord(1, 0, 0, &gSaveDataBody, 0xB0);
    if (result != 0) {
        result = readSaveRecord(1, 0, 1, &gSaveDataBody, 0xB0);
    }
    gs->nabooStarfighterCheatHash = gSaveDataBody.nabooStarfighterCheatHash;
    return result == 0;
}

void persistSaveDataBody(void) {
    u8 buf[0x10];

    gSaveDataBody.saveMarker = 0x3A;
    gSaveDataBody.unlockBits[6] = gGameSettings.expansionPakPresent;
    gSaveDataBody.nabooStarfighterCheatHash = gGameSettings.nabooStarfighterCheatHash;
    if (gSaveServiceWorkerId == -1) {
        if (!(u8)writeSaveRecord(1, 0, 0, buf, &gSaveDataBody, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
        if (!(u8)writeSaveRecord(1, 0, 1, buf, &gSaveDataBody, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
    } else {
        triggerSaveMessage();
    }
}

void triggerSaveMessage(void) {
    struct ServiceMessage *msg = rs_malloc(sizeof(*msg), 0);

    rs_memset(msg, 0, sizeof(*msg));
    sendServiceMessage(gMainLoopWorkerId, gSaveServiceWorkerId, msg, 0);
}

void *recvServiceMessage(s32);
void saveServiceWorker(OSId *workerId) {
    u8 buf[0x10];
    void *msg;

    rs_memset(buf, 0, 0x10);
    while (1) {
        msg = recvServiceMessage(*workerId);
        if (!(u8)writeSaveRecord(1, 0, 0, buf, &gSaveDataBody, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
        if (!(u8)writeSaveRecord(1, 0, 1, buf, &gSaveDataBody, 0xB0)) {
            gGameSettings.saveFailed = 1;
        }
        rs_free(msg);
    }
}

s32 isSaveMarkerMissing(void) {
    return gSaveDataBody.saveMarker != 0x3A;
}

void setAccountHighscore(u8 rank, u16 medals, u8 levelId) {
    gSaveDataBody.highscores[rank].name[0] = gGameSettings.name[0];
    gSaveDataBody.highscores[rank].name[1] = gGameSettings.name[1];
    gSaveDataBody.highscores[rank].name[2] = gGameSettings.name[2];
    gSaveDataBody.highscores[rank].current_level = levelId;
    gSaveDataBody.highscores[rank].medals.as_short = medals;
    gSaveDataBody.highscores[rank].accountNumber = gMissionState.accountNumber;
}

s32 getAccountHighscore(u8 rank) {
    s32 medals;

    medals = gSaveDataBody.highscores[rank].medals.as_short;
    medals = ((medals & 0x1F) + 2*((medals >> 5) & 0x1F) + 4*((medals >> 10) & 0x1F)) * 2;
    if (gSaveDataBody.highscores[rank].accountNumber == gMissionState.accountNumber) {
        medals += 1;
    }
    return medals;
}

s32 getSecondaryWeaponCount(u8 craftId, u8 weaponId) {
    s32 count;

    count = 0;
    switch (craftId) {
    case CRAFT_XWING:
        count = 6;
        if (weaponId == SECONDARY_WEAPON_ION_CANNON) {
            count = 0xFF;
        }
        break;
    case CRAFT_YWING:
        count = 0x14;
        break;
    case CRAFT_VWING:
    case CRAFT_SNOWSPEEDER:
        count = 6;
        break;
    case CRAFT_FALCON:
        count = 0xF;
        break;
    case CRAFT_AWING:
    case CRAFT_TIEINTER:
        count = 8;
        break;
    case CRAFT_T16:
        count = 0xFF;
        break;
    case CRAFT_KOELSCH:
        count = 0xA;
        break;
    }
    return count;
}

INCLUDE_ASM("asm/nonmatchings/main/game_settings_save", fake_func_8006F4AC);

// DO NOT DELTE ME, I'M REQUIRED FOR MATCHING
u32 data_junk = 0x03A0F021;
