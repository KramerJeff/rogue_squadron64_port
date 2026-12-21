// The radar dish NPC ("b_lrsp" model), placed from a level dat item (RadarDishTmpl). npcRadarDishUpdate is its
// message handler and struct RadarDish its state. While gTurretFireEnabled[3] is set it either spins or turns its
// top (yaw) and dish (pitch) nodes toward its target (npcRadarDishComputeAimMotion); when destroyed it explodes
// into debris. initRadarDishObject is the object init callback.
#include "common.h"
#include "factor5_list.h"
#include "main/npc_cues_emitters.h"
#include "PR/ultratypes.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/math_vec_trig.h"
#include "main/192E0.h"
#include "main/matrix_frame_math.h"
#include "main/streamed_voices_3d_audio.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/random_effect_npcs.h"
#include "hob.h"
#include "npc_common.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "main/mesh_objects.h"
#include "main/random_effect_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/object_collision.h"
#include "main/craft_npc_spawning.h"
#include "main/debris_npcs.h"
#include "main/explosion_effects.h"
#include "common_variables.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "main/random_numbers.h"

typedef struct {
    f32 v[3];
} RadarVec3;

RadarVec3 gRadarDishForwardAxis = { 0.0f, 0.0f, -1.0f };
u32 D_mission_overlay_8010A95C = 0x8FC30088;

/* A vector in a 16-byte stack slot. */
typedef union {
    RadarVec3 s;
    Vec4f q;
} RadarVec4;

/* The level dat item a radar dish is placed from. */
struct RadarDishTmpl {
    u8 pad00[0x10];
    f32 pos[3];      /* 0x10 */
    f32 rot[3];      /* 0x1C */
    f32 scale[3];    /* 0x28 */
    u8 pad34[0x38];
    s32 health;      /* 0x6C */
    s32 objective[6]; /* 0x70 */
    s32 unk88;
    s32 detailLevel; /* 0x8C */
    s32 wantsFourthSlot; /* 0x90 */
    f32 turnSpeed;   /* 0x94 */
    s32 spinOnly;    /* 0x98: turn round and round instead of aiming */
    s32 targetMode;
};

struct RadarDish {
    Mat4x3 frame;                           /* 0x00 */
    struct MeshInstance *mesh;  /* 0x30 */
    struct RadarDishTmpl *tmpl;             /* 0x34 */
    void *obj;                              /* 0x38 */
    u8 *topMat;                             /* 0x3C */
    u8 *dishMat;                            /* 0x40 */
    struct meshdef0 *topNode;               /* 0x44 */
    struct meshdef0 *dishNode;              /* 0x48 */
    f32 radius;                             /* 0x4C */
    f32 scale;                              /* 0x50 */
    f32 yaw;                                /* 0x54 */
    f32 pitch;                              /* 0x58 */
    f32 eyeHeight;                          /* 0x5C */
    f32 turnSpeed;                          /* 0x60 */
    u16 slots[4];                           /* 0x64 */
    u8 audio[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 audioOn;                             /* 0xB0 */
    u8 state;                               /* 0xB1: 1 alive, 2 destroyed */
    s16 outOfRange;                         /* 0xB2 */
    struct GlowNode dat;                     /* 0xB4 */
};

void npcRadarDishComputeAimMotion(struct RadarDish *npc, f32 dt) {
    Mat4x3 frameMtx;
    Mat4x3 invMtx;
    RadarVec4 toTarget;
    RadarVec4 dir;
    f32 *targetPos;
    f32 angle;
    f32 negPitch;
    f32 pitch;
    u8 hasTarget;
    s32 los;

    hasTarget = isPendingChildNpcActive(npc->obj);
    if (hasTarget == 1 && (los = computeActorAnchorDeltaAfterLOS(npc->obj)) == hasTarget) {
        targetPos = getObjectMeshTransformOrLocal(npc->obj, NULL);
        buildMat34FromFrame(frameMtx, npc->frame, 1.0f);
        mat3x3InverseInto(invMtx, frameMtx);
        transformVec3ByMat34(invMtx, targetPos, dir.s.v);
        dir.s.v[1] -= npc->eyeHeight;
        vec3NormalizeInto(toTarget.s.v, dir.s.v);
        buildRotationMatrixX(frameMtx, npc->pitch);
        rotateMat34Y(frameMtx, npc->yaw);
        transformVec3ByMat34(frameMtx, gRadarDishForwardAxis.v, dir.s.v);
        angle = acosfApprox(vec3Dot(dir.s.v, toTarget.s.v)) * 57.29578f;
        if (angle > 0.001f) {
            RadarVec4 axis;
            Vec4f q;
            RadarVec4 c;
            RadarVec4 a;
            RadarVec4 b;

            if (angle > 10.0f && npc->audioOn == 0) {
                npc->audioOn = los;
                sndAddEmitterEx((void *)npc->audio, (void *)npc, (void *)npc->frame[3], 8.0f, 0.1f, 7, 0x4B,
                                        los, 0x64, 0x28);
            }
            if (npc->turnSpeed * (dt * 30.0f) < angle) {
                angle = npc->turnSpeed * (dt * 30.0f);
            }
            vec3Cross(axis.s.v, dir.s.v, toTarget.s.v);
            normalize_vector(axis.s.v);
            quatFromAxisAngle(q, axis.s.v, angle);
            rotateVec3ByQuat(q, dir.s.v, toTarget.s.v);
            axis.s.v[0] = toTarget.s.v[0];
            axis.s.v[1] = 0.0f;
            axis.s.v[2] = toTarget.s.v[2];
            angle = acosfApprox(vec3Dot(gRadarDishForwardAxis.v, axis.s.v) /
                                       (vec3Length(gRadarDishForwardAxis.v) * vec3Length(axis.s.v))) *
                  57.29578f;
            a.s = gRadarDishForwardAxis;
            a.s.v[1] = 0.0f;
            b.s = axis.s;
            b.s.v[1] = 0.0f;
            vec3Cross(c.s.v, a.s.v, b.s.v);
            if (!(c.s.v[1] >= 0.0f)) {
                angle = -angle;
            }
            buildRotationMatrixY(frameMtx, -angle);
            transformVec3ByMat34(frameMtx, toTarget.s.v, axis.s.v);
            axis.s.v[0] = 0.0f;
            npc->yaw = angle;
            negPitch = acosfApprox(vec3Dot(gRadarDishForwardAxis.v, axis.s.v) /
                                        (vec3Length(gRadarDishForwardAxis.v) * vec3Length(axis.s.v))) *
                   57.29578f;
            if (!(axis.s.v[1] <= 0.0f)) {
                negPitch = -negPitch;
            }
            pitch = -negPitch;
            npc->pitch = pitch;
            if (pitch > 24.0f) {
                npc->pitch = 24.0f;
            } else if (pitch < -50.0f) {
                npc->pitch = -50.0f;
            }
        } else if (npc->audioOn == los) {
            npc->audioOn = 0;
            sndRemoveEmitter((void *)npc->audio);
        }
    } else {
        npc->yaw = floatModulo(npc->yaw + npc->turnSpeed * (dt * 30.0f), 360.0f);
    }
}

#include "fp_asm_helpers.h"

struct UnkMinimalNpcOwner;
void initRadarDishObject(struct UnkMinimalNpcOwner *);

/* Poses the top (yaw) part of the dish. */
static inline void radarDishPoseTop(struct RadarDish *npc, u8 *mat, struct meshdef0 *node) {
    f32 (*m)[3] = ((struct meshdef0_inner *)mat)->mtx;

    setMat34Identity(m);
    if (node->flags & 1) {
        translateMat34(m, -node->somevector0[0], -node->somevector0[1], -node->somevector0[2]);
    }
    if (node->flags & 2) {
        applyScaleToMat3x4(m, node->somevector1[0], node->somevector1[1], node->somevector1[2]);
    }
    if (node->flags & 4) {
        rotateMat34ByQuat(m, node->somequat0);
    }
    rotateMat34Y(m, npc->yaw);
    if ((node->flags & 9) == 9) {
        translateMat34(m, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1],
                      node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(m, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(m, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

/* Poses the dish (pitch) part. */
static inline void radarDishPoseDish(struct RadarDish *npc, u8 *mat, struct meshdef0 *node) {
    f32 (*m)[3] = ((struct meshdef0_inner *)mat)->mtx;

    setMat34Identity(m);
    if (node->flags & 1) {
        translateMat34(m, -node->somevector0[0], -node->somevector0[1], -node->somevector0[2]);
    }
    if (node->flags & 2) {
        applyScaleToMat3x4(m, node->somevector1[0], node->somevector1[1], node->somevector1[2]);
    }
    if (node->flags & 4) {
        rotateMat34ByQuat(m, node->somequat0);
    }
    rotateMat34X(m, npc->pitch);
    if ((node->flags & 9) == 9) {
        translateMat34(m, node->somevector2[0] + node->somevector0[0], node->somevector2[1] + node->somevector0[1],
                      node->somevector2[2] + node->somevector0[2]);
    } else if ((node->flags & 9) == 8) {
        translateMat34(m, node->somevector2[0], node->somevector2[1], node->somevector2[2]);
    } else if (node->flags & 1) {
        translateMat34(m, node->somevector0[0], node->somevector0[1], node->somevector0[2]);
    }
}

/* The hit message (5). */
struct RadarDishHit {
    u16 projectileSlot; /* 0x00 */
    u16 shooter;
    u16 hitKind;
    u16 damage;         /* 0x06 */
};

s32 npcRadarDishUpdate(struct NpcContext *self, u16 msg, void *data) {
    struct RadarDish *npc;
    f32 dt;

    npc = (struct RadarDish *)self->ctx;
    switch (msg) {
    case 1:
        {
            struct RadarDishTmpl *tmpl = data;
            f32 inv;

            npc->tmpl = data;
            npc->mesh = instantiateHobObjectByName("b_lrsp");
            npc->frame[0][0] = tmpl->pos[0];
            npc->frame[0][1] = tmpl->pos[1];
            npc->frame[0][2] = tmpl->pos[2];
            setFrameFromEulerAngles(npc->frame, tmpl->rot[0], tmpl->rot[1] + 180.0f, tmpl->rot[2]);
            npc->frame[3][0] = npc->frame[3][1] = npc->frame[3][2] = 0.0f;
            inv = 1.0f / npc->mesh->object_entry->afloat;
            npc->scale = inv * tmpl->scale[0];
            buildScaleMat34(npc->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1],
                                    inv * tmpl->scale[2]);
            rotateMat34X(npc->mesh->meshdef0[0].mtx, tmpl->rot[0]);
            rotateMat34Y(npc->mesh->meshdef0[0].mtx, tmpl->rot[1] + 180.0f);
            rotateMat34Z(npc->mesh->meshdef0[0].mtx, tmpl->rot[2]);
            translateMat34(npc->mesh->meshdef0[0].mtx, npc->frame[0][0], npc->frame[0][1], npc->frame[0][2]);
            self->frame = (void *)npc;
            self->mesh = (u32)npc->mesh;
            npc->slots[0] = linkNpcIntoChain(gNpcCategoryHeads[14], self);
            npc->slots[1] = linkNpcIntoChain(
                gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x13 : tmpl->detailLevel == 0 ? 0x14 : 0x15], self);
            npc->eyeHeight = (npc->scale / 0.05f) * -4.0f;
            npc->topMat = findMeshInstanceNodeByName((struct UnkHmtOwner *)npc->mesh, "top_tran", (npc->topNode = 0, (s32 *)&npc->topNode));
            npc->dishMat = findMeshInstanceNodeByName((struct UnkHmtOwner *)npc->mesh, "dish", (npc->dishNode = 0, (s32 *)&npc->dishNode));
            npc->slots[2] = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
            if (tmpl->wantsFourthSlot != 0) {
                npc->slots[3] = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
            } else {
                npc->slots[3] = 0xFFFF;
            }
            npc->radius = npc->mesh->object_entry->afloat_list[2] * npc->scale;
            npc->yaw = 0.0f;
            npc->pitch = 0.0f;
            npc->outOfRange = 0;
            npc->audioOn = 0;
            createAndInitObject((struct ActorObject **)&npc->obj, 0, self, (void *)initRadarDishObject, NULL);
            createMeshGlows(&npc->dat, (void *)npc->mesh);
        }
        return 1;
    case 2:
        if (npc->audioOn == 1) {
            npc->audioOn = 0;
            sndRemoveEmitter((void *)npc->audio);
        }
        initActorRenderDescriptorIfUninit(npc->obj, getNpcCurrentHealth(npc->obj) < 1, (void *)npc->tmpl, 0,
                                          (void *)npc->tmpl->objective);
        clearPendingAndDestroyChildNpc(&npc->obj);
        releaseMeshGlows(&npc->dat, npc->mesh);
        releaseMeshInstance(npc->mesh);
        return 1;
    case 3:
        dt = *(f32 *)data;
        switch (npc->state) {
        case 0: /* gives the target's case tree */
            break;
        case 1:
            if (gTurretFireEnabled[3] == 1) {
                if (npc->tmpl->spinOnly != 0) {
                    npc->yaw = floatModulo(npc->yaw + npc->turnSpeed * (dt * 30.0f), 360.0f);
                } else {
                    updateActorTargetSelection(npc->obj, npc->tmpl->targetMode, 6, dt);
                    npcRadarDishComputeAimMotion(npc, dt);
                }
            }
            break;
        case 2:
            {
                f32 blastPos[3];
                f32 debrisPos[3];
                f32 debrisVel[3];
                f32 blastScale;
                f32 a;
                f32 b;
                f32 walkerScale;
                s32 i;
                s32 debrisCount;

                transformMeshPartIntoWorld(npc->mesh, blastPos);
                blastScale = npc->scale * 20.0f;
                spawnExplosionSprite(blastPos, npc->radius * 3.0f);
                spawnTerrainPointLight((f32 *)npc);
                spawnOrientedNpc(0x8002, (void *)blastPos, NULL, 0, blastScale * 0.75f, blastScale * 1.2f, 1.0f, 0.4f);
                spawnDestructionEffectBurst(blastPos, 0xFFFF, 1.6f, blastScale * 2.5f, 1.5f, 1.0f);
                i = 0;
                debrisCount = (s16)((s16)rand() % 3) + 7;
                for (; i < debrisCount; i++) {
                    randomDirectionInCone(debrisPos, debrisVel, npc->radius / 3.0f, 0x3C, 0, 0);
                    debrisPos[0] += blastPos[0];
                    debrisPos[1] += blastPos[1];
                    debrisPos[2] += blastPos[2];
                    scaleVec3ByRandomRange(debrisVel, 1.5f, 3.0f);
                    a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 12.8f) + 12.0f;
                    b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 42.666668f) + 2.5f;
                    spawnDebris1Npc(debrisPos, debrisVel, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
                }
                walkerScale = npc->scale * 35.0f;
                spawnStaticShadowNpc(npc, walkerScale, walkerScale, 0xC);
                sndAddEmitter(NULL, (void *)npc, (void *)npc->frame[3], 24.0f, 0.5f, 0, 0x26, 0x7F, 0x50);
            }
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (isNpcWithinActiveReferenceRange(npc->frame[0]) != 0) {
            npc->outOfRange = 0;
        } else if (++npc->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        destroyObjectOwnedNpcSlot(npc->obj);
        if (npc->dat.glowType != 0xFF) {
            advanceMeshGlowBlink(&npc->dat, npc->mesh, *(f32 *)data);
        }
        return 1;
    case 4:
        radarDishPoseTop(npc, npc->topMat, npc->topNode);
        radarDishPoseDish(npc, npc->dishMat, npc->dishNode);
        buildMat34FromFrame(npc->mesh->meshdef0[0].mtx, npc->frame, npc->scale);
        if (submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)data, npc->mesh, npc->frame[0], npc->radius) != 0 &&
            npc->dat.glowType != 0xFF) {
            queueMeshGlowsForDraw(&npc->dat, (void *)npc->mesh, data);
        }
        if (npc->audioOn != 0) {
            sndUpdateEmitter((void *)npc->audio, (void *)npc, (void *)npc->frame[3], 0x64);
        }
        return 1;
    case 5:
        {
            struct RadarDishHit *hit = data;

            if (getNpcCurrentHealth(npc->obj) > 0) {
                spawnNpcHitImpactEffects(data);
                sndAddEmitter(NULL, (void *)npc, (void *)npc->frame[3], 20.0f, 0.5f, 0, 0x2A, 0x7F, 0x50);
                if (getObjectDetailLevel(npc->obj) == 1 && gCinematicActive == 0) {
                    func_mission_overlay_800EFD6C(500);
                }
                if (dealDamageToNpc(npc->obj, hit->damage) <= 0) {
                    npc->state = 2;
                    unregisterAndFreeNpcSlot(npc->slots[0], self);
                    unregisterAndFreeNpcSlot(npc->slots[1], self);
                    unregisterAndFreeNpcSlot(npc->slots[2], self);
                    if (npc->slots[3] != 0xFFFF) {
                        unregisterAndFreeNpcSlot(npc->slots[3], self);
                    }
                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                    datItemSetObjectiveBooleanCount(npc->tmpl->objective[2], npc->tmpl->objective[3],
                                                    npc->tmpl->objective[0], npc->tmpl->objective[1],
                                                    npc->tmpl->objective[4], npc->tmpl->objective[5]);
                    tallyMidDetailObject(self);
                    clearPendingChildNpc(npc->obj);
                    setObjectFlagBit4((void *)self);
                    if (npc->audioOn == 1) {
                        npc->audioOn = 0;
                        sndRemoveEmitter((void *)npc->audio);
                    }
                }
            }
            if (hit->projectileSlot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->projectileSlot);
            }
        }
        return 1;
    case 7:
        dispatchSlotAction5IfActive(self, data);
        return 1;
    }
    return 1;
}

struct UnkMinimalNpcStats {
    u8 pad00[0x6C];
    s32 health[8]; /* 0x6C: health block for setNpcHealth */
    s32 detailLevel;
    u8 pad90[4];
    f32 turnSpeed;
    u8 pad98[8];
    f32 targetConeDeg;
    f32 targetRange;
};

struct UnkMinimalNpcCtx {
    u8 pad00[offsetof(struct RadarDish, tmpl)];
    struct UnkMinimalNpcStats *tmpl;
    void *obj;
    u8 pad3C[offsetof(struct RadarDish, turnSpeed) - offsetof(struct RadarDish, obj) - sizeof(void *)];
    f32 turnSpeed;
    u8 pad64[offsetof(struct RadarDish, state) - offsetof(struct RadarDish, turnSpeed) - sizeof(f32)];
    u8 state;
};

struct UnkMinimalNpcOwner {
    u8 pad0[offsetof(struct NpcContext, ctx)];
    struct UnkMinimalNpcCtx *ctx;
};


void initRadarDishObject(struct UnkMinimalNpcOwner *owner) {
    struct UnkMinimalNpcCtx *ctx = owner->ctx;

    ctx->state = 1;
    ctx->turnSpeed = ctx->tmpl->turnSpeed;
    setNpcHealth(ctx->obj, ctx->tmpl->health, ctx->tmpl);
    initActorTargeting(ctx->obj, ctx->tmpl->targetConeDeg, ctx->tmpl->targetRange, 0.0f, 0.0f);
    setObjectDetailLevel(ctx->obj, ctx->tmpl->detailLevel);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_radar_dish", fake_func_800DD2C4);

/* Garbage words in the rodata alignment padding after the last literal. */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x3C018005, 0xC422FE50, 0x46020003\n"
        ".section .text\n");
#endif
