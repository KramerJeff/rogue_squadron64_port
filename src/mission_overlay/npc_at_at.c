// The AT-AT walker NPC. npcAtAtUpdate is its slot handler (spawn, tick, draw, hit, set messages): the walk and death
// animations, footstep sounds, head aiming (tickAtAtBodyTransform), the two guns (fireAtAtCannon), crushing ground
// troops under its feet, and the destruction effects. Structs: AtAtActor (the context), AtAtTemplate (its DAT item).
// Also findNearestNpcWithinRange, the snowspeeder tow-cable search for the nearest AT-AT leg point
// (player_snow_speeder.c).
#include "common.h"
#include "levels.h"
#include "main/npc_cues_emitters.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "mission_overlay/mission_flow.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "game_settings.h"
#include "PR/ultratypes.h"
#include "main/npc_slots.h"
#include "main/craft_npc_spawning.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/random_numbers.h"
#include "main/npc_spawn_groups.h"
#include "main/math_vec_trig.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/mesh_objects.h"
#include "main/heavy_mech_effects.h"
#include "main/model_animation.h"
#include "main/explosion_effects.h"
#include "main/debris_npcs.h"
#include "main/random_effect_npcs.h"
#include "main/terrain_sampling.h"
#include "main/scene_slots.h"
#include "common_types.h"
#include "hob.h"
#include "mission_overlay/object_context_pool.h"
#include "main/dat_file_loading.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "main/string_utils.h"
#include "mission_overlay/npc_at_at.h"

struct AtAtVec3 {
    f32 x, y, z;
};

extern char strAtAtLegLlft[];
extern char strAtAtLegLlrt[];
extern char strAtAtLegRlrt[];
extern char strAtAtLegRlft[];
extern char strAtAtLegLlfb[];
extern char strAtAtLegLlrb[];
extern char strAtAtLegRlrb[];
extern char strAtAtLegRlfb[];

f32 atAtLodDistances = 22.0f;
f32 atAtLodDistancesAlt = 22.0f;
struct AtAtVec3 atAtForwardAxis = { 0.0f, 0.0f, 1.0f };
f32 atAtShotScale[3] = { 3.0f, 3.0f, 3.0f };
f32 atAtStepSoundTimes[9] = { 0.139f, 0.202f, 0.378f, 0.447f, 0.632f, 0.712f, 0.881f, 0.954f, 2.0f };
u8 atAtStepSoundKinds[8] = { 0, 1, 0, 1, 0, 1, 0, 1 };
char *atAtLegAttachPointNames[9] = {
    strAtAtLegLlft, strAtAtLegLlrt, strAtAtLegRlrt, strAtAtLegRlft, strAtAtLegLlfb,
    strAtAtLegLlrb, strAtAtLegRlrb, strAtAtLegRlfb, NULL,
};

struct UnkHmtTex30 {
    f32 pos[3];
    u8 padC[0x24];
};


u16 findNearestNpcWithinRange(f32 range, f32 *bestDist, struct UnkHmtTex30 *outPoints, s32 *outPointIdx) {
    f32 *playerPos;
    struct findActiveNpcInSlotChain_arg1 iter;
    struct UnkHmtTex30 tex;
    f32 delta[3];
    u16 best;
    s32 point;
    f32 *pos;
    struct NpcContext *ctx;
    struct NpcContext *bestCtx;
    u16 idx;
    s32 j;
    s32 k;
    s32 ringStart;
    f32 dist;

    bestCtx = NULL;
    playerPos = getNpcFrame(getPlayerNpcSlot(0));
    best = 0xFFFF;
    *bestDist = 1000000.0f;
    idx = findActiveNpcInSlotChain(gNpcCategoryHeads[0x10], &iter);
    while (idx != 0xFFFF) {
        pos = getNpcFrame(idx);
        delta[0] = playerPos[0] - pos[0];
        delta[1] = playerPos[1] - pos[1];
        delta[2] = playerPos[2] - pos[2];
        if (!(range < vec3Length(delta))) {
            ctx = getNpcContextByIndex(idx);
            for (point = 0; atAtLegAttachPointNames[point] != NULL; point++) {
                computeAttachPointTransform((void *)ctx->mesh, atAtLegAttachPointNames[point], 0, (f32 *)&tex, 0, 0);
                delta[0] = playerPos[0] - tex.pos[0];
                delta[1] = playerPos[1] - tex.pos[1];
                delta[2] = playerPos[2] - tex.pos[2];
                dist = vec3Length(delta);
                if (!(*bestDist < dist)) {
                    best = idx;
                    *bestDist = dist;
                    outPoints[0] = tex;
                    *outPointIdx = point;
                    bestCtx = ctx;
                }
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
    if (best != 0xFFFF) {
        j = *outPointIdx;
        ringStart = (j >= 4) * 4;
        for (k = 1; k < 4; k++) {
            j++;
            if ((j & 3) == 0) {
                j = ringStart;
            }
            computeAttachPointTransform((void *)bestCtx->mesh, atAtLegAttachPointNames[j], 0, (f32 *)&outPoints[k], 0, 0);
        }
    }
    return best;
}

/* AtAtTemplate as the object init reads it: per-difficulty targeting values (read by offset) and the gun timing. */
struct AtAtActorTemplate {
    u8 pad00[0x4C];
    s32 flags;
    u8 pad50[0x6C - 0x50];
    s32 health;
    u8 pad70[0xA0 - 0x70];
    s32 detailLevel;
    u8 padA4[0xB0 - 0xA4];
    s32 targetConeDeg[1];
    s32 targetRange[1];
    f32 headTurnSpeed[1];
    s32 targetAltConeDeg[1];
    f32 targetAltRange[1];
    f32 gunBurstDuration;
    f32 gunBurstPause;
    f32 gunShotsPerBurst;
    f32 gunJitter;
    u8 padD4[4];
    f32 effectIntensity;
};

/* The start of AtAtActor, as the object callbacks see it. */
struct AtAtActorView {
    u8 pad00[0x24];
    f32 velocity[3];
    void *mesh;
    struct AtAtActorTemplate *tmpl;
    void *obj;
};

struct AtAtActorOwner {
    u8 pad0[4];
    struct AtAtActorView *actor;
};

extern s32 gMissionDifficulty;
s32 fireAtAtCannon(struct AtAtActorOwner *owner, s32 gun);

static void atAtSetState(struct AtAtActorView *actor, u8 state);
static void atAtSetHeadTurnSpeed(struct AtAtActorView *actor, f32 speed);

void initActorFromSpawnTemplate(struct AtAtActorOwner *owner) {
    struct AtAtActorView *actor = owner->actor;
    s32 health;
    struct AtAtActorTemplate *tmpl;
    s32 difficulty;

    health = setNpcHealth(actor->obj, &actor->tmpl->health, actor->tmpl);
    setObjectDetailLevel(actor->obj, actor->tmpl->detailLevel);
    if (health > 0) {
        tmpl = actor->tmpl;
        if (tmpl->flags >= 0) {
            atAtSetState(actor, 0);
            difficulty = gMissionDifficulty;
            atAtSetHeadTurnSpeed(actor, ((struct AtAtActorTemplate *)(difficulty + (s32 *)actor->tmpl))->headTurnSpeed[0] * 3.0f);
            initActorTargeting(actor->obj, (difficulty + (f32 *)tmpl)[0x2C], (difficulty + (f32 *)tmpl)[0x2D],
                                  (difficulty + (f32 *)tmpl)[0x2F], (difficulty + (f32 *)tmpl)[0x30]);
            initActorGun(actor->obj, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                    fireAtAtCannon, 0, 10.0f, 15.0f, 0);
            setEffectIntensity(actor->obj, tmpl->effectIntensity);
        } else {
            atAtSetState(actor, 3);
        }
    } else {
        atAtSetState(actor, 4);
    }
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_at_at", strAtAtGunAttachA);

extern char strAtAtGunAttachA[];

/* Message 0xA to the shot (weaponCueNpcHandler, CueSetMsg in npc_cues_emitters.c): home on target. */
struct AtAtCueSetMsg {
    s16 id;
    s16 target;
    u8 pad4[8];
    f32 turnRate;
    f32 lockAngle;
    u8 pad14[0xC];
};

struct SndEmitter;
struct SndFVector;

s32 fireAtAtCannon(struct AtAtActorOwner *owner, s32 gun) {
    struct AtAtActorView *actor = owner->actor;
    f32 gunFrame[12];
    struct AtAtCueSetMsg event;
    u8 fired;

    if (gun == 0) {
        computeAttachPointTransform((struct MeshInstance *)actor->mesh, strAtAtGunAttachA, 0, gunFrame, 0, 0);
        setActorGunBarrelDelay(actor->obj, 0.06666667f, 0);
    } else {
        computeAttachPointTransform(actor->mesh, "b", 0, gunFrame, 0, 0);
    }
    fired = checkGunLineOfFire(actor->obj, gunFrame, 0, 0);
    if (fired == 1) {
        event.id = 0;
        event.target = getActorTargetSlot(actor->obj);
        event.turnRate = 5.0f;
        event.lockAngle = 10.0f;
        slotDispatcherIter(triggerCueWithSlotEffect(actor->obj, 5, gunFrame, atAtShotScale, fired, 10.0f, -1.0f),
                           0xA, (UNIDENTIFIED_TYPE *)&event);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->velocity, 20.0f, 0.4f, 0, 0xD, 0x78, 0x28);
    }
    return 0;
}

/* Rows: position, forward, up, velocity. */
union AtAtFrame {
    Mat4x3 m;
    struct AtAtVec3 row[4];
};

struct AtAtModelHdr {
    u8 pad00[offsetof(struct object_entry, afloat)];
    f32 scale;                   /* 0x34: model scale */
    u8 pad38[offsetof(struct object_entry, afloat_list[2]) - offsetof(struct object_entry, afloat) - sizeof(f32)];
    f32 radius;                   /* 0x44: radius */
};

/* The AT-AT mesh (instantiateHobObjectByName). */
struct AtAtModel {
    struct AtAtModelHdr *hdr;
    f32 *lodDistances;                  /* 0x04: LOD distances */
    u16 flags;                   /* 0x08: flags */
    u8 pad0A[offsetof(struct MeshInstance, meshdef0[0].firstChild) - offsetof(struct MeshInstance, flags) - sizeof(u16)];
    void *animTree;                   /* 0x18: animation tree */
    u8 pad1C[offsetof(struct MeshInstance, meshdef0[0].mtx) - offsetof(struct MeshInstance, meshdef0[0].firstChild) - sizeof(void *)];
    Mat4x3 mtx;                /* 0x28: mesh matrix */
};

struct AtAtObject {
    u8 pad000[offsetof(struct ActorObject, npcSlot)];
    u16 npcSlot;
};

/* What findMeshInstanceNodeByName returns (the joint_4 and head parts). */
struct AtAtHmtNode {
    u8 pad00[offsetof(struct meshdef0_inner, mtx)];
    Mat4x3 mtx;                  /* 0x1C */
};

/* The part definitions written through findMeshInstanceNodeByName's third argument. */
struct AtAtMaterial {
    u8 pad00[offsetof(struct meshdef0, flags)];
    s32 flags;                   /* 0x4C: 1 pivot, 2 scale, 4 rotation, 8 offset */
    f32 pivotX;
    f32 pivotY;
    f32 pivotZ;
    f32 scaleX;
    f32 scaleY;
    f32 scaleZ;
    f32 rotation[4];
    f32 offsetX;
    f32 offsetY;
    f32 offsetZ;
};

#include "npc_common.h"

/* The level dat item an AT-AT is placed from. */
struct AtAtTemplate {
    u16 type;                          /* 0x00 */
    u8 pad02[0xE];
    f32 pos[3];                        /* 0x10 */
    f32 rot[3];                        /* 0x1C */
    f32 scale[3];                      /* 0x28 */
    u16 triggerZones[0xC];                    /* 0x34: to checkDatTriggerZoneCrossings */
    s32 flags;                         /* 0x4C: flags (0x40000000 head off, 0x80000000 linked) */
    u8 pad50[0x6C - 0x50];
    s32 health;                         /* 0x6C: health (read indexed by gMissionDifficulty) */
    struct ObjectiveCallArgs objective; /* 0x70 */
    s32 destroyOutOfRange;                         /* 0x88: destroy when out of range */
    s32 nameOffset;                    /* 0x8C */
    f32 walkRate;                         /* 0x90: walk cycle rate */
    f32 pathOffsetDist;
    f32 pathOffsetAngle;
    f32 pathStartTime;
    s32 detailLevel;                         /* 0xA0: detail level */
    s32 linkSlotCat12;                         /* 0xA4: fourth slot wanted */
    s32 targetMode;                         /* 0xA8: to updateActorTargetSelection */
    s32 targetAltMode;
    u8 padB0[0xDC - 0xB0];             /* 0xB0: per-difficulty arrays */
    f32 healthKeptOnFall;                         /* 0xDC: health fraction kept when the legs give way */
};

struct AtAtActor {
    union AtAtFrame frame;       /* 0x00 */
    struct AtAtModel *mesh;  /* 0x30: mesh */
    struct AtAtTemplate *tmpl;  /* 0x34 */
    void *obj;                 /* 0x38: object */
    struct AtAtHmtNode *jointNode;   /* 0x3C: joint_4 */
    struct AtAtHmtNode *headNode;   /* 0x40: head */
    struct AtAtMaterial *jointPart;  /* 0x44 */
    struct AtAtMaterial *headPart;  /* 0x48 */
    struct CraftShadow *shadow; /* 0x4C */
    f32 radius;                   /* 0x50: radius */
    f32 scale;                   /* 0x54: scale */
    f32 headYaw;                   /* 0x58: head yaw */
    f32 headPitch;                   /* 0x5C: head pitch */
    u16 slotCat14;                   /* 0x60: NPC slot ids */
    u16 slotCat22;
    u16 unk64;
    u16 slotCat7;
    u16 slotCat12;
    u16 towableSlot;
    u8 linked;                    /* 0x6C: linked to another AT-AT */
    s8 deathStep;                    /* 0x6D: footstep index in the death animation */
    u8 nextFoot;                    /* 0x6E: next foot to test */
    u8 animIdx;                    /* 0x6F: animation index (0 walk, 1 die) */
    s32 anims[2];                /* 0x70: walk/die animations */
    s32 animSlot;                   /* 0x78: animation slot */
    s32 animChannel;                   /* 0x7C: animation channel */
    f32 animTime;                   /* 0x80: animation time */
    f32 cycleDuration;                   /* 0x84: cycle duration */
    f32 cycleRate;                   /* 0x88: cycle rate */
    u8 pad8C[4];
    u8 startDeathAnim;                    /* 0x90: switch to the death animation */
    u8 dying;                    /* 0x91: dying */
    u8 destroyed;                    /* 0x92: destroyed */
    u8 audioActive;                    /* 0x93: audio active */
    struct SndEmitter audioNode;       /* 0x94: audio node */
    s32 unkD8;
    f32 savedAnimRamp;                   /* 0xDC: saved anim ramp value */
    u16 bodyChild;                   /* 0xE0: inherited NPCs ("sb", "sh") */
    u16 headChild;
    s16 outOfRangeCount;                   /* 0xE4: out-of-range counter */
    u8 state;                    /* 0xE6: state (0 start, 1 walk, 2 falling, 3 down, 4 head off, 5 burning) */
    s8 stepSoundIdx;                    /* 0xE7: step sound index */
    u16 linkedSlot;                   /* 0xE8: linked AT-AT slot */
    u8 padEA[2];
    s32 unkEC;
    f32 stepPhase;                   /* 0xF0: step sound phase */
    f32 nextStepTime;                   /* 0xF4: next step sound time */
    f32 headTurnSpeed;                   /* 0xF8: head turn speed, then burn timer */
    f32 lodOverrideTimer;                   /* 0xFC: LOD override timer */
};

_Static_assert(offsetof(struct AtAtActorView, mesh) == offsetof(struct AtAtActor, mesh), "AT-AT view mesh");
_Static_assert(offsetof(struct AtAtActorView, tmpl) == offsetof(struct AtAtActor, tmpl), "AT-AT view template");
_Static_assert(offsetof(struct AtAtActorView, obj) == offsetof(struct AtAtActor, obj), "AT-AT view object");

static void atAtSetState(struct AtAtActorView *actor, u8 state) {
    ((struct AtAtActor *)actor)->state = state;
}

static void atAtSetHeadTurnSpeed(struct AtAtActorView *actor, f32 speed) {
    ((struct AtAtActor *)actor)->headTurnSpeed = speed;
}

static inline f32 (*atAtCameraMtx(struct CameraObject *cam))[3] {
    return (f32 (*)[3])&cam->mtx;
}

/* A vec3 padded to 16 bytes, for the then-branch vectors of tickAtAtBodyTransform (stack slot reuse, as in
 * aimAtStHeadAtTarget in npc_at_st.c) */
typedef struct {
    f32 x, y, z, w;
} AtAtVec3P;

#define AAV(v) ((f32 *)&(v))

void tickAtAtBodyTransform(struct AtAtActor *actor, f32 dt) {
    Mat4x3 mtx;
    Mat4x3 inv;
    struct AtAtVec3 targetDir;
    struct AtAtVec3 aimDir;
    struct AtAtVec3 targetPos;
    f32 objMtxBuf[12];
    f32 *objMtx;
    f32 angle;
    f32 maxStep;
    f32 yaw;
    f32 pitch;
    u8 hasTarget;
    s32 targetOk;

    hasTarget = isPendingChildNpcActive(actor->obj);
    if (hasTarget == 1 && (targetOk = computeActorAnchorDeltaAfterLOS(actor->obj)) == hasTarget) {
        AtAtVec3P axis;
        f32 q[4];
        AtAtVec3P cross;
        AtAtVec3P fwdFlat;
        AtAtVec3P axisFlat;

        objMtx = getObjectMeshTransformOrLocal(actor->obj, objMtxBuf);
        predictTargetLeadPosition((f32 *)actor, (f32 (*)[3])objMtx, 10.0f, AAV(targetPos));
        buildMat34FromFrame(mtx, (f32 (*)[3])actor, 1.0f);
        mat3x3InverseInto(inv, mtx);
        transformVec3ByMat34(inv, AAV(targetPos), AAV(aimDir));
        aimDir.x += actor->scale * -0.851765f;
        aimDir.y += actor->scale * 55.2586f;
        aimDir.z += actor->scale * -33.5938f;
        vec3NormalizeInto(AAV(targetDir), AAV(aimDir));
        buildRotationMatrixX(mtx, actor->headPitch);
        rotateMat34Y(mtx, actor->headYaw);
        transformVec3ByMat34(mtx, AAV(atAtForwardAxis), AAV(aimDir));
        angle = acosfApprox(vec3Dot(AAV(aimDir), AAV(targetDir))) * 57.29578f;
        if (angle > 0.001f) {
            if (angle > 5.0f) {
                if (actor->audioActive == 0) {
                    actor->audioActive = targetOk;
                    sndAddEmitterEx(&actor->audioNode, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 9.0f, 0.1f, 7, 0x49, targetOk, 0x6E, 0x28);
                }
            } else if (actor->audioActive == targetOk) {
                actor->audioActive = 0;
                sndRemoveEmitter(&actor->audioNode);
            }
            maxStep = actor->headTurnSpeed * dt;
            if (maxStep < angle) {
                angle = maxStep;
            }
            vec3Cross(AAV(axis), AAV(aimDir), AAV(targetDir));
            normalize_vector(AAV(axis));
            quatFromAxisAngle(q, AAV(axis), angle);
            rotateVec3ByQuat(q, AAV(aimDir), AAV(targetDir));
            axis.x = targetDir.x;
            axis.y = 0.0f;
            axis.z = targetDir.z;
            yaw = acosfApprox(vec3Dot(AAV(atAtForwardAxis), AAV(axis)) / (vec3Length(AAV(atAtForwardAxis)) * vec3Length(AAV(axis)))) * 57.29578f;
            *(struct AtAtVec3 *)&fwdFlat = atAtForwardAxis;
            fwdFlat.y = 0.0f;
            *(struct AtAtVec3 *)&axisFlat = *(struct AtAtVec3 *)&axis;
            axisFlat.y = 0.0f;
            vec3Cross(AAV(cross), AAV(fwdFlat), AAV(axisFlat));
            if (!(cross.y >= 0.0f)) {
                yaw = -yaw;
            }
            buildRotationMatrixY(mtx, -yaw);
            transformVec3ByMat34(mtx, AAV(targetDir), AAV(axis));
            axis.x = 0.0f;
            actor->headYaw = yaw;
            pitch = acosfApprox(vec3Dot(AAV(atAtForwardAxis), AAV(axis)) / (vec3Length(AAV(atAtForwardAxis)) * vec3Length(AAV(axis)))) * 57.29578f;
            if (!(axis.y <= 0.0f)) {
                pitch = -pitch;
            }
            actor->headPitch = pitch;
            if (actor->headYaw > 22.0f) {
                actor->headYaw = 22.0f;
            } else if (actor->headYaw < -22.0f) {
                actor->headYaw = -22.0f;
            }
            if (actor->headPitch > 30.0f) {
                actor->headPitch = 30.0f;
            } else if (actor->headPitch < -30.0f) {
                actor->headPitch = -30.0f;
            }
        } else if (actor->audioActive == targetOk) {
            actor->audioActive = 0;
            sndRemoveEmitter(&actor->audioNode);
        }
    } else {
        Mat4x3 m2;
        struct AtAtVec3 newDir;
        struct AtAtVec3 aimDir2;
        struct AtAtVec3 axis;
        f32 q[4];
        struct AtAtVec3 cross;
        struct AtAtVec3 fwdFlat;
        struct AtAtVec3 axisFlat;

        buildRotationMatrixX(m2, actor->headPitch);
        rotateMat34Y(m2, actor->headYaw);
        transformVec3ByMat34(m2, AAV(atAtForwardAxis), AAV(aimDir2));
        angle = acosfApprox(vec3Dot(AAV(atAtForwardAxis), AAV(aimDir2))) * 57.29578f;
        if (angle > 0.001f) {
            if (angle > 5.0f) {
                if (actor->audioActive == 0) {
                    actor->audioActive = 1;
                    sndAddEmitterEx(&actor->audioNode, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 9.0f, 0.1f, 7, 0x49, 1, 0x6E, 0x28);
                }
            } else if (actor->audioActive == 1) {
                actor->audioActive = 0;
                sndRemoveEmitter(&actor->audioNode);
            }
            maxStep = actor->headTurnSpeed * dt;
            if (maxStep < angle) {
                angle = maxStep;
            }
            vec3Cross(AAV(axis), AAV(aimDir2), AAV(atAtForwardAxis));
            normalize_vector(AAV(axis));
            quatFromAxisAngle(q, AAV(axis), angle);
            rotateVec3ByQuat(q, AAV(aimDir2), AAV(newDir));
            axis.x = newDir.x;
            axis.y = 0.0f;
            axis.z = newDir.z;
            yaw = acosfApprox(vec3Dot(AAV(atAtForwardAxis), AAV(axis)) / (vec3Length(AAV(atAtForwardAxis)) * vec3Length(AAV(axis)))) * 57.29578f;
            fwdFlat = atAtForwardAxis;
            fwdFlat.y = 0.0f;
            axisFlat = axis;
            axisFlat.y = 0.0f;
            vec3Cross(AAV(cross), AAV(fwdFlat), AAV(axisFlat));
            if (!(cross.y >= 0.0f)) {
                yaw = -yaw;
            }
            buildRotationMatrixY(m2, -yaw);
            transformVec3ByMat34(m2, AAV(newDir), AAV(axis));
            axis.x = 0.0f;
            actor->headYaw = yaw;
            pitch = acosfApprox(vec3Dot(AAV(atAtForwardAxis), AAV(axis)) / (vec3Length(AAV(atAtForwardAxis)) * vec3Length(AAV(axis)))) * 57.29578f;
            if (!(axis.y <= 0.0f)) {
                pitch = -pitch;
            }
            actor->headPitch = pitch;
        } else if (actor->audioActive == 1) {
            actor->audioActive = 0;
            sndRemoveEmitter(&actor->audioNode);
        }
    }
}

void startAtAtDeathAnimation(struct AtAtActor *actor) {
    f32 u UNUSED;
    f32 ten;
    f32 t;
    clearModelAnimChannelEntry(actor->animChannel);
    releaseModelAnimSlot(actor->animSlot);
    actor->animIdx = 1;
    t = actor->cycleDuration * actor->cycleRate;
    actor->cycleRate = 0.1012200043f / actor->scale;
    actor->cycleDuration = 1.0f / t;
    sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 24.0f, 0.8f, 0, 0x60, 0x7F, 0x7F);
    actor->deathStep = 0;
    initActorRenderDescriptorWithNpcVelocity(actor->obj, (void *)actor->tmpl);
    ten = 10.0f;
    actor->cycleDuration = 1.0f / (actor->cycleDuration * actor->cycleRate);
    actor->animSlot = flattenAnimTreeAndAllocateSlot((struct UnkAnimHandleNode *)actor->mesh->animTree, (struct UnkAnimHeader *)actor->anims[actor->animIdx]);
    actor->animChannel = markModelAnimChannelEntryActive(actor->animSlot, 0);
    setModelAnimSlotCycleDuration(actor->animSlot, actor->cycleDuration);
    if (actor->animIdx == 0) {
        actor->stepPhase += ten / actor->cycleDuration;
        if (actor->stepPhase > 1.0f) {
            actor->stepSoundIdx = 0;
            actor->stepPhase = actor->animTime;
            actor->nextStepTime = atAtStepSoundTimes[0];
        }
    }
    actor->startDeathAnim = 0;
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_at_at", strAtAtBodyAttach);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_at_at", strAtAtHeadAttach);

struct AtAtAttachFrame {
    f32 pos[3];
    u8 padC[0x24];
};

struct AtAtCrushMsg {
    u8 pad0[0x18];
    u8 subKind;
};


void crushGroundTroopsUnderAtAtFoot(struct AtAtActor *actor) {
    struct AtAtAttachFrame tex;
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 delta[3];
    char footName[4];
    struct AtAtCrushMsg event;
    f32 *pos;
    f32 crushRadius;
    u16 idx;

    footName[0] = 's';
    footName[1] = 'f';
    footName[2] = actor->nextFoot + '1';
    footName[3] = 0;
    computeAttachPointTransform((struct MeshInstance *)actor->mesh, footName, 0, (f32 *)&tex, 0, 0);
    idx = findActiveNpcInSlotChain(gNpcCategoryHeads[0x11], &iter);
    while (idx != 0xFFFF) {
        pos = getNpcFrame(idx);
        delta[1] = pos[1] - tex.pos[1];
        if (delta[1] < 0.05f) {
            delta[0] = pos[0] - tex.pos[0];
            delta[2] = pos[2] - tex.pos[2];
            crushRadius = (actor->scale / 0.042175f) * 0.3239f;
            if (delta[0] * delta[0] + delta[2] * delta[2] <= crushRadius * crushRadius) {
                event.subKind = 9;
                slotDispatcherIter(idx, 9, (UNIDENTIFIED_TYPE *)&event);
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
    actor->nextFoot = (actor->nextFoot + 1) & 3;
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_at_at", atAtExplosionColor);

typedef struct {
    u8 c[4];
} AtAtColor;


extern AtAtColor atAtExplosionColor;
extern char strAtAtHeadAttach[];
extern char strAtAtBodyAttach[];
void npcAtAtHandleDestruction(struct AtAtActor *actor, s32 mode) {
    struct AtAtVec3 debrisPos;
    struct AtAtVec3 debrisVel;
    struct AtAtVec3 center;
    AtAtColor color = atAtExplosionColor;
    struct AtAtAttachFrame tex;
    f32 size;
    f32 a;
    f32 b;
    s32 debrisCount;
    s32 i;

    switch (mode) {
    case 0:
        computeAttachPointTransform((struct MeshInstance *)actor->mesh, strAtAtBodyAttach, 0, (f32 *)&tex, 0, 0);
        center = *(struct AtAtVec3 *)tex.pos;
        size = actor->scale * 23.7107296f;
        spawnEffectNpcWithRampedScale(&center, 0xFFFF, size * 10.0f, size * 30.0f, 0.5f);
        spawnExplosionSprite(&center, actor->radius * 4.0f);
        spawnTerrainPointLight((f32 *)actor);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 24.0f, 0.6f, 0, 0x21, 0x7D, 0x50);
        if (gGameSettings.expansionPakPresent != 0) {
            debrisCount = 80;
        spawn:
            spawnOrientedNpc(0x8002, &center, NULL, NULL, size * 2.2f, size * 3.5f, 1.0f, 1.0f);
            spawnOrientedNpc(0x8003, &center, NULL, NULL, size + size, size * 3.3f, 1.0f, 0.9f);
            spawnOrientedNpc(1, &center, NULL, &color, size, size * 4.9f, 1.5f, 2.0f);
        } else {
            switch ((s32)gCurrentLevel) {
            case 3:
            case 6:
            case 9:
            case 13:
                debrisCount = 15;
                break;
            default:
                debrisCount = 40;
                goto spawn;
            }
        }
        for (i = 0; i < debrisCount; i++) {
            randomDirectionInCone(AAV(debrisPos), AAV(debrisVel), actor->radius * 0.5f, 0xA0, 0, 0);
            debrisPos.x += center.x;
            debrisPos.y += center.y;
            debrisPos.z += center.z;
            scaleVec3ByRandomRange(AAV(debrisVel), 1.5f, 3.0f);
            a = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.125f);
            a += 15.0f;
            b = fabsfAsm(((rand() & 0x7F) - 64.0f) / 25.6f);
            b += 2.0f;
            spawnDebris1Npc(&debrisPos, &debrisVel, a, b, fabsfAsm(((rand() & 0x7F) - 64.0f) / 213.33333f) + 0.3f);
        }
        spawnStaticShadowNpc(&tex, actor->scale * 38.4f, actor->scale * 64.0f, 12);
        computeAttachPointTransform((struct MeshInstance *)actor->mesh, strAtAtHeadAttach, 0, (f32 *)&tex, 0, 0);
        spawnStaticShadowNpc(&tex, actor->scale * 30.0f, actor->scale * 35.0f, 12);
        break;
    case 1:
        computeAttachPointTransform((struct MeshInstance *)actor->mesh, strAtAtHeadAttach, 0, (f32 *)&tex, 0, 0);
        center = *(struct AtAtVec3 *)tex.pos;
        size = actor->scale * 23.7107296f;
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 24.0f, 0.6f, 0, 0x21, 0x7D, 0x50);
        i = 0;
        center.y -= 0.5f;
        spawnExplosionSprite(&center, size * 3.0f);
        spawnOrientedNpc(2, &center, NULL, NULL, size * 0.4f, size * 0.7f, 1.0f, 1.0f);
        spawnDestructionEffectBurst((f32 *)&tex, 0xFFFF, 2.0f, size, 0.8f, 0.6f);
        for (; i < 12; i++) {
            randomDirectionInCone(AAV(debrisPos), AAV(debrisVel), actor->radius * 0.125f, 0xA0, 0, 0);
            debrisPos.x += center.x;
            debrisPos.y += center.y;
            debrisPos.z += center.z;
            scaleVec3ByRandomRange(AAV(debrisVel), 1.5f, 3.0f);
            a = fabsfAsm(((rand() & 0x7F) - 64.0f) / 12.8f);
            a += 12.0f;
            b = fabsfAsm(((rand() & 0x7F) - 64.0f) / 42.666668f);
            b += 1.0f;
            spawnDebris1Npc(&debrisPos, &debrisVel, a, b, fabsfAsm(((rand() & 0x7F) - 64.0f) / 320.0f) + 0.3f);
        }
        spawnTerrainPointLight((f32 *)actor);
        spawnStaticShadowNpc(&tex, actor->scale * 30.0f, actor->scale * 35.0f, 12);
        actor->tmpl->flags |= 0x40000000;
        break;
    }
}

struct UnkVec3 {
    f32 x, y, z;
};

struct AtAtDustEmitterTmpl {
    f32 cullRadius;
    struct UnkVec3 pos;
    s32 velX;
    f32 velY;
    s32 velZ;
    s32 speedJitter;
    s32 fwdX;
    s32 fwdY;
    f32 fwdZ;
    f32 sideX;
    s32 sideY;
    s32 sideZ;
    f32 posJitter;
    s16 spreadAngleFwd;
    s16 spreadAngleSide;
    f32 spawnRate;
    s32 spawnRateJitter;
    s32 spawnRateDecay;
    f32 lifetime;
    s32 lifetimeJitter;
    f32 drag;
    f32 unk58;
    s32 unk5C;
    u8 pad60[4];
    u32 spriteFrames;
    u32 paletteFrames;
    u8 spriteFrameCount;
    u8 paletteFrameCount;
    u8 pad6E[2];
    u16 scaleStart;
    u16 scaleEnd;
    s16 particleLimit;
    s32 unk78;
    s16 flags;
};

extern u8 D_main_bss_80138058[];

void spawnAtAtFootstepDustBurst(f32 *pos) {
    struct AtAtDustEmitterTmpl params;
    f32 sx = 1.5f;
    f32 sy = 2.25f;

    params.cullRadius = 5.0f;
    params.pos = *(struct UnkVec3 *)pos;
    params.velX = 0;
    params.velY = -2.0f;
    params.velZ = 0;
    params.speedJitter = 0;
    params.fwdX = 0;
    params.fwdY = 0;
    params.fwdZ = 1.0f;
    params.sideX = 1.0f;
    params.sideY = 0;
    params.sideZ = 0;
    params.posJitter = 0.1f;
    params.spreadAngleFwd = 0;
    params.spreadAngleSide = 0;
    params.spawnRate = 16.0f;
    params.spawnRateJitter = 0;
    params.spawnRateDecay = 0;
    params.lifetime = sx;
    params.lifetimeJitter = 0;
    params.drag = 0.8f;
    params.unk58 = 1.0f;
    params.unk5C = 0;
    params.spriteFrames = (u32)(uintptr_t)(gParticleSprites + 0x1C);
    params.spriteFrameCount = 1;
    params.paletteFrames = (u32)(uintptr_t)(!isTerrainCellBlockedAtWorldXz(pos[0], pos[2], D_main_bss_80138058) ? (u8 *)gSmokeColorRamp : (u8 *)gSmokeColorRampAlt);
    params.paletteFrameCount = 0x10;
    params.scaleStart = (u32)(sx * 256.0f);
    params.scaleEnd = (u32)(sy * 256.0f);
    params.particleLimit = 8;
    params.unk78 = 0x09000000;
    params.flags = 1;
    spawnParticleEmitter(&params);
}

extern char strAtAtBodyAttach[];
void spawnAtAtFootstepDustBurst(f32 *);

void spawnAtAtCollapseDust(struct AtAtActor *actor) {
    f32 start[3];
    f32 a[3];
    f32 b[3];
    f32 dustPos[3];
    struct AtAtAttachFrame tex;
    s32 i;
    f32 fi;

    computeAttachPointTransform((struct MeshInstance *)actor->mesh, strAtAtBodyAttach, 0, (f32 *)&tex, 0, 0);
    computeWalkerLimbStrideTargets(((struct AtAtObject *)actor->obj)->npcSlot, start, a, b, 0.7f);
    start[0] = tex.pos[0] - a[0] * 0.5f - b[0] * 0.5f;
    start[1] = tex.pos[1] - a[1] * 0.5f - b[1] * 0.5f;
    start[2] = tex.pos[2] - a[2] * 0.5f - b[2] * 0.5f;
    for (i = 0; i < 3; i++) {
        fi = i;
        dustPos[0] = start[0] + b[0] * 0.5f * fi;
        dustPos[2] = start[2] + b[2] * 0.5f * fi;
        dustPos[1] = sampleTerrainHeightAtWorldXz(dustPos[0], dustPos[2], D_main_bss_80138058, 0);
        spawnAtAtFootstepDustBurst(dustPos);
        dustPos[0] = start[0] + a[0] + b[0] * 0.5f * fi;
        dustPos[2] = start[2] + a[2] + b[2] * 0.5f * fi;
        dustPos[1] = sampleTerrainHeightAtWorldXz(dustPos[0], dustPos[2], D_main_bss_80138058, 0);
        spawnAtAtFootstepDustBurst(dustPos);
    }
}

/* Spawn record when the AT-AT is a child of another NPC (slot flag 0x20). */
struct AtAtParentKind {
    u8 unk00[2];
    u8 kind;
};

struct AtAtParent {
    char *name;                  /* 0x00 */
    struct AtAtParentKind *kind; /* 0x04 */
    struct AtAtVec3 *pos;        /* 0x08 */
    struct AtAtTemplate *tmpl;   /* 0x0C */
};

/* Message 4 (draw). */
struct AtAtDrawMsg {
    struct UnkRenderCtx *render; /* 0x00 */
    s32 unk04;
    struct CraftNode **nodes;    /* 0x08 */
};

/* What a hit came from: the part name. */
struct AtAtHitPart {
    u8 pad00[0x24];
    u32 name;
};

/* Message 5 (hit). */
struct AtAtHitMsg {
    u16 projectileSlot;                   /* 0x00: projectile slot */
    u16 attacker;
    u16 weaponType;
    u16 damage;                   /* 0x06: damage */
    struct AtAtHitPart *part;   /* 0x08 */
};

/* Message 9 (set); also what one AT-AT sends to the AT-AT it is linked to (sub-kind 14). */
struct AtAtSetMsg {
    union {
        s32 asInt;
        u16 asU16;
    } value;                     /* 0x00: detail level / sender slot */
    s32 unk04;
    u8 pad08[0x18 - 0x08];
    u8 subKind;                    /* 0x18: sub-kind */
};

struct AtAtHeavyMechTmpl {
    u16 parent;
    u8 pad02[2];
    char *name;
    f32 velocity[3];
    f32 accelY;
    f32 timer;
    f32 bounce;
    f32 pivotX;
    f32 pivotY;
    f32 pivotZ;
    f32 spinRate;
};

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_at_at", strAtAtNoItemName);

extern char strAtAtNoItemName[];
void setFrameFromEulerAngles(Mat4x3, f32, f32, f32);
void mat3x4Multiply(Mat4x3, Mat4x3, Mat4x3);
void rs_free(void *);
void zmemcpy(void *, void *, u32);
void setRandomPartLaunch(f32 *);

/* Footstep sounds of the walk cycle (the same code as playAtStFootstepSounds in npc_at_st.c). */
static inline void atAtStepSound(struct AtAtActor *ctx, f32 dt, f32 *times, u8 *kinds) {
    ctx->stepPhase += dt / ctx->cycleDuration;
    if (ctx->stepPhase > 1.0f) {
        ctx->stepSoundIdx = 0;
        ctx->stepPhase = ctx->animTime;
        ctx->nextStepTime = atAtStepSoundTimes[0]; /* the array itself, as in startAtAtDeathAnimation: keeps the
                                                        load after the stepPhase store */
    } else if (ctx->nextStepTime <= ctx->stepPhase) {
        if (kinds[ctx->stepSoundIdx++] == 0) {
            sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 8, 0x7F, 0x5A);
        } else {
            sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 15.0f, 0.6f, 0, 9, 0x78, 0x28);
        }
        ctx->nextStepTime = times[ctx->stepSoundIdx];
    }
}

s32 npcAtAtUpdate(struct NpcContext *self, u16 msg, void *arg) {
    struct AtAtActor *ctx;
    struct AtAtTemplate *tmpl;
    struct AtAtParent *parent;
    char *name;
    s32 health;
    f32 invModelScale;
    f32 dt;

    ctx = self->ctx;
    switch (msg) {
    case 1:
    case 8: {
        tmpl = arg;
        parent = arg;
        self->flags |= 0x100;
        if (!(self->flags & 0x20)) {
            ctx->tmpl = arg;
            ctx->frame.m[0][0] = tmpl->pos[0];
            ctx->frame.m[0][1] = tmpl->pos[1];
            ctx->frame.m[0][2] = tmpl->pos[2];
            name = (char *)(tmpl->nameOffset + (s32)tmpl);
        } else {
            tmpl = parent->tmpl;
            ctx->tmpl = tmpl;
            if (parent->kind->kind == 3) {
                ctx->frame.row[0] = *parent->pos;
                name = parent->name;
            } else {
                name = strAtAtNoItemName; /* "-" (a literal once the INCLUDE_RODATA line can go) */
                ctx->frame.m[0][0] = 0.0f;
                ctx->frame.m[0][1] = 0.0f;
                ctx->frame.m[0][2] = 0.0f;
            }
        }
        health = *(gMissionDifficulty + &ctx->tmpl->health);
        ctx->mesh = (struct AtAtModel *)instantiateHobObjectByName("atat");
        ctx->mesh->lodDistances = &atAtLodDistances;
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        invModelScale = 1.0f / ctx->mesh->hdr->scale;
        ctx->scale = invModelScale * tmpl->scale[0];
        buildScaleMat34(ctx->mesh->mtx, invModelScale * tmpl->scale[0], invModelScale * tmpl->scale[1], invModelScale * tmpl->scale[2]);
        rotateMat34X(ctx->mesh->mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        if (health > 0) {
            ctx->slotCat14 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
            ctx->jointNode = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "joint_4", (ctx->jointPart = 0, (s32 *)&ctx->jointPart));
            ctx->headNode = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "head", (ctx->headPart = 0, (s32 *)&ctx->headPart));
            ctx->slotCat7 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
            if (tmpl->linkSlotCat12 != 0) {
                ctx->slotCat12 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
            } else {
                ctx->slotCat12 = 0xFFFF;
            }
            if (!(ctx->tmpl->flags & 0x40000000)) {
                f32 v[3]; /* declared here, its slot is free again for message 3 (needed to match the frame) */

                v[2] = 0.0f;
                v[0] = 0.0f;
                v[1] = ctx->scale * -20.0f;
                ctx->bodyChild = spawnInheritedNpcVariantC(self->slot, strAtAtBodyAttach, v);
                v[1] = ctx->scale * -5.0f;
                ctx->headChild = spawnInheritedNpcVariantC(self->slot, strAtAtHeadAttach, v);
            } else {
                ctx->bodyChild = 0xFFFF;
                ctx->headChild = 0xFFFF;
            }
            if (!(ctx->tmpl->flags & 0xC0000000)) {
                ctx->slotCat22 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : 0x16], self);
            } else {
                ctx->slotCat22 = 0xFFFF;
            }
        } else {
            ctx->slotCat14 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            ctx->jointNode = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "joint_4", (ctx->jointPart = 0, (s32 *)&ctx->jointPart));
            ctx->headNode = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "head", (ctx->headPart = 0, (s32 *)&ctx->headPart));
            ctx->bodyChild = 0xFFFF;
            ctx->headChild = 0xFFFF;
        }
        ctx->radius = ctx->mesh->hdr->radius * ctx->scale;
        ctx->headYaw = 0.0f;
        ctx->headPitch = 0.0f;
        ctx->dying = 0;
        ctx->linked = 0;
        ctx->destroyed = 0;
        ctx->nextFoot = 0;
        ctx->outOfRangeCount = 0;
        ctx->audioActive = 0;
        ctx->shadow = allocateCraftShadow(ctx->scale * 12.0f, ctx->scale * 32.0f, 11);
        ctx->shadow->fadeHeight = 7.0f;
        ctx->shadow->forwardOffset = ctx->scale * 0.0f;
        ctx->shadow->lightShift = 0.0f;
        ctx->shadow->alphaScale = 0.6f;
        createAndInitObject((struct ActorObject **)&ctx->obj, 0, self, (void *)initActorFromSpawnTemplate,
                            msg == 1 ? NULL : (void *)parent);
        ctx->lodOverrideTimer = 0.0f;
        if (health > 0) {
            ctx->unkD8 = 0;
            if (ctx->tmpl->flags >= 0 && *name != '-') {
                initActorAsType1(ctx->obj, getLevelDatItemByName(name), ctx->tmpl->walkRate, ctx->tmpl->pathStartTime,
                                 ctx->tmpl->pathOffsetDist, ctx->tmpl->pathOffsetAngle, 0.0f);
                updateActorFlags(ctx->obj, 0x24, 0);
            }
        }
        ctx->startDeathAnim = 0;
        ctx->anims[0] = (s32)load_model_animation("imp_stuff/atat_walk");
        ctx->anims[1] = (s32)load_model_animation("imp_stuff/atat_die");
        if (health > 0 && ctx->tmpl->flags >= 0) {
            ctx->animIdx = 0;
            ctx->stepPhase = 0.0f;
            ctx->cycleRate = 0.0379575f / ctx->scale;
            ctx->nextStepTime = atAtStepSoundTimes[0];
            ctx->stepSoundIdx = 0;
            ctx->animTime = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.015625f);
            ctx->towableSlot = linkNpcIntoChain(gNpcCategoryHeads[0x10], self);
        } else {
            ctx->animIdx = 1;
            ctx->cycleRate = 0.1012200043f / ctx->scale;
            ctx->stepPhase = 2.0f;
            ctx->nextStepTime = atAtStepSoundTimes[0];
            ctx->stepSoundIdx = 0;
            ctx->animTime = 1.0f;
            ctx->mesh->flags |= 0x40;
            ctx->dying = 1;
            ctx->towableSlot = 0xFFFF;
            clearPendingChildNpc(ctx->obj);
            setObjectFlagBit4((void *)self);
        }
        ctx->animSlot = flattenAnimTreeAndAllocateSlot((struct UnkAnimHandleNode *)ctx->mesh->animTree, (struct UnkAnimHeader *)ctx->anims[ctx->animIdx]);
        ctx->animChannel = markModelAnimChannelEntryActive(ctx->animSlot, 0);
        ctx->cycleDuration = 1.0f / (ctx->tmpl->walkRate * ctx->cycleRate);
        if (ctx->state != 4 && !(ctx->tmpl->flags & 0x40000000)) {
            setModelAnimSlotCycleDuration(ctx->animSlot, ctx->cycleDuration);
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, ctx->animTime);
        } else {
            struct AtAtHeavyMechTmpl ht; /* in the else block: freed again for message 3 */

            setModelAnimSlotCycleDuration(ctx->animSlot, 1.0f);
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, 1.0f);
            setRandomPartLaunch((void *)&ht);
            ht.timer = 0.0f;
            spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&ht, (struct UnkHeavyMechSource *)self, "joint_4");
        }
        return 1;
    }
    case 2:
        if (ctx->anims[0] != 0) {
            ctx->anims[0] = 0;
            clearModelAnimChannelEntry(ctx->animChannel);
            releaseModelAnimSlot(ctx->animSlot);
        }
        if (ctx->audioActive == 1) {
            ctx->audioActive = 0;
            sndRemoveEmitter(&ctx->audioNode);
        }
        rs_free(ctx->shadow);
        if (ctx->bodyChild != 0xFFFF) {
            destroyNpcSlotByIndex(ctx->bodyChild);
            ctx->bodyChild = 0xFFFF;
        }
        if (ctx->headChild != 0xFFFF) {
            destroyNpcSlotByIndex(ctx->headChild);
            ctx->headChild = 0xFFFF;
        }
        initActorRenderDescriptorIfUninit(ctx->obj, ctx->destroyed, (void *)ctx->tmpl, 0, &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->obj);
        releaseMeshInstance((void *)ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)arg;
        /* Stack slots (needed to match the frame): a block-local whose address is taken moves out one block level
           after each expression statement of its current level, and its slot is freed when that level ends. ev
           (sp+0x28, in the rest of message 1's freed slots) moves out to this switch's level through the two ifs
           without braces and `hasLos = 0`, so it stays allocated until the switch ends: the frame copy below no longer
           fits in the remaining 0x20 bytes and goes to sp+0x68. The cases are braced blocks so that no statement
           of this level follows, and message 4 then reuses all of it. */
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
        case 1: {
            s32 hasLos;

            if (ctx->animIdx == 0) {
                checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                dispatchEffectByActorType(ctx->obj, dt);
                ctx->animTime += dt / ctx->cycleDuration;
                if (ctx->linked == 1) {
                    ctx->animTime = 1.0f;
                }
                if (ctx->animTime >= 1.0f) {
                    ctx->animTime -= 1.0f;
                    if (ctx->dying == 1) {
                        if (ctx->linked != 0) {
                            struct AtAtSetMsg ev;

                            ev.subKind = 0xE;
                            ev.value.asU16 = self->slot;
                            ev.unk04 = ctx->unkEC;
                            slotDispatcherIter(ctx->linkedSlot, 9, (void *)&ev);
                        }
                        ctx->startDeathAnim = 1;
                        ctx->state = 2;
                        ctx->mesh->flags |= 0x40;
                    }
                    if (ctx->startDeathAnim != 0)
                        startAtAtDeathAnimation(ctx);
                }
                if (ctx->animIdx == 0)
                    atAtStepSound(ctx, dt, atAtStepSoundTimes, atAtStepSoundKinds);
            }
            hasLos = 0; /* before the calls: the target clears it in the delay slot of the seek */
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, ctx->animTime * ctx->cycleDuration);
            updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, ctx->tmpl->targetAltMode, dt);
            tickAtAtBodyTransform(ctx, dt);
            if (isPendingChildNpcActive(ctx->obj) == 1) {
                union AtAtFrame saved;

                saved = ctx->frame;
                computeAttachPointTransform((void *)ctx->mesh, (char *)strAtAtGunAttachA, 0, ctx->frame.m[0], NULL, 0);
                if (validateActorTargetLOS(ctx->obj) == 1) {
                    hasLos = 1;
                }
                ctx->frame = saved;
            }
            if (hasLos == 1) {
                tickActorGun(ctx->obj, dt, 0.0f, 0);
            }
            crushGroundTroopsUnderAtAtFoot(ctx);
            break;
        }
        case 2: {
            s32 curHealth;

            ctx->animTime += dt / ctx->cycleDuration;
            switch (ctx->deathStep) {
            case 0:
                if (ctx->animTime > 0.42f) {
                    ctx->deathStep++;
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.8f, 0, 0x61, 0x7F, 0x7F);
                }
                break;
            case 1:
                if (ctx->animTime > 0.68f) {
                    ctx->deathStep++;
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.8f, 0, 0x61, 0x7F, 0x7F);
                }
                break;
            case 2:
                if (ctx->animTime > 0.75f) {
                    ctx->deathStep++;
                    spawnAtAtCollapseDust(ctx);
                }
            case 3:
                if (ctx->animTime > 0.92f) {
                    ctx->deathStep++;
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.6f, 0, 0x77, 0x7D, 0x7D);
                }
                break;
            }
            if (ctx->animTime > 1.0f) {
                if (ctx->linked != 0) {
                    gMissionEventRequests |= 0x80;
                }
                ctx->animTime = 1.0f;
                ctx->state = 3;
                curHealth = getNpcCurrentHealth(ctx->obj);
                if (ctx->tmpl->healthKeptOnFall > 0.0f && ctx->tmpl->healthKeptOnFall < 1.0f) {
                    dealDamageToNpc(ctx->obj, curHealth * ctx->tmpl->healthKeptOnFall);
                } else if (ctx->tmpl->healthKeptOnFall == 0.0f) {
                    dealDamageToNpc(ctx->obj, curHealth + 10);
                    npcAtAtHandleDestruction(ctx, 0);
                    ctx->state = 5;
                    gMissionEventRequests &= ~0x80;
                    ctx->headTurnSpeed = 1.0f;
                    ctx->destroyed = 1;
                    return 1;
                } else if ((s32)ctx->tmpl->healthKeptOnFall < curHealth) {
                    dealDamageToNpc(ctx->obj, curHealth - (s32)ctx->tmpl->healthKeptOnFall);
                }
                {
                    struct AtAtTemplate *t = ctx->tmpl;

                    datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                    t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                }
                tallyMidDetailObject(self);
                unregisterAndFreeNpcSlot(ctx->slotCat22, self);
            }
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, ctx->animTime * ctx->cycleDuration);
            updateActorTargetSelection(ctx->obj, 6, 6, dt);
            tickAtAtBodyTransform(ctx, dt);
            break;
        }
        case 3: {
            setModelAnimSlotCycleDuration(ctx->animSlot, 1.0f);
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, 1.0f);
            if (getNpcCurrentHealth(ctx->obj) <= 0) {
                npcAtAtHandleDestruction(ctx, 0);
                goto remove;
            }
            break;
        }
        case 5: {
            ctx->headTurnSpeed -= dt;
            if (ctx->headTurnSpeed <= 0.0f) {
                gMissionEventRequests |= 0x80;
                ctx->destroyed = 1;
            remove:
                /* shared by state 3 and the out-of-range test below (the target has one copy, here) */
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            return 1;
        }
        }
        if (ctx->lodOverrideTimer != 0.0f) {
            ctx->lodOverrideTimer -= dt;
            if (ctx->lodOverrideTimer <= 0.0f) {
                ctx->lodOverrideTimer = 0.0f;
                ctx->mesh->lodDistances = &atAtLodDistances;
            }
        }
        if (ctx->tmpl->destroyOutOfRange == 0 || isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0) {
            ctx->outOfRangeCount = 0;
        } else if (++ctx->outOfRangeCount >= 0x15) {
            goto remove;
        }
        destroyObjectOwnedNpcSlot(ctx->obj);
        break;
    case 4: {
        struct AtAtDrawMsg *draw = arg;

        if (ctx->state == 5) {
            break;
        }
        if (isMeshSphereVisible(draw->render, (s32)ctx->mesh, ctx, ctx->radius) != 0) {
            if (ctx->state != 4) {
                Mat4x3 rot;
                Mat4x3 tmp;
                f32 pos[3];
                f32 cam[3];
                f32 d[3];
                f32 (*m)[3];
                struct AtAtMaterial *mat;

                pos[0] = ctx->frame.m[0][0];
                pos[1] = ctx->frame.m[0][1] - ctx->scale * 80.0f;
                pos[2] = ctx->frame.m[0][2];
                m = atAtCameraMtx(gSceneViewSlots[0].camera); /* same variable as the part matrices below */
                cam[0] = m[3][0];
                cam[1] = m[3][1];
                cam[2] = m[3][2];
                d[0] = pos[0] - cam[0];
                d[1] = pos[1] - cam[1];
                d[2] = pos[2] - cam[2];
                if (raycastTerrain(cam, d, D_main_bss_80138058, NULL) == 0) {
                    applyModelAnimSlotToNodes(ctx->animSlot);
                }
                mat = ctx->jointPart;
                m = ctx->jointNode->mtx;
                translateMat34(m, -mat->pivotX, -mat->pivotY, -mat->pivotZ);
                rotateMat34X(m, ctx->headPitch * 0.5f);
                translateMat34(m, mat->pivotX, mat->pivotY, mat->pivotZ);
                buildRotationMatrixY(rot, ctx->headYaw * 0.25f);
                zmemcpy(tmp, m, 0x30);
                mat3x4Multiply(tmp, rot, m);
                mat = ctx->headPart;
                m = ctx->headNode->mtx;
                setMat34Identity(m);
                if (mat->flags & 1) {
                    translateMat34(m, -mat->pivotX, -mat->pivotY, -mat->pivotZ);
                }
                if (mat->flags & 2) {
                    applyScaleToMat3x4(m, mat->scaleX, mat->scaleY, mat->scaleZ);
                }
                if (mat->flags & 4) {
                    rotateMat34ByQuat(m, mat->rotation);
                }
                rotateMat34X(m, ctx->headPitch * 0.5f);
                rotateMat34Y(m, ctx->headYaw);
                if ((mat->flags & 9) == 9) {
                    translateMat34(m, mat->offsetX + mat->pivotX, mat->offsetY + mat->pivotY, mat->offsetZ + mat->pivotZ);
                } else if ((mat->flags & 9) == 8) {
                    translateMat34(m, mat->offsetX, mat->offsetY, mat->offsetZ);
                } else if (mat->flags & 1) {
                    translateMat34(m, mat->pivotX, mat->pivotY, mat->pivotZ);
                }
            }
            buildMat34FromFrame(ctx->mesh->mtx, (f32 (*)[3])ctx, ctx->scale);
            submitMeshInstanceIfVisible(draw->render, (void *)ctx->mesh, ctx->frame.m[0], ctx->radius);
        } else {
            releaseMeshInstanceId((void *)ctx->mesh);
            buildMat34FromFrame(ctx->mesh->mtx, (f32 (*)[3])ctx, ctx->scale);
            if (rs64_past_n64_view()) {
                if (ctx->state != 4) {
                    rs64_far_pose(ctx->mesh, ctx->animSlot);
                    rs64_far_turn(ctx->mesh, ctx->jointNode, &ctx->jointPart->pivotX, ctx->headPitch * 0.5f, ctx->headYaw * 0.25f, 0);
                }
                submitMeshInstanceIfVisible(draw->render, (void *)ctx->mesh, ctx->frame.m[0], ctx->radius);
            }
        }
        /* no braces: the call is a statement of this block, which moves the matrices above out to the switch level
           (message 5's ht then goes above them, at sp+0xB8) */
        if (ctx->audioActive != 0)
            sndUpdateEmitter(&ctx->audioNode, (void *)ctx, (void *)ctx->frame.m[3], 100);
        if (ctx->shadow != NULL) {
            struct AtAtAttachFrame tex;

            computeAttachPointTransform((void *)ctx->mesh, (char *)strAtAtBodyAttach, 0, tex.pos, NULL, 0);
            updateCraftShadow(draw->nodes, draw->render, (void *)&tex, ctx->shadow);
            return 1;
        }
        break;
    }
    case 5: {
        struct AtAtHitMsg *hit = arg;
        f32 damageScale;
        u8 weakSpot;
        s32 standing;

        spawnNpcHitImpactEffects(arg);
        sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 20.0f, 0.5f, 0, 0x2A, 0x78, 0x50);
        if (getNpcCurrentHealth(ctx->obj) > 0) {
            weakSpot = 0;
            if (hit->part != NULL && hit->part->name != 0 && rs_strcmp((char *)(uintptr_t)hit->part->name, "body") != 0) {
                if (rs_strcmp((char *)(uintptr_t)hit->part->name, "head") == 0) {
                    damageScale = 0.6f;
                    weakSpot = 1;
                } else if (rs_strcmp((char *)(uintptr_t)hit->part->name, "neck") == 0) {
                    damageScale = 1.0f;
                    weakSpot = 1;
                } else {
                    goto body;
                }
            } else {
            body:
                damageScale = 0.2f;
                if (ctx->state < 2) {
                    damageScale = 0.1f;
                }
            }
            standing = 0;
            switch (ctx->state) {
            case 0:
            case 1:
                standing = 1;
            case 2:
            case 3:
                hit->damage = hit->damage * damageScale;
                break;
            }
            if (dealDamageToNpc(ctx->obj, hit->damage) <= 0) {
                if (standing == 1 || !weakSpot) {
                    if (ctx->dying == 0) {
                        struct AtAtTemplate *t = ctx->tmpl;

                        datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                        t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                    }
                    npcAtAtHandleDestruction(ctx, 0);
                    ctx->destroyed = 1;
                    destroyNpcSlotByIndex(self->slot);
                } else {
                    struct AtAtHeavyMechTmpl ht;

                    if (ctx->audioActive == 1) {
                        ctx->audioActive = 0;
                        sndRemoveEmitter(&ctx->audioNode);
                    }
                    npcAtAtHandleDestruction(ctx, 1);
                    setRandomPartLaunch((void *)&ht);
                    ht.timer = 0.0f;
                    spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&ht, (struct UnkHeavyMechSource *)self, "joint_4");
                    ctx->state = 4;
                    ctx->mesh->flags &= ~0x40;
                    if (ctx->headChild != 0xFFFF) {
                        destroyNpcSlotByIndex(ctx->headChild);
                        ctx->headChild = 0xFFFF;
                    }
                    dealDamageToNpc(ctx->obj, dealDamageToNpc(ctx->obj, 0) - 500);
                }
                clearPendingChildNpc(ctx->obj);
                setObjectFlagBit4((void *)self);
            }
        }
        if (hit->projectileSlot != 0xFFFF) {
            destroyNpcSlotByIndex(hit->projectileSlot);
        }
        break;
    }
    case 9: {
        struct AtAtSetMsg *set = arg;

        switch (set->subKind) {
        case 12:
            ctx->savedAnimRamp = getActorSpeed(ctx->obj);
            updateType1AnimRamp(ctx->obj, 0.0f, 0.0f, 0.0f, 0);
            ctx->mesh->lodDistances = &atAtLodDistancesAlt;
            ctx->lodOverrideTimer = 0.0f;
            break;
        case 13:
            updateType1AnimRamp(ctx->obj, ctx->savedAnimRamp, 0.0f, 0.0f, 0);
            ctx->lodOverrideTimer = 3.0f;
            break;
        case 14:
            ctx->dying = 1;
            ctx->tmpl->flags |= 0x80000000;
            ctx->unkEC = set->unk04;
            ctx->linkedSlot = set->value.asU16;
            ctx->linked = 1;
            ctx->lodOverrideTimer = 3.0f;
            if (ctx->towableSlot != 0xFFFF) {
                unregisterAndFreeNpcSlot(ctx->towableSlot, self);
                ctx->towableSlot = 0xFFFF;
            }
            clearPendingChildNpc(ctx->obj);
            setObjectFlagBit4((void *)self);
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
            break;
        }
        break;
    }
    case 7:
        dispatchSlotAction5IfActive(self, arg);
        break;
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_at_at", fake_func_800CEF1C);
