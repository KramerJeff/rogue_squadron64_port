// Mission objective state and the per-level dispatch: levelObjectiveHandlers holds each level's four lvN_ hooks
// (initialize, player respawn, friendlies saved, per-frame check), called through initializeObjectiveTracking,
// runLevelRespawnHook, calculateFriendliesSaved and checkComplexObjectives. The rest are the helpers the level
// scripts call: objective booleans, counts and timers, hidden / complete objective flags, DAT item damage,
// requestMissionFailed / requestMissionComplete and startCutsceneCamera (events for mission_flow.c).
#include "common.h"
#include "main/effect_objects.h"
#include "main/animation_phase_pools.h"
#include "mission_overlay/mission_flow.h"

#include "level_objectives.h"
#include "mission_state.h"
#include "mission_stats.h"

#include "main/random_numbers.h"
#include "main/craft_npc_spawning.h"
#include "mission_overlay/objective_tracking.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "mission_overlay/level_objective_handling/all_levels.h"
#include "main/speech_playback.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/npc_actor_helpers.h"

struct LevelObjectiveScript levelObjectiveHandlers[0x15] = {
    {lv0_initializeObjectTracking,
    lv0_handlePlayerRespawn,
    lv0_calculateFriendliesSaved,
    lv0_checkComplexObjectives,},

    {lv1_initializeObjectTracking,
    lv1_handlePlayerRespawn,
    lv1_calculateFriendliesSaved,
    lv1_checkComplexObjectives,},

    {lv2_initializeObjectTracking,
    lv2_handlePlayerRespawn,
    lv2_calculateFriendliesSaved,
    lv2_checkComplexObjectives,},

    {lv3_initializeObjectTracking,
    lv3_handlePlayerRespawn,
    lv3_calculateFriendliesSaved,
    lv3_checkComplexObjectives,},

    {lv4_initializeObjectTracking,
    lv4_handlePlayerRespawn,
    lv4_calculateFriendliesSaved,
    lv4_checkComplexObjectives,},

    {lv5_initializeObjectTracking,
    lv5_handlePlayerRespawn,
    lv5_calculateFriendliesSaved,
    lv5_checkComplexObjectives,},

    {lv6_initializeObjectTracking,
    lv6_handlePlayerRespawn,
    lv6_calculateFriendliesSaved,
    lv6_checkComplexObjectives,},

    {lv7_initializeObjectTracking,
    lv7_handlePlayerRespawn,
    lv7_calculateFriendliesSaved,
    lv7_checkComplexObjectives,},

    {lv8_initializeObjectTracking,
    lv8_handlePlayerRespawn,
    lv8_calculateFriendliesSaved,
    lv8_checkComplexObjectives,},

    {lv9_initializeObjectTracking,
    lv9_handlePlayerRespawn,
    lv9_calculateFriendliesSaved,
    lv9_checkComplexObjectives,},

    {lva_initializeObjectTracking,
    lva_handlePlayerRespawn,
    lva_calculateFriendliesSaved,
    lva_checkComplexObjectives,},

    {lvb_initializeObjectTracking,
    lvb_handlePlayerRespawn,
    lvb_calculateFriendliesSaved,
    lvb_checkComplexObjectives,},

    {lvc_initializeObjectTracking,
    lvc_handlePlayerRespawn,
    lvc_calculateFriendliesSaved,
    lvc_checkComplexObjectives,},

    {lvd_initializeObjectTracking,
    lvd_handlePlayerRespawn,
    lvd_calculateFriendliesSaved,
    lvd_checkComplexObjectives,},

    {lve_initializeObjectTracking,
    lve_handlePlayerRespawn,
    lve_calculateFriendliesSaved,
    lve_checkComplexObjectives,},

    {lvf_initializeObjectTracking,
    lvf_handlePlayerRespawn,
    lvf_calculateFriendliesSaved,
    lvf_checkComplexObjectives,},

    {lvg_initializeObjectTracking,
    lvg_handlePlayerRespawn,
    lvg_calculateFriendliesSaved,
    lvg_checkComplexObjectives,},

    {lvh_initializeObjectTracking,
    lvh_handlePlayerRespawn,
    lvh_calculateFriendliesSaved,
    lvh_checkComplexObjectives,},

    {lvi_initializeObjectTracking,
    lvi_handlePlayerRespawn,
    lvi_calculateFriendliesSaved,
    lvi_checkComplexObjectives,},

    {lvj_initializeObjectTracking,
    lvj_handlePlayerRespawn,
    lvj_calculateFriendliesSaved,
    lvj_checkComplexObjectives,},

    {lvk_initializeObjectTracking,
    lvk_handlePlayerRespawn,
    lvk_calculateFriendliesSaved,
    lvk_checkComplexObjectives,},
};

void initializeObjectiveTracking(void) {
    levelObjectiveHandlers[gCurrentLevel].initializeObjectTracking();
}

void runLevelRespawnHook(void) {
    levelObjectiveHandlers[gCurrentLevel].handlePlayerRespawn();
}

void calculateFriendliesSaved(void) {
    levelObjectiveHandlers[gCurrentLevel].calculateFriendliesSaved();
}

void checkComplexObjectives(f32 dt) {
    // dt is still in $f12 at the indirect call; levels 8, b, c, f and g read it.
    levelObjectiveHandlers[gCurrentLevel].checkComplexObjectives(dt);
}

// Message 5 (hit), as SprayHitMsg in npc_cues_emitters.c.
struct DatItemDamage {
    u16 source;
    u16 owner;
    u16 kind;
    s16 amount;
    void *hit;
};

struct DatItemHealthQuery {
    u16 unk0;
    s16 unk2;
    s32 health;
};

extern s32 gMissionDifficulty;

s32 dealDamagetoDatItem(const char *name, s32 damage) {
    u8 *item;
    u8 *rec;
    s32 idx;
    s32 result;
    struct DatItemDamage dmg;
    struct DatItemHealthQuery query;
    struct NpcContext *npc;

    result = 0;
    item = getLevelDatItemByName((char *)name);
    if (item != NULL) {
        if (*(u16 *)(item + 6) != 0xFFFF) {
            dmg.source = 0xFFFF;
            dmg.owner = 0xFFFF;
            dmg.kind = 7;
            if (damage <= 0xFFFF) {
                dmg.amount = damage;
            } else {
                dmg.amount = -1;
            }
            dmg.hit = 0;
            slotDispatcherIter(*(u16 *)(item + 6), 5, (UNIDENTIFIED_TYPE *)&dmg);
            npc = getNpcContextByIndex(*(u16 *)(item + 6));
            if (npc->object != 0) {
                result = getNpcCurrentHealth((struct ActorObject *)getNpcContextByIndex(*(u16 *)(item + 6))->object);
            } else {
                query.unk0 = 0xFFFF;
                query.unk2 = -1;
                slotDispatcherIter(npc->slot, 11, (UNIDENTIFIED_TYPE *)&query);
                if (query.unk2 != -1) {
                    result = query.health;
                } else {
                    result = *(s32 *)(item + 0x6C + gMissionDifficulty * 4);
                }
            }
        } else {
            // no-op branch, identical arms (jump2 merges them): keeps rec a separate copy
            // of item (a3 in the target) and idx/result as separate pseudos
            if (damage > 0) {
                idx = gMissionDifficulty;
                rec = item;
            } else {
                idx = gMissionDifficulty;
                rec = item;
            }
            *(s32 *)(rec + 0x6C + idx * 4) -= damage;
            result = *(s32 *)(rec + 0x6C + idx * 4);
            if (*(u16 *)rec == 0x14) {
                datItemSetObjectiveBooleanCount(*(s32 *)(rec + 0x78), *(s32 *)(rec + 0x7C), *(s32 *)(rec + 0x70), *(s32 *)(rec + 0x74), *(s32 *)(rec + 0x80), *(s32 *)(rec + 0x84));
            }
        }
    }
    return result;
}

enum Level getCurrentLevel(void) {
    return gCurrentLevel;
}

extern s32 gMissionDifficulty;

s32 getMissionDifficulty(void) {
    return gMissionDifficulty;
}

enum PlayerCraft getLocalPlayerVehicleId(void) {
    return getPlayerVehicleId(0);
}

u32 setObjectiveBoolean(s32 booleanIndex, u8 booleanValue) {
    u32 oldValue;

    if (booleanIndex != 0) {
        oldValue = gObjectiveBooleans[booleanIndex - 1];
        gObjectiveBooleans[booleanIndex - 1] = booleanValue;
        return oldValue;
    } else {
        return 1;
    }
}

void setObjectiveBooleans(u8 *indices, s8 value) {

    while (*indices != 0) {
        gObjectiveBooleans[*indices++ - 1] = value;
    }
}

s32 getObjectiveBoolean(s32 booleanIndex) {
    if (booleanIndex != 0) {
        return gObjectiveBooleans[booleanIndex - 1];
    } else {
        return 1U;
    }
}

u32 setObjectiveCount(s32 countIndex, u32 countValue) {
    u32 oldValue;

    if (countIndex != 0) {
        oldValue = gObjectiveCounts[countIndex - 1];
        gObjectiveCounts[countIndex - 1] = countValue;
        return oldValue;
    } else {
        return 0;
    }
}

u32 increaseObjectiveCount(s32 countIndex, s32 amount) {
    if (countIndex != 0) {
        gObjectiveCounts[countIndex - 1] += amount;
        return gObjectiveCounts[countIndex - 1];
    } else {
        return 0;
    }
}

s32 getObjectiveCount(s32 countIndex) {
    if (countIndex != 0) {
        return gObjectiveCounts[countIndex - 1];
    } else {
        return 0;
    }
}

extern u8 gTurretFireEnabled[];

s32 exchangeTurretFireEnabled(s32 turretKind, s32 enabled) {
    s32 oldValue;

    oldValue = gTurretFireEnabled[turretKind];
    gTurretFireEnabled[turretKind] = enabled;
    return oldValue;
}

void setObjectiveHiddenFlag(s32 hidden, s32 objectiveNumber) {
    u32 bit;
    struct MissionState *state;

    bit = objectiveNumber - 1;
    if (bit >= 8) return;

    state = &gMissionState;
    if (hidden != 0) {
        state->hiddenObjectiveFlags |= 1 << bit;
    } else {
        state->hiddenObjectiveFlags &= ~(1 << bit);
    }
}

void activateObjectiveCompleteFlag(s32 objectiveNumber) {
    u32 bit;

    bit = objectiveNumber - 1;
    if (bit < 8U) {
        gMissionState.completedObjectiveFlags |= 1 << bit;
    }
}

f32 getObjectiveTimer(s32 timerIndex) {
    return gObjectiveTimers[timerIndex];
}

f32 setObjectiveTimer(s32 timerIndex, f32 timerValue) {
    f32 oldValue;
    oldValue = gObjectiveTimers[timerIndex];
    gObjectiveTimers[timerIndex] = timerValue;
    return oldValue;
}

extern f32 gMissionElapsedTime;

f32 getMissionElapsedTime(void) {
    return gMissionElapsedTime;
}

extern f32 gObjectiveElapsedTime;

f32 getObjectiveGlobalFloat(void) {
    return gObjectiveElapsedTime;
}


void requestMissionFailed(void) {
    if (gMissionMode == 0) {
        gMissionEventRequests |= 4;
        fadeOutSpeechAndLockQueue();
    }
}

void requestMissionComplete(void) {
    if (gMissionMode == 0) {
        gMissionEventRequests |= 8;
        fadeOutSpeechAndLockQueue();
    }
}

extern u8 gMissionFirstAttempt;

s32 isMissionRetry(void) {
    return gMissionFirstAttempt == 0;
}

void setFriendliesSaved(s32 count) {
    if (count < 0) {
        count = 0;
    }
    if (count >= 0x100) {
        count = 0xFF;
    }
    missionStats.friendlies_saved = count;
}

s16 randMod(s32 modulus) {
    s16 value = rand();
    return (value % modulus);
}

u8 addBooleanCountHandleWrapper(void (*handle)(), s32 booleanIndex, s32 booleanValue, s32 countIndex, s32 countValue) {
    return addBooleanCountHandle(handle, booleanIndex, booleanValue, countIndex, (u32) countValue, 0U);
}

u8 addTimerHandleWrapper(void (*handle)(), f32 timerValue) {
    return addTimerHandle(handle, timerValue);
}


void startCutsceneCamera(const char *cameraItemName) {
    gCutsceneCameraItemName = (char *)cameraItemName;
    gMissionEventRequests |= 0x40;
}
