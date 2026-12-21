#ifndef MISSION_OBJECT_CONTEXT_POOL_H
#define MISSION_OBJECT_CONTEXT_POOL_H

#include "PR/ultratypes.h"
#include "common_types.h"

struct NpcContext;

struct ActorTargeting {
    f32 coneCos;
    f32 range;
    f32 altConeCos;
    f32 altRange;
    f32 retargetTimer;
    char *forcedTargetName;
    s8 modeOverride;
    s8 altModeOverride;
    u16 targetIdx;
    u16 targetChain;
    u16 targetLink;
    u8 hasTarget;
    u8 enabled;
    u8 pickedTarget;
    u8 unk23;
};

struct ActorGun {
    f32 burstDuration;
    f32 burstPause;
    f32 jitter;
    f32 shotTimer;
    f32 barrelDelay;
    f32 intensity;
    s32 (*fireCallback)(struct NpcContext *, s32);
    s16 shotsPerBurst;
    s16 shotCount;
    f32 blockDist;
    s16 rangeX100;
    s16 shotSpeedX100;
    s8 barrelIdx;
    u8 blocked;
    s8 aimJitter;
    u8 active;
};

struct ActorStatusBytes {
    u8 finished;
    u8 unk1;
    u8 unk2;
    u8 hasSpawnData;
};

struct ActorObject {
    void *poolBlock;
    u8 poolSlotCount;
    u8 poolSlotIndex;
    u8 unk006[0x10E];
    s16 actorFlags;
    u8 moveType;
    u8 unk113;
    struct ActorTargeting targeting;
    struct ActorGun guns[2];
    s32 health;
    s32 maxHealth;
    u16 npcSlot;
    s16 detailLevel;
    s32 *liveCountPtr;
    s32 *destroyedCountPtr;
    union {
        struct ActorStatusBytes b;
        u32 word;
    } status;
    void *payload;
    u8 data[1];
};

void resetObjectContextPool(void);
void freeAllObjectContextPoolNodes(void);
struct UnkObjectSpawnData;
s32  createAndInitObject(struct ActorObject **, s32, struct NpcContext *,
                         void (*)(struct NpcContext *, void *, struct UnkObjectSpawnData *),
                         struct UnkObjectSpawnData *);
s32  clearPendingAndDestroyChildNpc(void **);
void destroyObjectOwnedNpcSlot(struct ActorObject *);

#endif
