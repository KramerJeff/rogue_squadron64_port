// Controller input and demo playback. Each frame
// updateControllerInputs normalises the polled sticks into gStickNormalized, drops press-only buttons that were
// already down last frame (gPressOnlyButtonMask, gPrevControllerPads) and accumulates gButtonHoldTime per button.
// initControllerBindings and loadControllerBindingPreset copy a controllerSettingPresets entry into
// gControllerBindings. Demos: loadDemoPlayback loads demo/<level>_DEM into demoInputs and forces the demo settings,
// applyDemoInputToPad feeds the recording to pad 0, restoreSettingsAfterDemo puts the saved settings back.
#include "common.h"

#include "controller_settings.h"
#include "demo.h"
#include "game_settings.h"
#include "mission_state.h"
#include "player.h"

#include "main/data_9E9D0.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "hmp.h"
#include "common_types.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "main/random_numbers.h"
#include "main/lookup_tables_asset_load.h"
#include "main/game_settings_save.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/mission_flow.h"

union ControllerSettings *controllerSettingPresets[CONTROLLER_SETTING_NUM] = {
    &LukesControllerSettings,
    &WedgesControllerSettings,
    &JansonsControllerSettings,
    &HobbiesControllerSettings,
};
s32 demoStep = 0;
char *demoFileNames[] = {
    "c1_l1",
    "c2_l1",
    "c2_l3",
    "c3_l1",
    "c3_l2",
    "c5_l2",
};
// DO NOT DELETE ME I AM REQUIRED FOR MATCHING
u32 data_0BF800_pad = 0xC7C0007C;

struct demoInput *demoInputs;
u32 gDemoSavedSettingsFlags0;
u32 gDemoSavedSettingsFlags1;
u8  gDemoSavedControllerSetting;
u8  gDemoSavedVolumes[0x128]; // why is it so big???
f32 gStickNormalized[4][2];
f32 gControllerCountdowns[4][2];
union ControllerSettings gControllerBindings[4];
f32 gButtonHoldTime[4][0x10];
u16 gPressOnlyButtonMask[4];
OSContPad gPrevControllerPads[4];

void applyDemoPlaybackSettings(void) {
    gDemoSavedSettingsFlags0 = gGameSettings.unlockAndSettingsFlags[0];
    gGameSettings.unlockAndSettingsFlags[0] = GAME_SETTING_MASK(GAME_SETTINGS_BIT_8)
        | GAME_SETTING_MASK(GAME_SETTINGS_COCKPIT)
        | GAME_SETTING_MASK(GAME_SETTINGS_HUD)
        | GAME_SETTING_MASK(GAME_SETTINGS_AUTO_ROLL)
        | GAME_SETTING_MASK(GAME_SETTINGS_AUTO_LEVEL);
    gDemoSavedVolumes[0] = gGameSettings.musicVolume;
    gDemoSavedVolumes[1] = gGameSettings.soundFxVolume;
    gDemoSavedVolumes[2] = gGameSettings.speechVolume;
    if ((gDemoSavedSettingsFlags0 & GAME_SETTING_MASK(GAME_SETTINGS_BIT_24)) != 0) {
        gGameSettings.unlockAndSettingsFlags[0] = GAME_SETTING_MASK(GAME_SETTINGS_BIT_24)
            | GAME_SETTING_MASK(GAME_SETTINGS_BIT_8)
            | GAME_SETTING_MASK(GAME_SETTINGS_COCKPIT)
            | GAME_SETTING_MASK(GAME_SETTINGS_HUD)
            | GAME_SETTING_MASK(GAME_SETTINGS_AUTO_ROLL)
            | GAME_SETTING_MASK(GAME_SETTINGS_AUTO_LEVEL);
    }
    gGameSettings.unlockAndSettingsFlags[1] = GAME_SETTING_MASK(GAME_SETTINGS_DISABLE_SUBTITLES);
    if (gGameSettings.expansionPakPresent != 0) {
        gGameSettings.unlockAndSettingsFlags[1] = GAME_SETTING_MASK(GAME_SETTINGS_DISABLE_SUBTITLES)
            | GAME_SETTING_MASK(GAME_SETTINGS_HIGH_RESOLUTION);
    }
    gGameSettings.musicVolume = 0x7F;
    gGameSettings.soundFxVolume = 0x7F;
    gGameSettings.speechVolume = 0x7F;
    applyVolumeSettingsToMixer();
    setRngSeed(1);
    demoStep = 0;
    gPolledControllerPads[0].stick_x = 0;
    gPolledControllerPads[0].stick_y = 0;
    gPolledControllerPads[0].button = 0;
    demoInputs->stick_x = 0;
    demoInputs->stick_y = 0;
    demoInputs->button = 0;
    demoInputs->timestep = 1.0f/30.0f;
}

void applyDemoInputToPad(s32 controllerId, struct demoInput *demoInput) {
    if ((demoStep == 0x348) || ((gPolledControllerPads[controllerId].button != 0) && (gPolledControllerPads[controllerId].errno == 1))) {
        gMissionEventRequests |= 1;
        if (gPolledControllerPads[controllerId].button != 0) {
            gMissionState.missionResult = 5;
        } else {
            gMissionState.missionResult = 4;
        }
    }
    if (demoStep < 0x384) {
        gPolledControllerPads[controllerId].stick_x = demoInput[demoStep].stick_x;
        gPolledControllerPads[controllerId].stick_y = demoInput[demoStep].stick_y;
        gPolledControllerPads[controllerId].button  = demoInput[demoStep].button;
        demoStep += 1;
    } else {
        gPolledControllerPads[controllerId].stick_x = 0;
        gPolledControllerPads[controllerId].stick_y = 0;
        gPolledControllerPads[controllerId].button  = 0;
    }
    gPolledControllerPads[controllerId].errno = 1;
}

void clearControllerInputState(s32 controller) {
    s32 bit;

    gPolledControllerPads[controller].stick_x = 0;
    gPolledControllerPads[controller].stick_y = 0;
    gPolledControllerPads[controller].button = 0;
    gPrevControllerPads[controller].button = gPressOnlyButtonMask[controller];
    gPrevControllerPads[controller].stick_x = 0;
    gPrevControllerPads[controller].stick_y = 0;
    for (bit = 0; bit < 0x10; bit++) {
        gButtonHoldTime[controller][bit] = 0.0f;
    }
    gControllerCountdowns[controller][0] = 0.0f;
    gControllerCountdowns[controller][1] = 0.0f;
}

void initControllerBindings(void) {
    u32 preset;
    s32 i;
    s32 controller;
    u16 *presetBindings;

    if (gGameSettings.unlockAndSettingsFlags[1] & 0x60) {
        gDemoSavedControllerSetting = gGameSettings.controllerSetting;
        gGameSettings.controllerSetting = 0;
    }
    for (controller = 0; controller < 4; controller++) {
        preset = gGameSettings.controllerSetting;
        gPressOnlyButtonMask[controller] = 0;
        clearControllerInputState(controller);
        presetBindings = controllerSettingPresets[preset]->asArray;
        for (i = 0; i < CONTROLLER_INPUT_NUM; i++) {
            gControllerBindings[controller].asArray[i] = presetBindings[i];
        }
    }
    for (controller = 0; controller < 1; controller++) {
        gPlayers[controller].inner.unk294 = 0;
        gPlayers[controller].inner.unk298 = 0x1D;
    }
}

// The funny placement of this is likely an indicator that either the wrong compiler is being used
// or that string interning order is sensitive to things like function names
void rs64_demo_swap(void *inputs, u32 count);
s32 get_asset_size_extra(s32, char *);

const char demo_format[] = "demo/%s_DEM";

#include "fp_asm_helpers.h"

// https://decomp.me/scratch/6pt2m
void updateControllerInputs(f32 dt) {
    s32 bit;
    s32 controller;
    u16 buttons;

    if ((gGameSettings.noControllerAtBoot != 0) || (gMissionMode == 7)) {
        gPolledControllerPads[0].stick_x = 0;
        gPolledControllerPads[0].stick_y = 0;
        gPolledControllerPads[0].button = 0;
    }

    if (gGameSettings.unlockAndSettingsFlags[1] & 0x20) {
        applyDemoInputToPad(0, demoInputs);
    }

    for (controller = 0; controller < 4; controller++) {
        if (gPolledControllerPads[controller].errno == CONT_ERR_NO_CONTROLLER) {
            buttons = gPolledControllerPads[controller].button;
            gPolledControllerPads[controller].button &= ~(gPrevControllerPads[controller].button & gPressOnlyButtonMask[controller]);
            gPrevControllerPads[controller].button  = buttons;
            gPrevControllerPads[controller].stick_x = gPolledControllerPads[controller].stick_x;
            gPrevControllerPads[controller].stick_y = gPolledControllerPads[controller].stick_y;

            gStickNormalized[controller][0] = gPolledControllerPads[controller].stick_x / 75.0f;
            if (gStickNormalized[controller][0] > 1.0f) {
                gStickNormalized[controller][0] = 1.0f;
            }
            if (gStickNormalized[controller][0] < -1.0f) {
                gStickNormalized[controller][0] = -1.0f;
            }
            if (fabsfAsm(gStickNormalized[controller][0]) < 0.015f) {
                gStickNormalized[controller][0] = 0.0f;
            }

            gStickNormalized[controller][1] = gPolledControllerPads[controller].stick_y / 80.0f;
            if (gStickNormalized[controller][1] > 1.0f) {
                gStickNormalized[controller][1] = 1.0f;
            }
            if (gStickNormalized[controller][1] < -1.0f) {
                gStickNormalized[controller][1] = -1.0f;
            }
            if (fabsfAsm(gStickNormalized[controller][1]) < 0.015f) {
                gStickNormalized[controller][1] = 0.0f;
            }

            if (gControllerCountdowns[controller][0] > 0.0f) {
                gControllerCountdowns[controller][0] -= dt;
            }
            if (gControllerCountdowns[controller][1] > 0.0f) {
                gControllerCountdowns[controller][1] -= dt;
            }

            for (bit = 0; bit < 0x10; bit++) {
                if ((buttons >> bit) & 1) {
                    gButtonHoldTime[controller][bit] += dt;
                } else {
                    gButtonHoldTime[controller][bit] = 0.0f;
                }
            }
        } else {
            clearControllerInputState(controller);
        }
    }
}

const u32 rodata_0BF800_pad[] = {
    0x00000000,
    0x27BDFFB0,
    0xAFBF0048,
};

void loadControllerBindingPreset(s32 controller, s32 preset) {
    s32 i;
    union ControllerSettings *presetBindings;

    gPressOnlyButtonMask[controller] = 0;
    clearControllerInputState(controller);
    presetBindings = controllerSettingPresets[preset];
    for (i = 0; i < CONTROLLER_INPUT_NUM; i++) {
        gControllerBindings[controller].asArray[i] = presetBindings->asArray[i];
    }
}

s32 countTrailingZeros16(u16 mask) {
    s32 bit;

    if (mask & 0xFF) {
        bit = 0;
        while (!(mask & 1)) {
            mask >>= 1;
            bit += 1;
        }
    } else {
        bit = 0xF;
        while (!(mask & 0x8000)) {
            mask <<= 1;
            bit -= 1;
        }
    }
    return bit;
}

void saveSettingsForDemoMission(void) {
    u32 highRes;
    if (gGameSettings.unlockAndSettingsFlags[1] & 0x60) {
        gDemoSavedSettingsFlags1 = gGameSettings.unlockAndSettingsFlags[1];
        if (gGameSettings.expansionPakPresent != 0) {
            GAME_SETTING_SET(1, GAME_SETTINGS_HIGH_RESOLUTION);
        }
        highRes = gGameSettings.unlockAndSettingsFlags[1] & 1;
        gHudHighResVariant = highRes;
        gHighResTextureVariant = highRes;
    }
}

void restoreSettingsAfterDemo(void) {
    gGameSettings.unlockAndSettingsFlags[0] = gDemoSavedSettingsFlags0;
    gGameSettings.unlockAndSettingsFlags[1] = gDemoSavedSettingsFlags1;
    gGameSettings.controllerSetting = gDemoSavedControllerSetting;
    gGameSettings.musicVolume   = gDemoSavedVolumes[0];
    gGameSettings.soundFxVolume = gDemoSavedVolumes[1];
    gGameSettings.speechVolume  = gDemoSavedVolumes[2];
    applyVolumeSettingsToMixer();
}

void loadDemoPlayback(s32 demoId) {
    char path[0x20];

    sprintf(path, demo_format, demoFileNames[demoId]);
    demoInputs = load_asset(path);
    rs64_demo_swap(demoInputs, (u32)get_asset_size_extra(gDataManifestSlot, path) / 8);
    applyDemoPlaybackSettings();
    gGameSettings.unlockAndSettingsFlags[1] |= 0x20;
}

f32 getDemoRecordedTimestep(f32 dt) {
    f32 step;

    step = dt;
    if (demoStep < 0x384) {
        step = demoInputs[demoStep].timestep;
    }
    return step;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/input_and_demo_playback", fake_func_800BF498);
