// Shuttle NPCs: the imperial shuttle (imp_shuttle), v_hls_hi, mshuttle and raptor, placed from level DAT items
// 0x24, 0x2C, 0x48 and 0x4D. ShuttleCtx is the per-NPC context and ShuttleTmpl the DAT record. npcShuttleUpdate is
// the NPC handler (spawn, tick, draw, hit, script messages); it folds and opens the wings, fires the guns through
// the fireShuttleGunsA / fireShuttleGunsB / fireShuttleSecondary callbacks (only with the wings open; the secondary
// shot sends message 0xA, a ShuttleSlotEvent, to home on the target) and crashes or explodes the craft through
// npcShuttleHandleDestruction.
#include <stddef.h>
#include "common.h"
#include "factor5_list.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/192E0.h"

#include "PR/ultratypes.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/random_numbers.h"
#include "main/math_vec_trig.h"
#include "main/terrain_sampling.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "main/explosion_effects.h"
#include "main/debris_npcs.h"
#include "main/random_effect_npcs.h"
#include "main/matrix_frame_math.h"
#include "common_variables.h"
#include "main/main_heap.h"
#include "main/dat_file_loading.h"
#include "main/dat_npc_setup.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/scripted_actor_effects.h"

#include "npc_common.h"

struct ShuttleVec3 {
    f32 x, y, z;
};

/* The words from 0xC8 on for the imperial shuttle and the v_hls_hi (one gun channel). The arrays marked
   "per difficulty" are read at index gMissionDifficulty (and the motion pair at that index and the next). */
struct ShuttleTmplGun {
    f32 motion[2];                      /* 0xC8: per difficulty, to initActorTargeting */
    f32 gunBurst[4];                    /* 0xD0: to initActorGun */
    f32 maxAimAngle[3];                 /* 0xE0: per difficulty, the turn limit of resolveNpcAttachmentPos */
};

/* The words from 0xC8 on for the mshuttle (main guns, then the "scnd" channel). */
struct ShuttleTmplTwoGun {
    s32 targetAltMode;                  /* 0xC8: to updateActorTargetSelection */
    f32 motion[2];                      /* 0xCC: per difficulty, to initActorTargeting */
    f32 gunBurst[4];                    /* 0xD4: main guns, to initActorGun */
    u8 padE4[4];
    f32 trackingParams[2];              /* 0xE8: per difficulty, to evaluateTargetTrackingVisibility */
    f32 scndGunBurst[4];                /* 0xF0: "scnd" channel, to initActorGun */
    f32 maxAimAngle[3];                 /* 0x100: per difficulty, both channels */
};

/* The level dat item a shuttle is placed from (type 0x24 imperial shuttle, 0x2C v_hls_hi, 0x48 mshuttle,
   0x4D raptor). The words from 0xC8 on depend on the kind (byType). */
struct ShuttleTmpl {
    u16 type;                           /* 0x00 */
    u8 pad02[0xE];
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u16 triggerZones[0x1C];             /* 0x34: to checkDatTriggerZoneCrossings */
    s32 health;                         /* 0x6C */
    struct ObjectiveCallArgs objective;  /* 0x70 */
    s32 despawnOutOfRange;              /* 0x88: destroy after 21 frames out of range */
    s32 nameOffset;                     /* 0x8C */
    f32 pathSpeed;                      /* 0x90: initActorAsType1/4 speed */
    f32 pathOffsetDist;                 /* 0x94 */
    f32 pathOffsetAngle;                /* 0x98 */
    f32 pathStartTime;                  /* 0x9C */
    s32 noObstacleRays;                 /* 0xA0: actor flag 0x40, skips the type-4 obstacle raycasts */
    s32 noForwardProbe;                 /* 0xA4: actor flag 0x80, skips the type-4 forward probe */
    s32 pathSkill;                      /* 0xA8: initActorAsType4 */
    f32 pathTurnRate;                   /* 0xAC: initActorAsType4 */
    s32 wingsStartOpen;                 /* 0xB0 */
    s32 resetTilt;                      /* 0xB4: resetType1ActorTilt */
    s32 levelPitch;                     /* 0xB8: actor flag 8, takes the pitch out of the path frame */
    s32 detailLevel;                    /* 0xBC */
    s32 wantsFourthSlot;                /* 0xC0: take slot3 */
    s32 targetMode;                     /* 0xC4: to updateActorTargetSelection */
    union {
        struct ShuttleTmplGun gun;          /* types 0 and 1 */
        struct ShuttleTmplTwoGun twoGun;    /* type 2 (mshuttle) */
    } byType;                           /* 0xC8 */
};

struct ShuttleDatItem {
    u8 unk00[2];
    u8 kind;                            /* 0x02 */
};

/* Spawn record when the slot flag 0x20 is set. */
struct ShuttleParent {
    char *name;                         /* 0x00 */
    struct ShuttleDatItem *kind;        /* 0x04 */
    struct ShuttleVec3 *pos;            /* 0x08 */
    struct ShuttleTmpl *tmpl;           /* 0x0C */
};

/* Same layout as HmNode in main/heavy_mech_effects.c. */
struct ShuttleHmNode {
    struct ShuttleHmNode *next;
    struct ShuttleHmNode *prev;
    struct ShuttleHmNode *parent;
    struct ShuttleHmNode *child;
    u8 pad10[offsetof(struct meshdef0_inner, mtx) - offsetof(struct meshdef0_inner, meshdef1_pointer)];
    Mat4x3 m;                           /* 0x1C */
};

struct ShuttleBone {
    u8 pad0[offsetof(struct meshdef0, flags)];
    s32 flags;                          /* 0x4C */
    f32 pivot[3];                       /* 0x50 */
    f32 scale[3];                       /* 0x5C */
    f32 quat[4];                        /* 0x68 */
    f32 offset[3];                      /* 0x78 */
};

/* Rows: position, forward, up, velocity. */
union ShuttleFrame {
    Mat4x3 m;
    struct ShuttleVec3 row[4];
};

typedef struct ShuttleCtx {
    union ShuttleFrame frame;               /* 0x00 */
    struct MeshInstance *mesh;  /* 0x30 */
    struct ShuttleTmpl *tmpl;               /* 0x34 */
    void *object;                           /* 0x38 */
    struct ShuttleHmNode *wingA;            /* 0x3C */
    struct ShuttleHmNode *wingB;            /* 0x40 */
    struct ShuttleBone *boneA;              /* 0x44 */
    struct ShuttleBone *boneB;              /* 0x48 */
    f32 radius;                             /* 0x4C */
    f32 scale;                              /* 0x50 */
    u16 slot0;                              /* 0x54: NPC slot ids */
    u16 slot1;
    u16 slot2;
    u16 slot3;
    s16 gunPair;                            /* 0x5C: which gun pair (or "scnd" port) fires next */
    s16 state;                              /* 0x5E: 0 idle, 1 active, 2 falling, 3 crashed, 4 gone */
    f32 wingAngle;                          /* 0x60 */
    f32 wingPos;                            /* 0x64: 0 folded .. 1 open */
    f32 wingRate;                           /* 0x68 */
    s32 outOfRange;                         /* 0x6C */
    f32 spinAxis[3];                        /* 0x70 */
    f32 spinSpeed;                          /* 0x7C */
    u8 audio[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 audioOn;                             /* 0xC4 */
    u8 type;                                /* 0xC5: 0 imp_shuttle, 1 v_hls_hi, 2 mshuttle, 3 raptor */
    u8 padC6[2];
    struct GlowNode dat;                     /* 0xC8 */
} ShuttleCtx; // size = 0x100

/* Message 0xA to the fired shot: kind 0 homes on targetSlot (GuidedSetMsg in guided_effect_npcs.c; 0 keeps the
   default lifetime and max speed, a negative turnRate keeps the turn rate). */
typedef struct {
    /* 0x00 */ s16 kind;
    /* 0x02 */ s16 targetSlot;
    /* 0x04 */ f32 steerPeriod;
    /* 0x08 */ f32 lifetime;
    /* 0x0C */ f32 maxSpeed;
    /* 0x10 */ f32 turnRate;
    /* 0x14 */ u8 avoidTerrain;
    /* 0x15 */ u8 pad15[0xB];
} ShuttleSlotEvent; // size 0x20

/* The pooled object at ShuttleCtx.object (opaque here; the callees each take their own view of it). */
struct ShuttleObject {
    u8 pad000[offsetof(struct ActorObject, npcSlot)];
    u16 ownerSlot;                      /* 0x198: owner NPC slot (createAndInitObject copies self->slot) */
};

extern s32 gMissionDifficulty;

f32 gShuttleShotScaleA[3] = { 0.4f, 0.4f, 0.8f };
f32 gShuttleShotScaleB[3] = { 1.0f, 1.0f, 1.0f };
f32 gShuttleSecondaryShotScale[3] = { 1.0f, 1.0f, 1.0f };
f32 gShuttleLodDistances[2] = { 8.0f, 14.0f };
u32 D_mission_overlay_8010A87C = 0xF7B40078;


s32 fireShuttleGunsA(struct NpcContext *self, s32 barrel);
s32 fireShuttleGunsB(struct NpcContext *self, s32 barrel);
s32 fireShuttleSecondary(struct NpcContext *self);

void npcShuttleResetState(struct NpcContext *self, void *data UNUSED, struct UnkObjectSpawnData *spawn UNUSED) {
    ShuttleCtx *ctx = self->ctx;
    struct ShuttleTmpl *tmpl = ctx->tmpl;

    ctx->state = 0;
    ctx->gunPair = 0;
    setNpcHealth(ctx->object, &tmpl->health, (void *)tmpl);
    setObjectDetailLevel(ctx->object, ctx->tmpl->detailLevel);
    /* (index + array)[k], not array[index + k]: the other order swaps the operands of the addu. */
    switch (ctx->type) {
    case 0:
        initActorTargeting(ctx->object, (gMissionDifficulty + tmpl->byType.gun.motion)[0],
                              (gMissionDifficulty + tmpl->byType.gun.motion)[1],
                              (gMissionDifficulty + tmpl->byType.gun.motion)[0],
                              (gMissionDifficulty + tmpl->byType.gun.motion)[1]);
        initActorGun(ctx->object, tmpl->byType.gun.gunBurst[0], tmpl->byType.gun.gunBurst[1],
                                tmpl->byType.gun.gunBurst[2], tmpl->byType.gun.gunBurst[3], fireShuttleGunsA, 0, 10.0f,
                                15.0f, 0);
        break;
    case 1:
        initActorTargeting(ctx->object, (gMissionDifficulty + tmpl->byType.gun.motion)[0],
                              (gMissionDifficulty + tmpl->byType.gun.motion)[1],
                              (gMissionDifficulty + tmpl->byType.gun.motion)[0],
                              (gMissionDifficulty + tmpl->byType.gun.motion)[1]);
        initActorGun(ctx->object, tmpl->byType.gun.gunBurst[0], tmpl->byType.gun.gunBurst[1],
                                tmpl->byType.gun.gunBurst[2], tmpl->byType.gun.gunBurst[3], fireShuttleGunsB, 0, 10.0f,
                                15.0f, 0);
        break;
    case 2:
        initActorTargeting(ctx->object, (gMissionDifficulty + tmpl->byType.twoGun.motion)[0],
                              (gMissionDifficulty + tmpl->byType.twoGun.motion)[1],
                              (gMissionDifficulty + tmpl->byType.twoGun.motion)[0],
                              (gMissionDifficulty + tmpl->byType.twoGun.motion)[1]);
        initActorGun(ctx->object, tmpl->byType.twoGun.gunBurst[0], tmpl->byType.twoGun.gunBurst[1],
                                tmpl->byType.twoGun.gunBurst[2], tmpl->byType.twoGun.gunBurst[3], fireShuttleGunsB, 0,
                                10.0f, 15.0f, 0);
        initActorGun(ctx->object, tmpl->byType.twoGun.scndGunBurst[0], tmpl->byType.twoGun.scndGunBurst[1],
                                tmpl->byType.twoGun.scndGunBurst[2], tmpl->byType.twoGun.scndGunBurst[3],
                                fireShuttleSecondary, 1, 5.0f, 50.0f, 0);
        break;
    }
}

s32 fireShuttleGunsA(struct NpcContext *self, s32 barrel) {
    Mat4x3 buf;
    f32 progress;
    ShuttleCtx *ctx = self->ctx;
    f32 maxAimAngle;
    u8 result;

    if (ctx->wingAngle < 90.0f) {
        return 0;
    }
    if (ctx->gunPair == 0) {
        if (barrel == 0) {
            computeAttachPointTransform(ctx->mesh, "a_c", 0, buf[0], 0, 0);
            setActorGunBarrelDelay(ctx->object, 0.16666667f, 0);
        } else {
            computeAttachPointTransform(ctx->mesh, "a_c", 1, buf[0], 0, 0);
            ctx->gunPair ^= 1;
        }
    } else {
        if (barrel == 0) {
            computeAttachPointTransform(ctx->mesh, "b_d", 0, buf[0], 0, 0);
            setActorGunBarrelDelay(ctx->object, 0.16666667f, 0);
        } else {
            computeAttachPointTransform(ctx->mesh, "b_d", 1, buf[0], 0, 0);
            ctx->gunPair ^= 1;
        }
    }
    maxAimAngle = (gMissionDifficulty + ctx->tmpl->byType.gun.maxAimAngle)[0];
    if (maxAimAngle != 0.0f) {
        resolveNpcAttachmentPos(ctx->object, buf, 10.0f, maxAimAngle);
    }
    result = checkGunLineOfFire(ctx->object, buf[0], 0, &progress);
    if (result != 1) {
        return 0;
    }
    triggerCueWithSlotEffect(ctx->object, 2, buf[0], gShuttleShotScaleA, result, 10.0f, progress);
    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 18.0f, 0.3f, 0, 0x48, 0x6E, 0x28);
    return 0;
}

s32 fireShuttleGunsB(struct NpcContext *self, s32 barrel) {
    Mat4x3 buf;
    f32 progress;
    ShuttleCtx *ctx = self->ctx;
    f32 maxAimAngle;
    u8 result;

    if (ctx->wingAngle < 70.0f) {
        return 0;
    }
    if (ctx->gunPair == 0) {
        if (barrel == 0) {
            computeAttachPointTransform(ctx->mesh, "a_b", 0, buf[0], 0, 0);
            setActorGunBarrelDelay(ctx->object, 0.16666667f, 0);
        } else {
            computeAttachPointTransform(ctx->mesh, "a_b", 1, buf[0], 0, 0);
            ctx->gunPair ^= 1;
        }
    } else {
        if (barrel == 0) {
            computeAttachPointTransform(ctx->mesh, "c_d", 0, buf[0], 0, 0);
            setActorGunBarrelDelay(ctx->object, 0.16666667f, 0);
        } else {
            computeAttachPointTransform(ctx->mesh, "c_d", 1, buf[0], 0, 0);
            ctx->gunPair ^= 1;
        }
    }
    if (ctx->type == 1) {
        maxAimAngle = (gMissionDifficulty + ctx->tmpl->byType.gun.maxAimAngle)[0];
    } else {
        maxAimAngle = (gMissionDifficulty + ctx->tmpl->byType.twoGun.maxAimAngle)[0];
    }
    if (maxAimAngle != 0.0f) {
        resolveNpcAttachmentPos(ctx->object, buf, 10.0f, maxAimAngle);
    }
    result = checkGunLineOfFire(ctx->object, buf[0], 0, &progress);
    if (result != 1) {
        return 0;
    }
    triggerCueWithSlotEffect(ctx->object, 2, buf[0], gShuttleShotScaleB, result, 10.0f, progress);
    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 18.0f, 0.3f, 0, 0x48, 0x6E, 0x28);
    return 0;
}


s32 fireShuttleSecondary(struct NpcContext *self) {
    Mat4x3 buf;
    ShuttleSlotEvent event;
    f32 progress;
    ShuttleCtx *ctx = self->ctx;
    f32 maxAimAngle;
    s32 result;
    u16 cue;

    if (ctx->wingAngle < 70.0f) {
        return 0;
    }
    computeAttachPointTransform(ctx->mesh, "scnd", ctx->gunPair, buf[0], 0, 0);
    ctx->gunPair ^= 1;
    maxAimAngle = (gMissionDifficulty + ctx->tmpl->byType.twoGun.maxAimAngle)[0];
    if (maxAimAngle != 0.0f) {
        resolveNpcAttachmentPos(ctx->object, buf, 5.0f, maxAimAngle);
    }
    result = checkGunLineOfFire(ctx->object, buf[0], 1, &progress);
    if (result != 1) {
        return 0;
    }
    cue = triggerCueWithSlotEffect(ctx->object, 0xB, buf[0], gShuttleSecondaryShotScale, 0, 5.0f, progress);
    event.kind = 0;
    event.steerPeriod = 0.0f;
    event.lifetime = 0.0f;
    event.maxSpeed = 0.0f;
    event.avoidTerrain = result;
    event.turnRate = -1.0f;
    event.targetSlot = getActorTargetSlot(ctx->object);
    slotDispatcherIter(cue, 0xA, &event);
    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 18.0f, 0.3f, 0, 0x30, 0x78, 0x50);
    return 0;
}


#include "fp_asm_helpers.h"

void npcShuttleHandleDestruction(ShuttleCtx *ctx, s32 projectileSlot UNUSED, s32 shooterSlot UNUSED, s32 damageType) {
    f32 velocity[4];
    f32 position[3];
    f32 transform[12];
    f32 speed;
    f32 size;
    f32 scale;
    s32 count;
    s32 i;

    // the switch value shares the loop counter; with a separate variable the target's registers do not match
    i = (damageType == 0xC) * 2;
    switch (i) {
    case 0:
        spawnExplosionSprite(ctx->frame.m[0], ctx->radius * 4.0f);
        ctx->state = 4;
        zmemcpy(transform, &ctx->frame, 0x30);
        if (ctx->type == 0) {
            transform[9] = ctx->radius;
            transform[10] = ctx->radius;
            transform[11] = ctx->radius;
        } else {
            transform[9] = ctx->radius * 0.6f;
            transform[10] = ctx->radius * 0.6f;
            transform[11] = ctx->radius * 0.6f;
        }
        scale = ctx->radius;
        spawnShockwaveAtFrame(2, transform, 0, scale * 0.8f, scale * 1.2f, 0.5f);
        spawnDestructionEffectBurst(ctx->frame.m[0], 0xFFFF, 1.0f, 0.7f, 1.2f, 0.5f);
        count = (s16)((s16)rand() % 5) + 5;
        for (i = 0; i < count; i++) {
            randomDirectionInCone(position, velocity, ctx->radius * 0.5f, 0x87, 0, 0);
            position[0] += ctx->frame.m[0][0];
            position[1] += ctx->frame.m[0][1];
            position[2] += ctx->frame.m[0][2];
            scaleVec3ByRandomRange(velocity, 3.0f, 4.0f);
            speed = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.03125f * 5.0f) + 40.0f;
            size = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.0078125f) + 1.0f;
            spawnDebris1Npc(position, velocity, speed, size,
                            fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 213.33333f) + 0.3f);
        }
        break;
    case 1:
        ctx->state = 2;
        switch ((s16)rand() % 3) {
        case 0:
            spawnDestructionEffectBurst(ctx->frame.m[0], ((struct ShuttleObject *)ctx->object)->ownerSlot, 2.0f, 0.7f,
                                        1.2f, 1.5f);
            break;
        case 1:
            spawnDebrisSmokeEmitter(((struct ShuttleObject *)ctx->object)->ownerSlot, ctx, 0.6f, 20.0f, 3.0f);
            break;
        case 2:
            spawnDirectionalDebrisBurst(ctx->frame.m[0], ((struct ShuttleObject *)ctx->object)->ownerSlot, 1.0f, 0.5f,
                                        0.0f, 5.0f);
            break;
        }
        break;
    case 2:
    default:
        ctx->state = 2;
        break;
    }
    do {
        ctx->spinAxis[0] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
        ctx->spinAxis[1] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
        ctx->spinAxis[2] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
    } while (vec3Length(ctx->spinAxis) == 0.0f);
    normalize_vector(ctx->spinAxis);
    ctx->spinSpeed = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.0625f) + 4.0f;
}

/* Message 4 (draw). */
struct ShuttleDrawMsg {
    struct UnkRenderCtx *render;        /* 0x00 */
};

/* Message 5 (hit). */
struct ShuttleHitMsg {
    u16 projectileSlot;                 /* 0x00 */
    u16 shooterSlot;                    /* 0x02 */
    u16 damageType;                     /* 0x04 */
    u16 damage;                         /* 0x06 */
    f32 *hitPosVel;                     /* 0x08: hit position and velocity */
};

/* Message 9: the layout after the first word depends on the sub-kind at 0x18. */
struct ShuttleSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
        struct {
            u16 hi;
            u16 lo;
        } h;
    } value;                             /* 0x00: 1 to move the wings (0), waitTime (1), projectile and damage (6),
                                            path name (7), detail level (8) */
    union {
        s32 asInt;
        f32 asFloat;
    } arg1;                              /* 0x04: open the wings when not 0 (0), waitCountMin (1) */
    union {
        struct {
            u8 waitCountIdx;
            u8 waitBooleanIdx;
            u8 waitBooleanValue;
        } b;
        f32 asFloat;
    } arg2;                              /* 0x08: wing move time in seconds (0), setType1ActorParams bytes (1) */
    f32 rampTime;                       /* 0x0C */
    u8 rampRelative;                    /* 0x10 */
    u8 pad11[7];
    u8 subKind;                         /* 0x18 */
};

struct ShuttleNameMsg {
    char *name;
    u8 pad[0x18 - sizeof(char *)];
    u8 subKind;
};

/* Message 9 sub-kind 6: a message 5 (hit, same layout as ShuttleHitMsg) the shuttle sends itself. */
struct ShuttleEvent {
    u16 projectileSlot;
    u16 shooterSlot;
    u16 damageType;
    u16 damage;
    f32 *hitPosVel;
};

extern u8 gCinematicActive;
extern u8 D_main_bss_80138058[];
f32 cosf(f32);

/* Opens or folds the wings: wingPos runs between 0 and 1 at wingRate, wingAngle follows it on a cosine. */
static inline void shuttleWingFlap(ShuttleCtx *ctx, f32 dt) {
    if (ctx->wingRate > 0.0f) {
        ctx->wingPos += ctx->wingRate * dt;
        if (ctx->wingPos > 1.0f) {
            ctx->wingPos = 1.0f;
            ctx->wingRate = 0.0f;
        }
        ctx->wingAngle = (1.0f - (cosf(ctx->wingPos * 3.1415927f) + 1.0f) * 0.5f) * 110.0f;
    } else if (ctx->wingRate < 0.0f) {
        ctx->wingPos += ctx->wingRate * dt;
        if (ctx->wingPos < 0.0f) {
            ctx->wingPos = 0.0f;
            ctx->wingRate = 0.0f;
        }
        ctx->wingAngle = (1.0f - (cosf(ctx->wingPos * 3.1415927f) + 1.0f) * 0.5f) * 110.0f;
    }
}

static inline void shuttleBoneBegin(Mat4x3 m, struct ShuttleBone *bone) {
    setMat34Identity(m);
    if (bone->flags & 1) {
        translateMat34(m, -bone->pivot[0], -bone->pivot[1], -bone->pivot[2]);
    }
    if (bone->flags & 2) {
        applyScaleToMat3x4(m, bone->scale[0], bone->scale[1], bone->scale[2]);
    }
    if (bone->flags & 4) {
        rotateMat34ByQuat(m, bone->quat);
    }
}

static inline void shuttleBoneEnd(Mat4x3 m, struct ShuttleBone *bone) {
    if ((bone->flags & 9) == 9) {
        translateMat34(m, bone->offset[0] + bone->pivot[0], bone->offset[1] + bone->pivot[1],
                      bone->offset[2] + bone->pivot[2]);
    } else if ((bone->flags & 9) == 8) {
        translateMat34(m, bone->offset[0], bone->offset[1], bone->offset[2]);
    } else if (bone->flags & 1) {
        translateMat34(m, bone->pivot[0], bone->pivot[1], bone->pivot[2]);
    }
}

s32 npcShuttleUpdate(struct NpcContext *self, u16 msg, void *payload) {
    ShuttleCtx *ctx;
    struct ShuttleTmpl *tmpl;
    struct ShuttleParent *parent;
    char *name;
    u8 kind;
    u16 flags;
    f32 inv;
    f32 dt;
    /* The target's frame has three buffers shared by all messages: sp+0x28 (quaternion or position),
       sp+0x38 (rotated row, debris velocity or slot event) and sp+0x48 (smoke transform). */
    f32 v[4];
    union {
        struct ShuttleVec3 s;
        f32 v[3];
        struct ShuttleEvent ev;
    } u;
    f32 transform[12];

    ctx = self->ctx;
    switch (msg) {
    case 1:
    case 8:
        tmpl = payload;
        kind = 0;
        parent = payload;
        if (!(self->flags & 0x20)) {
            ctx->tmpl = payload;
            ctx->frame.m[0][0] = tmpl->pos[0];
            ctx->frame.m[0][1] = tmpl->pos[1];
            ctx->frame.m[0][2] = tmpl->pos[2];
            /* Integer add: a char * add puts the operands of the addu the other way round. */
            name = (char *)(tmpl->nameOffset + (s32)tmpl);
        } else {
            tmpl = parent->tmpl;
            ctx->tmpl = tmpl;
            if (parent->kind->kind == 3) {
                ctx->frame.row[0] = *parent->pos;
                name = parent->name;
            } else {
                name = "-";
                ctx->frame.m[0][0] = 0.0f;
                ctx->frame.m[0][1] = 0.0f;
                ctx->frame.m[0][2] = 0.0f;
            }
        }
        switch (tmpl->type) {
        case 0x24:
            kind = 0;
            ctx->mesh = instantiateHobObjectByName("imp_shuttle");
            break;
        case 0x2C:
            kind = 1;
            ctx->mesh = instantiateHobObjectByName("v_hls_hi");
            break;
        case 0x48:
            kind = 2;
            ctx->mesh = instantiateHobObjectByName("mshuttle");
            break;
        case 0x4D:
            kind = 3;
            ctx->mesh = instantiateHobObjectByName("raptor");
            break;
        }
        ctx->mesh->flags |= 0x40;
        ctx->mesh->lodDistances = gShuttleLodDistances;
        ctx->type = kind;
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0001f;
        inv = 1.0f / ctx->mesh->object_entry->afloat;
        ctx->scale = inv * tmpl->scale[0];
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1], inv * tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        if (ctx->type != 3) {
            ctx->wingA = (struct ShuttleHmNode *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "wngrot_a", (ctx->boneA = 0, (s32 *)&ctx->boneA));
            ctx->wingB = (struct ShuttleHmNode *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "wngrot_b", (ctx->boneB = 0, (s32 *)&ctx->boneB));
        }
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        ctx->slot0 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slot1 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x19 : 0x18], self);
        ctx->slot2 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 5 : 0], self);
        if (tmpl->wantsFourthSlot != 0) {
            ctx->slot3 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slot3 = 0xFFFF;
        }
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->tmpl->scale[0];
        createAndInitObject((struct ActorObject **)&ctx->object, 0, self, npcShuttleResetState,
                            msg == 1 ? NULL : (void *)parent);
        if (*name == '+') {
            initActorAsType4(ctx->object, name + 1, ctx->tmpl->pathSpeed, ctx->tmpl->pathTurnRate, ctx->tmpl->pathSkill);
            flags = (ctx->tmpl->noObstacleRays != 0) << 6;
            if (ctx->tmpl->noForwardProbe != 0) {
                flags |= 0x80;
            }
            updateActorFlags(ctx->object, flags, flags ^ 0xFFFF);
        } else if (*name != '-') {
            initActorAsType1(ctx->object, getLevelDatItemByName(name), ctx->tmpl->pathSpeed, ctx->tmpl->pathStartTime,
                             ctx->tmpl->pathOffsetDist, ctx->tmpl->pathOffsetAngle, 0.5f);
            ctx->state = 1;
            updateActorFlags(ctx->object, ctx->tmpl->levelPitch != 0 ? 0xA : 2, 0);
            if (tmpl->resetTilt != 0) {
                resetType1ActorTilt(ctx->object);
            }
        }
        ctx->outOfRange = 0;
        if (tmpl->wingsStartOpen == 0) {
            ctx->wingAngle = 0.0f;
            ctx->wingPos = 0.0f;
        } else {
            /* Needed to match: the identical arms are cross-jumped and the test deleted after register
               allocation, but kind stays live up to here (target registers s3-s8) and the block boundary
               keeps the 110.0f load and store before the 1.0f one. */
            if (kind != 3) {
                ctx->wingAngle = 110.0f;
            } else {
                ctx->wingAngle = 110.0f;
            }
            ctx->wingPos = 1.0f;
        }
        ctx->wingRate = 0.0f;
        if (ctx->type != 3) {
            ctx->audioOn = 1;
            sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 14.0f, 0.4f, 0xF, 0x39, 1, 0x78, 0x28);
        } else {
            ctx->audioOn = 1;
            sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 18.0f, 0.6f, 0xF, 0x53, 1, 0x7F, 0x28);
        }
        createMeshGlows(&ctx->dat, (void *)ctx->mesh);
        return 1;
    case 2:
        if (ctx->audioOn == 1) {
            sndRemoveEmitter((void *)ctx->audio);
        }
        initActorRenderDescriptorIfUninit(ctx->object, getNpcCurrentHealth(ctx->object) < 1, (void *)ctx->tmpl, 0,
                                          &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->object);
        releaseMeshGlows(&ctx->dat, ctx->mesh);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)payload;
        checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
        switch (ctx->state) {
        case 0:
            shuttleWingFlap(ctx, dt);
            break;
        case 1:
            dispatchEffectByActorType(ctx->object, dt);
            shuttleWingFlap(ctx, dt);
            switch (ctx->type) {
            case 0:
            case 1:
                updateActorTargetSelection(ctx->object, ctx->tmpl->targetMode, 6, dt);
                if (validateActorTargetLOS(ctx->object) == 1) {
                    tickActorGun(ctx->object, dt, 0.0f, 0);
                }
                break;
            case 2:
                {
                    struct ShuttleTmpl *t = ctx->tmpl;

                    updateActorTargetSelection(ctx->object, t->targetMode, t->byType.twoGun.targetAltMode, dt);
                    if (validateActorTargetLOS(ctx->object) == 1) {
                        tickActorGun(ctx->object, dt, 0.0f, 0);
                    }
                    if (evaluateTargetTrackingVisibility(ctx->object, (gMissionDifficulty + t->byType.twoGun.trackingParams)[1],
                                                         (gMissionDifficulty + t->byType.twoGun.trackingParams)[0]) == 1) {
                        tickActorGun(ctx->object, dt, 0.0f, 1);
                    }
                }
                break;
            }
            break;
        case 2:
            if (ctx->state == 2) {
                f32 ground;

                ctx->frame.m[0][0] += ctx->frame.m[3][0] * dt;
                ctx->frame.m[0][1] += ctx->frame.m[3][1] * dt;
                ctx->frame.m[0][2] += ctx->frame.m[3][2] * dt;
                if (spawnNpcAnchoredEffectSlot(ctx->object, dt, 100) == 1) {
                    ctx->state = 3;
                }
                ctx->frame.m[3][1] += dt * 2.2f;
                ground = sampleTerrainHeightAtWorldXz(ctx->frame.m[0][0], ctx->frame.m[0][2], D_main_bss_80138058, NULL);
                if (ground < ctx->frame.m[0][1]) {
                    ctx->frame.m[0][1] = ground;
                    ctx->state = 3;
                }
                quatFromAxisAngle(v, ctx->spinAxis, -ctx->spinSpeed);
                /* Needed to match: identical arms, deleted after register allocation; the label stops cse
                   from keeping &u in a saved register for both calls (target: addiu a2,sp,0x38 each time). */
                if (ctx->state == 3) {
                    rotateVec3ByQuat(v, ctx->frame.m[1], u.v);
                } else {
                    rotateVec3ByQuat(v, ctx->frame.m[1], u.v);
                }
                ctx->frame.row[1] = u.s;
                rotateVec3ByQuat(v, ctx->frame.m[2], u.v);
                ctx->frame.row[2] = u.s;
            }
            break;
        case 3:
            {
                f32 speed;
                f32 size;
                f32 scale;
                s32 count;
                s32 i;

                count = (s16)((s16)rand() % 5) + 5;
                for (i = 0; i < count; i++) {
                    randomDirectionInCone(v, u.v, ctx->radius * 0.5f, 0x5A, 0, 0);
                    v[0] += ctx->frame.m[0][0];
                    v[1] += ctx->frame.m[0][1];
                    v[2] += ctx->frame.m[0][2];
                    scaleVec3ByRandomRange(u.v, 3.0f, 4.0f);
                    speed = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.03125f * 5.0f) + 40.0f;
                    size = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.0078125f) + 1.0f;
                    spawnDebris1Npc(v, u.v, speed, size,
                                    fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 213.33333f) + 0.3f);
                }
                spawnDestructionEffectBurst(ctx->frame.m[0], 0xFFFF, 2.0f, 1.5f, 1.2f, 0.8f);
                spawnOrientedEffectIfBudgetOk((void *)ctx, NULL, 0, 2.5f, 1.0f);
                zmemcpy(transform, &ctx->frame, 0x30);
                if (ctx->type == 0) {
                    transform[9] = ctx->radius;
                    transform[10] = ctx->radius;
                    transform[11] = ctx->radius;
                } else {
                    transform[9] = ctx->radius * 0.6f;
                    transform[10] = ctx->radius * 0.6f;
                    transform[11] = ctx->radius * 0.6f;
                }
                scale = ctx->radius;
                spawnShockwaveAtFrame(2, transform, 0, scale * 0.8f, scale * 1.2f, 0.5f);
                spawnExplosionSprite(ctx->frame.m[0], ctx->radius * 4.0f);
                if (ctx->type != 3) {
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.3f, 0, 0x22, 0x7D, 0x50);
                } else {
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.8f, 0, 0x22, 0x7F, 0x50);
                }
            }
            /* fall through */
        case 4:
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (ctx->tmpl->despawnOutOfRange == 0 || isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0) {
            ctx->outOfRange = 0;
        } else if (++ctx->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        destroyObjectOwnedNpcSlot(ctx->object);
        if (ctx->dat.glowType != 0xFF) {
            advanceMeshGlowBlink(&ctx->dat, ctx->mesh, *(f32 *)payload);
        }
        return 1;
    case 4:
        {
            struct ShuttleDrawMsg *draw = payload;

            if (ctx->type != 3) {
                struct ShuttleBone *bone;
                f32 (*m)[3];

                bone = ctx->boneA;
                m = ctx->wingA->m;
                shuttleBoneBegin(m, bone);
                rotateMat34Z(m, ctx->wingAngle);
                shuttleBoneEnd(m, bone);
                bone = ctx->boneB;
                m = ctx->wingB->m;
                shuttleBoneBegin(m, bone);
                rotateMat34Z(m, -ctx->wingAngle);
                shuttleBoneEnd(m, bone);
            }
            buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
            if (submitMeshInstanceIfVisible(draw->render, ctx->mesh, ctx->frame.m[0], ctx->radius) != 0 &&
                ctx->dat.glowType != 0xFF) {
                queueMeshGlowsForDraw(&ctx->dat, (void *)ctx->mesh, (void *)draw);
            }
            if (ctx->audioOn == 1) {
                sndUpdateEmitter((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 0x6E);
            }
        }
        return 1;
    case 6:
        if (*(u16 *)payload != 0xFFFF) {
            f32 *p;
            f32 len;

            p = getNpcFrame(*(u16 *)payload);
            v[0] = ctx->frame.m[0][0] - p[0];
            v[1] = ctx->frame.m[0][1] - p[1];
            v[2] = ctx->frame.m[0][2] - p[2];
            len = vec3Length(v);
            if (len > 0.0f) {
                v[0] = v[0] / len * 0.2f;
                v[1] = v[1] / len * 0.2f;
                v[2] = v[2] / len * 0.2f;
                syncType1ActorFrameToAnchorIfZeroGate(ctx->object, v);
            }
        }
        return 1;
    case 5:
        {
            struct ShuttleHitMsg *hit = payload;

            if (getNpcCurrentHealth(ctx->object) > 0) {
                if (hit->hitPosVel != NULL) {
                    f32 s;

                    s = 0.2f;
                    vec3ExtrapolateFirstOrder(hit->hitPosVel, 0, v, s);
                    if (hit->damageType != 0xC) {
                        spawnCameraConeSparkBurst(v, 0.05f, s);
                        spawnExplosionSprite(v, s);
                    } else {
                        spawnRandomScaleColoredEffectAltVariant(v, 0.4f);
                    }
                }
                if (ctx->type != 3) {
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 18.0f, 0.1f, 0, 0x4F, 0x78, 0x50);
                } else {
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 20.0f, 0.3f, 0, 0x4F, 0x78, 0x50);
                }
                if (getObjectDetailLevel(ctx->object) == 1 && gCinematicActive == 0) {
                    func_mission_overlay_800EFD6C(500);
                }
                if (dealDamageToNpc(ctx->object, hit->damage) <= 0) {
                    npcShuttleHandleDestruction(ctx, hit->projectileSlot, hit->shooterSlot, hit->damageType);
                    unregisterAndFreeNpcSlot(ctx->slot0, self);
                    unregisterAndFreeNpcSlot(ctx->slot1, self);
                    unregisterAndFreeNpcSlot(ctx->slot2, self);
                    if (ctx->slot3 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot3, self);
                    }
                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                    {
                        struct ShuttleTmpl *t = ctx->tmpl;

                        datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                        t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                    }
                    tallyMidDetailObject(self);
                    setObjectFlagBit4((void *)self);
                }
            }
            if (hit->projectileSlot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->projectileSlot);
            }
        }
        return 1;
    case 9:
        {
            struct ShuttleSetMsg *set = payload;

            switch (set->subKind) {
            case 0:
                if (set->value.asInt == 1) {
                    /* open (arg1 != 0) or fold the wings over arg2 seconds. The sound is written in both
                       arms: cross-jumping merges the tails, so the division ends up after the join. */
                    if ((s32)set->arg1.asFloat == 0) {
                        ctx->wingRate = -1.0f / set->arg2.asFloat;
                        if (ctx->type != 3) {
                            sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 10.0f, 0.1f, 0, 0x50, 0x78,
                                             0x28);
                        }
                    } else {
                        ctx->wingRate = 1.0f / set->arg2.asFloat;
                        if (ctx->type != 3) {
                            sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 10.0f, 0.1f, 0, 0x50, 0x78,
                                             0x28);
                        }
                    }
                }
                break;
            case 1:
                setType1ActorParams(ctx->object, set->value.asFloat, set->arg2.b.waitBooleanIdx, set->arg2.b.waitBooleanValue,
                                    set->arg2.b.waitCountIdx, set->arg1.asInt);
                return 1;
            case 6:
                if (ctx->type != 2) {
                    u.ev.projectileSlot = set->value.h.hi;
                    u.ev.shooterSlot = 0xFFFF;
                    u.ev.damageType = 7;
                    u.ev.damage = set->value.h.lo;
                    u.ev.hitPosVel = 0;
                    slotDispatcherIter(self->slot, 5, (void *)&u.ev);
                }
                break;
            case 7:
                {
                    char *n = ((struct ShuttleNameMsg *)payload)->name;

                    if (*n == '+') {
                        initActorAsType4(ctx->object, n + 1, getActorSpeed(ctx->object),
                                         ctx->tmpl->pathTurnRate, ctx->tmpl->pathSkill);
                        flags = (ctx->tmpl->noObstacleRays != 0) << 6;
                        if (ctx->tmpl->noForwardProbe != 0) {
                            flags |= 0x80;
                        }
                        updateActorFlags(ctx->object, flags, flags ^ 0xFFFF);
                    }
                }
                return 1;
            case 8:
                if (getNpcCurrentHealth(ctx->object) > 0) {
                    unregisterAndFreeNpcSlot(ctx->slot1, self);
                    ctx->slot1 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0x17 : 0x16], self);
                    unregisterAndFreeNpcSlot(ctx->slot2, self);
                    ctx->slot2 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 7 : 9], self);
                    if (ctx->slot3 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot3, self);
                        if (ctx->tmpl->wantsFourthSlot != 0) {
                            ctx->slot3 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0xD : 0xC], self);
                        }
                    }
                    setObjectDetailLevel(ctx->object, set->value.asInt);
                }
                return 1;
            }
        }
        break;
    case 7:
        dispatchSlotAction5IfActive(self, payload);
        break;
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_shuttle", fake_func_800D4EC4);

/* Garbage words in the alignment padding after the last literal. */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x8FC30020\n"
        ".word 0x30624000\n"
        ".section .text\n");
#endif
