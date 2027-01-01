// Objective script for level 0x0F, The Battle of Calamari (LEVEL_CALAMARI): stop the three Devastators.
// lvf_initializeObjectTracking registers the dialogue handlers; lvf_checkComplexObjectives fails the mission on
// city losses (count 1, threshold by difficulty), wins on count 2 (Devastators destroyed), and runs
// lvf_updateDevastatorMusic. Entry points are the four lvf_* functions in the per-level table.

#include "common.h"

#include "mission_overlay/objective_tracking.h"
#include "mission_overlay/dat_item_helpers.h"
#include "mission_overlay/level_objective_handling/lv_f.h"

s32 gLvFMusicTrack;
f32 gLvFMusicHoldTimer;
s32 gLvFMissionEnded;
s32 gLvFShieldHintPlayed;
s32 gLvFDevastatorsStoppedPlayed;

s32 lvf_initializeObjectTracking(void) {
    gLvFMissionEnded = 0;
    gLvFShieldHintPlayed = 0;
    gLvFDevastatorsStoppedPlayed = 0;
    gLvFMusicTrack = 0;
    gLvFMusicHoldTimer = 0;
    addBooleanCountHandleWrapper(lvf_playFirstDevastatorDownLine, 0, 0, 2, 1);
    addBooleanCountHandleWrapper(lvf_playSecondDevastatorDownLine, 0, 0, 2, 2);
    addBooleanCountHandleWrapper(lvf_playAnotherVictoryLine, 0, 0, 3, 5);
    addBooleanCountHandleWrapper(lvf_playLegJetsHintDialogue, 0x12, 1, 0, 0);
    addBooleanCountHandleWrapper(lvf_playDevastatorsNearCityLine, 0, 0, 1, 8);
    addBooleanCountHandleWrapper(lvf_playWeaponsMalfunctionLine, 0, 0, 1, 5);
    addBooleanCountHandleWrapper(lvf_playInboundFightersLine, 0, 0, 1, 2);
    addBooleanCountHandleWrapper(lvf_clearMusicHoldTimer, 0, 0, 0x78, 1);
    addBooleanCountHandleWrapper(lvf_clearMusicHoldTimer, 0, 0, 0x79, 1);
    addBooleanCountHandleWrapper(lvf_clearMusicHoldTimer, 0, 0, 0x7A, 1);
    return 0;
}

s32 lvf_checkComplexObjectives(f32 dt) {
    s32 countSum0AToC;
    s32 difficulty;

    countSum0AToC = getObjectiveCount(0xA) + getObjectiveCount(0xB) + getObjectiveCount(0xC);
    if (gLvFMissionEnded == 0) {
        if ((getObjectiveCount(1) >= 0x19) && (getMissionDifficulty() == 0)) {
            gLvFMissionEnded = 1;
            requestMissionFailed();
            playObjectiveVoiceLine1(0x250U);
        }
        if (getObjectiveCount(1) >= 0x12) {
            difficulty = getMissionDifficulty();
            if (difficulty == 1) {
                gLvFMissionEnded = difficulty;
                requestMissionFailed();
                playObjectiveVoiceLine1(0x250U);
            }
        }
        if ((getObjectiveCount(1) >= 0xB) && (getMissionDifficulty() == 2)) {
            gLvFMissionEnded = 1;
            requestMissionFailed();
            playObjectiveVoiceLine1(0x250U);
        }
        if ((getObjectiveCount(1) >= 9) && (getMissionDifficulty() == 3)) {
            gLvFMissionEnded = 1;
            requestMissionFailed();
            playObjectiveVoiceLine1(0x250U);
        }
        if (getObjectiveCount(2) >= 3) {
            activateObjectiveCompleteFlag(1);
        }
        if ((getObjectiveCount(2) >= 3) && (countSum0AToC == 0x14)) {
            gLvFMissionEnded = 1;
            requestMissionComplete();
            activateObjectiveCompleteFlag(2);
        }
        if ((gLvFShieldHintPlayed == 0) && (calculateDatItemDistanceToPlayer("Dev_South") <= 15.0f)) {
            gLvFShieldHintPlayed = 1;
            playObjectiveVoiceLine2(0x270U, 0.0f);
            playObjectiveVoiceLine2(0x2AEU, 1.0f);
        }
        if ((gLvFDevastatorsStoppedPlayed == 0) && (countSum0AToC < 0x14) && (getObjectiveCount(2) == 3)) {
            gLvFDevastatorsStoppedPlayed = 1;
            playObjectiveVoiceLine2(0x24FU, 2.0f);
            playObjectiveVoiceLine2(0x2ADU, 2.0f);
        }
    }
    lvf_updateDevastatorMusic(dt);
    return 0;
}

void lvf_updateDevastatorMusic(f32 dt) {
    f32 distance;

    if (getObjectiveCount(0x78) == 0) {
        distance = calculateDatItemDistanceToPlayer("Dev_South");
    } else if (getObjectiveCount(0x79) == 0) {
        distance = calculateDatItemDistanceToPlayer("Dev_North");
    } else if (getObjectiveCount(0x7A) == 0) {
        distance = calculateDatItemDistanceToPlayer("Dev_East");
    } else {
        if (gLvFMusicTrack != 2) {
            gLvFMusicTrack = 2;
            playStageMusicForNamedDatItem("MUSICRNG_LevelSettings", 2);
        }
        return;
    }
    if (distance < 30.0f) {
        if (gLvFMusicTrack != 1) {
            gLvFMusicTrack = 1;
            playStageMusicForNamedDatItem("MUSICRNG_LevelSettings", 1);
        }
        gLvFMusicHoldTimer = 6.0f;
    } else if (gLvFMusicTrack == 1) {
        gLvFMusicHoldTimer -= dt;
        if (gLvFMusicHoldTimer <= 0.0f) {
            gLvFMusicTrack = 0;
            playStageMusicForNamedDatItem("MUSICRNG_LevelSettings", 0);
        }
    }
}

void lvf_playFirstDevastatorDownLine(void) {
    playObjectiveVoiceLine1(0x1FCU);
    setObjectiveBoolean(7, 1U);
}

void lvf_playSecondDevastatorDownLine(void) {
    playObjectiveVoiceLine1(0x1EBU);
    setObjectiveBoolean(6, 1U);
}

void lvf_playAnotherVictoryLine(void) {
    playObjectiveVoiceLine1(0x230U);
}

void lvf_playLegJetsHintDialogue(void) {
    playObjectiveVoiceLine2(0x2AFU, 0.0f);
    playObjectiveVoiceLine2(0x2B0U, 0.0f);
}

void lvf_playDevastatorsNearCityLine(void) {
    playObjectiveVoiceLine1(0x48U);
}

void lvf_playWeaponsMalfunctionLine(void) {
    playObjectiveVoiceLine2(0x293U, 0.0f);
}

void lvf_playInboundFightersLine(void) {
    playObjectiveVoiceLine2(0xBAU, 0.0f);
}

void lvf_clearMusicHoldTimer(void) {
    gLvFMusicHoldTimer = 0;
}

s32 lvf_handlePlayerRespawn(void) {
    return 0;
}

s32 lvf_calculateFriendliesSaved(void) {
    setFriendliesSaved(0x5C - (getObjectiveCount(1) + getObjectiveCount(5)));
    return 0;
}

// DO NOT DELETE ME I AM REQUIRED FOR MATCHING
const u32 rodata_pad_lv_f = 0x0802AB35;
