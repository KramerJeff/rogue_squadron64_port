// Objective script for level 6, Imperial Construction Yards (LEVEL_CONST_YARD): row 6 of the per-level table in
// objective_tracking.c. The handlers play the scanner warnings and upgrade line; lv6_checkComplexObjectives fails
// the mission when any of counts 0x22-0x27 reaches 1 ("The base is alerted"), and succeeds once count 0x62 reaches 6
// (scanners out: "they're blind. Now take out those factories") and count 0x32 reaches 4.
#include "common.h"

#include "mission_overlay/objective_tracking.h"
#include "mission_overlay/dat_item_helpers.h"
#include "mission_overlay/level_objective_handling/lv_6.h"

// I can't help but wonder if the weird goto in here is a leftover of some function inlining
s32 lv6_checkComplexObjectives(f32 dt UNUSED) {
    if (getObjectiveCount(0x22) == 1) {
        why:
        requestMissionFailed();
        playObjectiveVoiceLine1(0x65U);
        return 0;
    }
    if ((getObjectiveCount(0x23) != 1) && (getObjectiveCount(0x24) != 1) && (getObjectiveCount(0x25) != 1) && (getObjectiveCount(0x26) != 1) && (getObjectiveCount(0x27) != 1)) {
        if ((getObjectiveCount(0x62) == 6) && (getObjectiveBoolean(0x62) == 0)) {
            setObjectiveBoolean(0x62, 1U);
            increaseObjectiveCount(0x63, 1);
            playObjectiveVoiceLine2(0x64U, 0.0f);
            activateObjectiveCompleteFlag(1);
        }
        if ((getObjectiveCount(0x32) == 4) && (getObjectiveBoolean(0x63) == 0)) {
            setObjectiveBoolean(0x63, 1U);
            increaseObjectiveCount(0x63, 1);
        }
        if (getObjectiveBoolean(0x28) == 1) {
            activateObjectiveCompleteFlag(2);
        }
        if (getObjectiveCount(0x5A) >= 3) {
            activateObjectiveCompleteFlag(3);
        }
        if ((getObjectiveCount(0x63) == 2) && (getObjectiveBoolean(0xB) == 0)) {
            setObjectiveBoolean(0xB, 1U);
            requestMissionComplete();
        }
        return 0;
    }
    goto why;
}

const char lv_6_string[] = {
    "MUSICRNG_LevelSettings"
};

s32 lv6_initializeObjectTracking(void) {
    setHomingShotMaxSpeed(15.0f);
    addBooleanCountHandleWrapper(lv6_playScannersFirstVoice, 0, 0, 0x14, 1);
    addBooleanCountHandleWrapper(lv6_playNearScannersVoice, 0, 0, 0x15, 1);
    addBooleanCountHandleWrapper(lv6_playBombUpgradeVoice, 0, 0, 0xD, 1);
    addBooleanCountHandleWrapper(lv6_playLevelSettingsMusic, 0x7F, 1, 0, 0);
    return 0;
}

s32 lv6_handlePlayerRespawn(void) {
    return 0;
}

s32 lv6_calculateFriendliesSaved(void) {
    return 0;
}

void lv6_playScannersFirstVoice(void) {
    playObjectiveVoiceLine2(0x63U, 1.0f);
    playObjectiveVoiceLine2(0x101U, 1.6f);
}

void lv6_playNearScannersVoice(void) {
    playObjectiveVoiceLine1(0x150U);
}

void lv6_playBombUpgradeVoice(void) {
    playObjectiveVoiceLine1(0x296U);
}

void lv6_playLevelSettingsMusic(void) {
    playStageMusicForNamedDatItem(lv_6_string, 0);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/level_objective_handling/lv_6", fake_func_801044D8);
