// Turret NPCs (level DAT items 0x0D, 0x1E, 0x28, 0x41, 0x42): the gun turret i_gtu_hi, i_mtu_hi, the megaturret,
// r_tur and b_ttu. TurretCtx is the per-NPC context and TurretTmpl the DAT record. npcTurretUpdate is the NPC
// handler: it turns the top and barrel toward the target (aimTurretAtTarget), animates the barrel
// recoil and plays the dying burst. npcTurretResetState installs the kind's fire callback
// (fireTurretTwinLasers, fireTurretGuidedShots, fireTurretSingleLaser or fireTurretLasersOrGuidedShots).
#include "common.h"

#include <stddef.h>

#include "factor5_list.h"
#include "main/npc_cues_emitters.h"
#include "main/streamed_voices_3d_audio.h"
#include "mission_overlay/npc_turret.h"
#include "PR/ultratypes.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/npc_slots.h"
#include "main/random_numbers.h"
#include "main/matrix_frame_math.h"
#include "main/random_effect_npcs.h"
#include "main/debris_npcs.h"
#include "main/explosion_effects.h"
#include "main/musyx_synth.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "levels.h"
#include "main/dat_file_loading.h"
#include "main/dat_npc_setup.h"

/* struct TurretCtx as npcTurretResetState sees it (same offsets, raw template pointer). */
struct NiObj;

typedef struct {
    u8 pad0[4];
    struct NiObj *obj;
} NiActor;

typedef struct {
    s16 id;
    s16 targetSlot;
    f32 steerPeriod;
    f32 lifetime;
    f32 maxSpeed;
    f32 turnRate;
    s8 avoidTerrain;
    u8 pad[0x20 - 0x15];
} ImpactSlotArgs; /* message 0xA (set homing parameters) to the fired cue; same layout as GuidedSetMsg */

#include "npc_common.h"

/* The level dat item a turret is placed from (type 0xD, 0x1E, 0x28, 0x41 or 0x42). */
struct TurretTmpl {
    u16 type;                              /* 0x00 */
    u8 pad02[0xE];
    f32 pos[3];                            /* 0x10 */
    f32 rot[3];                            /* 0x1C */
    f32 scale[3];                          /* 0x28 */
    u16 triggerZones[0x1C];                       /* 0x34 */
    union {
        s32 health[4];                     /* 0x6C: per difficulty */
        struct {
            s32 pad;
            struct ObjectiveCallArgs args;  /* 0x70: objective on death */
        } objective;
    } u6C;
    s32 unk88;                             /* 0x88 */
    s32 detail;                            /* 0x8C: detail level */
    s32 wantsFourthSlot;                   /* 0x90: take slot[3] */
    s32 targetMode;                            /* 0x94: to updateActorTargetSelection */
    /* 0x98: per-kind parameters. Per-difficulty values are read at [gMissionDifficulty + k] and overlap
       the following words. Kind 1 (fireTurretGuidedShots): shots left at [10 + d], twin-barrel flag [11],
       slot cue flag [12], cue time in frames at [13 + d], height limit (f) [14]. */
    union {
        s32 i[0x12];
        f32 f[0x12];
    } p;
};

typedef struct {
    Vec3f v;
} TurretVec3;

/* Rows: position, forward, up, velocity. */
union TurretFrame {
    Mat4x3 m;
    TurretVec3 row[4];
};

/* The turret NPC context (npcTurretUpdate). */
struct TurretCtx {
    union TurretFrame frame;               /* 0x00 */
    struct MeshInstance *mesh; /* 0x30 */
    struct TurretTmpl *tmpl;               /* 0x34 */
    void *obj;                             /* 0x38 */
    struct meshdef0_inner *mat[3];         /* 0x3C: top, barrel, rohr / barrels */
    struct meshdef0 *bone[3];              /* 0x48 */
    f32 scale;                             /* 0x54 */
    f32 radius;                            /* 0x58 */
    f32 yaw;                               /* 0x5C */
    f32 pitch;                             /* 0x60 */
    u16 slot[4];                           /* 0x64 */
    s32 outOfRange;                        /* 0x6C */
    s16 kind;                              /* 0x70: 0 gun, 1 mega, 2 megaturret, 3 r_tur, 4 b_ttu */
    s16 state;                             /* 0x72: 0 start, 1 active, 2 dying, 3 destroyed */
    u16 barrel;                            /* 0x74: alternating barrel */
    u8 pad76[2];
    f32 turnRate;                          /* 0x78 */
    f32 recoilT;                           /* 0x7C */
    f32 recoil;                            /* 0x80 */
    f32 timer;                             /* 0x84 */
    s32 bursts;                            /* 0x88 */
    u8 audio[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u16 pitchBend;                           /* 0xD0 */
    u8 audioActive;                        /* 0xD2 */
};

struct NiObj {
    u8 pad0[offsetof(struct TurretCtx, tmpl)];
    u8 *tmpl;
    void *obj;
    u8 pad3C[offsetof(struct TurretCtx, kind) - offsetof(struct TurretCtx, obj) - sizeof(void *)];
    s16 kind;
    s16 state;
    s16 barrel;
    u8 pad76[2];
    f32 turnRate;
    f32 recoilT;
    s32 recoil;
    s32 timer;
};

/* The object passed to the initActorGun callbacks. */
struct TurretOwner {
    u8 pad0[4];
    struct TurretCtx *ctx;
};

extern s32 gMissionDifficulty;
extern f32 gTurretShotScale[];
extern char strTurretAttachA[];


void npcTurretResetState(NiActor *self) {
    struct NiObj *ctx = self->obj;
    u8 *tmpl;

    if (setNpcHealth(ctx->obj, (s32 *)(ctx->tmpl + 0x6C), ctx->tmpl) > 0) {
        ctx->state = 0;
    } else {
        ctx->state = 3;
    }
    ctx->timer = 0;
    ctx->recoil = 0;
    ctx->barrel = 0;
    ctx->recoilT = 1.0f;
    ctx->turnRate = *(f32 *)(gMissionDifficulty * 4 + ctx->tmpl + 0x9C);
    initActorTargeting(ctx->obj, *(f32 *)(ctx->tmpl + gMissionDifficulty * 4 + 0x98),
                          *(f32 *)(ctx->tmpl + gMissionDifficulty * 4 + 0xA0),
                          *(f32 *)(ctx->tmpl + gMissionDifficulty * 4 + 0xA4),
                          *(f32 *)(ctx->tmpl + gMissionDifficulty * 4 + 0xA8));
    setObjectDetailLevel(ctx->obj, *(s32 *)(ctx->tmpl + 0x8C));
    switch (ctx->kind) {
        case 1:
            tmpl = ctx->tmpl;
            initActorGun(ctx->obj, *(f32 *)(tmpl + 0xAC), *(f32 *)(tmpl + 0xB0), *(f32 *)(tmpl + 0xB4),
                                    *(f32 *)(tmpl + 0xB8), fireTurretGuidedShots, 0, 5.0f, 50.0f,
                                    *(f32 *)(gMissionDifficulty * 4 + tmpl + 0xBC));
            break;
        case 3:
            tmpl = ctx->tmpl;
            initActorGun(ctx->obj, *(f32 *)(tmpl + 0xAC), *(f32 *)(tmpl + 0xB0), *(f32 *)(tmpl + 0xB4),
                                    *(f32 *)(tmpl + 0xB8), fireTurretSingleLaser, 0, 10.0f, 15.0f,
                                    *(f32 *)(gMissionDifficulty * 4 + tmpl + 0xBC));
            break;
        case 4:
            tmpl = ctx->tmpl;
            initActorGun(ctx->obj, *(f32 *)(tmpl + 0xAC), *(f32 *)(tmpl + 0xB0), *(f32 *)(tmpl + 0xB4),
                                    *(f32 *)(tmpl + 0xB8), fireTurretLasersOrGuidedShots, 0, 10.0f, 50.0f,
                                    *(f32 *)(gMissionDifficulty * 4 + tmpl + 0xBC));
            break;
        default:
            tmpl = ctx->tmpl;
            initActorGun(ctx->obj, *(f32 *)(tmpl + 0xAC), *(f32 *)(tmpl + 0xB0), *(f32 *)(tmpl + 0xB4),
                                    *(f32 *)(tmpl + 0xB8), fireTurretTwinLasers, 0, 10.0f, 15.0f,
                                    *(f32 *)(gMissionDifficulty * 4 + tmpl + 0xBC));
            break;
    }
}

s32 fireTurretTwinLasers(u8 *self) {
    Mat4x3 emitA;
    Mat4x3 emitB;
    Mat4x3 matrix;
    f32 progressA;
    f32 progressB;
    s32 stateA;
    s32 stateB;
    u8 *npc;

    npc = (u8 *)((struct TurretOwner *)self)->ctx;
    computeAttachPointTransform(((struct TurretCtx *)npc)->mesh, "a_b", 0, emitA[0], matrix, 0);
    computeAttachPointTransform(((struct TurretCtx *)npc)->mesh, "a_b", 1, emitB[0], matrix, 1);
    generatePerpEmitDirectionWithJitter(((struct TurretCtx *)npc)->obj, emitA[0], 0);
    generatePerpEmitDirectionWithJitter(((struct TurretCtx *)npc)->obj, emitB[0], 1);
    stateA = checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitA[0], 0, &progressA);
    if (stateA == 1) {
        stateB = checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitB[0], 0, &progressB);
        if (stateB == stateA) {
            triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 2, emitA[0], gTurretShotScale, stateB, 10.0f, progressA);
            triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 2, emitB[0], gTurretShotScale, 0, 10.0f, progressB);
            *(s32 *)&((struct TurretCtx *)npc)->recoilT = 0;
            sndAddEmitter(0, (struct SndFVector *)npc, (struct SndFVector *)((struct TurretCtx *)npc)->frame.m[3], 18.0f, 0.5f, 0, 0x16, 0x7F, 0x28);
        }
    }
    return 0;
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_turret", strTurretAttachA);

void spawnTerrainPointLightColored(f32 *, u8);

s32 fireTurretGuidedShots(struct TurretOwner *self) {
    ImpactSlotArgs args;
    Mat4x3 emitA;
    Mat4x3 emitB;
    Mat4x3 matrix;
    f32 progressA;
    f32 progressB;
    struct TurretCtx *ctx;
    struct TurretTmpl *tmpl;
    s32 *shots;
    s32 v;
    s32 left;
    s32 result;
    s32 idA;
    s32 idB;

    ctx = self->ctx;
    tmpl = ctx->tmpl;
    if (((f32 *)getObjectMeshTransformOrLocal(ctx->obj, emitA))[1] > tmpl->p.f[14] * 0.25f) {
        return 0;
    }
    shots = &tmpl->p.i[gMissionDifficulty + 10];
    v = *shots;
    result = 0;
    if (v <= 0) {
        return result;
    }
    /* A new variable for the decremented count: reusing v makes gcc use bnezl. */
    if (tmpl->p.i[11] == 0) {
        left = v - 2;
    } else {
        left = v - 1;
    }
    *shots = left;
    if (left <= 0) {
        result = 1;
    }
    args.id = 0;
    idB = 0xFFFF;
    args.targetSlot = getActorTargetSlot(ctx->obj);
    args.steerPeriod = (f32)(gMissionDifficulty + tmpl->p.i)[13] * 0.033333335f;
    args.lifetime = 0.0f;
    args.maxSpeed = 0.0f;
    args.turnRate = -1.0f;
    args.avoidTerrain = 2;
    computeAttachPointTransform(ctx->mesh, "a_b", 0, emitA[0], matrix, 0);
    computeAttachPointTransform(ctx->mesh, "a_b", 1, emitB[0], matrix, 1);
    generatePerpEmitDirectionWithJitter(ctx->obj, emitA[0], 0);
    generatePerpEmitDirectionWithJitter(ctx->obj, emitB[0], 1);
    idA = idB;
    if (tmpl->p.i[11] == 0) {
        if (checkGunLineOfFire(ctx->obj, emitA[0], 0, &progressA) == 1) {
            idA = triggerCueWithSlotEffect(ctx->obj, 0xB, emitA[0], NULL, 0, 5.0f, progressA);
            spawnTerrainPointLightColored(emitA[0], 0x80);
        }
        if (checkGunLineOfFire(ctx->obj, emitB[0], 0, &progressB) == 1) {
            idB = triggerCueWithSlotEffect(ctx->obj, 0xB, emitB[0], NULL, 0, 5.0f, progressB);
            spawnTerrainPointLightColored(emitB[0], 0x80);
        }
    } else {
        ctx->barrel ^= 1;
        if (ctx->barrel != 0) {
            if (checkGunLineOfFire(ctx->obj, emitA[0], 0, &progressA) == 1) {
                idA = triggerCueWithSlotEffect(ctx->obj, 0xB, emitA[0], NULL, 0, 5.0f, progressA);
                spawnTerrainPointLightColored(emitA[0], 0x80);
            }
        } else if (checkGunLineOfFire(ctx->obj, emitB[0], 0, &progressB) == 1) {
            idA = triggerCueWithSlotEffect(ctx->obj, 0xB, emitB[0], NULL, 0, 5.0f, progressB);
            spawnTerrainPointLightColored(emitB[0], 0x80);
        }
    }
    if (tmpl->p.i[12] != 0) {
        if ((u16)idA != 0xFFFF) {
            slotDispatcherIter(idA & 0xFFFF, 0xA, (void *)&args);
        }
        if ((u16)idB != 0xFFFF) {
            slotDispatcherIter(idB & 0xFFFF, 0xA, (void *)&args);
        }
    }
    if ((u16)idA != 0xFFFF || (u16)idB != 0xFFFF) {
        sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 19.0f, 0.5f, 0, 0x30,
                         0x7F, 0x28);
    }
    return result;
}

s32 fireTurretLasersOrGuidedShots(u8 *self) {
    Mat4x3 emitA;
    Mat4x3 emitB;
    Mat4x3 matrix;
    ImpactSlotArgs args;
    f32 progressA;
    f32 progressB;
    u8 *npc;
    u8 *tmpl;
    s32 stateA;
    s32 stateB;
    s32 idA;
    s32 idB;
    s32 *shots;
    s32 v;

    npc = (u8 *)((struct TurretOwner *)self)->ctx;
    tmpl = (u8 *)((struct TurretCtx *)npc)->tmpl;
    if (*(s32 *)(tmpl + 0xC0) == 0) {
        computeAttachPointTransform(((struct TurretCtx *)npc)->mesh, "a_b", 0, emitA[0], matrix, 0);
        computeAttachPointTransform(((struct TurretCtx *)npc)->mesh, "a_b", 1, emitB[0], matrix, 1);
        generatePerpEmitDirectionWithJitter(((struct TurretCtx *)npc)->obj, emitA[0], 0);
        generatePerpEmitDirectionWithJitter(((struct TurretCtx *)npc)->obj, emitB[0], 1);
        stateA = checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitA[0], 0, &progressA) & 0xFF;
        if (stateA != 1) {
            return 0;
        }
        stateB = checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitB[0], 0, &progressB) & 0xFF;
        if (stateB != stateA) {
            return 0;
        }
        triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 2, emitA[0], gTurretShotScale, stateB, 10.0f, progressA);
        triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 2, emitB[0], gTurretShotScale, 0, 10.0f, progressB);
        sndAddEmitter(0, (struct SndFVector *)npc, (struct SndFVector *)((struct TurretCtx *)npc)->frame.m[3], 18.0f, 0.5f, 0, 0x16, 0x7F, 0x28);
        return 0;
    } else {
        if (*(f32 *)(getObjectMeshTransformOrLocal(((struct TurretCtx *)npc)->obj, emitA) + 4) > *(f32 *)(tmpl + 0xD4) * 0.25f) {
            return 0;
        }
        shots = (s32 *)&tmpl[gMissionDifficulty * 4 + 0xC4];
        v = *shots;
        if (v <= 0) {
            return 0;
        }
        if (*(s32 *)(tmpl + 0xC8) == 0) {
            *shots = v - 2;
        } else {
            *shots = v - 1;
        }
        args.id = 0;
        idB = 0xFFFF;
        args.targetSlot = getActorTargetSlot(((struct TurretCtx *)npc)->obj);
        args.steerPeriod = (f32)*(s32 *)&tmpl[gMissionDifficulty * 4 + 0xD0] * 0.033333335f;
        args.lifetime = 0.0f;
        args.maxSpeed = 0.0f;
        args.turnRate = -1.0f;
        args.avoidTerrain = 2;
        computeAttachPointTransform(((struct TurretCtx *)npc)->mesh, "a_b", 0, emitA[0], matrix, 0);
        computeAttachPointTransform(((struct TurretCtx *)npc)->mesh, "a_b", 1, emitB[0], matrix, 1);
        generatePerpEmitDirectionWithJitter(((struct TurretCtx *)npc)->obj, emitA[0], 0);
        generatePerpEmitDirectionWithJitter(((struct TurretCtx *)npc)->obj, emitB[0], 1);
        idA = idB;
        if (*(s32 *)(tmpl + 0xC8) == 0) {
            if ((checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitA[0], 0, &progressA)) == 1) {
                idA = triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 0xB, emitA[0], NULL, 0, 5.0f, progressA);
            }
            if ((checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitB[0], 0, &progressB)) == 1) {
                idB = triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 0xB, emitB[0], NULL, 0, 5.0f, progressB);
            }
        } else {
            ((struct TurretCtx *)npc)->barrel ^= 1;
            if (((struct TurretCtx *)npc)->barrel != 0) {
                if ((checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitA[0], 0, &progressA)) == 1) {
                    idA = triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 0xB, emitA[0], NULL, 0, 5.0f, progressA);
                }
            } else if ((checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emitB[0], 0, &progressB)) == 1) {
                idA = triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 0xB, emitB[0], NULL, 0, 5.0f, progressB);
            }
        }
        if (*(s32 *)(tmpl + 0xCC) != 0) {
            if ((u16)idA != 0xFFFF) {
                slotDispatcherIter(idA & 0xFFFF, 0xA, &args);
            }
            if ((u16)idB != 0xFFFF) {
                slotDispatcherIter(idB & 0xFFFF, 0xA, &args);
            }
        }
        if ((u16)idA != 0xFFFF || (u16)idB != 0xFFFF) {
            sndAddEmitter(0, (struct SndFVector *)npc, (struct SndFVector *)((struct TurretCtx *)npc)->frame.m[3], 19.0f, 0.5f, 0, 0x30, 0x7F, 0x28);
        }
    }
    return 0;
}

/* Turret pitch limits per kind: above 180 degrees (up) and below (down). */
typedef struct {
    f32 up;
    f32 down;
} TurretPitchLimit;

TurretVec3 gTurretForwardAxis = { { 0.0f, 0.0f, 1.0f } };
f32 gTurretShotScale[3] = { 2.0f, 2.0f, 4.0f };
f32 gTurretAimHeightOffsets[5] = { 18.0f, 18.4053f, 20.5f, 19.0f, 22.0f };
TurretPitchLimit gTurretPitchLimits[5] = { { 45.0f, 0.0f }, { 45.0f, 0.0f }, { 45.0f, -20.0f }, { 5.0f, -5.0f }, { 45.0f, -45.0f } };
f32 D_mission_overlay_8010A5F4 = 0.0f;
u32 D_mission_overlay_8010A5F8[2] = { 0x8FC30030, 0x8C6200B8 };


static inline f32 turretSignedYaw(TurretVec3 *v) {
    TurretVec3 cross;
    TurretVec3 ref;
    TurretVec3 cur;
    f32 angle;

    angle = acosfApprox(vec3Dot(gTurretForwardAxis.v, v->v) /
                                 (vec3Length(gTurretForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    ref = gTurretForwardAxis;
    ref.v[1] = 0.0f;
    cur = *v;
    cur.v[1] = 0.0f;
    vec3Cross(cross.v, ref.v, cur.v);
    if (0.0f <= cross.v[1]) {
        return angle;
    }
    return -angle;
}

static inline f32 turretSignedPitch(TurretVec3 *v) {
    f32 angle;

    angle = acosfApprox(vec3Dot(gTurretForwardAxis.v, v->v) /
                                 (vec3Length(gTurretForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    if (v->v[1] <= 0.0f) {
        return angle;
    }
    return -angle;
}

void aimTurretAtTarget(struct TurretCtx *ctx, f32 dt) {
    TurretVec3 saved;
    Mat4x3 m;
    TurretVec3 dir;
    TurretVec3 local;
    TurretVec3 rel;
    Mat4x3 meshBuf;
    Mat4x3 m2;
    Mat4x3 inv;
    u8 hasLos;
    u8 turningFast;
    f32 angle;
    f32 limit;
    f32 result;

    saved = ctx->frame.row[1];
    buildRotationMatrixX(m, ctx->pitch);
    rotateMat34Y(m, ctx->yaw + 180.0f);
    transformVec3ByMat34(m, saved.v, ctx->frame.m[1]);
    hasLos = 0;
    if (isPendingChildNpcActive(ctx->obj) == 1) {
        hasLos = computeActorAnchorDeltaAfterLOS(ctx->obj) == 1;
    }
    ctx->frame.row[1] = saved;
    if (hasLos == 1) {
        TurretVec3 axis;
        f32 quat[4];
        void *target;

        target = getObjectMeshTransformOrLocal(ctx->obj, meshBuf);
        /* Two calls (cross-jumped into one): float literals in an argument register become lui immediates. */
        if (ctx->kind != 1) {
            predictTargetLeadPosition(ctx->frame.m[0], target, 10.0f, rel.v);
        } else {
            predictTargetLeadPosition(ctx->frame.m[0], target, 5.0f, rel.v);
        }
        buildMat34FromFrame(m2, ctx->frame.m, 1.0f);
        mat3x3InverseInto(inv, m2);
        transformVec3ByMat34(inv, rel.v, local.v);
        local.v[1] += gTurretAimHeightOffsets[ctx->kind] * ctx->scale;
        vec3NormalizeInto(dir.v, local.v);
        buildRotationMatrixX(m2, ctx->pitch + 180.0f);
        rotateMat34Y(m2, ctx->yaw);
        transformVec3ByMat34(m2, gTurretForwardAxis.v, local.v);
        angle = acosfApprox(vec3Dot(local.v, dir.v)) * 57.29578f;
        if (angle > 0.001f) {
            turningFast = 0;
            if (angle > 10.0f) {
                turningFast = 1;
            }
            limit = ctx->turnRate * (dt * 30.0f);
            if (limit < angle) {
                angle = limit;
            }
            vec3Cross(axis.v, local.v, dir.v);
            normalize_vector(axis.v);
            quatFromAxisAngle(quat, axis.v, angle);
            rotateVec3ByQuat(quat, local.v, dir.v);
            axis.v[1] = 0.0f;
            axis.v[0] = dir.v[0];
            axis.v[2] = dir.v[2];
            angle = turretSignedYaw(&axis);
            buildRotationMatrixY(m2, -angle + 180.0f);
            transformVec3ByMat34(m2, dir.v, axis.v);
            axis.v[0] = 0.0f;
            ctx->yaw = angle + 180.0f;
            result = turretSignedPitch(&axis);
            ctx->pitch = result + 180.0f;
            if (ctx->pitch > 180.0f) {
                if (gTurretPitchLimits[ctx->kind].up < 360.0f - ctx->pitch) {
                    ctx->pitch = 360.0f - gTurretPitchLimits[ctx->kind].up;
                }
            } else if (-ctx->pitch < gTurretPitchLimits[ctx->kind].down) {
                ctx->pitch = -gTurretPitchLimits[ctx->kind].down;
            }
            if (turningFast) {
                if (ctx->audioActive == 0) {
                    ctx->audioActive = 1;
                    ctx->pitchBend = 0x2000;
                    sndAddEmitterEx((struct SndEmitter *)ctx->audio, (struct SndFVector *)ctx,
                                            (struct SndFVector *)ctx->frame.m[3], 8.0f, 0.1f, 7, 0x27, 1, 100, 0x28);
                }
                return;
            }
        }
        if (ctx->audioActive == 1) {
            ctx->audioActive = 0;
            sndRemoveEmitter((struct SndEmitter *)ctx->audio);
        }
    }
}

void swapTurretToDestroyedModel(struct TurretCtx *npc) {
    struct TurretTmpl *tmpl;

    releaseMeshInstance(npc->mesh);
    switch (npc->kind) {
        case 2:
            npc->mesh = instantiateHobObjectByName("megaturdst");
            break;
        case 3:
            npc->mesh = instantiateHobObjectByName("r_tur_dst");
            break;
        case 4:
            npc->mesh = instantiateHobObjectByName("b_ttu_dst");
            break;
        default:
            npc->mesh = instantiateHobObjectByName("i_gtu_hi_dst");
            break;
    }
    tmpl = npc->tmpl;
    buildScaleMat34(npc->mesh->meshdef0[0].mtx, tmpl->scale[0], tmpl->scale[1], tmpl->scale[2]);
    rotateMat34X(npc->mesh->meshdef0[0].mtx, tmpl->rot[0]);
    rotateMat34Y(npc->mesh->meshdef0[0].mtx, tmpl->rot[1]);
    rotateMat34Z(npc->mesh->meshdef0[0].mtx, tmpl->rot[2]);
    translateMat34(npc->mesh->meshdef0[0].mtx, npc->frame.m[0][0], npc->frame.m[0][1], npc->frame.m[0][2]);
}

/* Message 4. */
struct TurretDrawMsg {
    struct UnkRenderCtx *render;
};

/* Message 5. */
struct TurretHitMsg {
    u16 slot;   /* 0x00: projectile NPC slot */
    u8 pad2[4];
    u16 damage; /* 0x06 */
};

/* Message 9. */
struct TurretSetMsg {
    s32 level;  /* 0x00: detail level for sub-kind 8 */
    u8 pad4[0x14];
    u8 kind;    /* 0x18 */
};

/* Message 11. */
struct TurretTypeMsg {
    u16 unk0;
    u16 type;   /* 0x02 */
};

extern u8 gTurretFireEnabled[];

#include "fp_asm_helpers.h"

/* Rotates the forward row by the aim angles for the line-of-sight test, then restores it. A statement
   expression: its locals are freed afterwards (the dying burst reuses their stack slots) while their
   addresses stay in registers, unlike the locals of an inline function. */
#define TURRET_AIM_HAS_LOS(ctx)                               \
    ({                                                        \
        TurretVec3 saved_;                                    \
        Mat4x3 m_;                                            \
        u8 los_;                                              \
                                                              \
        saved_ = (ctx)->frame.row[1];                         \
        buildRotationMatrixX(m_, (ctx)->pitch);           \
        rotateMat34Y(m_, (ctx)->yaw + 180.0f);  \
        transformVec3ByMat34(m_, saved_.v, (ctx)->frame.m[1]); \
        los_ = validateActorTargetLOS((ctx)->obj);            \
        (ctx)->frame.row[1] = saved_;                         \
        los_;                                                 \
    })


static inline void turretBoneBegin(Mat4x3 m, struct meshdef0 *bone) {
    setMat34Identity(m);
    if (bone->flags & 1) {
        translateMat34(m, -bone->somevector0[0], -bone->somevector0[1], -bone->somevector0[2]);
    }
    if (bone->flags & 2) {
        applyScaleToMat3x4(m, bone->somevector1[0], bone->somevector1[1], bone->somevector1[2]);
    }
    if (bone->flags & 4) {
        rotateMat34ByQuat(m, bone->somequat0);
    }
}

static inline void turretBoneEnd(Mat4x3 m, struct meshdef0 *bone) {
    if ((bone->flags & 9) == 9) {
        translateMat34(m, bone->somevector2[0] + bone->somevector0[0], bone->somevector2[1] + bone->somevector0[1],
                      bone->somevector2[2] + bone->somevector0[2]);
    } else if ((bone->flags & 9) == 8) {
        translateMat34(m, bone->somevector2[0], bone->somevector2[1], bone->somevector2[2]);
    } else if (bone->flags & 1) {
        translateMat34(m, bone->somevector0[0], bone->somevector0[1], bone->somevector0[2]);
    }
}

s32 npcTurretUpdate(struct NpcContext *self, u16 msg, void *payload) {
    struct TurretCtx *ctx;
    struct TurretDrawMsg *draw;
    f32 step;
    struct TurretTmpl *tmpl;
    char *name;
    char *n0;
    char *n1;
    char *n2;
    s16 kind; /* s16: the switches on it work on a copy (move a0,s4) */
    s32 health;
    s32 k;
    s32 i;
    s32 n;
    f32 inv;
    f32 dt;
    f32 speed;
    f32 size;

    ctx = self->ctx;
    switch (msg) {
    case 1:
        tmpl = payload;
        switch (tmpl->type) {
        default:
        case 0xD:
            kind = 0;
            break;
        case 0x1E:
            kind = 1;
            break;
        case 0x28:
            kind = 2;
            break;
        case 0x41:
            kind = 3;
            break;
        case 0x42:
            kind = 4;
            break;
        }
        ctx->tmpl = tmpl;
        health = *(gMissionDifficulty + tmpl->u6C.health);
        switch (kind) {
        default:
            if (health > 0) {
                name = "i_gtu_hi";
            } else {
                name = "i_gtu_hi_dst";
            }
            break;
        case 1:
            if (health > 0) {
                name = "i_mtu_hi";
            } else {
                name = "i_gtu_hi_dst";
            }
            break;
        case 2:
            if (health > 0) {
                name = "megaturret";
            } else {
                name = "megaturdst";
            }
            break;
        case 3:
            if (health > 0) {
                name = "r_tur_hi";
            } else {
                name = "r_tur_dst";
            }
            break;
        case 4:
            if (health > 0) {
                name = "b_ttu_hi";
            } else {
                name = "b_ttu_dst";
            }
            break;
        }
        ctx->mesh = instantiateHobObjectByName(name);
        ctx->frame.m[0][0] = tmpl->pos[0];
        ctx->frame.m[0][1] = tmpl->pos[1];
        ctx->frame.m[0][2] = tmpl->pos[2];
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        inv = 1.0f / ctx->mesh->object_entry->afloat;
        ctx->scale = inv * tmpl->scale[0];
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, tmpl->scale[0], tmpl->scale[1], tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        if (health > 0) {
            ctx->slot[0] = linkNpcIntoChain(gNpcCategoryHeads[14], self);
            ctx->slot[1] = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detail == 1 ? 0x17 : 0x16], self);
            if (kind == 0 || kind >= 3) {
                n0 = "top_tran";
                n1 = "barrel_t";
                n2 = "rohr_tra";
            } else {
                n0 = "top_tran";
                n1 = "barrel_t";
                n2 = "barrels";
            }
            ctx->mat[0] = (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, n0, (ctx->bone[0] = 0, (s32 *)&ctx->bone[0]));
            ctx->mat[1] = (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, n1, (ctx->bone[1] = 0, (s32 *)&ctx->bone[1]));
            ctx->mat[2] = (struct meshdef0_inner *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, n2, (ctx->bone[2] = 0, (s32 *)&ctx->bone[2]));
            ctx->slot[2] = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detail == 1 ? 6 : 8], self);
            if (tmpl->wantsFourthSlot != 0) {
                ctx->slot[3] = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detail == 1 ? 0xD : 0xC], self);
            } else {
                ctx->slot[3] = 0xFFFF;
            }
        } else {
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
        }
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        ctx->kind = kind;
        createAndInitObject((struct ActorObject **)&ctx->obj, 0, self, (void *)npcTurretResetState, NULL);
        ctx->yaw = 0.0f;
        ctx->pitch = 0.0f;
        ctx->outOfRange = 0;
        ctx->audioActive = 0;
        break;
    case 2:
        if (ctx->audioActive == 1) {
            ctx->audioActive = 0;
            sndRemoveEmitter((struct SndEmitter *)ctx->audio);
        }
        initActorRenderDescriptorIfUninit(ctx->obj, 0, (struct UnkActorRenderDesc *)ctx->tmpl, 0,
                                          &ctx->tmpl->u6C.objective.args);
        clearPendingAndDestroyChildNpc(&ctx->obj);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)payload;
        ctx->timer -= dt;
        switch (ctx->state) {
        case 0:
            updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, 6, 10.0f);
            ctx->state = 1;
            break;
        case 1:
            k = 0;
            switch (ctx->kind) {
            case 0:
                k = 0;
                break;
            case 1:
                k = 1;
                break;
            case 2:
                k = 2;
                break;
            case 3:
                k = 4;
                break;
            case 4:
                k = 5;
                break;
            }
            if (gTurretFireEnabled[k] == 1) {
                updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, 6, dt);
                ctx->state = 1;
                aimTurretAtTarget(ctx, dt);
                if (TURRET_AIM_HAS_LOS(ctx) != 0) {
                    tickActorGun(ctx->obj, dt, 0.0f, 0);
                }
            }
            break;
        case 2:
            ctx->timer -= dt;
            if (ctx->timer <= 0.0) {
                TurretVec3 pos;

                ctx->timer = fabsfAsm(((rand() & 0x7F) - 64.0f) / 800.0f) + 0.1f;
                pos.v[0] = ctx->frame.m[0][0] + ((rand() & 0x7F) - 64.0f) / 400.0f * 4.0f;
                pos.v[1] = ctx->frame.m[0][1] - fabsfAsm(((rand() & 0x7F) - 64.0f) / 320.0f * 4.0f);
                pos.v[2] = ctx->frame.m[0][2] + ((rand() & 0x7F) - 64.0f) / 400.0f * 4.0f;
                spawnRandomScaleEffectDefault(&pos);
                sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 24.0f, 0.5f, 0,
                                 0x2A, 0x7F, 0x50);
                if (--ctx->bursts <= 0) {
                    TurretVec3 at;
                    TurretVec3 vel;

                    spawnExplosionSprite(ctx, ctx->radius * 3.0f);
                    spawnTerrainPointLight(ctx->frame.m[0]);
                    sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 25.0f, 0.8f,
                                     0, 0x26, 0x7F, 0x5A);
                    ctx->state = 3;
                    swapTurretToDestroyedModel(ctx);
                    self->mesh = 0;
                    unregisterAndFreeNpcSlot(ctx->slot[0], self);
                    /* Written out: an inline random-modulo helper keeps the divisor in a register (div). */
                    if (ctx->kind != 2) {
                        n = (s16)((s16)rand() % 4) + 3;
                    } else {
                        n = (s16)((s16)rand() % 3) + 5;
                    }
                    for (i = 0; i < n; i++) {
                        randomDirectionInCone(at.v, vel.v, ctx->radius * 0.5f, 0x3C, 0, 0);
                        at.v[0] += ctx->frame.m[0][0];
                        at.v[1] += ctx->frame.m[0][1];
                        at.v[2] += ctx->frame.m[0][2];
                        scaleVec3ByRandomRange(vel.v, 3.0f, 4.0f);
                        /* The third value is computed in the call: a variable shared by both branches would
                           force it into one register, while the target uses $f2 in one branch and $f0 in the
                           other. */
                        if (ctx->kind != 2) {
                            speed = fabsfAsm(((rand() & 0x7F) - 64.0f) / 12.8f);
                            speed += 12.0f;
                            size = fabsfAsm(((rand() & 0x7F) - 64.0f) / 42.666668f);
                            size += 2.0f;
                            spawnDebris1Npc(&at, &vel, speed, size, fabsfAsm(((rand() & 0x7F) - 64.0f) / 213.33333f) + 0.3f);
                        } else {
                            speed = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.125f);
                            speed += 18.0f;
                            /* The loop note keeps the 3.0f add ahead of the next rand() call (it fills that
                               call's delay slot); without it sched1 sinks the add below the call. */
                            do {
                                size = fabsfAsm(((rand() & 0x7F) - 64.0f) / 25.6f);
                                size += 3.0f;
                            } while (0);
                            spawnDebris1Npc(&at, &vel, speed, size, fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.0078125f) + 0.5f);
                        }
                    }
                }
            }
            break;
        }
        if (ctx->kind != 1) {
            /* Before the test: the target computes the step above the branch. */
            step = dt * 4.0f;
            if (ctx->recoilT < 1.0f) {
                ctx->recoilT += step;
                if (ctx->recoilT > 1.0f) {
                    ctx->recoilT = 1.0f;
                    ctx->recoil = 0.0f;
                } else if (ctx->recoilT < 0.2f) {
                    ctx->recoil = ctx->recoilT * 5.0f;
                } else {
                    ctx->recoil = 1.0f - (ctx->recoilT - 0.2f) * 1.25f;
                }
            }
        }
        if (isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0) {
            ctx->outOfRange = 0;
        } else if (++ctx->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        destroyObjectOwnedNpcSlot(ctx->obj);
        return 1;
    case 4:
        draw = payload;
        if (ctx->state != 3) {
            f32 (*m)[3];
            struct meshdef0 *bone;

            m = ctx->mat[0]->mtx;
            bone = ctx->bone[0];
            turretBoneBegin(m, bone);
            rotateMat34Y(m, ctx->yaw);
            turretBoneEnd(m, bone);
            m = ctx->mat[1]->mtx;
            bone = ctx->bone[1];
            turretBoneBegin(m, bone);
            rotateMat34X(m, ctx->pitch);
            turretBoneEnd(m, bone);
            m = ctx->mat[2]->mtx;
            bone = ctx->bone[2];
            turretBoneBegin(m, bone);
            translateMat34(m, 0.0f, 0.0f, ctx->recoil * 4.0f);
            turretBoneEnd(m, bone);
        }
        if (ctx->audioActive != 0) {
            sndUpdateEmitter((struct SndEmitter *)ctx->audio, (struct SndFVector *)ctx,
                                      (struct SndFVector *)ctx->frame.m[3], 100);
            sndFXPitchBend(sndEmitterVoiceID((struct SndEmitterVoiceView *)ctx->audio), ctx->pitchBend);
        }
        submitMeshInstanceIfVisible(draw->render, ctx->mesh, ctx->frame.m[0], ctx->radius);
        return 1;
    case 5:
        {
            struct TurretHitMsg *hit = payload;

            if (getNpcCurrentHealth(ctx->obj) > 0) {
                spawnNpcHitImpactEffects(payload);
                sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 24.0f, 0.5f, 0,
                                 0x2A, 0x7F, 0x50);
                if (dealDamageToNpc(ctx->obj, hit->damage) <= 0) {
                    if (ctx->audioActive == 1) {
                        ctx->audioActive = 0;
                        sndRemoveEmitter((struct SndEmitter *)ctx->audio);
                    }
                    ctx->state = 2;
                    ctx->timer = 0.0f;
                    ctx->bursts = (s16)((s16)rand() % 3) + 3;
                    if (gCurrentLevel != 0x11) {
                        spawnDestructionEffectBurst(ctx->frame.m[0], 0xFFFF, 1.6f, 0.7f, 1.2f, 1.5f);
                    }
                    unregisterAndFreeNpcSlot(ctx->slot[1], self);
                    unregisterAndFreeNpcSlot(ctx->slot[2], self);
                    if (ctx->slot[3] != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot[3], self);
                    }
                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                    {
                        struct TurretTmpl *t = ctx->tmpl;

                        datItemSetObjectiveBooleanCount(t->u6C.objective.args.v[2], t->u6C.objective.args.v[3],
                                                        t->u6C.objective.args.v[0], t->u6C.objective.args.v[1],
                                                        t->u6C.objective.args.v[4], ctx->tmpl->u6C.objective.args.v[5]);
                    }
                    tallyMidDetailObject(self);
                    clearPendingChildNpc(ctx->obj);
                    setObjectFlagBit4((void *)self);
                }
            }
            if (hit->slot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->slot);
            }
        }
        return 1;
    case 9:
        {
            struct TurretSetMsg *set = payload;

            if (set->kind == 8 && getNpcCurrentHealth(ctx->obj) > 0) {
                unregisterAndFreeNpcSlot(ctx->slot[1], self);
                ctx->slot[1] = linkNpcIntoChain(gNpcCategoryHeads[set->level == 1 ? 0x17 : 0x16], self);
                unregisterAndFreeNpcSlot(ctx->slot[2], self);
                ctx->slot[2] = linkNpcIntoChain(gNpcCategoryHeads[set->level == 1 ? 7 : 9], self);
                if (ctx->slot[3] != 0xFFFF) {
                    unregisterAndFreeNpcSlot(ctx->slot[3], self);
                    if (ctx->tmpl->wantsFourthSlot != 0) {
                        ctx->slot[3] = linkNpcIntoChain(gNpcCategoryHeads[set->level == 1 ? 0xD : 0xC], self);
                    }
                }
                setObjectDetailLevel(ctx->obj, set->level);
            }
        }
        // original game bug, kept to match: no break, so message 9 falls into case 7 and hands its payload to
        // dispatchSlotAction5IfActive, which reads it as a 12-byte hit message (+4, +8..11 are not set by any
        // message 9 sender). No current sender delivers message 9 to a turret (audit P8-D2-1).
    case 7:
        dispatchSlotAction5IfActive(self, payload);
        return 1;
    case 11:
        ((struct TurretTypeMsg *)payload)->type = ctx->tmpl->type;
        return 1;
    }
    return 1;
}

s32 fireTurretSingleLaser(u8 *self) {
    u8 *npc;
    Mat4x3 emit;
    f32 progress;
    u8 state;

    npc = (u8 *)((struct TurretOwner *)self)->ctx;
    computeAttachPointTransform(((struct TurretCtx *)npc)->mesh, strTurretAttachA, 0, emit[0], 0, 0);
    generatePerpEmitDirectionWithJitter(((struct TurretCtx *)npc)->obj, emit[0], 0);
    state = checkGunLineOfFire(((struct TurretCtx *)npc)->obj, emit[0], 0, &progress);
    if (state == 1) {
        triggerCueWithSlotEffect(((struct TurretCtx *)npc)->obj, 0, emit[0], gTurretShotScale, state, 10.0f, progress);
        sndAddEmitter(0, (struct SndFVector *)npc, (struct SndFVector *)((struct TurretCtx *)npc)->frame.m[3], 15.0f, 0.5f, 0, 0x16, 0x7F, 0x28);
    }
    return 0;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_turret", fake_func_800CA26C);

/* garbage words in the alignment padding after the last literal */
const u32 D_mission_overlay_800A6B74[] = { 0x3C02801C, 0x8C423BBC, 0x3043008B };
