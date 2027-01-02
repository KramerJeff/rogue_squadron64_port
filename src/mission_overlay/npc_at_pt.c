// The AT-PT walker NPC ("atpt_imp"), placed from a level DAT item (AtPtTemplate). It walks on the walk/start/stop
// animations with footstep sounds (playAtPtFootstepSounds, switchAtPtWalkAnim), turns its gun toward a target
// (aimAtPtGunAtTarget) and fires through fireAtPtCannon, then breaks up into debris
// and fire when destroyed. AtPt is the NPC context. Entry points: npcAtPtUpdate (the NPC message handler) and
// resetAtPtHitSpeechCooldown (from object_context_pool.c).
#include "common.h"
#include "main/object_collision.h"
#include "main/npc_cues_emitters.h"
#include "game_settings.h"
#include "main/streamed_voices_3d_audio.h"
#include "PR/ultratypes.h"

#include "common_types.h"
#include "levels.h"
#include "mission_overlay/npc_at_pt.h"
#include "main/main_heap.h"
#include "main/random_numbers.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/192E0.h"
#include "main/dat_file_loading.h"
#include "main/matrix_frame_math.h"
#include "main/scene_slots.h"
#include "main/terrain_sampling.h"
#include "main/random_effect_npcs.h"
#include "main/dat_npc_setup.h"
#include "main/speech_playback.h"
#include "main/craft_npc_spawning.h"
#include "main/debris_npcs.h"
#include "main/explosion_effects.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "hob.h"
#include "main/mesh_objects.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "main/mesh_objects.h"
#include "main/model_animation.h"


struct AtPtVec3 {
    f32 x, y, z;
};

#include "npc_common.h"

/* Rows: position, forward, up, velocity. */
typedef union {
    Mat4x3 m;
    struct BankingBasis basis;
    struct AtPtVec3 row[4];
} AtPtFrame;

/* The level dat item an AT-PT is placed from. */
struct AtPtTemplate {
    u8 unk00[0x10];
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u16 triggerZones[0x1C];             /* 0x34: to checkDatTriggerZoneCrossings */
    s32 health;                         /* 0x6C */
    struct ObjectiveCallArgs objective;  /* 0x70 */
    s32 despawnOutOfRange;              /* 0x88: destroy when out of range */
    s32 nameOffset;                     /* 0x8C */
    f32 walkSpeed;                      /* 0x90 */
    f32 pathOffsetDist;                 /* 0x94 */
    f32 pathOffsetAngle;                /* 0x98 */
    f32 pathStartTime;                  /* 0x9C */
    s32 detailLevel;                    /* 0xA0 */
    s32 unkA4;                          /* 0xA4 */
    s32 linkSlotCat12;                  /* 0xA8: also link into category 12/13 */
    s32 targetMode;                     /* 0xAC: to updateActorTargetSelection */
    s32 targetAlt;                      /* 0xB0: to updateActorTargetSelection */
    f32 motionParams[9];                /* 0xB4: per-difficulty motion parameters, then the cue parameters */
    f32 shotLockAngle[3];               /* 0xD8: per-difficulty homing cone of the shot (degrees) */
};

/* Object record handled by this file (self->ctx). */
typedef struct {
    /* 0x00 */ AtPtFrame frame;
    /* 0x30 */ struct MeshInstance *mesh;
    /* 0x34 */ struct AtPtTemplate *tmpl;
    /* 0x38 */ void *obj;
    /* 0x3C */ struct meshdef0_inner *gunMat;
    /* 0x40 */ struct meshdef0_inner *barrelMat;
    /* 0x44 */ struct meshdef0 *gunPart;
    /* 0x48 */ struct meshdef0 *barrelPart;
    /* 0x4C */ struct CraftShadow *shadow;
    /* 0x50 */ f32 radius;
    /* 0x54 */ f32 scale;
    /* 0x58 */ f32 aimTurnRate;
    /* 0x5C */ f32 fade;
    /* 0x60 */ f32 recoil;
    /* 0x64 */ f32 aimYaw;
    /* 0x68 */ f32 aimPitch;
    /* 0x6C */ s16 state;
    /* 0x6E */ s16 unk6E;
    /* 0x70 */ f32 stepPhase;
    /* 0x74 */ f32 nextStepTime;
    /* 0x78 */ u16 stepIdx;
    /* 0x7A */ u16 slotCat14;
    /* 0x7C */ u16 slotCat22;
    /* 0x7E */ u16 pad7E;
    /* 0x80 */ u16 slotCat7;
    /* 0x82 */ u16 slotCat12;
    /* 0x84 */ s16 animIdx;
    /* 0x86 */ s16 pad86;
    /* 0x88 */ void *anim[3];
    /* 0x94 */ s32 animSlot;
    /* 0x98 */ s32 chan;
    /* 0x9C */ f32 phase;
    /* 0xA0 */ f32 dur;
    /* 0xA4 */ f32 rate;
    /* 0xA8 */ f32 waitTime;
    /* 0xAC */ s32 waitCountMin;
    /* 0xB0 */ u8 waitCountIdx;
    /* 0xB1 */ u8 waitBooleanIdx;
    /* 0xB2 */ u8 waitBooleanValue;
    /* 0xB3 */ u8 pendingState;
    /* 0xB4 */ s32 outOfRange;
} AtPt;

struct AtPtSlot {
    u8 unk00[4];
    AtPt *ctx; /* 0x04 */
};

void initAtPtObject(struct AtPtSlot *owner);
s32 fireAtPtCannon(struct AtPtSlot *owner, s32 barrel);

extern s32 gMissionDifficulty;
f32 gAtPtLodDistances[3] = { 6.0f, 12.0f, 12.0f };
f32 gAtPtForwardAxis[3] = { 0.0f, 0.0f, 1.0f };
f32 gAtPtShotScale[3] = { 2.0f, 2.0f, 2.0f };
f32 gAtPtWalkStepTimes[5] = { 0.16f, 0.333f, 0.67f, 0.845f, 2.0f };
u8 gAtPtWalkStepSounds[4] = { 0x00, 0x01, 0x00, 0x01 };
f32 gAtPtStartStepTimes[4] = { 0.185f, 0.605f, 0.825f, 2.0f };
u8 gAtPtStartStepSounds[4] = { 0x01, 0x00, 0x01, 0x00 };
f32 gAtPtStopStepTimes[2] = { 0.39f, 2.0f };
u8 gAtPtStopStepSounds[8] = { 0x00, 0x40, 0x01, 0x40, 0x08, 0x04, 0x2C, 0x75 };
f32 gAtPtHitSpeechReadyTime;

void initAtPtObject(struct AtPtSlot *owner) {
    AtPt *ctx;
    struct AtPtTemplate *tmpl;

    ctx = owner->ctx;
    if (setNpcHealth(ctx->obj, &ctx->tmpl->health, (void *)ctx->tmpl) > 0) {
        tmpl = ctx->tmpl;
        ctx->state = 0;
        ctx->recoil = 0.0f;
        ctx->unk6E = 0;
        ctx->fade = 1.0f;
        ctx->aimTurnRate = (gMissionDifficulty + ctx->tmpl->motionParams)[2] * 10.0f;
        initActorTargeting(ctx->obj, (gMissionDifficulty + ctx->tmpl->motionParams)[0],
                              (gMissionDifficulty + ctx->tmpl->motionParams)[1], (gMissionDifficulty + ctx->tmpl->motionParams)[3],
                              (gMissionDifficulty + ctx->tmpl->motionParams)[4]);
        initActorGun(ctx->obj, tmpl->motionParams[5], tmpl->motionParams[6], tmpl->motionParams[7], tmpl->motionParams[8],
                                fireAtPtCannon, 0, 10.0f, 15.0f, 0.0f);
        setObjectDetailLevel(ctx->obj, ctx->tmpl->detailLevel);
    } else {
        ctx->state = 3;
    }
}


void playAtPtFootstepSounds(AtPt *ctx, f32 dt, u8 silent) {
    f32 *stepTimes;
    u8 *stepSounds;
    f32 t;

    switch (ctx->animIdx) {
    case 0:
        stepTimes = gAtPtWalkStepTimes;
        stepSounds = gAtPtWalkStepSounds;
        break;
    case 1:
        stepTimes = gAtPtStartStepTimes;
        stepSounds = gAtPtStartStepSounds;
        break;
    case 2:
        stepTimes = gAtPtStopStepTimes;
        stepSounds = gAtPtStopStepSounds;
        break;
    default:
        return;
    }
    t = ctx->stepPhase + dt / ctx->dur;
    ctx->stepPhase = t;
    if (t > 1.0f) {
        ctx->stepIdx = 0;
        ctx->stepPhase = ctx->phase;
        ctx->nextStepTime = stepTimes[0];
        return;
    }
    if (silent == 0 && ctx->nextStepTime <= t) {
        if (stepSounds[(s16)ctx->stepIdx++] == 0) {
            sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 12.0f, 0.3f, 0, 0x62, 0x78, 0x28);
        } else {
            sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 12.0f, 0.3f, 0, 0x63, 0x78, 0x28);
        }
        ctx->nextStepTime = stepTimes[(s16)ctx->stepIdx];
    }
}


s32 fireAtPtCannon(struct AtPtSlot *owner, s32 barrel) {
    Mat4x3 muzzle;
    /* message 0xA to the weapon cue (CueSetMsg in npc_cues_emitters.c): target, turn rate, lock cone; the trailing words are unused here but set the stack frame size */
    struct {
        s16 id;
        s16 target;
        s32 pad04[2];
        f32 turnRate;
        f32 lockAngle;
        s32 pad[2];
    } msg;
    s32 hit;
    AtPt *ctx;

    ctx = owner->ctx;
    computeAttachPointTransform(ctx->mesh, "a_b", barrel, (f32 *)muzzle, 0, 0);
    if (barrel == 0) {
        setActorGunBarrelDelay(ctx->obj, 0.06666667f, 0);
        ctx->fade = 0.0f;
    }
    hit = checkGunLineOfFire(ctx->obj, (f32 *)muzzle, 0, 0);
    if (hit == 1) {
        msg.id = 0;
        msg.target = getActorTargetSlot(ctx->obj);
        msg.turnRate = 5.0f;
        msg.lockAngle = *(gMissionDifficulty + ctx->tmpl->shotLockAngle); /* index first: addu (idx, base) */
        slotDispatcherIter(triggerCueWithSlotEffect(ctx->obj, 4, (f32 *)muzzle, gAtPtShotScale, hit, 10.0f, -1.0f), 0xA, (void *)&msg);
        sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 20.0f, 0.4f, 0, 0xD, 0x78, 0x28);
    }
    return 0;
}


typedef struct { f32 x, y, z; } AimVec3;

void aimAtPtGunAtTarget(AtPt *npc, f32 dt) {
    f32 mtx[12];
    f32 inv[12];
    f32 targetDir[3];
    f32 aimDir[3];
    f32 targetPos[3];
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

        predictTargetLeadPosition(npc->frame.m[0], (void *)getObjectMeshTransformOrLocal(npc->obj, targetBuf), 10.0f, targetPos);
        buildMat34FromFrame((void *)mtx, npc->frame.m, 1.0f);
        mat3x3InverseInto((void *)inv, (void *)mtx);
        transformVec3ByMat34((void *)inv, targetPos, aimDir);
        aimDir[0] += npc->scale * -0.033912f;
        aimDir[1] += npc->scale * 13.6147f;
        aimDir[2] += npc->scale * -6.70809f;
        vec3NormalizeInto(targetDir, aimDir);
        buildRotationMatrixX((void *)mtx, npc->aimPitch);
        rotateMat34Y((void *)mtx, npc->aimYaw);
        transformVec3ByMat34((void *)mtx, gAtPtForwardAxis, aimDir);
        ang = acosfApprox(vec3Dot(aimDir, targetDir)) * 57.29578f;
        if (0.001f < ang) {
            maxStep = npc->aimTurnRate * dt;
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
            ang = acosfApprox(vec3Dot(gAtPtForwardAxis, axis) / (vec3Length(gAtPtForwardAxis) * vec3Length(axis))) * 57.29578f;
            *(AimVec3 *)flatAxis = *(AimVec3 *)gAtPtForwardAxis;
            flatAxis[1] = 0.0f;
            *(AimVec3 *)flatAim = *(AimVec3 *)axis;
            flatAim[1] = 0.0f;
            vec3Cross(cross, flatAxis, flatAim);
            if (!(0.0f <= cross[1])) {
                ang = -ang;
            }
            buildRotationMatrixY((void *)mtx, -ang);
            transformVec3ByMat34((void *)mtx, targetDir, axis);
            axis[0] = 0.0f;
            npc->aimYaw = ang;
            pitch = acosfApprox(vec3Dot(gAtPtForwardAxis, axis) / (vec3Length(gAtPtForwardAxis) * vec3Length(axis))) * 57.29578f;
            if (!(axis[1] <= 0.0f)) {
                pitch = -pitch;
            }
            npc->aimPitch = pitch;
            if (25.0f < npc->aimYaw) {
                npc->aimYaw = 25.0f;
            } else if (npc->aimYaw < -25.0f) {
                npc->aimYaw = -25.0f;
            }
            if (25.0f < npc->aimPitch) {
                npc->aimPitch = 25.0f;
            } else if (npc->aimPitch < -25.0f) {
                npc->aimPitch = -25.0f;
            }
        }
    } else {
        f32 rot[12];
        f32 turned[4];
        f32 curDir[4];
        f32 axis[4];
        f32 q[4];
        f32 cross[4];
        f32 flatAxis[4];
        f32 flatAim[4];

        buildRotationMatrixX((void *)rot, npc->aimPitch);
        rotateMat34Y((void *)rot, npc->aimYaw);
        transformVec3ByMat34((void *)rot, gAtPtForwardAxis, curDir);
        ang = acosfApprox(vec3Dot(gAtPtForwardAxis, curDir)) * 57.29578f;
        if (0.001f < ang) {
            if (npc->aimTurnRate * (dt * 30.0f) < ang) {
                ang = npc->aimTurnRate * (dt * 30.0f);
            }
            vec3Cross(axis, curDir, gAtPtForwardAxis);
            normalize_vector(axis);
            quatFromAxisAngle(q, axis, ang);
            rotateVec3ByQuat(q, curDir, turned);
            axis[1] = 0.0f;
            axis[0] = turned[0];
            axis[2] = turned[2];
            ang = acosfApprox(vec3Dot(gAtPtForwardAxis, axis) / (vec3Length(gAtPtForwardAxis) * vec3Length(axis))) * 57.29578f;
            *(AimVec3 *)flatAxis = *(AimVec3 *)gAtPtForwardAxis;
            flatAxis[1] = 0.0f;
            *(AimVec3 *)flatAim = *(AimVec3 *)axis;
            flatAim[1] = 0.0f;
            vec3Cross(cross, flatAxis, flatAim);
            if (!(0.0f <= cross[1])) {
                ang = -ang;
            }
            buildRotationMatrixY((void *)rot, -ang);
            transformVec3ByMat34((void *)rot, turned, axis);
            axis[0] = 0.0f;
            npc->aimYaw = ang;
            pitch = acosfApprox(vec3Dot(gAtPtForwardAxis, axis) / (vec3Length(gAtPtForwardAxis) * vec3Length(axis))) * 57.29578f;
            if (!(axis[1] <= 0.0f)) {
                pitch = -pitch;
            }
            npc->aimPitch = pitch;
        }
    }
}


void switchAtPtWalkAnim(AtPt *ctx) {
    clearModelAnimChannelEntry(ctx->chan);
    releaseModelAnimSlot(ctx->animSlot);
    switch (ctx->pendingState) {
    case 1:
        ctx->animIdx = 2;
        ctx->dur = 1.0f / (ctx->dur * ctx->rate);
        ctx->rate = 0.14400001f / ctx->scale;
        break;
    case 2:
        ctx->phase = 0.0f;
        ctx->animIdx = 1;
        ctx->dur = 1.0f / (ctx->dur * ctx->rate);
        ctx->rate = 0.074999996f / ctx->scale;
        break;
    case 3:
        ctx->animIdx = 0;
        ctx->dur = 1.0f / (ctx->dur * ctx->rate);
        ctx->rate = 0.06f / ctx->scale;
        break;
    default:
        return;
    }
    ctx->dur = 1.0f / (ctx->dur * ctx->rate);
    ctx->animSlot = flattenAnimTreeAndAllocateSlot((struct UnkAnimHandleNode *)ctx->mesh->meshdef0[0].firstChild, ctx->anim[ctx->animIdx]);
    ctx->chan = markModelAnimChannelEntryActive(ctx->animSlot, 0);
    setModelAnimSlotCycleDuration(ctx->animSlot, ctx->dur);
    playAtPtFootstepSounds(ctx, 10.0f, 1);
    ctx->pendingState = 0;
}

/* Spawn record when the AT-PT is a child of another NPC (slot flag 0x20). */
struct AtPtParentKind {
    u8 unk00[2];
    u8 kind;
};

struct AtPtParent {
    char *name;                   /* 0x00 */
    struct AtPtParentKind *kind;  /* 0x04 */
    struct AtPtVec3 *pos;         /* 0x08 */
    struct AtPtTemplate *tmpl;    /* 0x0C */
};

/* Message 4 (draw). */
struct AtPtDrawMsg {
    struct UnkRenderCtx *render;  /* 0x00 */
    s32 unk04;
    struct CraftNode **nodes;     /* 0x08 */
};

/* Message 5 (hit). */
struct AtPtHitMsg {
    u16 projectileSlot;           /* 0x00 */
    u16 attacker;                 /* 0x02 */
    u16 weaponType;               /* 0x04 */
    u16 damage;                   /* 0x06 */
};

/* Message 9. */
struct AtPtSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
    } value;                      /* 0x00 */
    s32 waitCountMin;              /* 0x04 */
    u8 waitCountIdx;              /* 0x08 */
    u8 waitBooleanIdx;            /* 0x09 */
    u8 waitBooleanValue;          /* 0x0A */
    u8 pad0B[0xD];
    u8 kind;                      /* 0x18 */
};

/* The camera object; its view matrix holds the camera position in row 3. */
struct AtPtCamera {
    u8 pad00[0x28];
    Mat4x3 view;                  /* 0x28 */
};

extern u8 D_main_bss_80138058[];


/* Turns the frame by the aim angles for the line-of-sight test, then restores it. */
static inline s32 atPtAimHasLos(AtPt *ctx) {
    AtPtFrame saved;
    Mat4x3 mtx;
    s32 hit;

    hit = 0;
    if (isPendingChildNpcActive(ctx->obj) == 1) {
        saved = ctx->frame;
        buildRotationMatrixX(mtx, ctx->aimPitch);
        rotateMat34Y(mtx, ctx->aimYaw);
        transformVec3ByMat34(mtx, saved.m[1], ctx->frame.m[1]);
        transformVec3ByMat34(mtx, saved.m[2], ctx->frame.m[2]);
        if (validateActorTargetLOS(ctx->obj) == 1) {
            hit = 1;
        }
        ctx->frame = saved;
    }
    return hit;
}

s32 npcAtPtUpdate(struct NpcContext *self, u16 msg, void *arg) {
    AtPt *ctx;
    struct AtPtTemplate *tmpl;
    struct AtPtParent *parent;
    char *name;
    f32 dt;
    f32 t;
    f32 inv;
    f32 step;
    f32 *lods;
    struct MeshInstance *mesh;

    ctx = self->ctx;
    switch (msg) {
    case 1:
    case 8:
        tmpl = arg;
        parent = arg;
        if (!(self->flags & 0x20)) {
            ctx->tmpl = arg;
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
        /* The mesh store comes from v0 and the copy in a0 is used for the LOD table. */
        mesh = ctx->mesh = instantiateHobObjectByName("atpt_imp");
        if (gGameSettings.expansionPakPresent != 0) {
            lods = gAtPtLodDistances;
        } else {
            lods = &gAtPtLodDistances[2];
        }
        mesh->lodDistances = lods;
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
        ctx->slotCat14 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slotCat22 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : 0x16], self);
        ctx->gunMat = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "rohr_tra", (ctx->gunPart = 0, (s32 *)&ctx->gunPart));
        ctx->barrelMat = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "barrel_t", (ctx->barrelPart = 0, (s32 *)&ctx->barrelPart));
        ctx->slotCat7 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
        if (tmpl->linkSlotCat12 != 0) {
            ctx->slotCat12 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slotCat12 = 0xFFFF;
        }
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        ctx->aimYaw = 0.0f;
        ctx->aimPitch = 0.0f;
        ctx->outOfRange = 0;
        ctx->shadow = allocateCraftShadow(ctx->scale * 6.0f, ctx->scale * 10.0f, 10);
        ctx->shadow->fadeHeight = 1.0f;
        ctx->shadow->forwardOffset = ctx->scale * 0.0f;
        ctx->shadow->lightShift = 0.0f;
        ctx->shadow->alphaScale = 0.6f;
        createAndInitObject((struct ActorObject **)&ctx->obj, 0, self, (void *)initAtPtObject,
                            msg == 1 ? NULL : (void *)parent);
        if (*name != '-') {
            void *item = getLevelDatItemByName(name);

            initActorAsType1(ctx->obj, item, ctx->tmpl->walkSpeed, ctx->tmpl->pathStartTime, ctx->tmpl->pathOffsetDist, ctx->tmpl->pathOffsetAngle, 0.0f);
            updateActorFlags(ctx->obj, 0x17, 0);
        }
        ctx->animIdx = 0;
        ctx->stepPhase = 0.0f;
        ctx->rate = 0.06f / ctx->scale;
        ctx->nextStepTime = gAtPtWalkStepTimes[0];
        ctx->stepIdx = 0;
        ctx->pendingState = 0;
        ctx->anim[0] = load_model_animation("reb_stuff/atpt_walk");
        ctx->anim[1] = load_model_animation("reb_stuff/atpt_start");
        ctx->anim[2] = load_model_animation("reb_stuff/atpt_stop");
        ctx->animSlot = flattenAnimTreeAndAllocateSlot((struct UnkAnimHandleNode *)ctx->mesh->meshdef0[0].firstChild, ctx->anim[ctx->animIdx]);
        ctx->chan = markModelAnimChannelEntryActive(ctx->animSlot, 0);
        ctx->phase = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.015625f);
        ctx->dur = 1.0f / (ctx->tmpl->walkSpeed * ctx->rate);
        setModelAnimSlotCycleDuration(ctx->animSlot, ctx->dur);
        seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, 0.0f);
        return 1;
    case 2:
        if (ctx->anim[0] != NULL) {
            ctx->anim[0] = NULL;
            clearModelAnimChannelEntry(ctx->chan);
            releaseModelAnimSlot(ctx->animSlot);
        }
        rs_free(ctx->shadow);
        initActorRenderDescriptorIfUninit(ctx->obj, getNpcCurrentHealth(ctx->obj) < 1, (void *)ctx->tmpl, 0, &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->obj);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)arg;
        /* Computed before the fade test, as in the target. */
        step = dt * 4.0f;
        if (ctx->fade < 1.0f) {
            t = ctx->fade + step;
            ctx->fade = t;
            if (t > 1.0f) {
                ctx->fade = 1.0f;
                ctx->recoil = 0.0f;
            } else if (t < 0.2f) {
                ctx->recoil = t * 5.0f;
            } else {
                ctx->recoil = 1.0f - (t - 0.2f) * 1.25f;
            }
        }
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
        case 1:
            switch (ctx->animIdx) {
            case 0:
                checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                dispatchEffectByActorType(ctx->obj, dt);
                ctx->phase += dt / ctx->dur;
                if (ctx->phase >= 1.0f) {
                    ctx->phase -= 1.0f;
                    if (ctx->pendingState != 0) {
                        switchAtPtWalkAnim(ctx);
                    }
                }
                playAtPtFootstepSounds(ctx, dt, 0);
                break;
            case 1:
                checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                dispatchEffectByActorType(ctx->obj, dt);
                ctx->phase += dt / ctx->dur;
                if (ctx->phase >= 1.0f) {
                    /* Phase before the flag store: the other order reuses the sum through a mov.s. */
                    ctx->phase -= 1.0f;
                    ctx->pendingState = 3;
                    switchAtPtWalkAnim(ctx);
                }
                playAtPtFootstepSounds(ctx, dt, 0);
                break;
            case 2:
                if (ctx->phase < 1.0f) {
                    ctx->phase += dt / ctx->dur;
                    if (ctx->phase >= 1.0f) {
                        ctx->phase = 1.0f;
                        setType1ActorParams(ctx->obj, ctx->waitTime, ctx->waitBooleanIdx, ctx->waitBooleanValue, ctx->waitCountIdx, ctx->waitCountMin);
                    } else {
                        checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                        dispatchEffectByActorType(ctx->obj, dt);
                        playAtPtFootstepSounds(ctx, dt, 0);
                    }
                } else {
                    dispatchEffectByActorType(ctx->obj, dt);
                    if (ctx->pendingState != 0) {
                        switchAtPtWalkAnim(ctx);
                    }
                }
                break;
            }
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, ctx->phase * ctx->dur);
            if (updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, ctx->tmpl->targetAlt, dt)) {
                ctx->state = 1;
            }
            aimAtPtGunAtTarget(ctx, dt);
            if (atPtAimHasLos(ctx) == 1) {
                tickActorGun(ctx->obj, dt, 0.0f, 0);
            }
            break;
        case 2:
            /* The return inside the block frees its stack slots for message 4. */
            {
                f32 at[3];
                f32 dir[3];
                struct AtPtVec3 center;
                u8 color[4] = {0x9C, 0x52, 0x10, 0xFF};
                f32 fxScale;
                s32 n;
                s32 i;
                f32 a, b;

                fxScale = ctx->scale * 13.333f;
                transformMeshPartIntoWorld(ctx->mesh, &center.x);
                spawnExplosionSprite(&center, ctx->radius * 3.0f);
                spawnTerrainPointLight(ctx->frame.m[0]);
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.7f, 0, 0x21, 0x7D, 0x50);
                /* The level test sits after the spawns in the target and jumps back into them. */
                if (gGameSettings.expansionPakPresent != 0) {
                spawnFire:
                    spawnOrientedNpc(0x8002, (void *)&center, NULL, 0, fxScale * 0.75f, fxScale * 1.2f, 1.0f, 0.6f);
                    spawnOrientedNpc(0x8003, (void *)&center, NULL, color, fxScale * 0.6f, fxScale, 1.0f, 0.6f);
                } else {
                    /* s32: the target's decision tree uses slti (enum Level compares unsigned). */
                    switch ((s32)gCurrentLevel) {
                    case 3:
                    case 6:
                    case 9:
                    case 13:
                        break;
                    default:
                        goto spawnFire;
                    }
                }
                spawnDestructionEffectBurst(ctx->frame.m[0], 0xFFFF, 1.6f, fxScale * 1.6f, 1.4f, 1.0f);
                n = (s16)((s16)rand() % 3) + 4;
                for (i = 0; i < n; i++) {
                    randomDirectionInCone(at, dir, ctx->radius * 0.5f, 0x3C, 0, 0);
                    at[0] += center.x;
                    at[1] += center.y;
                    at[2] += center.z;
                    scaleVec3ByRandomRange(dir, 3.0f, 4.0f);
                    a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 12.8f) + 12.0f;
                    b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.0078125f) + 1.4f;
                    spawnDebris1Npc(at, dir, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
                }
                /* 0x41666667: one ulp above 14.4f, probably a folded product in the original. */
                spawnStaticShadowNpc(ctx, ctx->scale * 14.400001f, ctx->scale * 20.0f, 0xC);
                ctx->state = 3;
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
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
            struct AtPtDrawMsg *draw = arg;

            if (isMeshSphereVisible(draw->render, (s32)ctx->mesh, ctx, ctx->radius) != 0) {
                if (ctx->state != 3) {
                    struct AtPtVec3 below;
                    struct AtPtVec3 cam;
                    struct AtPtVec3 ray;
                    struct meshdef0 *part;
                    f32 (*m)[3];
                    s32 partFlags;

                    below.x = ctx->frame.m[0][0] - ctx->frame.m[1][0] * ctx->scale * 0.3f;
                    below.y = ctx->frame.m[0][1] - ctx->scale * 20.0f;
                    below.z = ctx->frame.m[0][2] - ctx->frame.m[1][2] * ctx->scale * 0.3f;
                    /* One matrix pointer for the camera view and the part matrices (s2 in the target). */
                    m = ((struct AtPtCamera *)gSceneViewSlots[0].camera)->view;
                    cam.x = m[3][0];
                    cam.y = m[3][1];
                    cam.z = m[3][2];
                    ray.x = below.x - cam.x;
                    ray.y = below.y - cam.y;
                    ray.z = below.z - cam.z;
                    if (raycastTerrain(&cam.x, &ray.x, D_main_bss_80138058, NULL) == 0) {
                        applyModelAnimSlotToNodes(ctx->animSlot);
                    }
                    part = ctx->gunPart;
                    m = ctx->gunMat->mtx;
                    translateMat34(m, -part->somevector0[0], -part->somevector0[1], -part->somevector0[2]);
                    rotateMat34X(m, ctx->aimPitch);
                    rotateMat34Y(m, ctx->aimYaw);
                    translateMat34(m, part->somevector0[0], part->somevector0[1], part->somevector0[2]);
                    part = ctx->barrelPart;
                    m = ctx->barrelMat->mtx;
                    setMat34Identity(m);
                    if (part->flags & 1) {
                        translateMat34(m, -part->somevector0[0], -part->somevector0[1], -part->somevector0[2]);
                    }
                    if (part->flags & 2) {
                        applyScaleToMat3x4(m, part->somevector1[0], part->somevector1[1], part->somevector1[2]);
                    }
                    if (part->flags & 4) {
                        rotateMat34ByQuat(m, part->somequat0);
                    }
                    translateMat34(m, 0.0f, 0.0f, ctx->recoil * -2.0f);
                    partFlags = part->flags;
                    if ((partFlags & 9) == 9) {
                        translateMat34(m, part->somevector2[0] + part->somevector0[0], part->somevector2[1] + part->somevector0[1],
                                      part->somevector2[2] + part->somevector0[2]);
                    } else if ((partFlags & 9) == 8) {
                        translateMat34(m, part->somevector2[0], part->somevector2[1], part->somevector2[2]);
                    } else if (partFlags & 1) {
                        translateMat34(m, part->somevector0[0], part->somevector0[1], part->somevector0[2]);
                    }
                }
                buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
                submitMeshInstanceIfVisible(draw->render, ctx->mesh, ctx->frame.m[0], ctx->radius);
            } else {
                releaseMeshInstanceId((void *)ctx->mesh);
                buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
                if (rs64_long_view()) {
                    if (ctx->state != 3) {
                        rs64_far_pose(ctx->mesh, ctx->animSlot);
                        rs64_far_turn(ctx->mesh, ctx->gunMat, ctx->gunPart->somevector0, ctx->aimPitch, ctx->aimYaw, 1);
                    }
                    submitMeshInstanceIfVisible(draw->render, ctx->mesh, ctx->frame.m[0], ctx->radius);
                }
            }
            if (ctx->shadow != NULL) {
                updateCraftShadow(draw->nodes, draw->render, &ctx->frame.basis, ctx->shadow);
            }
        }
        return 1;
    case 5:
        {
            struct AtPtHitMsg *hit = arg;

            if (getNpcCurrentHealth(ctx->obj) > 0) {
                spawnNpcHitImpactEffects((void *)hit);
                sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0x2A, 0x7D, 0x50);
                if (dealDamageToNpc(ctx->obj, hit->damage) <= 0) {
                    ctx->state = 2;
                    unregisterAndFreeNpcSlot(ctx->slotCat14, self);
                    unregisterAndFreeNpcSlot(ctx->slotCat22, self);
                    unregisterAndFreeNpcSlot(ctx->slotCat7, self);
                    if (ctx->slotCat12 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slotCat12, self);
                    }
                    linkNpcIntoChain(gNpcCategoryHeads[10], self);
                    {
                        struct AtPtTemplate *t = ctx->tmpl;
                        datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                        t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                    }
                    tallyMidDetailObject(self);
                    clearPendingChildNpc(ctx->obj);
                    setObjectFlagBit4((void *)self);
                } else if (hit->attacker != 0xFFFF && getObjectDetailLevel(ctx->obj) == 0 && hit->attacker == getPlayerNpcSlot(0)
                           && gAtPtHitSpeechReadyTime < gMissionElapsedTime) {
                    s32 clip;

                    gAtPtHitSpeechReadyTime = gMissionElapsedTime + 20.0f;
                    /* Nested if/else: the && form puts the 0x217 arm in the fall-through. */
                    if (gCurrentLevel == 0xB) {
                        if (rand() & 1) {
                            clip = 0x1F0;
                        } else {
                            clip = 0x217;
                        }
                    } else {
                        clip = 0x217;
                    }
                    playSpeechClip(clip, 0x73, 0.0f, 0);
                }
            }
            if (hit->projectileSlot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->projectileSlot);
            }
        }
        return 1;
    case 9:
        {
            struct AtPtSetMsg *set = arg;
            s32 kind = set->kind;

            switch (kind) {
            case 1:
                ctx->waitBooleanIdx = set->waitBooleanIdx;
                ctx->waitBooleanValue = set->waitBooleanValue;
                ctx->waitCountIdx = set->waitCountIdx;
                ctx->waitCountMin = set->waitCountMin;
                ctx->waitTime = set->value.asFloat;
                ctx->pendingState = 1;
                break;
            case 2:
                ctx->dur = 1.0f / (set->value.asFloat * ctx->rate);
                setModelAnimSlotCycleDuration(ctx->animSlot, ctx->dur);
                return 1;
            case 3:
                ctx->pendingState = 2;
                break;
            case 8:
                if (getNpcCurrentHealth(ctx->obj) > 0) {
                    unregisterAndFreeNpcSlot(ctx->slotCat22, self);
                    ctx->slotCat22 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0x17 : 0x16], self);
                    unregisterAndFreeNpcSlot(ctx->slotCat7, self);
                    ctx->slotCat7 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 7 : 9], self);
                    if (ctx->slotCat12 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slotCat12, self);
                        if (ctx->tmpl->linkSlotCat12 != 0) {
                            ctx->slotCat12 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0xD : 0xC], self);
                        }
                    }
                    setObjectDetailLevel(ctx->obj, set->value.asInt);
                }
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

void resetAtPtHitSpeechCooldown(void) {
    gAtPtHitSpeechReadyTime = 0.0f;
}

/* Garbage words in the alignment padding after the last literal. */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0xE4400000\n"
        ".word 0x8FC20020\n"
        ".section .text\n");
#endif
