#include <stddef.h>
// The NPC handler for level dat items of type 0x21 (npcDebrisFieldUpdate, spawned from dat_npc_setup.c, also as
// a child of another NPC when slot flag 0x20 is set): a static object with a mesh named by its dat item, a
// health pool on its actor object and a second hit-point pool that only hit kind 0xC lowers. NpcDebrisContext
// is its context; with no secondary hit points left it sways (advanceDebrisFieldSway), and when its health
// runs out it explodes into debris. initDebrisFieldObject is its object init callback.
#include <stdint.h>
#include "common.h"
#include "factor5_list.h"

#include "PR/ultratypes.h"

#include "common_variables.h"
#include "main/main_heap.h"
#include "main/math_vec_trig.h"
#include "main/random_numbers.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/random_effect_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/debris_npcs.h"
#include "main/explosion_effects.h"
#include "main/streamed_voices_3d_audio.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "mission_overlay/scripted_actor_effects.h"


#include "fp_asm_helpers.h"

struct NpcDebrisVec3 {
    f32 v[3];
};

#include "npc_common.h"

/* The level dat item a debris field is placed from. */
struct NpcDebrisTemplate {
    u8 unk00[0x10];
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u16 triggerZones[0x12];                    /* 0x34 */
    s32 secondaryHitPointsMax;           /* 0x58: 0 = use secondaryHitPoints */
    u32 meshName;                       /* 0x5C */
    u8 unk60[0xC];
    s32 health;                         /* 0x6C */
    struct ObjectiveCallArgs objective;  /* 0x70 */
    s32 destroyWhenOutOfRange;          /* 0x88 */
    s32 nameOffset;   /* 0x8C */
    f32 pathSpeed;   /* 0x90 */
    f32 offsetDist;   /* 0x94 */
    f32 offsetAngle;   /* 0x98 */
    f32 startTime;   /* 0x9C */
    s32 resetsTilt;   /* 0xA0 */
    s32 detailLevel;   /* 0xA4 */
    s32 wantsFourthSlot;                /* 0xA8 */
    s32 ignoresSecondaryHits;           /* 0xAC */
    struct ObjectiveCallArgs objective2; /* 0xB0: when the secondary hit points run out */
    s32 secondaryHitPoints[4];          /* 0xC8: per difficulty, zeroed once used up; indexed by gMissionDifficulty as *(i + secondaryHitPoints) to get addu (idx, base) */
};

/* Rows: position, forward, up, velocity. */
union NpcDebrisFrame {
    Mat4x3 m;
    struct NpcDebrisVec3 row[4];
};

struct NpcDebrisContext {
    union NpcDebrisFrame frame;           /* 0x00 */
    struct MeshInstance *mesh; /* 0x30 */
    struct NpcDebrisTemplate *tmpl;       /* 0x34 */
    void *object;                         /* 0x38 */
    f32 radius;                           /* 0x3C */
    u16 slot40;                           /* 0x40: NPC slot ids */
    u16 slot42;                            /* 0x42 */
    u16 slot44;                            /* 0x44 */
    u16 slot46;                            /* 0x46 */
    s32 unk48;                            /* 0x48 */
    s32 outOfRangeTicks;                  /* 0x4C */
    s32 secondaryHitPointsMax;             /* 0x50 */
    s32 secondaryHitPoints;                /* 0x54: hit kind 0xC lowers it */
    union {
        s32 asInt;
        f32 asFloat;
    } swayPhaseX;                           /* 0x58 */
    union {
        s32 asInt;
        f32 asFloat;
    } swayPhaseZ;                           /* 0x5C */
    f32 swaySpeed;                         /* 0x60: used for both axes */
    f32 swaySpeedZ;                        /* 0x64: set, never read */
    f32 swayAmount;                        /* 0x68: ramps up to 1 */
    struct NpcDebrisVec3 restForward;     /* 0x6C */
    struct NpcDebrisVec3 restUp;          /* 0x78 */
    u8 audio[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 audioActive;                       /* 0xC8 */
    u8 state;                             /* 0xC9: 0 idle, 1 actor active, 2 swaying, 3 destroyed */
    struct GlowNode dat;                   /* 0xCC */
}; // size = 0x104

struct NpcDebrisSlot {
    u8 unk00[offsetof(struct NpcContext, ctx)];
    struct NpcDebrisContext *ctx;     /* 0x04 */
    u8 unk08[offsetof(struct NpcContext, flags) - offsetof(struct NpcContext, ctx) - sizeof(void *)];
    u16 flags;                         /* 0x14: 0x20 spawned by a parent NPC */
};

/* Spawn record when the field is a child of another NPC (slot flag 0x20). */
struct NpcDebrisParentKind {
    u8 unk00[2];
    u8 unk02;
};

struct NpcDebrisParent {
    char *name;                          /* 0x00 */
    struct NpcDebrisParentKind *kind;    /* 0x04 */
    struct NpcDebrisVec3 *pos;           /* 0x08 */
    struct NpcDebrisTemplate *tmpl;      /* 0x0C */
};

/* Message 5 (hit). */
struct NpcDebrisHitMsg {
    u16 projectileSlot; /* 0x00 */
    u16 shooter;    /* 0x02 */
    u16 hitKind;   /* 0x04: 0xC hits the secondary hit points */
    u16 damage;    /* 0x06 */
    f32 *impact;    /* 0x08 */
};

/* Message 9. */
struct NpcDebrisSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
    } waitTime;        /* 0x00 */
    s32 waitCountMin;  /* 0x04 */
    u8 waitCountIdx;  /* 0x08 */
    u8 waitBooleanIdx;  /* 0x09 */
    u8 waitBooleanValue;  /* 0x0A */
    u8 unk0B[0xD];
    u8 subKind;     /* 0x18 */
};

extern s32 gMissionDifficulty;
f32 sinf(f32);

void initDebrisFieldObject(struct NpcDebrisSlot *npc, s32 unused UNUSED, struct NpcDebrisParent *parent) {
    struct NpcDebrisContext *ctx;
    struct NpcDebrisTemplate *tmpl;

    ctx = npc->ctx;
    tmpl = ctx->tmpl;
    setNpcHealth(ctx->object, &tmpl->health, tmpl);
    setObjectDetailLevel(ctx->object, ctx->tmpl->detailLevel);
    if (!(npc->flags & 0x20)) {
        if ((ctx->secondaryHitPointsMax = tmpl->secondaryHitPointsMax) == 0) {
            if ((ctx->secondaryHitPointsMax = *(gMissionDifficulty + tmpl->secondaryHitPoints)) == 0) {
                ctx->secondaryHitPointsMax = 1;
            }
        }
        ctx->secondaryHitPoints = *(gMissionDifficulty + tmpl->secondaryHitPoints);
    } else {
        tmpl = parent->tmpl;
        if ((ctx->secondaryHitPointsMax = *(gMissionDifficulty + tmpl->secondaryHitPoints)) == 0) {
            ctx->secondaryHitPointsMax = 1;
        }
        ctx->secondaryHitPoints = ctx->secondaryHitPointsMax;
    }
    if (ctx->secondaryHitPoints > 0) {
        ctx->state = 0;
    } else {
        ctx->state = 2;
    }
    ctx->swayPhaseX.asInt = 0;
    ctx->swaySpeed = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f);
    ctx->swayPhaseZ.asInt = 0;
    ctx->swaySpeedZ = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f);
    ctx->swayAmount = 0.0f;
    ctx->restForward = ctx->frame.row[1];
    ctx->restUp = ctx->frame.row[2];
    ctx->audioActive = 0;
}

void advanceDebrisFieldSway(struct NpcDebrisContext *ctx, f32 dt) {
    Vec4f q1;
    Vec4f q2;
    Vec4f q3;
    struct NpcDebrisVec3 out;

    ctx->swayPhaseX.asFloat = ctx->swayPhaseX.asFloat + dt * ctx->swaySpeed;
    if (ctx->swayPhaseX.asFloat > 1.0f) {
        ctx->swayPhaseX.asFloat = ctx->swayPhaseX.asFloat - 2.0f;
    }
    ctx->swayPhaseZ.asFloat = ctx->swayPhaseZ.asFloat + dt * ctx->swaySpeed;
    if (ctx->swayPhaseZ.asFloat > 1.0f) {
        ctx->swayPhaseZ.asFloat = ctx->swayPhaseZ.asFloat - 2.0f;
    }
    ctx->swayAmount = ctx->swayAmount + dt * 0.5f;
    if (ctx->swayAmount > 1.0f) {
        ctx->swayAmount = 1.0f;
    }
    quatFromCardinalAxis(q1, 0, sinf(ctx->swayPhaseX.asFloat * 3.1415927f) * ctx->swayAmount);
    quatFromCardinalAxis(q2, 2, sinf(ctx->swayPhaseZ.asFloat * 3.1415927f) * ctx->swayAmount);
    quatMultiply(q2, q1, q3);
    rotateVec3ByQuat(q3, ctx->restForward.v, out.v);
    ctx->frame.row[1] = out;
    rotateVec3ByQuat(q3, ctx->restUp.v, out.v);
    ctx->frame.row[2] = out;
}

s32 npcDebrisFieldUpdate(struct NpcContext *self, u16 msg, void *payload) {
    struct NpcDebrisContext *ctx;
    struct NpcDebrisTemplate *tmpl;
    struct NpcDebrisParent *parent;
    char *name;
    f32 vec[3];
    f32 vel[3];
    f32 dt;
    s32 i;

    ctx = self->ctx;
    switch (msg) {
    case 1:
    case 8:
        tmpl = payload;
        parent = payload;
        ctx = rs_malloc(sizeof(*ctx), 0);
        self->ctx = ctx;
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
            if (parent->kind->unk02 == 3) {
                ctx->frame.row[0] = *parent->pos;
                name = parent->name;
            } else {
                name = "-";
                ctx->frame.m[0][0] = 0.0f;
                ctx->frame.m[0][1] = 0.0f;
                ctx->frame.m[0][2] = 0.0f;
            }
        }
        ctx->mesh = instantiateHobObjectByName((char *)(uintptr_t)tmpl->meshName);
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, tmpl->scale[0], tmpl->scale[1], tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        ctx->slot40 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slot42 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : tmpl->detailLevel == 0 ? 0x16 : 0x15], self);
        ctx->slot44 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 5 : 0], self);
        if (tmpl->wantsFourthSlot != 0) {
            ctx->slot46 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slot46 = 0xFFFF;
        }
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->tmpl->scale[0] * 1.25f;
        createAndInitObject((struct ActorObject **)&ctx->object, 0, self, (void *)initDebrisFieldObject,
                            msg == 1 ? NULL : (void *)parent);
        if (ctx->state != 2 && *name != '-') {
            void *item = getLevelDatItemByName(name);
            initActorAsType1(ctx->object, item, ctx->tmpl->pathSpeed, ctx->tmpl->startTime, ctx->tmpl->offsetDist, ctx->tmpl->offsetAngle, 0.5f);
            updateActorFlags(ctx->object, 1, 0);
            updateType1AnimRamp(ctx->object, (f32)ctx->secondaryHitPoints / (f32)ctx->secondaryHitPointsMax, 0.0f, 0.0f, 1);
            ctx->state = 1;
            if (tmpl->resetsTilt != 0) {
                resetType1ActorTilt(ctx->object);
            }
            ctx->audioActive = 1;
            sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 10.0f, 0.1f, 0xF, 0x36, 1, 0x6E, 0x28);
        }
        ctx->unk48 = ctx->outOfRangeTicks = 0;
        if (ctx->secondaryHitPoints <= 0) {
            for (i = 0; i < 6; i++) {
                spawnRandomParticleWithParent(0, self->slot, 0.6f, 1);
            }
        }
        createMeshGlows(&ctx->dat, (void *)ctx->mesh);
        return 1;
    case 2:
        if (ctx->audioActive == 1) {
            sndRemoveEmitter((void *)ctx->audio);
        }
        initActorRenderDescriptorIfUninit(ctx->object, getNpcCurrentHealth(ctx->object) < 1, (void *)ctx->tmpl, 0, &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->object);
        releaseMeshGlows(&ctx->dat, ctx->mesh);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)payload;
        checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
        switch (ctx->state) {
        case 0:
            break;
        case 1:
            dispatchEffectByActorType(ctx->object, dt);
            break;
        case 3:
            {
                s32 cnt;
                f32 a, b;

                cnt = (s16)((s16)rand() % 5) + 5;
                for (i = 0; i < cnt; i++) {
                    randomDirectionInCone(vec, vel, ctx->radius * 0.5f, 0x5A, 0, 0);
                    vec[0] += ctx->frame.m[0][0];
                    vec[1] += ctx->frame.m[0][1];
                    vec[2] += ctx->frame.m[0][2];
                    scaleVec3ByRandomRange(vel, 2.0f, 4.0f);
                    a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 32.0f * 5.0f) + 20.0f;
                    b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 25.6f) + 2.0f;
                    spawnDebris1Npc(vec, vel, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 213.33333f) + 0.3f);
                }
                spawnOrientedEffectIfBudgetOk((void *)ctx, NULL, 0, 2.5f, 1.0f);
                spawnExplosionSprite(ctx, ctx->radius * 3.0f);
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.8f, 0, 0x23, 0x7D, 0x50);
            }
            destroyNpcSlotByIndex(self->slot);
            return 1;
        case 2:
            advanceDebrisFieldSway(ctx, dt);
            break;
        }
        if (ctx->tmpl->destroyWhenOutOfRange == 0 || isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0) {
            ctx->outOfRangeTicks = 0;
        } else if (++ctx->outOfRangeTicks >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (ctx->dat.glowType != 0xFF) {
            advanceMeshGlowBlink(&ctx->dat, ctx->mesh, *(f32 *)payload);
        }
        destroyObjectOwnedNpcSlot(ctx->object);
        return 1;
    case 4:
        buildMat34FromFrameScaled3(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->tmpl->scale);
        if (submitMeshInstanceIfVisible(*(void **)payload, ctx->mesh, ctx->frame.m[0], ctx->radius) != 0 && ctx->dat.glowType != 0xFF) {
            queueMeshGlowsForDraw(&ctx->dat, (void *)ctx->mesh, payload);
        }
        if (ctx->audioActive == 1) {
            sndUpdateEmitter((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 0x6E);
        }
        return 1;
    case 6:
        if (*(u16 *)payload != 0xFFFF) {
            f32 *p = getNpcFrame(*(u16 *)payload);
            f32 len;

            vec[0] = ctx->frame.m[0][0] - p[0];
            vec[1] = ctx->frame.m[0][1] - p[1];
            vec[2] = ctx->frame.m[0][2] - p[2];
            len = vec3Length(vec);
            if (len > 0.0f) {
                vec[0] = vec[0] / len * 0.2f;
                vec[1] = vec[1] / len * 0.2f;
                vec[2] = vec[2] / len * 0.2f;
                syncType1ActorFrameToAnchorIfZeroGate(ctx->object, vec);
            }
        }
        return 1;
    case 5:
        {
            struct NpcDebrisHitMsg *hit = payload;

            if (hit->hitKind == 0xC && ctx->tmpl->ignoresSecondaryHits == 0) {
                if (hit->impact != NULL) {
                    vec3ExtrapolateFirstOrder(hit->impact, 0, vec, 0.2f);
                    spawnRandomScaleColoredEffectAltVariant(vec, 0.4f);
                }
                if (ctx->secondaryHitPoints > 0) {
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 20.0f, 0.3f, 0, 0x35, 0x7D, 0x50);
                    if (getObjectDetailLevel(ctx->object) == 1 && gCinematicActive == 0) {
                        func_mission_overlay_800EFD6C(500);
                    }
                    if ((ctx->secondaryHitPoints -= hit->damage) <= 0) {
                        ctx->secondaryHitPoints = 0;
                        if (!(self->flags & 0x20)) {
                            *(gMissionDifficulty + ctx->tmpl->secondaryHitPoints) = 0;
                            initActorRenderDescriptorWithNpcVelocity(ctx->object, (void *)ctx->tmpl);
                        }
                        sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.8f, 0, 0x44, 0x7E, 0x5A);
                        {
                            struct NpcDebrisTemplate *t = ctx->tmpl;
                            datItemSetObjectiveBooleanCount(t->objective2.v[2], t->objective2.v[3], t->objective2.v[0],
                                                            t->objective2.v[1], t->objective2.v[4], ctx->tmpl->objective2.v[5]);
                        }
                        for (i = 0; i < 6; i++) {
                            spawnRandomParticleWithParent(0, self->slot, 0.6f, 1);
                        }
                    }
                    updateType1AnimRamp(ctx->object, (f32)ctx->secondaryHitPoints / (f32)ctx->secondaryHitPointsMax, ctx->secondaryHitPoints > 0 ? 0.1f : 0.0f, 4.0f, 1);
                }
            } else if (getNpcCurrentHealth(ctx->object) > 0) {
                spawnNpcHitImpactEffects((void *)hit);
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 18.0f, 0.3f, 0, 0x4F, 0x78, 0x28);
                if (getObjectDetailLevel(ctx->object) == 1 && gCinematicActive == 0) {
                    func_mission_overlay_800EFD6C(500);
                }
                if (dealDamageToNpc(ctx->object, hit->damage) <= 0) {
                    ctx->state = 3;
                    unregisterAndFreeNpcSlot(ctx->slot40, self);
                    unregisterAndFreeNpcSlot(ctx->slot42, self);
                    unregisterAndFreeNpcSlot(ctx->slot44, self);
                    if (ctx->slot46 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot46, self);
                    }
                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                    {
                        struct NpcDebrisTemplate *t = ctx->tmpl;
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
            struct NpcDebrisSetMsg *set = payload;
            s32 kind = set->subKind; /* s32, not u8: a u8 local adds an andi before the compares */

            switch (kind) {
            case 1:
                setType1ActorParams(ctx->object, set->waitTime.asFloat, set->waitBooleanIdx, set->waitBooleanValue, set->waitCountIdx, set->waitCountMin);
                return 1;
            case 2:
                if (set->waitTime.asFloat == 0.0f) {
                    clearActorMoveType(ctx->object);
                    ctx->state = kind;
                    ctx->restForward = ctx->frame.row[1];
                    ctx->restUp = ctx->frame.row[2];
                }
                return 1;
            case 8:
                if (getNpcCurrentHealth(ctx->object) > 0) {
                    unregisterAndFreeNpcSlot(ctx->slot42, self);
                    ctx->slot42 = linkNpcIntoChain(gNpcCategoryHeads[set->waitTime.asInt == 1 ? 0x17 : 0x16], self);
                    unregisterAndFreeNpcSlot(ctx->slot44, self);
                    ctx->slot44 = linkNpcIntoChain(gNpcCategoryHeads[set->waitTime.asInt == 1 ? 7 : 9], self);
                    if (ctx->slot46 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot46, self);
                        if (ctx->tmpl->wantsFourthSlot != 0) {
                            ctx->slot46 = linkNpcIntoChain(gNpcCategoryHeads[set->waitTime.asInt == 1 ? 0xD : 0xC], self);
                        }
                    }
                    setObjectDetailLevel(ctx->object, set->waitTime.asInt);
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

/* Garbage words in the alignment padding after the last literal. */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x00000000\n"
        ".word 0x2404004B\n"
        ".word 0x0C01E9C9\n"
        ".section .text\n");
#endif

