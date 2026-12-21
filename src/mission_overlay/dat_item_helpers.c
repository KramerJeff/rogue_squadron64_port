// Small helpers the level scripts (lv_*.c) call on DAT items named by string: distance to the player, health,
// message-9 sends to the item's NPC (sub-kind 5 path speed ramp, sub-kind 8 detail level), starting a type-1 path
// on an actor toward a named node, and one-line wrappers for speech clips, stage music / ambient cues and sound cues.
#include "common.h"

#include "main/craft_npc_spawning.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "mission_overlay/dat_item_helpers.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/speech_playback.h"
#include "mission_overlay/object_context_pool.h"
#include <stddef.h>

#include "fp_asm_helpers.h"

f32 calculateDatItemDistanceToPlayer(const char *name) {
    f32 d[3];
    f32 *itemPos;
    f32 *playerPos;
    u8 *item;

    item = getLevelDatItemByName((char *)name);
    if (item != NULL && *(u16 *)(item + 6) != 0xFFFF) {
        itemPos = getNpcFrame(*(u16 *)(item + 6));
        playerPos = getNpcFrame(getPlayerNpcSlot(0));
        d[0] = itemPos[0] - playerPos[0];
        d[1] = itemPos[1] - playerPos[1];
        d[2] = itemPos[2] - playerPos[2];
        return sqrtfAsm(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    }
    return 1e7f;
}

f32 getScaledPlayerCraftSpeed(void) {
    return getPlayerPosition(0)[1] * 4.0f;
}

struct UnkNamedDatItem {
    u8 pad0[2];
    u8 category;
    u8 pad3[3];
    u16 npcSlot;
    u8 pad8[0x64];
    s32 healthByDifficulty[1];
};

struct UnkSpawnEffectEvent {
    u8 pad00[4];
    f32 speed;
    s32 minSpeed;
    f32 rampTime;
    u8 relative;
    u8 pad11[7];
    u8 kind;
    u8 pad19[7];
};

void rampNamedDatItemPathSpeed(const char *name, f32 speed, s32 relative, f32 rampTime) {
    struct UnkSpawnEffectEvent event;
    struct UnkNamedDatItem *item = getLevelDatItemByName((char *)name);

    if (item != NULL && item->npcSlot != 0xFFFF) {
        event.kind = 5;
        event.speed = speed;
        event.minSpeed = 0;
        event.rampTime = rampTime;
        event.relative = relative;
        slotDispatcherIter(item->npcSlot, 9, (UNIDENTIFIED_TYPE *)&event);
    }
}

struct UnkTowardActor {
    u8 pad000[16 + 0x44];
    f32 splineArg;
    f32 pathSpeed;
    u8 pad054[offsetof(struct ActorObject, moveType) - (16 + 0x4C)];
    u8 moveType;
};


u8 initActorTowardNamedDatItem(char *actorName, char *nodeName) {
    struct UnkNamedDatItem *item = getLevelDatItemByName(actorName);
    void *target;
    struct UnkTowardActor *actor;
    f32 splineArg;
    f32 speed;

    if (item != NULL) {
        if (item->npcSlot == 0xFFFF) {
            return 0;
        }
        target = getLevelDatItemByName(nodeName);
        if (target == NULL) {
            return 0;
        }
        actor = (struct UnkTowardActor *)getNpcContextByIndex(item->npcSlot)->object;
        if (actor != NULL) {
            if (actor->moveType == 1) {
                splineArg = actor->splineArg;
                speed = actor->pathSpeed;
            } else {
                splineArg = speed = 0.0f;
            }
            return initActorAsType1((struct UnkType1Actor *)actor, target, speed, 0.0f, 0.0f, 0.0f, splineArg);
        }
    }
    return 0;
}


s32 initAnchoredActorTowardNamedDatItem(char *actorName, char *nodeName) {
    struct UnkNamedDatItem *item = getLevelDatItemByName((char *)actorName);
    void *target;
    struct UnkTowardActor *actor;
    f32 splineArg;
    f32 speed;

    if (item != NULL) {
        if (item->npcSlot == 0xFFFF) {
            return 0;
        }
        target = getLevelDatItemByName((char *)nodeName);
        if (target == NULL) {
            return 0;
        }
        actor = (struct UnkTowardActor *)getNpcContextByIndex(item->npcSlot)->object;
        if (actor != NULL) {
            if (actor->moveType != 1) {
                return 0;
            }
            splineArg = actor->splineArg;
            speed = actor->pathSpeed;
            return initActorAsType1WithAnchor((struct UnkType1Actor *)actor, target, speed, 0.0f, 0.0f, 0.0f, splineArg);
        }
    }
    return 0;
}

struct UnkHealthQuery {
    u16 srcSlot;
    s16 type;
    s32 health;
};

extern s32 gMissionDifficulty;

s32 getDatItemHealth(char *name) {
    struct UnkNamedDatItem *item = getLevelDatItemByName((char *)name);
    void *npc;
    struct UnkHealthQuery query;

    if (item != NULL) {
        if (item->npcSlot != 0xFFFF) {
            npc = (void *)(getNpcContextByIndex(item->npcSlot)->object);
            if (npc != NULL) {
                return getNpcCurrentHealth(npc);
            }
            query.srcSlot = 0xFFFF;
            query.type = -1;
            slotDispatcherIter(item->npcSlot, 11, (UNIDENTIFIED_TYPE *)&query);
            if (query.type != -1) {
                return query.health;
            }
        } else if (item->category == 0) {
            return (gMissionDifficulty + (s32 *)item)[27];
        }
    }
    return 0x7FFFFFFF;
}


f32 getDatItemHealthPercentage(char *name) {
    struct UnkNamedDatItem *item = getLevelDatItemByName((char *)name);
    void *npc;

    if (item != NULL && item->npcSlot != 0xFFFF) {
        npc = (void *)(getNpcContextByIndex(item->npcSlot)->object);
        if (npc != NULL) {
            return getNpcHealthPercentage(npc);
        }
    }
    return 100.0f;
}


struct UnkDespawnEvent {
    s32 detailLevel;
    u8 pad04[0x14];
    u8 kind;
    u8 pad19[7];
};

void setNamedDatItemDetailLevel(char *name, s32 detailLevel) {
    struct UnkDespawnEvent event;
    struct UnkNamedDatItem *item = getLevelDatItemByName(name);

    if (item != NULL && item->npcSlot != 0xFFFF && detailLevel >= 0 && detailLevel < 3) {
        event.kind = 8;
        event.detailLevel = detailLevel;
        slotDispatcherIter(item->npcSlot, 9, (UNIDENTIFIED_TYPE *)&event);
    }
}

extern f32 gHomingShotMaxSpeed;

void setHomingShotMaxSpeed(f32 maxSpeed) {
    gHomingShotMaxSpeed = maxSpeed;
}


void playObjectiveVoiceLine1(u32 clip) {
    playSpeechClip(clip, 0x73, 0.0f, 0x43);
}

void playObjectiveVoiceLine2(u32 clip, f32 startTime) {
    playSpeechClip(clip, 0x73, startTime, 0x43);
}

void fadeOutSpeechForDatItem(void) {
    fadeOutSpeechAndLockQueue();
}

void playStageMusicForNamedDatItem(const char *name, s32 arg) {
    triggerStageMusicForNamedDatItem((char *)name, arg);
}

void switchStageMusicForDatItem(const char *name, s32 arg) {
    switchStageMusicForNamedDatItem((u8 *)name, arg);
}

void triggerSoundCueByType(s32 cue) {
    initSoundCueRequest(cue);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/dat_item_helpers", fake_func_800C7DB4);

const u32 D_mission_overlay_800A696C[] = { 0x93C20010 };
