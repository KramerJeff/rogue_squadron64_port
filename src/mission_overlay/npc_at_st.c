// The AT-ST walker, as an NPC and as the player-driven craft. The NPC (AtStActor, placed from a DAT
// AtStTemplate) walks on walk/start/stop animations with footsteps, turns its head toward a target and fires its
// chin guns (tickAtStCannonFireEffect), and on death swaps to "atstdest" or is removed. The player AT-ST
// (AtStPlayer) swaps its own camera table into gXWingCameraDefs while driven. Entry points: npcAtStUpdate and
// playerAtStUpdate (NPC message handlers).
#include "common.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "mission_overlay/mission_flow.h"
#include "game_settings.h"
#include "PR/ultratypes.h"
#include "main/npc_slots.h"
#include "main/craft_npc_spawning.h"
#include "player.h"
#include "mission_overlay/player_craft_physics.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/random_numbers.h"
#include "main/npc_cues_emitters.h"
#include "main/mesh_objects.h"
#include "main/terrain_sampling.h"
#include "main/scene_slots.h"
#include "main/heavy_mech_effects.h"
#include "main/model_animation.h"
#include "main/math_vec_trig.h"
#include "main/explosion_effects.h"
#include "factor5_list.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/debris_npcs.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "main/random_effect_npcs.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/object_context_pool.h"
#include "main/dat_file_loading.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/song_slots_cues.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/hud_targeting.h"
#include "common_variables.h"
#include "main/object_collision.h"
#include "main/effect_objects.h"

#include "npc_common.h"

/* The level dat item an AT-ST is placed from. */
struct AtStTemplate {
    u16 type;                          /* 0x00 */
    u8 pad02[0xE];
    f32 pos[3];                        /* 0x10 */
    f32 rot[3];                        /* 0x1C */
    f32 scale[3];                      /* 0x28 */
    u16 triggerZones[0x1C];            /* 0x34: to checkDatTriggerZoneCrossings */
    s32 health;                         /* 0x6C: health (read indexed by gMissionDifficulty) */
    struct ObjectiveCallArgs objective; /* 0x70 */
    s32 despawnOutOfRange;                     /* 0x88: destroy when out of range */
    s32 nameOffset;                    /* 0x8C */
    f32 walkSpeed;                      /* 0x90: walk cycle rate */
    f32 pathOffsetDist;                /* 0x94: initActorAsType1 */
    f32 pathOffsetAngle;               /* 0x98 */
    f32 pathStartTime;                 /* 0x9C */
    s32 detailLevel;                    /* 0xA0 */
    s32 wantsFourthSlot;               /* 0xA4 */
    s32 deathMode;                      /* 0xA8: on death 0 swaps to "atstdest", 1 spawnStaticShadowNpc, else remove */
    s32 targetMode;                      /* 0xAC: to updateActorTargetSelection */
    s32 targetAlt;                       /* 0xB0: to updateActorTargetSelection */
    u8 padB4[0xC8 - 0xB4];             /* 0xB4: per-difficulty arrays */
    f32 gunBurstDuration;              /* 0xC8: to initActorGun */
    f32 gunBurstPause;
    f32 gunShotsPerBurst;
    f32 gunJitter;
};

/* Spawn record when the AT-ST is a child of another NPC (slot flag 0x20). */
struct AtStParentKind {
    u8 unk00[2];
    u8 kind;
};

struct AtStParent {
    char *name;                  /* 0x00 */
    struct AtStParentKind *kind; /* 0x04 */
    struct Struct3f *pos;        /* 0x08 */
    struct AtStTemplate *tmpl;   /* 0x0C */
};

struct AtStModelHdr {
    u8 pad00[offsetof(struct object_entry, afloat)];
    f32 size;                    /* 0x34: scale is template scale / size */
    u8 pad38[offsetof(struct object_entry, afloat_list[2]) - offsetof(struct object_entry, afloat) - sizeof(f32)];
    f32 radius;                  /* 0x44 */
};

struct AtStModel {
    struct AtStModelHdr *hdr;
    f32 *lodDistances;                   /* 0x04 */
    u8 pad08[offsetof(struct MeshInstance, meshdef0[0].firstChild) - offsetof(struct MeshInstance, flags)];
    void *animTree;                        /* 0x18 */
    u8 pad1C[offsetof(struct MeshInstance, meshdef0[0].mtx) - offsetof(struct MeshInstance, meshdef0[0].firstChild) - sizeof(void *)];
    Mat4x3 mtx;                          /* 0x28 */
};

/* What findMeshInstanceNodeByName returns (the head and chin parts). */
struct AtStHmtNode {
    u8 pad00[offsetof(struct meshdef0_inner, mtx)];
    Mat4x3 mtx;                  /* 0x1C */
};

/* Rows: position, forward, up, velocity. */
union AtStFrame {
    Mat4x3 m;
    struct Struct3f row[4];
};

struct AtStPlayerMaterial;

struct AtStActor {
    union AtStFrame frame;              /* 0x00 */
    struct MeshInstance *mesh;              /* 0x30 */
    struct AtStTemplate *tmpl;           /* 0x34 */
    void *obj;                           /* 0x38 */
    struct AtStHmtNode *head;            /* 0x3C: "atst_hed" node */
    struct AtStHmtNode *chin;            /* 0x40: "atst_chn" node */
    struct AtStPlayerMaterial *headPart; /* 0x44 */
    struct AtStPlayerMaterial *chinPart; /* 0x48 */
    struct CraftShadow *shadow;          /* 0x4C */
    f32 radius;                          /* 0x50 */
    f32 scale;                           /* 0x54 */
    f32 headYaw;                         /* 0x58 */
    f32 headPitch;                       /* 0x5C */
    f32 aimTurnRate;                     /* 0x60: degrees per 1/30 s */
    f32 recoilT;                         /* 0x64: 0 on firing, rises to 1 */
    f32 recoil;                          /* 0x68: chin gun recoil */
    f32 aimHeight;                       /* 0x6C: gun height relative to the frame origin */
    u16 slot70;                          /* 0x70: NPC slot ids */
    u16 slot72;
    u16 slot74;
    u16 slot76;
    u16 slot78;
    u16 inheritedNpc;                    /* 0x7A */
    u8 unk7C;
    u8 pad7D;
    s16 animIdx;                         /* 0x7E: 0 walk, 1 start, 2 stop */
    s32 anim[3];                         /* 0x80: walk/start/stop animations */
    s32 animSlot;                        /* 0x8C */
    s32 chan;                            /* 0x90: animation channel */
    f32 phase;                           /* 0x94: animation time 0-1 */
    f32 dur;                             /* 0x98: cycle duration */
    f32 rate;                            /* 0x9C: cycle rate */
    f32 waitTime;                        /* 0xA0: setType1ActorParams arguments, saved from message 9 */
    s32 waitCountMin;
    u8 waitCountIdx;
    u8 waitBooleanIdx;
    u8 waitBooleanValue;
    u8 pendingState;                     /* 0xAB: 1 stop, 2 start, 3 walk */
    f32 stepPhase;                       /* 0xAC */
    f32 nextStepTime;                    /* 0xB0 */
    struct SndEmitter servoSound;          /* 0xB4: head servo sound node */
    u8 servoSoundOn;                     /* 0xF8 */
    u8 outOfRange;                       /* 0xF9: out-of-range counter */
    u8 state;                            /* 0xFA: 0 start, 1 alive, 2 destroyed, 3 remove */
    u8 stepIdx;                          /* 0xFB */
};

struct AtStOwner {
    u8 pad0[4];
    struct AtStActor *actor;
};

extern s32 gMissionDifficulty;
void setCameraFollowDistances(s32, f32, f32, void *, f32, f32);
s32 tickAtStCannonFireEffect(struct AtStOwner *owner, s32 barrel);
struct SndEmitter;
struct SndFVector;

typedef struct Struct3f AtStVec3;

f32 gAtStLodDistances[3] = { 8.0f, 22.0f, 22.0f };
AtStVec3 gAtStForwardAxis = { 0.0f, 0.0f, 1.0f };
f32 gAtStShotScale[3] = { 0.5f, 0.5f, 0.9f };
f32 gAtStWalkStepTimes[5] = { 0.0176f, 0.16f, 0.545f, 0.625f, 2.0f };
u8 gAtStWalkStepSounds[4] = { 0, 1, 0, 1 };
f32 gAtStStartStepTimes[2] = { 0.016f, 2.0f };
u8 gAtStStartStepSounds[4] = { 1, 0, 0, 0 };
f32 gAtStStopStepTimes[4] = { 0.021f, 0.07f, 0.25f, 2.0f };
u8 gAtStStopStepSounds[4] = { 0, 1, 0, 0 };
struct UnkEffectPieceDef gAtStCameraDefs[6] = {
    { 0x0003, 0x0001, 0x0000, 0, 1.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { 0x0002, 0x0003, 0x0000, 0, 8.0f, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 10.0f, -15.0f, -30.0f }, { -10.0f, 0.0f, 0.0f } },
    { 0x0001, 0x0003, 0x0004, 0, 4.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -22.0f, -22.0f }, { 0.0f, -8.0f, 11.0f } },
    { 0x0001, 0x0003, 0x0006, 0, 3.5f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -28.0f, -28.0f }, { 0.0f, -12.0f, 15.0f } },
    { 0x0001, 0x0003, 0x0002, 0, 1.75f, { 0.0f, -2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -30.0f, -45.0f }, { 0.0f, -20.0f, 20.0f } },
    { 0x0000, 0x0002, 0x0040, 0, 4.0f, { 2.0f, 2.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
u32 D_mission_overlay_8010A844[3] = { 0x3C018010, 0xC422974C, 0x46020001 };
/* Same 12 bytes as AtStVec3, with the f32[3] view the vector helpers take. */
typedef union {
    f32 v[3];
    AtStVec3 s;
} AtStVec3U;

/* The head and chin mesh parts findMeshInstanceNodeByName returns (headPart/chinPart): pivot, scale,
 * rotation and offset, each enabled by a flags bit. */
struct AtStPlayerMaterial {
    u8 pad00[offsetof(struct meshdef0, flags)];
    s32 flags;                           /* 0x4C: 1 pivot, 2 scale, 4 rotation, 8 offset */
    f32 pivotX;
    f32 pivotY;
    f32 pivotZ;
    f32 scaleX;
    f32 scaleY;
    f32 scaleZ;
    f32 quat[4];
    f32 offsetX;
    f32 offsetY;
    f32 offsetZ;
};

static inline f32 (*atStCameraMtx(struct CameraObject *cam))[3] {
    return (f32 (*)[3])&cam->mtx;
}

static inline struct CraftNode **atStRenderPath(void *msg) {
    return ((struct NpcRenderMsg *)msg)->path;
}

struct AtStPlayer {
    AtStVec3 pos;
    f32 vel[3];
    f32 up[3];
    f32 moveVel[3];                      /* step velocity; also the sound position */
    struct MeshInstance *mesh;
    struct AtStHmtNode *head;
    struct AtStHmtNode *chin;
    struct AtStPlayerMaterial *headPart;
    struct AtStPlayerMaterial *chinPart;
    f32 scale;
    f32 headYaw;
    f32 headPitch;
    f32 recoilT;
    f32 recoil;
    f32 fireCooldown;
    u8 nextBarrel;                       /* gun "a" or "b" */
    f32 speed;                           /* walk speed, negative backwards */
    f32 brakeTimer;
    f32 headYawTarget;
    f32 headPitchTarget;
    u8 pad70[0x72 - 0x70];
    u16 npcSlot;
    void *anim[3];
    s32 animSlot;
    s32 chan;
    f32 phase;
    f32 dur;
    f32 rate;
    u8 pad94[0x9F - 0x94];
    u8 unk9F;
    s16 animIdx;
    u8 blockedForward;
    u8 blockedBack;
    u8 *savedCameraDefs;                 /* gXWingCameraDefs while driving */
    u16 savedLookAround;
    u8 stepSoundB;
    u8 stepSoundA;
    u16 headDebrisSlot;
    u8 stepFinishing;
    u8 savedSettingsBit80;
    s32 health;
};

extern u8 D_main_bss_80138058[];

void playAtStFootstepSounds(struct AtStActor *ctx, f32 dt, u8 silent) {
    f32 *stepTimes;
    u8 *stepSounds;

    switch (ctx->animIdx) {
    case 0:
        stepTimes = gAtStWalkStepTimes;
        stepSounds = gAtStWalkStepSounds;
        break;
    case 1:
        stepTimes = gAtStStartStepTimes;
        stepSounds = gAtStStartStepSounds;
        break;
    case 2:
        stepTimes = gAtStStopStepTimes;
        stepSounds = gAtStStopStepSounds;
        break;
    default:
        return;
    }
    ctx->stepPhase += dt / ctx->dur;
    if (ctx->stepPhase > 1.0f) {
        ctx->stepIdx = 0;
        ctx->stepPhase = ctx->phase;
        ctx->nextStepTime = stepTimes[0];
    }
    if (silent == 0 && ctx->stepPhase >= ctx->nextStepTime) {
        if (stepSounds[ctx->stepIdx++] == 0) {
            sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 18.0f, 0.6f, 0, 5, 0x78, 0x32);
        } else {
            sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 16.0f, 0.5f, 0, 6, 0x78, 0x32);
        }
        ctx->nextStepTime = stepTimes[ctx->stepIdx];
    }
}

s32 tickAtStCannonFireEffect(struct AtStOwner *owner, s32 barrel) {
    struct AtStActor *actor = owner->actor;
    Mat4x3 muzzle;
    f32 progress;
    f32 w;
    u8 hit;

    if (barrel == 0) {
        computeAttachPointTransform(actor->mesh, "a", 0, muzzle[0], 0, 0);
        setActorGunBarrelDelay(actor->obj, 0.06666667f, 0);
        actor->aimHeight = muzzle[0][1] - actor->frame.m[0][1];
        actor->recoilT = 0.0f;
    } else {
        computeAttachPointTransform(actor->mesh, "b", 0, muzzle[0], 0, 0);
    }
    w = (gMissionDifficulty + (f32 *)actor->tmpl)[0x36];
    if (w != 0.0f) {
        resolveNpcAttachmentPos(actor->obj, muzzle, 10.0f, w);
    }
    generatePerpEmitDirectionWithJitter(actor->obj, muzzle[0], 0);
    hit = checkGunLineOfFire(actor->obj, muzzle[0], 0, &progress);
    if (hit == 1) {
        triggerCueWithSlotEffect(actor->obj, 3, muzzle[0], gAtStShotScale, hit, 10.0f, progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 20.0f, 0.4f, 0, 0xD, 0x78, 0x28);
    }
    return 0;
}



#define AV(v) ((f32 *)&(v))

/* A vec3 padded to 16 bytes. The then-branch vectors of aimAtStHeadAtTarget need this size (needed to
 * match): with 12-byte temps the freed stack slots are too small for the else-branch's curDir to reuse. */
typedef struct {
    f32 x, y, z, w;
} AtStVec3P;

void aimAtStHeadAtTarget(struct AtStActor *ctx, f32 dt) {
    Mat4x3 mtx;
    Mat4x3 inv;
    AtStVec3 targetDir;
    AtStVec3 aimDir;
    u8 targetBuf[0x30];
    f32 *targetPos;
    f32 ang;
    f32 maxStep;
    f32 yaw;
    f32 pitch;
    u8 r;
    u8 r2;

    r = isPendingChildNpcActive(ctx->obj);
    if (r == 1 && (r2 = computeActorAnchorDeltaAfterLOS(ctx->obj)) == r) {
        AtStVec3P axis;
        f32 q[4];
        AtStVec3P cross;
        AtStVec3P flatAxis;
        AtStVec3P flatAim;

        targetPos = getObjectMeshTransformOrLocal(ctx->obj, targetBuf);
        buildMat34FromFrame(mtx, ctx->frame.m, 1.0f);
        mat3x3InverseInto(inv, mtx);
        transformVec3ByMat34(inv, targetPos, AV(aimDir));
        aimDir.y -= ctx->aimHeight;
        vec3NormalizeInto(AV(targetDir), AV(aimDir));
        buildRotationMatrixX(mtx, ctx->headPitch);
        rotateMat34Y(mtx, ctx->headYaw);
        transformVec3ByMat34(mtx, AV(gAtStForwardAxis), AV(aimDir));
        ang = acosfApprox(vec3Dot(AV(aimDir), AV(targetDir))) * 57.29578f;
        if (ang > 0.001f) {
            if (ang > 5.0f && ctx->servoSoundOn == 0) {
                ctx->servoSoundOn = 1;
                sndAddEmitterEx(&ctx->servoSound, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 8.0f, 0.5f, 7, 0x49, 1, 0x6E, 0x28);
            }
            maxStep = ctx->aimTurnRate * (dt * 30.0f);
            if (maxStep < ang) {
                ang = maxStep;
            }
            vec3Cross(AV(axis), AV(aimDir), AV(targetDir));
            normalize_vector(AV(axis));
            quatFromAxisAngle(q, AV(axis), ang);
            rotateVec3ByQuat(q, AV(aimDir), AV(targetDir));
            axis.x = targetDir.x;
            axis.y = 0.0f;
            axis.z = targetDir.z;
            yaw = acosfApprox(vec3Dot(AV(gAtStForwardAxis), AV(axis)) / (vec3Length(AV(gAtStForwardAxis)) * vec3Length(AV(axis)))) * 57.29578f;
            *(AtStVec3 *)&flatAxis = gAtStForwardAxis;
            flatAxis.y = 0.0f;
            *(AtStVec3 *)&flatAim = *(AtStVec3 *)&axis;
            flatAim.y = 0.0f;
            vec3Cross(AV(cross), AV(flatAxis), AV(flatAim));
            if (!(cross.y >= 0.0f)) {
                yaw = -yaw;
            }
            buildRotationMatrixY(mtx, -yaw);
            transformVec3ByMat34(mtx, AV(targetDir), AV(axis));
            axis.x = 0.0f;
            ctx->headYaw = yaw;
            pitch = acosfApprox(vec3Dot(AV(gAtStForwardAxis), AV(axis)) / (vec3Length(AV(gAtStForwardAxis)) * vec3Length(AV(axis)))) * 57.29578f;
            if (!(axis.y <= 0.0f)) {
                pitch = -pitch;
            }
            ctx->headPitch = pitch;
            if (ctx->headYaw > 360.0f) {
                ctx->headYaw = 360.0f;
            } else if (ctx->headYaw < -360.0f) {
                ctx->headYaw = -360.0f;
            }
            if (ctx->headPitch > 20.0f) {
                ctx->headPitch = 20.0f;
            } else if (ctx->headPitch < -20.0f) {
                ctx->headPitch = -20.0f;
            }
        } else if (ctx->servoSoundOn == 1) {
            ctx->servoSoundOn = 0;
            sndRemoveEmitter(&ctx->servoSound);
        }
    } else {
        Mat4x3 rot;
        AtStVec3 turned;
        AtStVec3 curDir;
        AtStVec3 axis;
        f32 q[4];
        AtStVec3 cross;
        AtStVec3 flatAxis;
        AtStVec3 flatAim;

        buildRotationMatrixX(rot, ctx->headPitch);
        rotateMat34Y(rot, ctx->headYaw);
        transformVec3ByMat34(rot, AV(gAtStForwardAxis), AV(curDir));
        ang = acosfApprox(vec3Dot(AV(gAtStForwardAxis), AV(curDir))) * 57.29578f;
        if (ang > 0.001f) {
            if (ang > 5.0f && ctx->servoSoundOn == 0) {
                ctx->servoSoundOn = 1;
                sndAddEmitterEx(&ctx->servoSound, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 8.0f, 0.5f, 7, 0x49, 1, 0x6E, 0x28);
            }
            maxStep = ctx->aimTurnRate * (dt * 30.0f);
            if (maxStep < ang) {
                ang = maxStep;
            }
            vec3Cross(AV(axis), AV(curDir), AV(gAtStForwardAxis));
            normalize_vector(AV(axis));
            quatFromAxisAngle(q, AV(axis), ang);
            rotateVec3ByQuat(q, AV(curDir), AV(turned));
            axis.x = turned.x;
            axis.y = 0.0f;
            axis.z = turned.z;
            yaw = acosfApprox(vec3Dot(AV(gAtStForwardAxis), AV(axis)) / (vec3Length(AV(gAtStForwardAxis)) * vec3Length(AV(axis)))) * 57.29578f;
            flatAxis = gAtStForwardAxis;
            flatAxis.y = 0.0f;
            flatAim = axis;
            flatAim.y = 0.0f;
            vec3Cross(AV(cross), AV(flatAxis), AV(flatAim));
            if (!(cross.y >= 0.0f)) {
                yaw = -yaw;
            }
            buildRotationMatrixY(rot, -yaw);
            transformVec3ByMat34(rot, AV(turned), AV(axis));
            axis.x = 0.0f;
            ctx->headYaw = yaw;
            pitch = acosfApprox(vec3Dot(AV(gAtStForwardAxis), AV(axis)) / (vec3Length(AV(gAtStForwardAxis)) * vec3Length(AV(axis)))) * 57.29578f;
            if (!(axis.y <= 0.0f)) {
                pitch = -pitch;
            }
            ctx->headPitch = pitch;
        } else if (ctx->servoSoundOn == 1) {
            ctx->servoSoundOn = 0;
            sndRemoveEmitter(&ctx->servoSound);
        }
    }
}

typedef struct {
    u8 c[4];
} AtStColor;

struct AtStObj198 {
    u8 pad000[offsetof(struct ActorObject, npcSlot)];
    u16 npcSlot;
};


void npcAtStHandleDestruction(struct AtStActor *ctx) {
    AtStVec3U at;
    AtStVec3U dir;
    AtStVec3U pos;
    AtStColor color = { { 0x9C, 0x52, 0x10, 0xFF } };
    f32 fxScale;
    f32 a;
    f32 b;
    f32 t;
    s32 n;
    s32 i;
    struct MeshInstance *mesh;

    if (ctx->anim[0] != 0) {
        ctx->anim[0] = 0;
        clearModelAnimChannelEntry(ctx->chan);
        releaseModelAnimSlot(ctx->animSlot);
    }
    pos.s = ctx->frame.row[0];
    if (ctx->tmpl->deathMode == 0) {
        transformMeshPartIntoWorld(ctx->mesh, pos.v);
    }
    fxScale = ctx->scale * 2.0f;
    spawnExplosionSprite(pos.v, ctx->radius * 4.0f);
    spawnTerrainPointLight(ctx->frame.m[0]);
    sndAddEmitter(0, (struct SndFVector *)ctx, (struct SndFVector *)ctx->frame.m[3], 24.0f, 0.7f, 0, 0x21, 0x7D, 0x50);
    if (gGameSettings.expansionPakPresent != 0) {
spawn:
        spawnOrientedNpc(0x8002, pos.v, NULL, NULL, fxScale * 0.75f, fxScale * 1.2f, 1.0f, 0.6f);
        spawnOrientedNpc(0x8001, pos.v, NULL, &color, fxScale * 0.75f, fxScale * 0.9f, 1.0f, 0.4f);
    } else {
        /* gCurrentLevel is an enum (unsigned here); the target compares signed (slti). */
        switch ((s32)gCurrentLevel) {
        case 3:
        case 6:
        case 9:
        case 13:
            break;
        default:
            goto spawn;
        }
    }
    spawnDestructionEffectBurst(pos.v, 0xFFFF, 1.6f, fxScale * 0.5f, 1.5f, 1.0f);
    n = (s16)((s16)rand() % 3) + 5;
    for (i = 0; i < n; i++) {
        randomDirectionInCone(at.v, dir.v, ctx->radius * 0.5f, 0x3C, 0, 0);
        at.v[0] += pos.v[0];
        at.v[1] += pos.v[1];
        at.v[2] += pos.v[2];
        scaleVec3ByRandomRange(dir.v, 3.0f, 4.0f);
        t = ((rand() & 0x7F) - 64.0f) / 12.8f;
        a = fabsfAsm(t) + 12.0f;
        t = ((rand() & 0x7F) - 64.0f) * 0.0078125f;
        b = fabsfAsm(t) + 1.8f;
        spawnDebris1Npc(at.v, dir.v, a, b, fabsfAsm(((rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
    }
    switch (ctx->tmpl->deathMode) {
    case 0:
        releaseMeshInstance(ctx->mesh);
        mesh = instantiateHobObjectByName("atstdest");
        ctx->mesh = mesh;
        buildMat34FromFrame(mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
        getNpcContextByIndex(((struct AtStObj198 *)ctx->obj)->npcSlot)->mesh = (u32)ctx->mesh;
        ctx->state = 2;
        initActorRenderDescriptorWithNpcVelocity(ctx->obj, (struct UnkRenderDescriptor *)ctx->tmpl);
        break;
    case 1:
        spawnStaticShadowNpc(ctx, ctx->scale * 1.75f, ctx->scale * 2.25f, 12);
        /* fallthrough */
    default:
        ctx->state = 3;
        break;
    }
}


/* A plain-block macro, needed to match. As a static inline, the parameter k is set up first, the scale load
 * gets a shorter life and takes $f4 from the dur * rate product. Wrapped in do-while(0), the three per-case
 * 1.0f loads are cross-jumped into one. */
#define AT_ST_SET_ANIM_RATE(a, k)              \
    {                                          \
        f32 t_ = (a)->dur * (a)->rate;          \
        (a)->rate = (k) / (a)->scale;          \
        (a)->dur = 1.0f / t_;                  \
    }

void switchAtStWalkAnim(struct AtStActor *ctx) {
    clearModelAnimChannelEntry(ctx->chan);
    releaseModelAnimSlot(ctx->animSlot);
    switch (ctx->pendingState) {
    case 1:
        ctx->animIdx = 2;
        AT_ST_SET_ANIM_RATE(ctx, 0.35576922f);
        break;
    case 2:
        ctx->phase = 0.0f;
        ctx->animIdx = 1;
        AT_ST_SET_ANIM_RATE(ctx, 1.6818181f);
        break;
    case 3:
        ctx->animIdx = 0;
        AT_ST_SET_ANIM_RATE(ctx, 0.5f);
        break;
    default:
        return;
    }
    ctx->dur = 1.0f / (ctx->dur * ctx->rate);
    ctx->animSlot = flattenAnimTreeAndAllocateSlot((struct UnkAnimHandleNode *)ctx->mesh->meshdef0[0].firstChild, (struct UnkAnimHeader *)ctx->anim[ctx->animIdx]);
    ctx->chan = markModelAnimChannelEntryActive(ctx->animSlot, 0);
    setModelAnimSlotCycleDuration(ctx->animSlot, ctx->dur);
    playAtStFootstepSounds(ctx, 10.0f, 1);
    ctx->pendingState = 0;
}

/* Message 4 (draw). */
struct AtStDrawMsg {
    struct UnkRenderCtx *render; /* 0x00 */
    s32 unk04;
    struct CraftNode **nodes;    /* 0x08 */
};

/* Message 5 (hit). */
struct AtStHitMsg {
    u16 projectileSlot;          /* 0x00 */
    u16 shooter;                 /* 0x02 */
    u16 projectileKind;          /* 0x04 */
    u16 damage;                  /* 0x06 */
    f32 *hitPos;                 /* 0x08 */
};

/* Message 9 (set): the layout after the first word depends on the sub-kind at 0x18. */
struct AtStSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
    } value;                     /* 0x00 */
    s32 waitCountMin;            /* 0x04 */
    u8 waitCountIdx;
    u8 waitBooleanIdx;
    u8 waitBooleanValue;
    u8 pad0B[0x18 - 0x0B];
    u8 kind;                     /* 0x18 */
};

void rs_free(void *);
void zmemcpy(void *, void *, u32);
void mat3x4Multiply(Mat4x3, Mat4x3, Mat4x3);
void setFrameFromEulerAngles(Mat4x3, f32, f32, f32);
void initAtStObject(struct AtStOwner *owner);

/* Turns the frame by the head angles for the line-of-sight test, then restores it. An inline: its locals are
   one stack chunk that message 4's matrices reuse afterwards. */
static inline s32 atStHeadHasLos(struct AtStActor *ctx) {
    union AtStFrame saved;
    Mat4x3 m;
    s32 los = 0;

    if (isPendingChildNpcActive(ctx->obj) == 1) {
        saved = ctx->frame;
        buildRotationMatrixX(m, ctx->headPitch);
        rotateMat34Y(m, ctx->headYaw);
        transformVec3ByMat34(m, saved.m[1], ctx->frame.m[1]);
        transformVec3ByMat34(m, saved.m[2], ctx->frame.m[2]);
        if (validateActorTargetLOS(ctx->obj) == 1) {
            los = 1;
        }
        ctx->frame = saved;
    }
    return los;
}

s32 npcAtStUpdate(struct NpcContext *self, u16 msg, void *arg) {
    struct AtStActor *ctx;
    struct AtStTemplate *tmpl;
    struct AtStParent *parent;
    struct MeshInstance *mesh;
    char *name;
    s32 health;
    f32 inv;
    f32 dt;
    f32 step;

    ctx = self->ctx;
    switch (msg) {
    case 1:
    case 8: {
        f32 offset[3];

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
                name = "-";
                ctx->frame.m[0][0] = 0.0f;
                ctx->frame.m[0][1] = 0.0f;
                ctx->frame.m[0][2] = 0.0f;
            }
        }
        health = *(gMissionDifficulty + &ctx->tmpl->health);
        ctx->mesh = instantiateHobObjectByName(health > 0 ? "atst" : "atstdest");
        /* Read back into a variable that message 4 uses again: CSE then keeps the store from v0 (needed to match). */
        mesh = ctx->mesh;
        if (gGameSettings.expansionPakPresent != 0) {
            mesh->lodDistances = &gAtStLodDistances[0];
        } else {
            mesh->lodDistances = &gAtStLodDistances[2];
        }
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        inv = 1.0f / ctx->mesh->object_entry->afloat;
        ctx->scale = inv * tmpl->scale[0];
        ctx->aimHeight = ctx->scale * 4.0f * -0.520477f;
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, inv * tmpl->scale[0], inv * tmpl->scale[1], inv * tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        if (health > 0) {
            ctx->slot70 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
            ctx->slot72 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : 0x16], self);
            ctx->head = (struct AtStHmtNode *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "atst_hed", (ctx->headPart = 0, (s32 *)&ctx->headPart));
            ctx->chin = (struct AtStHmtNode *)findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, "atst_chn", (ctx->chinPart = 0, (s32 *)&ctx->chinPart));
            ctx->slot76 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
            if (tmpl->wantsFourthSlot != 0) {
                ctx->slot78 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
            } else {
                ctx->slot78 = 0xFFFF;
            }
            offset[0] = ctx->scale * 0.0f;
            offset[1] = ctx->scale * -1.8f;
            offset[2] = ctx->scale * 0.0f;
            ctx->inheritedNpc = spawnInheritedNpcVariantA(self->slot, offset);
        } else {
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            ctx->slot70 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
            ctx->inheritedNpc = 0xFFFF;
        }
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        ctx->headYaw = 0.0f;
        ctx->headPitch = 0.0f;
        ctx->outOfRange = 0;
        ctx->servoSoundOn = 0;
        ctx->shadow = allocateCraftShadow(ctx->scale * 0.7f, ctx->scale * 0.9f, 10);
        ctx->shadow->fadeHeight = 1.0f;
        ctx->shadow->forwardOffset = ctx->scale * -0.65f;
        ctx->shadow->lightShift = 0.0f;
        ctx->shadow->alphaScale = 0.6f;
        createAndInitObject((struct ActorObject **)&ctx->obj, 0, self, (void *)initAtStObject,
                            msg == 1 ? NULL : (void *)parent);
        if (health > 0) {
            if (*name != '-') {
                initActorAsType1(ctx->obj, getLevelDatItemByName(name), ctx->tmpl->walkSpeed, ctx->tmpl->pathStartTime,
                                 ctx->tmpl->pathOffsetDist, ctx->tmpl->pathOffsetAngle, 0.0f);
                updateActorFlags(ctx->obj, 7, 0);
            }
            ctx->animIdx = 0;
            ctx->stepPhase = 0.0f;
            ctx->rate = 0.5f / ctx->scale;
            ctx->nextStepTime = gAtStWalkStepTimes[0];
            ctx->stepIdx = 0;
            ctx->pendingState = 0;
            ctx->anim[0] = (s32)load_model_animation("imp_stuff/atst_walk");
            ctx->anim[1] = (s32)load_model_animation("imp_stuff/atst_start");
            ctx->anim[2] = (s32)load_model_animation("imp_stuff/atst_stop");
            ctx->animSlot = flattenAnimTreeAndAllocateSlot((struct UnkAnimHandleNode *)ctx->mesh->meshdef0[0].firstChild, (struct UnkAnimHeader *)ctx->anim[ctx->animIdx]);
            ctx->chan = markModelAnimChannelEntryActive(ctx->animSlot, 0);
            ctx->phase = fabsfAsm(((rand() & 0x7F) - 64.0f) * 0.015625f);
            ctx->dur = 1.0f / (ctx->tmpl->walkSpeed * ctx->rate);
            setModelAnimSlotCycleDuration(ctx->animSlot, ctx->dur);
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, 0.0f);
            return 1;
        }
        ctx->anim[2] = 0;
        ctx->anim[1] = 0;
        ctx->anim[0] = 0;
        break;
    }
    case 2:
        if (ctx->anim[0] != 0) {
            ctx->anim[0] = 0;
            clearModelAnimChannelEntry(ctx->chan);
            releaseModelAnimSlot(ctx->animSlot);
        }
        if (ctx->servoSoundOn == 1) {
            ctx->servoSoundOn = 0;
            sndRemoveEmitter(&ctx->servoSound);
        }
        if (ctx->shadow != NULL) {
            rs_free(ctx->shadow);
        }
        if (ctx->inheritedNpc != 0xFFFF) {
            destroyNpcSlotByIndex(ctx->inheritedNpc);
            ctx->inheritedNpc = 0xFFFF;
        }
        if (!(self->flags & 0x20)) {
            initActorRenderDescriptorIfUninit(ctx->obj, ctx->tmpl->deathMode != 0, (void *)ctx->tmpl, 0,
                                              &ctx->tmpl->objective);
        } else {
            initActorRenderDescriptorIfUninit(ctx->obj, getNpcCurrentHealth(ctx->obj) < 1, (void *)ctx->tmpl, 0,
                                              &ctx->tmpl->objective);
        }
        clearPendingAndDestroyChildNpc(&ctx->obj);
        releaseMeshInstance((void *)ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)arg;
        step = dt * 4.0f; /* before the test: the target multiplies ahead of the branch */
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
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
        case 1:
            switch (ctx->animIdx) {
            case 0:
                checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                dispatchEffectByActorType(ctx->obj, dt);
                ctx->phase += dt / ctx->dur;
                if (ctx->phase > 1.0f) {
                    ctx->phase -= 1.0f;
                    if (ctx->pendingState != 0) {
                        switchAtStWalkAnim(ctx);
                    }
                }
                playAtStFootstepSounds(ctx, dt, 0);
                break;
            case 1:
                checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                dispatchEffectByActorType(ctx->obj, dt);
                ctx->phase += dt / ctx->dur;
                if (ctx->phase > 1.0f) {
                    ctx->phase -= 1.0f;
                    ctx->pendingState = 3;
                    switchAtStWalkAnim(ctx);
                }
                playAtStFootstepSounds(ctx, dt, 0);
                break;
            case 2:
                if (ctx->phase < 1.0f) {
                    ctx->phase += dt / ctx->dur;
                    if (ctx->phase >= 1.0f) {
                        ctx->phase = 1.0f;
                        setType1ActorParams(ctx->obj, ctx->waitTime, ctx->waitBooleanIdx, ctx->waitBooleanValue, ctx->waitCountIdx, ctx->waitCountMin);
                    } else if (ctx->phase < 0.25f) {
                        checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
                        dispatchEffectByActorType(ctx->obj, dt);
                        playAtStFootstepSounds(ctx, dt, 0);
                    }
                } else {
                    dispatchEffectByActorType(ctx->obj, dt);
                    if (ctx->pendingState != 0) {
                        switchAtStWalkAnim(ctx);
                    }
                }
                break;
            }
            seekAllModelAnimChannelsInSlotToTime(ctx->animSlot, ctx->phase * ctx->dur);
            if (updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, ctx->tmpl->targetAlt, dt)) {
                ctx->state = 1;
            }
            aimAtStHeadAtTarget(ctx, dt);
            if (atStHeadHasLos(ctx) == 1) {
                tickActorGun(ctx->obj, dt, 0.0f, 0);
            }
            break;
        case 2:
            break;
        case 3:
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
        break;
    case 4: {
        struct AtStDrawMsg *draw = arg;

        if (isMeshSphereVisible(draw->render, (s32)ctx->mesh, ctx, ctx->radius) != 0) {
            if (ctx->state != 2) {
                /* The matrices first: they are carved out of the freed atStHeadHasLos chunk (sp+0x38/0x68), the
                   vectors then get new slots (0x98/0xA8/0xB8). */
                Mat4x3 rot;
                Mat4x3 tmp;
                f32 pos[3];
                f32 cam[3];
                f32 ray[3];
                f32 (*m)[3];
                struct AtStPlayerMaterial *mat;

                pos[0] = ctx->frame.m[0][0] - ctx->frame.m[1][0] * ctx->scale * 0.3f;
                pos[1] = ctx->frame.m[0][1] - ctx->scale * 2.6f;
                pos[2] = ctx->frame.m[0][2] - ctx->frame.m[1][2] * ctx->scale * 0.3f;
                m = atStCameraMtx(gSceneViewSlots[0].camera); /* same variable as the part matrices below (keeps it in s3) */
                cam[0] = m[3][0];
                cam[1] = m[3][1];
                cam[2] = m[3][2];
                ray[0] = pos[0] - cam[0];
                ray[1] = pos[1] - cam[1];
                ray[2] = pos[2] - cam[2];
                if (raycastTerrain(cam, ray, D_main_bss_80138058, NULL) == 0) {
                    applyModelAnimSlotToNodes(ctx->animSlot);
                }
                m = ctx->head->mtx;
                buildRotationMatrixX(rot, -ctx->headPitch);
                rotateMat34Y(rot, ctx->headYaw);
                zmemcpy(tmp, m, 0x30);
                mat3x4Multiply(tmp, rot, m);
                mat = ctx->chinPart;
                m = ctx->chin->mtx;
                setMat34Identity(m);
                if (mat->flags & 1) {
                    translateMat34(m, -mat->pivotX, -mat->pivotY, -mat->pivotZ);
                }
                if (mat->flags & 2) {
                    applyScaleToMat3x4(m, mat->scaleX, mat->scaleY, mat->scaleZ);
                }
                if (mat->flags & 4) {
                    rotateMat34ByQuat(m, mat->quat);
                }
                translateMat34(m, 0.0f, 0.0f, ctx->recoil * 8.0f);
                if ((mat->flags & 9) == 9) {
                    translateMat34(m, mat->offsetX + mat->pivotX, mat->offsetY + mat->pivotY, mat->offsetZ + mat->pivotZ);
                } else if ((mat->flags & 9) == 8) {
                    translateMat34(m, mat->offsetX, mat->offsetY, mat->offsetZ);
                } else if (mat->flags & 1) {
                    translateMat34(m, mat->pivotX, mat->pivotY, mat->pivotZ);
                }
            }
            if (ctx->servoSoundOn != 0) {
                sndUpdateEmitter(&ctx->servoSound, (void *)ctx, (void *)ctx->frame.m[3], 100);
            }
            buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
            mesh = ctx->mesh; /* see message 1 */
            submitMeshInstanceIfVisible(draw->render, (void *)mesh, ctx->frame.m[0], ctx->radius);
        } else {
            if (ctx->servoSoundOn != 0) {
                sndUpdateEmitter(&ctx->servoSound, (void *)ctx, (void *)ctx->frame.m[3], 100);
            }
            releaseMeshInstanceId((void *)ctx->mesh);
            buildMat34FromFrame(ctx->mesh->meshdef0[0].mtx, ctx->frame.m, ctx->scale);
            if (rs64_past_n64_view()) {
                if (ctx->state != 2) {
                    rs64_far_pose(ctx->mesh, ctx->animSlot);
                    rs64_far_turn(ctx->mesh, ctx->head, NULL, -ctx->headPitch, ctx->headYaw, 1);
                }
                submitMeshInstanceIfVisible(draw->render, ctx->mesh, ctx->frame.m[0], ctx->radius);
            }
        }
        if (ctx->shadow != NULL) {
            updateCraftShadow(draw->nodes, draw->render, (void *)ctx, ctx->shadow);
        }
        break;
    }
    case 5: {
        struct AtStHitMsg *hit = arg;

        if (ctx->state == 2) {
            if (hit->hitPos != NULL) {
                /* One literal held in an FPR for both calls (needed to match: a literal at each call is passed as li.s). */
                f32 size = 0.15f;

                if (hit->projectileKind != 0xC) {
                    spawnExplosionSprite(hit->hitPos, size);
                } else {
                    spawnRandomParticleWithParent(hit->hitPos, 0xFFFF, size, 0);
                }
            }
        } else {
            spawnNpcHitImpactEffects(arg);
        }
        if (getNpcCurrentHealth(ctx->obj) > 0) {
            sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.5f, 0, 0x21, 0x7D, 0x50);
            if (getObjectDetailLevel(ctx->obj) == 1 && gCinematicActive == 0) {
                func_mission_overlay_800EFD6C(500);
            }
            if (dealDamageToNpc(ctx->obj, hit->damage) <= 0) {
                npcAtStHandleDestruction(ctx);
                if (ctx->shadow != NULL) {
                    rs_free(ctx->shadow);
                }
                ctx->shadow = NULL;
                unregisterAndFreeNpcSlot(ctx->slot72, self);
                unregisterAndFreeNpcSlot(ctx->slot76, self);
                if (ctx->slot78 != 0xFFFF) {
                    unregisterAndFreeNpcSlot(ctx->slot78, self);
                }
                linkNpcIntoChain(gNpcCategoryHeads[10], self);
                {
                    struct AtStTemplate *t = ctx->tmpl;

                    datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                    t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                }
                tallyMidDetailObject(self);
                clearPendingChildNpc(ctx->obj);
                setObjectFlagBit4((void *)self);
                if (ctx->inheritedNpc != 0xFFFF) {
                    destroyNpcSlotByIndex(ctx->inheritedNpc);
                    ctx->inheritedNpc = 0xFFFF;
                }
                if (ctx->servoSoundOn == 1) {
                    ctx->servoSoundOn = 0;
                    sndRemoveEmitter(&ctx->servoSound);
                }
            }
        }
        if (hit->projectileSlot != 0xFFFF) {
            destroyNpcSlotByIndex(hit->projectileSlot);
        }
        break;
    }
    case 9: {
        struct AtStSetMsg *set = arg;

        switch (set->kind) {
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
            break;
        case 3:
            ctx->pendingState = 2;
            break;
        case 8:
            if (getNpcCurrentHealth(ctx->obj) > 0) {
                unregisterAndFreeNpcSlot(ctx->slot72, self);
                ctx->slot72 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0x17 : 0x16], self);
                unregisterAndFreeNpcSlot(ctx->slot76, self);
                ctx->slot76 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 7 : 9], self);
                if (ctx->slot78 != 0xFFFF) {
                    unregisterAndFreeNpcSlot(ctx->slot78, self);
                    if (ctx->tmpl->wantsFourthSlot != 0) {
                        ctx->slot78 = linkNpcIntoChain(gNpcCategoryHeads[set->value.asInt == 1 ? 0xD : 0xC], self);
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

struct AtStPlayerMesh {
    u8 pad00[0x04];
    void *lodDistances;
};

u8 refreshPlayerSecondaryWeaponHud(u8);

void playerAtStInit(s32 player UNUSED, s16 flags) {
    struct inner_player_struct *p = &gPlayers[0].inner;

    p->stateFlags.flags = flags;
    p->craftType = 0;
    initPlayerCraftMovementMode(p);
    p->flightParams[28] = 0.0f;
    p->flightParams[32] = 0.0f;
    p->flightParams[20] = 0.0f;
    p->flightParams[3] = 0.0f;
    p->flightParams[4] = 0.0f;
    p->flightParams[5] = 0.0f;
    p->blaster_to_fire = 0;
    p->currentHealth = 150.0f;
    p->maxHealth = 150.0f;
    p->flightParams[7] = 2.625f;
    p->flightParams[8] = 2.625f;
    p->flightParams[9] = 0.11875f;
    p->flightParams[10] = 0.11875f;
    p->flightParams[11] = 1.4f;
    p->flightParams[12] = 1.8f;
    p->flightParams[14] = 15.0f;
    p->flightParams[15] = 10.0f;
    p->flightParams[16] = 1.0f;
    p->flightParams[17] = -40.0f;
    p->flightParams[18] = -40.0f;
    p->flightParams[19] = 35.0f;
    p->flightParams[21] = 35.0f;
    p->flightParams[22] = 35.0f;
    p->flightParams[25] = 0.75f;
    p->flightParams[26] = 3.0f;
    p->flightParams[27] = 20.0f;
    p->flightParams[29] = 10.0f;
    p->flightParams[30] = 60.0f;
    p->flightParams[31] = 10.0f;
    p->flightParams[33] = 5.0f;
    p->flightParams[34] = 40.0f;
    p->flightParams[23] = 0.2f;
    p->flightParams[24] = 0.15f;
    p->blasterTimers[0] = 0.0f;
    p->unk170[0] = 0.0f;
    p->blasterTimers[1] = 0.0f;
    p->blasterTimers[2] = 0.0f;
    p->unk170[1] = 0.0f;
    p->unk194 = 4;
    gGameSettings.unlockAndSettingsFlags[0] &= 0xFEFFFFFF;
    p->secondaryWeaponHud = refreshPlayerSecondaryWeaponHud(0);
}

typedef struct {
    Mat4x3 m;
} AtStMtx;

s32 spawnPlayerAtStCannonFire(struct AtStPlayer *pl, s32 barrel) {
    f32 muzzle[12];
    AtStVec3 scale = { 1.0f, 1.0f, 1.5f };
    struct UnkAimCone cone;
    u8 flags[2];
    AtStMtx mtx;
    f32 axis[3];
    f32 quat[4];
    struct NpcContext *target;
    f32 ang;
    f32 maxTurn;

    flags[0] = 0xE;
    flags[1] = 0xFF;
    if (barrel == 0) {
        computeAttachPointTransform(pl->mesh, "a", 0, muzzle, 0, 0);
    } else {
        computeAttachPointTransform(pl->mesh, "b", 0, muzzle, 0, 0);
    }
    pl->recoilT = 0.0f;
    muzzle[0] -= muzzle[3] * 0.2f;
    muzzle[1] -= muzzle[4] * 0.2f;
    muzzle[2] -= muzzle[5] * 0.2f;
    cone.pos = *(AimConeVec3 *)&muzzle[0];
    cone.dir = *(AimConeVec3 *)&muzzle[3];
    cone.angleDeg = 6.0f;
    cone.maxRange = 15.0f;
    cone.minRange = 0.0f;
    cone.slotTypes = flags;
    cone.self = pl->npcSlot;
    cone.skipFlagged = 0;
    if (acquireNpcTargetsInAimCone(&cone) == 0) {
        dispatchCueByCategory(3, pl->npcSlot, muzzle, &scale.x, 1, 10.0f, 1.0f);
    } else {
        target = getNpcContextByIndex(cone.ids[0]);
        maxTurn = 3.5f;
        if (target->mesh == 0) {
            mtx = *(AtStMtx *)target->frame;
        } else {
            mtx = *(AtStMtx *)target->frame;
            transformMeshPartIntoWorld((struct MeshInstance *)target->mesh, (f32 *)&mtx);
        }
        predictTargetLeadPosition(muzzle, mtx.m, 10.0f, axis);
        *(AtStVec3 *)&mtx.m[0] = *(AtStVec3 *)axis;
        ang = computeTurnVectorTowardTarget((f32 (*)[3])muzzle, mtx.m[0], (struct Struct3f *)axis);
        if (fabsfAsm(ang) > 0.01f) {
            if (ang > maxTurn) {
                ang = maxTurn;
            } else if (ang < -maxTurn) {
                ang = -maxTurn;
            }
            quatFromAxisAngleSafe(quat, axis, ang);
            rotateVec3ByQuat(quat, &muzzle[3], &muzzle[3]);
            rotateVec3ByQuat(quat, &muzzle[6], &muzzle[6]);
        }
        dispatchCueByCategory(3, pl->npcSlot, muzzle, &scale.x, 1, 10.0f, 1.0f);
    }
    sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 20.0f, 0.4f, 0, 0xD, 0x78, 0x28);
    return 0;
}

u8 advancePlayerAtStLocomotion(struct AtStPlayer *pl, f32 dt UNUSED) {
    u8 hit[0x28];
    AtStVec3 pos;
    f32 dir[3];
    struct findActiveNpcInSlotChain_arg1 iter;
    u16 idx;
    u32 obj;
    f32 t;
    f32 u;

    if (pl->speed >= 0.0f) {
        pos.x = pl->pos.x + pl->vel[0];
        pos.z = pl->pos.z + pl->vel[2];
    } else {
        t = -pl->vel[0];
        pos.x = pl->pos.x + t;
        u = -pl->vel[2];
        pos.z = pl->pos.z + u;
    }
    if (sampleTerrainHeightAtWorldXz(pos.x, pos.z, D_main_bss_80138058, 0) < 0.8f) {
        return 1;
    }
    pos = pl->pos;
    pos.y -= 0.12f;
    dir[0] = pl->vel[0] * 0.2f;
    dir[1] = pl->vel[1] * 0.2f;
    dir[2] = pl->vel[2] * 0.2f;
    if (pl->speed < 0.0f) {
        dir[0] = -dir[0];
        dir[1] = -dir[1];
        dir[2] = -dir[2];
    }
    idx = findActiveNpcInSlotChain(gNpcCategoryHeads[0xE], &iter);
    while (idx != 0xFFFF) {
        if (idx != pl->npcSlot) {
            obj = getNpcContextByIndex(idx)->mesh;
            if (obj != 0 && findSegmentObjectSphereHit((struct MeshInstance *)obj, &pos, dir, (struct SegmentSphereHit *)hit)) {
                return 1;
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
    return 0;
}

void orthonormalizeFrameAndSnapToZero(Mat4x3);

void updatePlayerAtStBehavior(struct AtStPlayer *pl, f32 dt) {
    f32 quat[4];
    f32 stick;
    f32 sx;
    f32 k;
    s32 pad;

    pad = 0;
    if (!(gPolledControllerPads[pad].button & gControllerBindings[pad].asStruct.brakes1)) {
        stick = gStickNormalized[pad][1];
        sx = gStickNormalized[pad][0];
        if (pl->brakeTimer == 0.0f) {
            if (fabsf(stick) < 0.1f) {
                stick = 0.0f;
            }
            pl->speed = stick * ((gPolledControllerPads[pad].button & gControllerBindings[pad].asStruct.thrust) ? 5.0f : 3.0f);
        } else {
            // TODO(revisit): owner-approved dead-code trick (2026-12-03); replace it if the original source shape turns up.
            // Dead (k is reassigned before use): keeps sx live out of the first block for sched1, and
            // jump2 deletes the empty branch after flow, leaving only the sx load (dead in the target too).
            if (sx < 0.0f) {
                k = sx;
            }
            pl->brakeTimer -= dt;
            if (pl->brakeTimer < 0.0f) {
                pl->brakeTimer = 0.0f;
            }
        }
        if ((pl->blockedForward != 0 && pl->speed > 0.0f) || (pl->blockedBack != 0 && pl->speed < 0.0f)) {
            pl->speed = 0.0f;
        } else if (pl->speed > 0.0f && pl->blockedBack != 0) {
            pl->blockedBack = 0;
        } else if (pl->speed < 0.0f && pl->blockedForward != 0) {
            pl->blockedForward = 0;
        }
        if (advancePlayerAtStLocomotion(pl, dt)) {
            if (pl->speed > 0.0f) {
                pl->blockedForward = 1;
            } else if (pl->speed < 0.0f) {
                pl->blockedBack = 1;
            }
            pl->speed = 0.0f;
        }
        if (fabsfAsm(pl->speed) > 0.05f) {
            quatFromAxisAngle(quat, pl->up, gStickNormalized[0][0] * stick);
            rotateVec3ByQuat(quat, pl->vel, pl->vel);
            rotateVec3ByQuat(quat, pl->up, pl->up);
            orthonormalizeFrameAndSnapToZero((f32 (*)[3])pl);
        }
        if (gPolledControllerPads[1].errno != 1) {
            pl->headYawTarget = 0.0f;
            pl->headPitchTarget = 0.0f;
        } else {
            pad = 1;
            pl->headYawTarget = gStickNormalized[pad][0] * 80.0f;
            pl->headPitchTarget = gStickNormalized[pad][1] * -30.0f;
        }
    } else {
        if ((pl->blockedForward != 0 && pl->speed > 0.0f) || (pl->blockedBack != 0 && pl->speed < 0.0f)) {
            pl->speed = 0.0f;
        } else if (pl->speed > 0.0f && pl->blockedBack != 0) {
            pl->blockedBack = 0;
        } else if (pl->speed < 0.0f && pl->blockedForward != 0) {
            pl->blockedForward = 0;
        }
        if (advancePlayerAtStLocomotion(pl, dt)) {
            if (pl->speed > 0.0f) {
                pl->blockedForward = 1;
            } else if (pl->speed < 0.0f) {
                pl->blockedBack = 1;
            }
            pl->speed = 0.0f;
        }
        if (pl->stepFinishing != 0) {
            pl->speed = 0.0f;
        }
        pl->headYawTarget = gStickNormalized[pad][0] * 80.0f;
        pl->headPitchTarget = gStickNormalized[pad][1] * -30.0f;
        pl->brakeTimer = 0.06f;
    }
    if (pl->speed == 0.0f) {
        pl->stepFinishing = 0;
        pl->brakeTimer = 0.0f;
        if (pl->phase > 0.83f || pl->phase < 0.36f) {
            if (pl->phase > 0.13f && pl->phase < 0.36f) {
                pl->speed = -2.0f;
                pl->stepFinishing = 1;
            } else if (pl->phase > 0.83f) {
                pl->speed = 2.0f;
                pl->stepFinishing = 1;
            }
        } else if (pl->phase <= 0.83f && pl->phase > 0.6f) {
            pl->speed = -2.0f;
            pl->stepFinishing = 1;
        } else if (pl->phase < 0.53f) {
            pl->speed = 2.0f;
            pl->stepFinishing = 1;
        }
    }
    if (pl->speed > 0.5f) {
        if (pl->phase >= 0.0176f && pl->phase < 0.16f && pl->stepSoundA == 0) {
            pl->stepSoundA = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 18.0f, 0.6f, 0, 5, 0x78, 0x32);
            pl->stepSoundB = 0;
        } else if (pl->phase >= 0.16f && pl->phase < 0.545f && pl->stepSoundB == 0) {
            pl->stepSoundB = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 16.0f, 0.5f, 0, 6, 0x78, 0x32);
            pl->stepSoundA = 0;
        } else if (pl->phase >= 0.545f && pl->phase < 0.625f && pl->stepSoundA == 0) {
            pl->stepSoundA = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 18.0f, 0.6f, 0, 5, 0x78, 0x32);
            pl->stepSoundB = 0;
        } else if (pl->phase >= 0.625f && pl->phase < 1.0f && pl->stepSoundB == 0) {
            pl->stepSoundB = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 16.0f, 0.5f, 0, 6, 0x78, 0x32);
            pl->stepSoundA = 0;
        }
    } else if (pl->speed < -0.5f) {
        if (pl->phase < 1.0f && pl->phase > 0.625f && pl->stepSoundB == 0) {
            pl->stepSoundB = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 16.0f, 0.5f, 0, 6, 0x78, 0x32);
            pl->stepSoundA = 0;
        } else if (pl->phase < 0.59f && pl->phase > 0.545f && pl->stepSoundA == 0) {
            pl->stepSoundA = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 18.0f, 0.6f, 0, 5, 0x78, 0x32);
            pl->stepSoundB = 0;
        } else if (pl->phase < 0.53f && pl->phase > 0.16f && pl->stepSoundB == 0) {
            pl->stepSoundB = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 16.0f, 0.5f, 0, 6, 0x78, 0x32);
            pl->stepSoundA = 0;
        } else if (pl->phase < 0.12f && pl->phase > 0.0176f && pl->stepSoundA == 0) {
            pl->stepSoundA = 1;
            sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 18.0f, 0.6f, 0, 5, 0x78, 0x32);
            pl->stepSoundB = 0;
        }
    }
    if (pl->headYaw != pl->headYawTarget) {
        pl->headYaw += (pl->headYawTarget - pl->headYaw) * dt * 3.0f;
    }
    if (pl->headPitch != pl->headPitchTarget) {
        sx = pl->headPitchTarget;
        pl->headPitch += (sx - pl->headPitch) * dt * 3.0f;

    }
    if (pl->speed > 0.0f) {
        pl->dur = 1.0f / (pl->speed * pl->rate);
        setModelAnimSlotCycleDuration(pl->animSlot, pl->dur);
        pl->phase += dt / pl->dur;
        if (pl->phase > 1.0f) {
            pl->phase -= 1.0f;
        }
        seekAllModelAnimChannelsInSlotToTime(pl->animSlot, pl->phase * pl->dur);
    } else if (pl->speed < 0.0f) {
        pl->dur = -1.0f / (pl->speed * pl->rate);
        setModelAnimSlotCycleDuration(pl->animSlot, pl->dur);
        pl->phase -= dt / pl->dur;
        if (pl->phase < 0.0f) {
            pl->phase += 1.0f;
        }
        seekAllModelAnimChannelsInSlotToTime(pl->animSlot, pl->phase * pl->dur);
    }
    pl->moveVel[0] = pl->vel[0] * pl->speed * 0.1f;
    pl->moveVel[1] = pl->vel[1] * pl->speed * 0.1f;
    pl->moveVel[2] = pl->vel[2] * pl->speed * 0.1f;
    pl->pos.x += pl->moveVel[0] * dt;
    pl->pos.z += pl->moveVel[2] * dt;
    pl->pos.y = sampleTerrainHeightAtWorldXz(pl->pos.x, pl->pos.z, D_main_bss_80138058, 0);
    if (pl->fireCooldown != 0.0f) {
        pl->fireCooldown -= dt;
        if (pl->fireCooldown < 0.0f) {
            pl->fireCooldown = 0.0f;
        }
    }
    if (pl->fireCooldown == 0.0f
        && ((gPolledControllerPads[pad].button & gControllerBindings[pad].asStruct.fire_blasters) || pl->nextBarrel == 1)) {
        spawnPlayerAtStCannonFire(pl, pl->nextBarrel);
        k = 0.4f;
        pl->nextBarrel ^= 1;
        if (pl->nextBarrel != 0) {
            k = 0.1f;
        }
        pl->fireCooldown = k;
    }
    if (pl->recoilT < 1.0f) {
        pl->recoilT += dt * 5.0f;
        if (pl->recoilT > 1.0f) {
            pl->recoilT = 1.0f;
            pl->recoil = 0.0f;
        } else if (pl->recoilT < 0.2f) {
            pl->recoil = pl->recoilT * 5.0f;
        } else {
            pl->recoil = 1.0f - (pl->recoilT - 0.2f) * 1.25f;
        }
    }
}

struct AtStCraftCtx {
    u8 pad00[0x04];
    f32 unk04;
    u8 pad08[0x10 - 0x08];
    s32 unk10;
    f32 unk14;
    f32 unk18;
};

/* The template of the detached head (spawnHeavyMechSubEffect; see heavyMechSubEffectNpcHandler). */
struct AtStHeavyMechTmpl {
    u8 pad00[offsetof(struct HeavyMechPartTmpl, velocity)];
    f32 velocity[3];
    f32 verticalAccel;
    f32 timer;
    f32 bounceFactor;
    f32 pivotOffsetX;
    f32 pivotOffsetY;
    f32 pivotOffsetZ;
    f32 spinRate;
};

struct AtStUpdateArgs {
    u16 projectileSlot;          /* 0x00: message 5 */
    u8 pad02[0x06 - 0x02];
    u16 damage;                  /* 0x06: message 5 */
    f32 *unk08;
};

void *rs_malloc(u32, u16);
void playerAtStInit(s32, s16);
void resetTargetingHudStates(void);
void teardownHudInstancesAndUnbindNpcs(void);
void updatePlayerAtStBehavior(struct AtStPlayer *, f32);

static inline void setAtStCameraFollow(f32 dt) { setCameraFollowDistances(0, 0.046875f, 0.046875f, (f32 *)gPlayerCraftMatrices, 1.0f, dt); }

s32 playerAtStUpdate(struct NpcContext *self, u16 msg, void *arg) {
    struct AtStPlayer *pl = (struct AtStPlayer *)self->ctx;
    struct inner_player_struct *ps;
    struct CraftShadow *path;
    f32 at[3];

    if (msg != 2 && (gMissionFlags & 4)) {
        return 1;
    }
    ps = &gPlayers[0].inner;
    switch (msg) {
    case 1:
        pl->savedCameraDefs = rs_malloc(0x168, 0);
        zmemcpy(pl->savedCameraDefs, gXWingCameraDefs, 0x168);
        zmemcpy(gXWingCameraDefs, gAtStCameraDefs, 0x168);
        pl->savedLookAround = gControllerBindings[0].asStruct.look_around;
        gControllerBindings[0].asStruct.look_around = 0;
        pl->savedSettingsBit80 = (gGameSettings.unlockAndSettingsFlags[0] & 0x80) >> 7;
        gGameSettings.unlockAndSettingsFlags[0] &= ~0x80;
        ps = &gPlayers[0].inner;
        ps->object = instantiateHobObjectByName("atst");
        pl->mesh = ps->object;
        ((struct AtStPlayerMesh *)ps->object)->lodDistances = gAtStLodDistances;
        ps->npcSlot = self->slot;
        self->mesh = (u32)ps->object;
        self->frame = ps->frame.f;
        gPlayers[0].npcSlot = self->slot;
        ps->playerIndex = 0;
        loadPlayerStartPosition(ps, NULL);
        playerAtStInit((s32)pl, 1);
        linkNpcIntoChain(gNpcCategoryHeads[1], self);
        linkNpcIntoChain(gNpcCategoryHeads[14], self);
        pl->scale = (1.0f / pl->mesh->object_entry->afloat) * 0.2f;
        path = allocateCraftShadow(0.18f, 0.18f, 10);
        path->fadeHeight = 1.0f;
        path->lightShift = 0;
        path->forwardOffset = -0.08f;
        path->alphaScale = 0.5f;
        ps->craftShadow = path;
        pl->head = findMeshInstanceNodeByName((struct UnkHmtOwner *)pl->mesh, "atst_hed", (pl->headPart = 0, (s32 *)&pl->headPart));
        pl->chin = findMeshInstanceNodeByName((struct UnkHmtOwner *)pl->mesh, "atst_chn", (pl->chinPart = 0, (s32 *)&pl->chinPart));
        pl->headYaw = 0.0f;
        pl->headPitch = 0.0f;
        pl->speed = 0.1f;
        pl->npcSlot = self->slot;
        pl->stepSoundB = 1;
        pl->health = 40;
        pl->recoilT = 1.0f;
        pl->recoil = 0.0f;
        pl->fireCooldown = 0.0f;
        pl->nextBarrel = 0;
        pl->headYawTarget = 0;
        pl->headPitchTarget = 0;
        pl->brakeTimer = 0;
        pl->blockedBack = 0;
        pl->blockedForward = 0;
        pl->stepSoundA = 0;
        pl->headDebrisSlot = 0xFFFF;
        pl->stepFinishing = 0;
        pl->unk9F = 0;
        pl->animIdx = 0;
        pl->rate = 0.5f / pl->scale;
        pl->anim[0] = load_model_animation("imp_stuff/atst_walk");
        pl->anim[1] = NULL;
        pl->anim[2] = NULL;
        pl->animSlot = flattenAnimTreeAndAllocateSlot((struct UnkAnimHandleNode *)pl->mesh->meshdef0[0].firstChild, (struct UnkAnimHeader *)pl->anim[pl->animIdx]);
        pl->chan = markModelAnimChannelEntryActive(pl->animSlot, 0);
        pl->phase = 0.0f;
        pl->dur = 1.0f / (pl->speed * pl->rate);
        setModelAnimSlotCycleDuration(pl->animSlot, pl->dur);
        seekAllModelAnimChannelsInSlotToTime(pl->animSlot, 0.0f);
        clearObjectFlagBit4((struct NpcContext *)self);
        self->flags |= 0xC0;
        *(AtStMtx *)pl = *(AtStMtx *)&ps->frame;
        break;
    case 12:
        loadPlayerStartPosition(ps, ps->frame.v.pos);
        playerAtStInit((s32)pl, 0x40);
        resetTargetingHudStates();
        break;
    case 2:
        zmemcpy(gXWingCameraDefs, pl->savedCameraDefs, 0x168);
        rs_free(pl->savedCameraDefs);
        gControllerBindings[0].asStruct.look_around = pl->savedLookAround;
        if (pl->savedSettingsBit80 != 0) {
            gGameSettings.unlockAndSettingsFlags[0] |= 0x80;
        }
        rs_free(ps->craftShadow);
        releaseMeshInstance((void *)ps->object);
        teardownHudInstancesAndUnbindNpcs();
        break;
    case 3: {
        f32 *dt = arg;

        gPolledControllerPads[0].button &= 0xF0FF;
        gGameSettings.unlockAndSettingsFlags[0] &= ~0x80;
        if (pl->health > 0) {
            updatePlayerAtStBehavior(pl, *dt);
        }
        *(AtStMtx *)&ps->frame = *(AtStMtx *)pl;
        {
            f32 d = *dt;
            // TODO(revisit): owner-approved dead-code trick (2026-12-03); replace it if the original source shape turns up.
            /* Dead clamp (gcc deletes it), needed to match: d crosses its block boundary, so it is loaded first
               into its own FPR and stored to 0x14 before the 1.0f store. */
            {
                f32 x = ps->flightParams[7];

                if (x < d) {
                    x = d;
                }
            }
            setAtStCameraFollow(d);
        }
        break;
    }
    case 5: {
        struct AtStUpdateArgs *args = arg;

        if (args->unk08 != NULL) {
            vec3ExtrapolateFirstOrder(args->unk08, 0, at, -0.1f);
            spawnCameraConeSparkBurst(at, 0.05f, 0.2f);
            spawnExplosionSprite((AtStVec3 *)at, 0.2f);
        }
        if (pl->health > 0) {
            pl->health -= args->damage;
            if (pl->health <= 0) {
                struct AtStHeavyMechTmpl tmpl;
                AtStVec3U pos;

                transformMeshPartIntoWorld(pl->mesh, pos.v);
                pos.v[1] -= 0.12f;
                spawnTerrainPointLight(&pl->pos.x);
                spawnDestructionEffectBurst(pos.v, 0xFFFF, 1.2f, 0.5f, 0.6f, 10.0f);
                spawnExplosionSprite(pos.v, 3.0f);
                sndAddEmitter(0, (struct SndFVector *)pl, (struct SndFVector *)pl->moveVel, 24.0f, 0.7f, 0, 0x21, 0x7D, 0x50);
                buildRandomCameraFacingOrientation(NULL, tmpl.velocity, 0.0f, 5, -15, 1);
                tmpl.velocity[0] *= -2.0f;
                tmpl.velocity[1] *= -2.0f;
                tmpl.velocity[2] *= -2.0f;
                tmpl.spinRate = 180.0f;
                tmpl.pivotOffsetY = -0.05f;
                tmpl.verticalAccel = 4.0f;
                tmpl.timer = -3.0f;
                tmpl.bounceFactor = 0.5f;
                tmpl.pivotOffsetX = 0.0f;
                tmpl.pivotOffsetZ = 0.0f;
                pl->headDebrisSlot = spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&tmpl, (struct UnkHeavyMechSource *)self, "atst_hed");
                gMissionEventRequests |= 2;
            }
        }
        if (args->projectileSlot != 0xFFFF) {
            destroyNpcSlotByIndex(args->projectileSlot);
        }
        break;
    }
    case 15:
        *(u16 *)arg = 0xFFFF;
        break;
    case 4: {
        struct AtStUpdateArgs *args = arg;
        f32 (*pos)[3];

        if (pl->health > 0) {
            Mat4x3 rot;
            Mat4x3 tmp;
            f32 (*m)[3];
            struct AtStPlayerMaterial *mat;

            applyModelAnimSlotToNodes(pl->animSlot);
            m = pl->head->mtx;
            buildRotationMatrixX(rot, -pl->headPitch);
            rotateMat34Y(rot, pl->headYaw);
            zmemcpy(tmp, m, 0x30);
            mat3x4Multiply(tmp, rot, m);
            mat = pl->chinPart;
            m = pl->chin->mtx;
            setMat34Identity(m);
            if (mat->flags & 1) {
                translateMat34(m, -mat->pivotX, -mat->pivotY, -mat->pivotZ);
            }
            if (mat->flags & 2) {
                applyScaleToMat3x4(m, mat->scaleX, mat->scaleY, mat->scaleZ);
            }
            if (mat->flags & 4) {
                rotateMat34ByQuat(m, mat->quat);
            }
            translateMat34(m, 0.0f, 0.0f, pl->recoil * 8.0f);
            if ((mat->flags & 9) == 9) {
                translateMat34(m, mat->offsetX + mat->pivotX, mat->offsetY + mat->pivotY, mat->offsetZ + mat->pivotZ);
            } else if ((mat->flags & 9) == 8) {
                translateMat34(m, mat->offsetX, mat->offsetY, mat->offsetZ);
            } else if (mat->flags & 1) {
                translateMat34(m, mat->pivotX, mat->pivotY, mat->pivotZ);
            }
        }
        pos = ps->frame.m;
        buildMat34FromFrame(ps->object->meshdef0[0].mtx, pos, 0.2f);
        buildMat34FromFrame((f32 (*)[3])gPlayerCraftMatrices, pos, 1.0f);
        releaseMeshInstanceId(ps->object);
        if (!(ps->stateFlags.flags & 0x100)) {
            if (gSceneViewSlots[ps->playerIndex].camera->viewMode != 3) {
                submitMeshInstanceIfVisible(((struct NpcRenderMsg *)args)->ctx, ps->object, pos[0], 1.0f);
                if (pl->headDebrisSlot != 0xFFFF) {
                    slotDispatcherIter(pl->headDebrisSlot, 0xE, arg);
                }
                if (!(ps->stateFlags.flags & 0x80)) {
                    updateCraftShadow(atStRenderPath(arg), *(void **)args, (struct BankingBasis *)pos, ps->craftShadow);
                }
            }
            updatePlayerHudFrame(0, (struct HudCam **)args, ps->frame.f);
        }
        break;
    }
    }
    return 1;
}

void initAtStObject(struct AtStOwner *owner) {
    struct AtStActor *actor = owner->actor;
    struct AtStTemplate *tmpl = actor->tmpl;
    s32 i;

    actor->recoilT = 1.0f;
    actor->recoil = 0;
    if (setNpcHealth(actor->obj, &tmpl->health, tmpl) > 0) {
        actor->state = 0;
        actor->unk7C = 0;
        i = gMissionDifficulty;
        actor->aimTurnRate = ((f32 *)(i + (s32 *)tmpl))[0x2F];
        initActorTargeting(actor->obj, (i + (f32 *)tmpl)[0x2D], (i + (f32 *)tmpl)[0x2E],
                              (i + (f32 *)tmpl)[0x30], (i + (f32 *)tmpl)[0x31]);
        initActorGun(actor->obj, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                tickAtStCannonFireEffect, 0, 10.0f, 15.0f, 0);
        setObjectDetailLevel(actor->obj, tmpl->detailLevel);
    } else {
        actor->state = 2;
    }
}

void updatePlayerAtStCameraFollow(s32 unused UNUSED, f32 dt) {
    // TODO(revisit): owner-approved dead-code trick (2026-12-03); replace it if the original source shape turns up.
    /* Dead clamp (gcc deletes it), needed to match: dt crosses the block (mtc1 a1 at entry instead of sw a1), and
       the double compare holds $f0-$f3 at allocation, which puts dt in $f4. */
    {
        f64 x = gPlayers[0].inner.flightParams[7];

        if (x < dt) {
            x = dt;
        }
    }
    setAtStCameraFollow(dt);
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_at_st", fake_func_800D2C98);

// Garbage word in the .rodata alignment padding after updatePlayerAtStCameraFollow's 1.0f.
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x8FBE0008\n"
        ".section .text\n");
#endif
