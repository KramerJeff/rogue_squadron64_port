// Ground troop NPCs placed from level DAT items 0x3B (stormtrooper), 0x3C (rebel pilot), 0x3D (civilian) and
// 0x50 (black soldier): they run on shared animation pool entries (gGroundTroopAnimSlots), turn their aim
// toward a target (aimGroundTroopAtTarget) and stormtroopers stop to shoot (tickGroundTroopFireEffect fires).
// FsNpc is the NPC context, GtTemplate the DAT record. Entry point: npcGroundTroopUpdate (the NPC message
// handler); initGroundTroopObject is its createAndInitObject callback.
#include <stddef.h>
#include "common.h"
#include "PR/ultratypes.h"
#include "main/controller_input.h"
#include "main/dat_npc_setup.h"
#include "main/streamed_voices_3d_audio.h"

#include "PR/ultratypes.h"

#include "common_types.h"
#include "common_variables.h"
#include "game_settings.h"
#include "level_objectives.h"
#include "levels.h"
#include "main/main_heap.h"
#include "main/random_numbers.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "main/animation_phase_pools.h"
#include "main/mesh_objects.h"
#include "main/terrain_sampling.h"
#include "main/matrix_frame_math.h"
#include "main/random_effect_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/craft_npc_spawning.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "mission_overlay/scripted_actor_effects.h"

typedef struct {
    s32 x, y, z;
} FsV3i;

typedef union {
    f32 m[12];
    Mat4x3 mm;
} AttachMtx;

#include "npc_common.h"

struct GtVec3 {
    f32 x, y, z;
};

/* Rows: position, forward, up, velocity. */
typedef union {
    Mat4x3 m;
    AttachMtx a;
    struct BankingBasis basis;
    struct GtVec3 row[4];
} GtFrame;

/* The object created by createAndInitObject. */
struct GtObject {
    u8 pad000[offsetof(struct ActorObject, npcSlot)];
    u16 npcSlot;
};

/* Template the ground troop is placed from (level dat item). */
struct GtTemplate {
    u16 type;                     /* 0x00: 0x3B, 0x3C, 0x3D, 0x50 */
    u8 unk02[0xE];
    f32 pos[3];                   /* 0x10 */
    f32 rot[3];                   /* 0x1C */
    f32 scale[3];                 /* 0x28 */
    u16 triggerZones[0x16];       /* 0x34: 0xFFFF-terminated DAT trigger zone list */
    s32 objectiveBool;            /* 0x60: objective boolean (1-based) */
    s32 objectiveCount;           /* 0x64: objective count (1-based) */
    s32 objectiveCountMin;        /* 0x68: count threshold */
    u8 unk6C[4];
    struct ObjectiveCallArgs objective;                  /* 0x70 */
    s32 despawnOutOfRange;        /* 0x88: destroy when out of range */
    s32 nameOffset;               /* 0x8C */
    f32 runSpeed;                 /* 0x90: run anim rate, also the actor speed */
    f32 offsetDist;                /* 0x94 */
    f32 offsetAngle;                /* 0x98 */
    f32 startTime;                /* 0x9C */
    s32 detailLevel;              /* 0xA0 */
    s32 wantsFourthSlot;                /* 0xA4 */
    s32 targetMode;               /* 0xA8: mode for updateActorTargetSelection */
};

/* The level dat item an actor is placed on (kind 3, 6 or 7). */
struct GtDatItem {
    u8 unk00[2];
    u8 kind;                      /* 0x02 */
    u8 unk03[0xD];
    f32 pos[3];                   /* 0x10 */
    f32 rot[3];                   /* 0x1C: rot[0] is the radius for kind 7 */
    f32 scale[3];                 /* 0x28: box extents for kind 6 */
};

typedef struct {
    GtFrame frame;                /* 0x00 */
    struct MeshInstance *mesh; /* 0x30 */
    struct GtTemplate *tmpl;      /* 0x34 */
    void *obj;                    /* 0x38 */
    struct CraftShadow *shadow;   /* 0x3C */
    f32 radius;                   /* 0x40 */
    f32 scale;                    /* 0x44 */
    f32 aimYaw;                   /* 0x48 */
    f32 aimPitch;                 /* 0x4C */
    u16 slot50;                   /* 0x50 */
    u16 slot52;                   /* 0x52 */
    u16 slot54;                   /* 0x54 */
    u16 slot56;                   /* 0x56 */
    f32 runSpeed;                 /* 0x58 */
    f32 aimTurnRate;              /* 0x5C */
    s16 anim;                     /* 0x60: 0 strun, 1 rprun, 2 civrun, 3 iburun */
    s16 frameIdx;                 /* 0x62 */
    s16 state;                    /* 0x64 */
    u8 shotFired;                 /* 0x66 */
    s8 outOfRange;                /* 0x67 */
    f32 timer;                    /* 0x68 */
} FsNpc;

Vec3f gGroundTroopForwardAxis = { 0.0f, 0.0f, 1.0f };
f32 gGroundTroopShotScale[3] = { 0.5f, 0.5f, 0.5f };
u32 D_mission_overlay_8010B0C8[2] = { 0x3043FFFF, 0x14600012 };
extern s32 gMissionDifficulty;

/* Spawn record when the troop is a child of another NPC (slot flag 0x20). */
struct GtParentKind {
    u8 unk00[2];
    u8 kind;
};

struct GtParent {
    char *name;                   /* 0x00 */
    struct GtParentKind *kind;    /* 0x04 */
    struct GtVec3 *pos;           /* 0x08 */
    struct GtTemplate *tmpl;      /* 0x0C */
};

/* Message 4 (draw). */
struct GtDrawMsg {
    struct UnkRenderCtx *render;  /* 0x00 */
    s32 unk04;
    struct CraftNode **nodes;     /* 0x08 */
};

/* Message 5 (hit). */
struct GtHitMsg {
    u16 projectileSlot;           /* 0x00 */
    u16 shooter;
    u16 hitKind;
    u16 damage;                   /* 0x06 */
};

/* Message 9. */
struct GtSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
    } value;                      /* 0x00 */
    s32 waitCountMin;                  /* 0x04 */
    u8 waitCountIdx;                   /* 0x08 */
    u8 waitBooleanIdx;                   /* 0x09 */
    u8 waitBooleanValue;                   /* 0x0A */
    u8 unk0B[0xD];
    u8 kind;                      /* 0x18 */
};

/* Run/shoot animation pool entries, one pair per anim. */
struct GtAnimPair {
    u16 run;
    u16 shoot;
};

extern u8 D_main_bss_80138058[];


#include "fp_asm_helpers.h"

s32 tickGroundTroopFireEffect(void *owner);
void initGroundTroopObject(void *owner);

static inline void gtFireCue(FsNpc *npc, f32 dt, f32 one, f32 zero) {
    if (isPendingChildNpcActive(npc->obj) == 1 && validateActorTargetLOS(npc->obj) == 1) {
        initActorGun(npc->obj, one, zero, one, zero, tickGroundTroopFireEffect, 0, 10.0f, 15.0f, zero);
        tickActorGun(npc->obj, dt, zero, 0);
    }
}

void tryGroundTroopFire(FsNpc *npc, f32 dt) {
    GtFrame saved;
    Mat4x3 mtx;

    if (isPendingChildNpcActive(npc->obj) == 1) {
        saved = npc->frame;
        buildRotationMatrixX(mtx, npc->aimPitch);
        rotateMat34Y(mtx, npc->aimYaw);
        transformVec3ByMat34(mtx, saved.m[1], npc->frame.m[1]);
        transformVec3ByMat34(mtx, saved.m[2], npc->frame.m[2]);
        if (validateActorTargetLOS(npc->obj) == 1) {
            if (gGameSettings.expansionPakPresent != 0) {
                npc->state = 3;
            } else {
                gtFireCue(npc, dt, 1.0f, 0.0f);
            }
        }
        npc->frame = saved;
    }
}

void aimGroundTroopAtTarget(FsNpc *npc, f32 dt) {
    Mat4x3 mtx;
    Mat4x3 inv;
    f32 targetDir[4];
    f32 aimDir[4];
    f32 targetBuf[12];
    f32 ang;
    f32 maxStep;
    f32 pitch;

    if (isPendingChildNpcActive(npc->obj) == 1 && computeActorAnchorDeltaAfterLOS(npc->obj) == 1) {
        f32 axis[4];
        f32 q[4];
        f32 cross[4];
        f32 flatAxis[4];
        f32 flatAim[4];
        void *targetPos;

        targetPos = getObjectMeshTransformOrLocal(npc->obj, targetBuf);
        buildMat34FromFrame(mtx, (f32 (*)[3])npc, 1.0f);
        mat3x3InverseInto(inv, mtx);
        transformVec3ByMat34(inv, targetPos, aimDir);
        vec3NormalizeInto(targetDir, aimDir);
        buildRotationMatrixX(mtx, npc->aimPitch);
        rotateMat34Y(mtx, npc->aimYaw);
        transformVec3ByMat34(mtx, gGroundTroopForwardAxis, aimDir);
        ang = acosfApprox(vec3Dot(aimDir, targetDir)) * 57.29578f;
        if (0.001f < ang) {
            maxStep = npc->aimTurnRate * (dt * 30.0f);
            if (maxStep < ang) {
                ang = maxStep;
            }
            vec3Cross(axis, aimDir, targetDir);
            normalize_vector(axis);
            quatFromAxisAngle(q, axis, ang);
            rotateVec3ByQuat(q, aimDir, targetDir);
            axis[1] = 0.0f;
            axis[0] = targetDir[0];
            axis[2] = targetDir[2];
            ang = acosfApprox(vec3Dot(gGroundTroopForwardAxis, axis) / (vec3Length(gGroundTroopForwardAxis) * vec3Length(axis))) * 57.29578f;
            *(FsV3i *)flatAxis = *(FsV3i *)gGroundTroopForwardAxis;
            flatAxis[1] = 0.0f;
            *(FsV3i *)flatAim = *(FsV3i *)axis;
            flatAim[1] = 0.0f;
            vec3Cross(cross, flatAxis, flatAim);
            if (!(0.0f <= cross[1])) {
                ang = -ang;
            }
            buildRotationMatrixY(mtx, -ang);
            transformVec3ByMat34(mtx, targetDir, axis);
            axis[0] = 0.0f;
            npc->aimYaw = ang;
            pitch = acosfApprox(vec3Dot(gGroundTroopForwardAxis, axis) / (vec3Length(gGroundTroopForwardAxis) * vec3Length(axis))) * 57.29578f;
            if (!(axis[1] <= 0.0f)) {
                pitch = -pitch;
            }
            npc->aimPitch = pitch;
        }
    } else {
        Mat4x3 rot;
        f32 turned[4];
        f32 curDir[4];
        f32 axis[4];
        f32 q[4];
        f32 cross[4];
        f32 flatAxis[4];
        f32 flatAim[4];

        buildRotationMatrixX(rot, npc->aimPitch);
        rotateMat34Y(rot, npc->aimYaw);
        transformVec3ByMat34(rot, gGroundTroopForwardAxis, curDir);
        ang = acosfApprox(vec3Dot(gGroundTroopForwardAxis, curDir)) * 57.29578f;
        if (0.001f < ang) {
            maxStep = npc->aimTurnRate * (dt * 30.0f);
            if (maxStep < ang) {
                ang = maxStep;
            }
            vec3Cross(axis, curDir, gGroundTroopForwardAxis);
            normalize_vector(axis);
            quatFromAxisAngle(q, axis, ang);
            rotateVec3ByQuat(q, curDir, turned);
            axis[1] = 0.0f;
            axis[0] = turned[0];
            axis[2] = turned[2];
            ang = acosfApprox(vec3Dot(gGroundTroopForwardAxis, axis) / (vec3Length(gGroundTroopForwardAxis) * vec3Length(axis))) * 57.29578f;
            *(FsV3i *)flatAxis = *(FsV3i *)gGroundTroopForwardAxis;
            flatAxis[1] = 0.0f;
            *(FsV3i *)flatAim = *(FsV3i *)axis;
            flatAim[1] = 0.0f;
            vec3Cross(cross, flatAxis, flatAim);
            if (!(0.0f <= cross[1])) {
                ang = -ang;
            }
            buildRotationMatrixY(rot, -ang);
            transformVec3ByMat34(rot, turned, axis);
            axis[0] = 0.0f;
            npc->aimYaw = ang;
            pitch = acosfApprox(vec3Dot(gGroundTroopForwardAxis, axis) / (vec3Length(gGroundTroopForwardAxis) * vec3Length(axis))) * 57.29578f;
            if (!(axis[1] <= 0.0f)) {
                pitch = -pitch;
            }
            npc->aimPitch = pitch;
        }
    }
}

/* Swaps between the running and the shooting mesh. */
static inline void gtSwapMesh(FsNpc *ctx, s32 shoot) {
    releaseMeshInstance(ctx->mesh);
    ctx->mesh = instantiateHobObjectByName(shoot == 0 ? "gt_strun" : "gt_stsht");
    getNpcContextByIndex(((struct GtObject *)ctx->obj)->npcSlot)->mesh = (u32)ctx->mesh;
    buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
}

s32 npcGroundTroopUpdate(struct NpcContext *self, u16 msg, void *arg) {
    FsNpc *ctx;
    struct GtTemplate *tmpl;
    struct GtParent *parent;
    char *name;
    char *meshName;
    f32 speed;
    f32 inv;
    f32 dt;
    f32 offset[3];

    ctx = self->ctx;
    switch (msg) {
    case 1:
    case 8:
        tmpl = arg;
        parent = arg;
        self->flags |= 0x100;
        speed = 2.4f;
        if (gGameSettings.expansionPakPresent != 0) {
            speed = 12.0f;
        }
        if (!(self->flags & 0x20)) {
            ctx->tmpl = arg;
            ctx->frame.m[0][0] = tmpl->pos[0];
            ctx->frame.m[0][1] = tmpl->pos[1];
            ctx->frame.m[0][2] = tmpl->pos[2];
            name = (char *)tmpl + tmpl->nameOffset;
        } else {
            tmpl = parent->tmpl;
            ctx->tmpl = tmpl;
            switch (parent->kind->kind) {
            case 3:
            case 6:
            case 7:
                ctx->frame.row[0] = *parent->pos;
                name = parent->name;
                break;
            default:
                name = "-";
                ctx->frame.m[0][0] = 0.0f;
                ctx->frame.m[0][1] = 0.0f;
                ctx->frame.m[0][2] = 0.0f;
                break;
            }
        }
        switch (tmpl->type) {
        case 0x3B:
            ctx->anim = 0;
            meshName = "gt_strun";
            setPoolEntryPhase(((struct GtAnimPair *)gGroundTroopAnimSlots)[0].run, speed * tmpl->runSpeed);
            setPoolEntryPhase(((struct GtAnimPair *)gGroundTroopAnimSlots)[0].shoot, speed * tmpl->runSpeed);
            break;
        case 0x3C:
            ctx->anim = 1;
            meshName = "gt_rprun";
            setPoolEntryPhase(gGroundTroopAnimSlots[2], speed * tmpl->runSpeed);
            break;
        case 0x3D:
        default:
            ctx->anim = 2;
            meshName = "gt_civrun";
            setPoolEntryPhase(gGroundTroopAnimSlots[4], speed * tmpl->runSpeed);
            break;
        case 0x50:
            ctx->anim = 3;
            meshName = "gt_iburun";
            setPoolEntryPhase(gGroundTroopAnimSlots[6], speed * tmpl->runSpeed);
            break;
        }
        ctx->mesh = instantiateHobObjectByName(meshName);
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        inv = 1.0f / ctx->mesh->object_entry->afloat;
        ctx->scale = inv * tmpl->scale[0];
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1], inv * tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        ctx->slot50 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slot52 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : 0x16], self);
        ctx->slot54 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
        if (tmpl->wantsFourthSlot != 0) {
            ctx->slot56 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slot56 = 0xFFFF;
        }
        linkNpcIntoChain(gNpcCategoryHeads[0x11], self);
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        ctx->aimYaw = 0.0f;
        ctx->aimPitch = 0.0f;
        ctx->frameIdx = 0;
        ctx->outOfRange = 0;
        ctx->timer = 0.0f;
        createAndInitObject((struct ActorObject **)&ctx->obj, 0, self, (void *)initGroundTroopObject,
                            msg == 1 ? NULL : (void *)parent);
        if (*name != '-') {
            struct GtDatItem *item = getLevelDatItemByName(name);

            switch (item->kind) {
            case 3:
                initActorAsType1(ctx->obj, (void *)item, ctx->runSpeed, ctx->tmpl->startTime, ctx->tmpl->offsetDist, ctx->tmpl->offsetAngle, 0.0f);
                updateActorFlags(ctx->obj, 4, 0);
                break;
            case 7:
                initActorAsType2(ctx->obj, (s32)item, ctx->runSpeed, 5.0f);
                setType2ActorVelocity(ctx->obj, 4.0f, 3.0f, 22.5f, 180.0f, 1.0f);
                if (self->flags & 0x20) {
                    ctx->frame.m[0][0] = item->pos[0] + ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / item->rot[0]);
                    ctx->frame.m[0][1] = item->pos[1];
                    ctx->frame.m[0][2] = item->pos[2] + ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / item->rot[0]);
                    offset[0] = ctx->frame.m[0][0] - item->pos[0];
                    offset[1] = ctx->frame.m[0][1] - item->pos[1];
                    offset[2] = ctx->frame.m[0][2] - item->pos[2];
                    {
                        f32 len = vec3Length(offset);

                        if (item->rot[0] < len) {
                            ctx->frame.m[0][0] = item->pos[0] + offset[0] * (item->rot[0] / len);
                            ctx->frame.m[0][2] = item->pos[2] + offset[2] * (item->rot[0] / len);
                        }
                    }
                    ctx->frame.m[0][1] = sampleTerrainHeightAtWorldXz(ctx->frame.m[0][0], ctx->frame.m[0][2], D_main_bss_80138058, NULL);
                    ctx->frame.m[1][0] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    ctx->frame.m[1][1] = 0.0f;
                    ctx->frame.m[1][2] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    normalize_vector(ctx->frame.m[1]);
                }
                break;
            case 6:
                initActorAsType3(ctx->obj, (s32)item, ctx->runSpeed, 5.0f);
                setType3ActorParams(ctx->obj, 4.0f, 3.0f, 22.5f, 180.0f, 1.0f);
                if (self->flags & 0x20) {
                    ctx->frame.m[0][0] = item->pos[0] + fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / (64.0f / item->scale[0]));
                    ctx->frame.m[0][2] = item->pos[2] + fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / (64.0f / item->scale[2]));
                    ctx->frame.m[0][1] = sampleTerrainHeightAtWorldXz(ctx->frame.m[0][0], ctx->frame.m[0][2], D_main_bss_80138058, NULL);
                    ctx->frame.m[1][0] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    ctx->frame.m[1][1] = 0.0f;
                    ctx->frame.m[1][2] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    normalize_vector(ctx->frame.m[1]);
                }
                break;
            }
            updateActorFlags(ctx->obj, 4, 0);
        }
        ctx->shadow = allocateCraftShadow(ctx->scale, ctx->scale, 10);
        ctx->shadow->fadeHeight = 1.0f;
        ctx->shadow->lightShift = 0.0f;
        ctx->shadow->alphaScale = 0.8f;
        break;
    case 2:
        if (ctx->shadow != NULL) {
            rs_free(ctx->shadow);
        }
        initActorRenderDescriptorIfUninit(ctx->obj, getNpcCurrentHealth(ctx->obj) < 1, (void *)ctx->tmpl, 0, &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->obj);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)arg;
        if (gCurrentLevel == 0x14) {
            struct GtTemplate *t = ctx->tmpl;

            if ((t->objectiveBool != 0 && gObjectiveBooleans[t->objectiveBool - 1] == 0) ||
                (t->objectiveCount != 0 && gObjectiveCounts[t->objectiveCount - 1] < t->objectiveCountMin)) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
        }
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
        case 1:
            ctx->frameIdx = getPoolEntryFrameIndex(((struct GtAnimPair *)gGroundTroopAnimSlots)[ctx->anim].run);
            checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
            dispatchEffectByActorType(ctx->obj, dt);
            if (ctx->anim == 0) {
                if (gGameSettings.expansionPakPresent != 0) {
                    if (ctx->frameIdx >= 2) {
                        if (updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, 6, dt)) {
                            ctx->state = 1;
                        }
                        aimGroundTroopAtTarget(ctx, dt);
                        tryGroundTroopFire(ctx, dt);
                    }
                } else {
                    ctx->timer += dt;
                    if (ctx->timer >= 1.0f) {
                        ctx->timer -= 1.0f;
                        if (updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, 6, dt)) {
                            ctx->state = 1;
                        }
                        aimGroundTroopAtTarget(ctx, dt);
                        tryGroundTroopFire(ctx, dt);
                    }
                }
            }
            break;
        case 3:
            if ((ctx->frameIdx = getPoolEntryFrameIndex(((struct GtAnimPair *)gGroundTroopAnimSlots)[0].run)) == 0) {
                gtSwapMesh(ctx, 1);
                ctx->state = 4;
                ctx->shotFired = 0;
            } else {
                checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                dispatchEffectByActorType(ctx->obj, dt);
            }
            break;
        case 4:
            if ((ctx->frameIdx = getPoolEntryFrameIndex(gGroundTroopAnimSlots[1])) == 0 && ctx->shotFired == 1) {
                gtSwapMesh(ctx, 0);
                ctx->state = 1;
            } else if (ctx->frameIdx == 4) {
                gtFireCue(ctx, dt, 1.0f, 0.0f);
                ctx->shotFired = 1;
            }
            break;
        case 2:
            spawnExplosionSprite(ctx, ctx->radius * 3.0f);
            sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0x4E, 0x78, 0x3C);
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (ctx->tmpl->despawnOutOfRange == 0 || isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0) {
            ctx->outOfRange = 0;
        } else if (++ctx->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        destroyObjectOwnedNpcSlot(ctx->obj);
        return 1;
    case 4:
        {
            struct GtDrawMsg *draw = arg;

            buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
            submitMeshInstanceIfVisible(draw->render, ctx->mesh, ctx->frame.m[0], ctx->radius);
            if (ctx->shadow != NULL) {
                updateCraftShadow(draw->nodes, draw->render, &ctx->frame.basis, ctx->shadow);
            }
        }
        return 1;
    case 5:
        {
            struct GtHitMsg *hit = arg;

            if (getNpcCurrentHealth(ctx->obj) > 0) {
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0xC, 0x78, 0x3C);
                if (getObjectDetailLevel(ctx->obj) == 1 && gCinematicActive == 0) {
                    func_mission_overlay_800EFD6C(500);
                }
                if (dealDamageToNpc(ctx->obj, hit->damage) <= 0) {
                    ctx->state = 2;
                    unregisterAndFreeNpcSlot(ctx->slot50, self);
                    unregisterAndFreeNpcSlot(ctx->slot52, self);
                    unregisterAndFreeNpcSlot(ctx->slot54, self);
                    if (ctx->slot56 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot56, self);
                    }
                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                    {
                        struct GtTemplate *t = ctx->tmpl;
                        datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                        t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                    }
                    tallyMidDetailObject(self);
                    clearPendingChildNpc(ctx->obj);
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
            struct GtSetMsg *set = arg;

            switch (set->kind) {
            case 1:
                setType1ActorParams(ctx->obj, set->value.asFloat, set->waitBooleanIdx, set->waitBooleanValue, set->waitCountIdx, set->waitCountMin);
                return 1;
            case 8:
                if (getNpcCurrentHealth(ctx->obj) > 0) {
                    unregisterAndFreeNpcSlot(ctx->slot52, self);
                    ctx->slot52 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0x17 : 0x16], self);
                    unregisterAndFreeNpcSlot(ctx->slot54, self);
                    ctx->slot54 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 7 : 9], self);
                    if (ctx->slot56 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot56, self);
                        if (ctx->tmpl->wantsFourthSlot != 0) {
                            ctx->slot56 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0xD : 0xC], self);
                        }
                    }
                    setObjectDetailLevel(ctx->obj, set->value.asInt);
                }
                return 1;
            case 9:
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0x4E, 0x78, 0x3C);
                {
                    struct GtTemplate *t = ctx->tmpl;
                    datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                    t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                }
                spawnStaticShadowNpc(ctx, ctx->scale, ctx->scale, 0xC);
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
        }
        break;
    case 7:
        dispatchSlotAction5IfActive(self, arg);
        break;
    }
    return 1;
}

s32 tickGroundTroopFireEffect(void *owner) {
    AttachMtx mtx;
    f32 progress;
    FsNpc *npc = (FsNpc *)((struct NpcContext *)owner)->ctx;
    u8 hit;

    mtx = *(AttachMtx *)npc;
    mtx.m[1] -= npc->scale * 2.4f;
    resolveNpcAttachmentPos((struct ActorObject *)npc->obj, mtx.mm, 10.0f, 45.0f);
    hit = checkGunLineOfFire(npc->obj, mtx.m, 0, &progress);
    if (hit == 1) {
        triggerCueWithSlotEffect(npc->obj, 6, mtx.m, gGroundTroopShotScale, hit, 10.0f, progress);
        sndAddEmitter(0, (struct SndFVector *)npc, (struct SndFVector *)&npc->frame.row[3], 12.0f, 0.8f, 0, 0x1D, 0x6E, 0x28);
    }
    return 0;
}

void initGroundTroopObject(void *owner) {
    FsNpc *npc = (FsNpc *)((struct NpcContext *)owner)->ctx;
    u8 *tmpl = (u8 *)npc->tmpl;

    npc->state = 0;
    npc->runSpeed = npc->tmpl->runSpeed;
    npc->aimTurnRate = 10.0f;
    setNpcHealth(npc->obj, (s32 *)(tmpl + 0x6C), tmpl);
    setObjectDetailLevel(npc->obj, npc->tmpl->detailLevel);
    if (npc->anim == 0) {
        initActorTargeting(npc->obj, ((f32 *)(tmpl + 0xAC))[gMissionDifficulty], ((f32 *)(tmpl + 0xB0))[gMissionDifficulty], ((f32 *)(tmpl + 0xB4))[gMissionDifficulty], ((f32 *)(tmpl + 0xB8))[gMissionDifficulty]);
        initActorGun((struct ActorObject *)npc->obj, 1.0f, 0.0f, 1.0f, 0.0f, tickGroundTroopFireEffect, 0, 10.0f, 15.0f, 0.0f);
    }
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_ground_troops", fake_func_800E8A34);
