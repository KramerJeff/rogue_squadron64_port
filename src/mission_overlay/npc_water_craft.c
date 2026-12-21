// Water craft NPCs: the assault boat (dat item type 0x3E) and the waveskimmer (0x40). npcWaterCraftUpdate is the
// message handler and struct CraftActor its state. The craft bobs on the water and leaves a wake trail; each of its
// two turrets (gWaterCraftTurretDefs) aims at the target (aimWaterCraftTurrets), is posed with recoil
// (poseWaterCraftTurrets) and fires through the weapon callbacks fireAssaultBoatTwinGun / fireAssaultBoatSingleGun /
// fireWaveskimmerGuns. npcWaterCraftHandleDestruction is the explosion on death.
#include "common.h"
#include "factor5_list.h"

#include <stddef.h>
#include "main/npc_cues_emitters.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "main/streamed_voices_3d_audio.h"

#include "PR/ultratypes.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/random_numbers.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/explosion_effects.h"
#include "main/debris_npcs.h"
#include "main/random_effect_npcs.h"
#include "common_variables.h"
#include "game_settings.h"
#include "levels.h"
#include "main/main_heap.h"
#include "main/npc_slots.h"
#include "main/dat_file_loading.h"
#include "main/dat_npc_setup.h"
#include "main/craft_npc_spawning.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "mission_overlay/dat_event_triggers.h"
#include "mission_overlay/object_context_pool.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "main/object_collision.h"

#include "npc_common.h"

/* The level dat item a water craft is placed from (type 0x3E assault boat, 0x40 waveskimmer). */
struct CraftTmpl {
    u16 type;                           /* 0x00 */
    u8 pad02[0xE];
    f32 pos[3];                         /* 0x10 */
    f32 rot[3];                         /* 0x1C */
    f32 scale[3];                       /* 0x28 */
    u16 triggerZones[0x1C];             /* 0x34: to checkDatTriggerZoneCrossings */
    s32 health;                           /* 0x6C */
    struct ObjectiveCallArgs objective;  /* 0x70 */
    s32 despawnWhenFar;                          /* 0x88: destroy when out of range */
    s32 nameOffset;                     /* 0x8C */
    f32 pathSpeed;                      /* 0x90: initActorAsType1 speed */
    f32 pathOffsetDist;                 /* 0x94 */
    f32 pathOffsetAngle;                /* 0x98 */
    f32 pathStartTime;                  /* 0x9C */
    f32 pathHeightOffset;               /* 0xA0: setType1ActorHeightOffset */
    f32 bobAmplitude;                          /* 0xA4 */
    s32 detailLevel;                          /* 0xA8 */
    s32 wantsFourthSlot;                          /* 0xAC: take a slot3 */
    s32 targetMode;                     /* 0xB0: to updateActorTargetSelection */
    s32 targetAltMode;                  /* 0xB4 */
    u8 padB8[0xCC - 0xB8];              /* 0xB8: per-difficulty arrays */
    f32 gunBurstDuration;               /* 0xCC: to initActorGun */
    f32 gunBurstPause;
    f32 gunShotsPerBurst;
    f32 gunJitter;
};

struct CraftRow {
    f32 x, y, z;
};

typedef struct {
    f32 m[4][3];
} CraftMat;

/* Rows: position, forward, up, velocity. */
union CraftFrame {
    Mat4x3 m;
    CraftMat cm;
    struct BankingBasis basis;
    struct CraftRow row[4];
};

struct CraftBone {
    u8 pad0[offsetof(struct meshdef0, flags)];
    s32 flags;
    f32 pivot[3];
    f32 scale[3];
    f32 quat[4];
    f32 offset[3];
};

struct CraftActor {
    union CraftFrame frame;                /* 0x00 */
    struct MeshInstance *mesh;      /* 0x30 */
    struct CraftTmpl *tmpl;
    void *obj;
    void *topNodes[2];      /* 0x3C: turret yaw node matrices */
    void *barrelNodes[2];   /* 0x44: turret pitch node matrices */
    void *recoilNodes[2];   /* 0x4C */
    struct CraftBone *topBones[2];
    struct CraftBone *barrelBones[2];
    struct CraftBone *recoilBones[2];
    f32 radius;  /* 0x6C */
    f32 scale;   /* 0x70 */
    f32 turretYaw[2];   /* 0x74 */
    f32 turretPitch[2]; /* 0x7C */
    f32 bobPhase;                  /* 0x84 */
    f32 bobSpeed;                  /* 0x88 */
    struct CraftShadow *shadow;  /* 0x8C: see gWaterCraftShadowParams */
    u16 slot0;                  /* 0x90 */
    u16 slot1;                  /* 0x92 */
    u16 slot2;                  /* 0x94 */
    u16 slot3;                  /* 0x96 */
    s8 outOfRange;                   /* 0x98: frames out of range */
    u8 kind;                   /* 0x99: 0 assault boat, 1 waveskimmer */
    u8 state;                   /* 0x9A: 0 start, 1 alive, 2 destroyed */
    u8 unk9B;
    f32 turnSpeed; /* 0x9C: turret turn speed */
    f32 pathSpeed;                 /* 0xA0: tmpl->pathSpeed */
    f32 recoilTimer[2];  /* 0xA4: 0 when a gun fires, back up to 1 */
    f32 recoilOffset[2]; /* 0xAC */
    u8 audio[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 audioOn;                   /* 0xF8 */
    u8 engineVolume;            /* 0xF9: sndUpdateEmitter volume of audio */
    f32 trailTimer;                  /* 0xFC: wake trail spawn timer */
    struct GlowNode dat;         /* 0x100 */
}; // size = 0x138

struct CraftOwner {
    u8 pad0[4];
    struct CraftActor *actor;
};

extern s32 gMissionDifficulty;
extern char strAttachPointA[];

struct CraftCueDef {
    f32 shotScale[2][3];
    f32 range[2];
};

struct CraftAnchorDef {
    char *topNodeNames[2];
    char *barrelNodeNames[2];
    char *recoilNodeNames[2];
    f32 aimOffset[2][3];
    f32 baseAngle[2];
    f32 yawMax[2];
    f32 yawMin[2];
    f32 pitchMax[2];
    f32 pitchMin[2];
    f32 recoilDistance[2];
};

struct CraftShadowDef {
    f32 fadeHeight;
    f32 lightShift;
    f32 halfLength;
    f32 halfWidth;
    f32 forwardOffset;
    f32 alphaScale;
    u16 unk18;
    u16 shadowType;
};

typedef struct {
    Vec3f v;
} SplVec3;

f32 gWaterCraftLodDistances[3] = { 8.0f, 8.0f, 16.0f };
SplVec3 gWaterCraftForwardAxis = { { 0.0f, 0.0f, 1.0f } };
struct CraftShadowDef gWaterCraftShadowParams[2] = { { 0.0f }, { 0.0f } };
struct CraftCueDef gWaterCraftGunShotParams[2] = {
    { { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } }, { 10.0f, 10.0f } },
    { { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } }, { 10.0f, 10.0f } },
};
struct CraftAnchorDef gWaterCraftTurretDefs[2] = {
    {
        { NULL, "top_trn" },
        { "brrl_trn", "rohr_trn" },
        { NULL, NULL },
        { { 0.0f, 5.30429f, -8.10552f }, { 0.0f, 5.02924f, 8.63213f } },
        { 0.0f, 180.0f },
        { 0.0f, 135.0f },
        { 0.0f, -135.0f },
        { 45.0f, 60.0f },
        { 0.0f, 0.0f },
        { 0.5f, -1.0f },
    },
    {
        { NULL, NULL },
        { "gun_2", "gun_1" },
        { NULL, NULL },
        { { 6.77026f, 27.5899f, 14.8706f }, { -6.77026f, 27.5899f, 14.8706f } },
        { 0.0f, 0.0f },
        { 0.0f, 0.0f },
        { 0.0f, 0.0f },
        { 20.0f, 20.0f },
        { -70.0f, -70.0f },
        { 2.0f, 2.0f },
    },
};

s32 fireAssaultBoatTwinGun(struct CraftOwner *owner);
s32 fireAssaultBoatSingleGun(struct CraftOwner *owner);
s32 fireWaveskimmerGuns(struct CraftOwner *owner);

void initWaterCraftObject(struct CraftOwner *owner) {
    struct CraftActor *actor = owner->actor;
    struct CraftTmpl *tmpl = actor->tmpl;
    s32 difficulty;
    s32 j;

    actor->state = 0;
    for (j = 0; j < 2; j++) {
        actor->turretYaw[j] = 0;
        actor->turretPitch[j] = 0;
        actor->recoilTimer[j] = 1.0f;
        actor->recoilOffset[j] = 0;
    }
    actor->unk9B = 0;
    actor->pathSpeed = actor->tmpl->pathSpeed;
    setNpcHealth(actor->obj, &actor->tmpl->health, actor->tmpl);
    setObjectDetailLevel(actor->obj, actor->tmpl->detailLevel);
    difficulty = gMissionDifficulty;
    actor->turnSpeed = ((f32 *)(difficulty + (s32 *)actor->tmpl))[0xC0 / 4];
    initActorTargeting(actor->obj, (difficulty + (f32 *)actor->tmpl)[0xB8 / 4], (difficulty + (f32 *)actor->tmpl)[0xBC / 4],
                          (difficulty + (f32 *)actor->tmpl)[0xC4 / 4], ((f32 *)(difficulty + (s32 *)actor->tmpl))[0xC8 / 4]);
    switch (actor->kind) {
    case 0:
        initActorGun(actor->obj, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                fireAssaultBoatTwinGun, 0, gWaterCraftGunShotParams[actor->kind].range[0],
                                15.0f, 0);
        initActorGun(actor->obj, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                fireAssaultBoatSingleGun, 1, gWaterCraftGunShotParams[actor->kind].range[1],
                                15.0f, 0);
        break;
    case 1:
        initActorGun(actor->obj, tmpl->gunBurstDuration, tmpl->gunBurstPause, tmpl->gunShotsPerBurst, tmpl->gunJitter,
                                fireWaveskimmerGuns, 0, gWaterCraftGunShotParams[actor->kind].range[0],
                                15.0f, 0);
        break;
    }
}

s32 fireAssaultBoatTwinGun(struct CraftOwner *owner) {
    struct CraftActor *actor = owner->actor;
    Mat4x3 muzzle0;
    Mat4x3 muzzle1;
    Mat4x3 extra;
    f32 progress0;
    f32 progress1;
    f32 aimWeight;

    computeAttachPointTransform(actor->mesh, "b_c", 0, muzzle0[0], extra, 0);
    computeAttachPointTransform(actor->mesh, "b_c", 1, muzzle1[0], extra, 1);
    aimWeight = (gMissionDifficulty + (f32 *)actor->tmpl)[0xDC / 4];
    if (aimWeight != 0.0f) {
        resolveNpcAttachmentPos(actor->obj, muzzle0, gWaterCraftGunShotParams[actor->kind].range[0], aimWeight);
        resolveNpcAttachmentPos(actor->obj, muzzle1, gWaterCraftGunShotParams[actor->kind].range[0], aimWeight);
    }
    if (checkGunLineOfFire(actor->obj, muzzle0[0], 0, &progress0) == 1) {
        if (checkGunLineOfFire(actor->obj, muzzle1[0], 0, &progress1) == 1) {
            actor->recoilTimer[0] = 0.0f;
            triggerCueWithSlotEffect(actor->obj, 2, muzzle0[0], gWaterCraftGunShotParams[actor->kind].shotScale[0], 1,
                                     gWaterCraftGunShotParams[actor->kind].range[0], progress0);
            triggerCueWithSlotEffect(actor->obj, 2, muzzle1[0], gWaterCraftGunShotParams[actor->kind].shotScale[0], 0,
                                     gWaterCraftGunShotParams[actor->kind].range[0], progress1);
            sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 14.0f, 0.1f, 0, 0x1D, 0x78, 0x28);
        }
    }
    return 0;
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_water_craft", strAttachPointA);

s32 fireAssaultBoatSingleGun(struct CraftOwner *owner) {
    struct CraftActor *actor = owner->actor;
    Mat4x3 muzzle;
    f32 progress;
    f32 aimWeight;

    computeAttachPointTransform(actor->mesh, strAttachPointA, 0, muzzle[0], 0, 0);
    aimWeight = (gMissionDifficulty + (f32 *)actor->tmpl)[0xDC / 4];
    if (aimWeight != 0.0f) {
        resolveNpcAttachmentPos(actor->obj, muzzle, gWaterCraftGunShotParams[actor->kind].range[1], aimWeight);
    }
    if (checkGunLineOfFire(actor->obj, muzzle[0], 1, &progress) == 1) {
        actor->recoilTimer[1] = 0.0f;
        triggerCueWithSlotEffect(actor->obj, 2, muzzle[0], gWaterCraftGunShotParams[actor->kind].shotScale[1], 1,
                                 gWaterCraftGunShotParams[actor->kind].range[1], progress);
        sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 14.0f, 0.1f, 0, 0x1D, 0x78, 0x28);
    }
    return 0;
}

s32 fireWaveskimmerGuns(struct CraftOwner *owner) {
    struct CraftActor *actor = owner->actor;
    Mat4x3 muzzle0;
    Mat4x3 muzzle1;
    f32 progress0;
    f32 progress1;
    f32 aimWeight;

    computeAttachPointTransform(actor->mesh, strAttachPointA, 0, muzzle0[0], 0, 0);
    computeAttachPointTransform(actor->mesh, "b", 0, muzzle1[0], 0, 0);
    aimWeight = (gMissionDifficulty + (f32 *)actor->tmpl)[0xDC / 4];
    if (aimWeight != 0.0f) {
        resolveNpcAttachmentPos(actor->obj, muzzle0, gWaterCraftGunShotParams[actor->kind].range[0], aimWeight);
        resolveNpcAttachmentPos(actor->obj, muzzle1, gWaterCraftGunShotParams[actor->kind].range[1], aimWeight);
    }
    if (checkGunLineOfFire(actor->obj, muzzle0[0], 0, &progress0) == 1) {
        if (checkGunLineOfFire(actor->obj, muzzle1[0], 0, &progress1) == 1) {
            actor->recoilTimer[0] = 0.0f;
            actor->recoilTimer[1] = 0.0f;
            triggerCueWithSlotEffect(actor->obj, 2, muzzle0[0], gWaterCraftGunShotParams[actor->kind].shotScale[0], 1,
                                     gWaterCraftGunShotParams[actor->kind].range[0], progress0);
            triggerCueWithSlotEffect(actor->obj, 2, muzzle1[0], gWaterCraftGunShotParams[actor->kind].shotScale[1], 0,
                                     gWaterCraftGunShotParams[actor->kind].range[1], progress1);
            sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 14.0f, 0.1f, 0, 0x1D, 0x6E, 0x28);
        }
    }
    return 0;
}


void fireWaterCraftTurretsWhenAimed(struct CraftActor *actor, f32 dt) {
    s32 i;
    CraftMat savedFrame;
    CraftMat turretMtx;
    u8 hasLos;

    for (i = 0; i < 2; i++) {
        if (isPendingChildNpcActive(actor->obj) != 1) {
            continue;
        }
        savedFrame = *(CraftMat *)actor;
        buildRotationMatrixX(turretMtx.m, actor->turretPitch[i] + gWaterCraftTurretDefs[actor->kind].baseAngle[i]);
        rotateMat34Y(turretMtx.m, actor->turretYaw[i]);
        transformVec3ByMat34(turretMtx.m, savedFrame.m[1], ((CraftMat *)actor)->m[1]);
        transformVec3ByMat34(turretMtx.m, savedFrame.m[2], ((CraftMat *)actor)->m[2]);
        switch (actor->kind) {
        case 0:
        case 1:
            hasLos = validateActorTargetLOS(actor->obj);
            break;
        default:
            *(CraftMat *)actor = savedFrame;
            continue;
        }
        if (hasLos == 1) {
            switch (i) {
            case 0:
                tickActorGun(actor->obj, dt, 0, 0);
                break;
            case 1:
                tickActorGun(actor->obj, dt, 0, 1);
                break;
            }
        }
        *(CraftMat *)actor = savedFrame;
    }
}


#define SPL_POS(a) (*(SplVec3 *)((u8 *)(a) + 0xC))
#define SPL_DEF (gWaterCraftTurretDefs[actor->kind])

static inline f32 craftSignedYaw(SplVec3 *v) {
    SplVec3 cross;
    SplVec3 ref;
    SplVec3 cur;
    f32 angle;

    angle = acosfApprox(vec3Dot(gWaterCraftForwardAxis.v, v->v) /
                                 (vec3Length(gWaterCraftForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    ref = gWaterCraftForwardAxis;
    ref.v[1] = 0.0f;
    cur = *v;
    cur.v[1] = 0.0f;
    vec3Cross(cross.v, ref.v, cur.v);
    if (0.0f <= cross.v[1]) {
        return angle;
    }
    return -angle;
}

static inline f32 craftSignedPitch(SplVec3 *v) {
    f32 angle;

    angle = acosfApprox(vec3Dot(gWaterCraftForwardAxis.v, v->v) /
                                 (vec3Length(gWaterCraftForwardAxis.v) * vec3Length(v->v))) *
            57.29578f;
    if (v->v[1] <= 0.0f) {
        return angle;
    }
    return -angle;
}

void aimWaterCraftTurrets(struct CraftActor *actor, f32 dt) {
    CraftMat m;
    CraftMat invFrame;
    SplVec3 dir;
    SplVec3 local;
    SplVec3 toTarget;
    u8 meshBuf[0x30];
    s32 i;
    u8 hasTarget;
    f32 angle;
    f32 maxStep;
    f32 pitch;

    for (i = 0; i < 2; i++) {
        buildMat34FromFrame(m.m, actor->frame.m, 1.0f);
        mat3x3InverseInto(invFrame.m, m.m);
        if (actor->kind != 0) {
            hasTarget = 0;
            if (isPendingChildNpcActive(actor->obj) == 1) {
                hasTarget = computeActorAnchorDeltaAfterLOS(actor->obj) == 1;
            }
        } else {
            switch (i) {
            case 0:
                hasTarget = 0;
                if (isPendingChildNpcActive(actor->obj) == 1) {
                    hasTarget = computeActorAnchorDeltaAfterLOS(actor->obj) == 1;
                }
                break;
            case 1:
                hasTarget = 0;
                dir = SPL_POS(actor);
                SPL_POS(actor).v[0] = -SPL_POS(actor).v[0];
                SPL_POS(actor).v[1] = -SPL_POS(actor).v[1];
                SPL_POS(actor).v[2] = -SPL_POS(actor).v[2];
                if (isPendingChildNpcActive(actor->obj) == i) {
                    hasTarget = computeActorAnchorDeltaAfterLOS(actor->obj) == 1;
                }
                SPL_POS(actor) = dir;
                break;
            default:
                continue;
            }
        }
        if (hasTarget == 1) {
            SplVec3 axis;
            f32 quat[4];

            predictTargetLeadPosition(actor->frame.m[0], (f32 (*)[3])getObjectMeshTransformOrLocal(actor->obj, meshBuf),
                                                         gWaterCraftGunShotParams[actor->kind].range[i], toTarget.v);
            transformVec3ByMat34(invFrame.m, toTarget.v, local.v);
            local.v[0] += SPL_DEF.aimOffset[i][0] * actor->scale;
            local.v[1] += SPL_DEF.aimOffset[i][1] * actor->scale;
            local.v[2] += SPL_DEF.aimOffset[i][2] * actor->scale;
            vec3NormalizeInto(dir.v, local.v);
            buildRotationMatrixX(m.m, actor->turretPitch[i] + SPL_DEF.baseAngle[i]);
            rotateMat34Y(m.m, actor->turretYaw[i]);
            transformVec3ByMat34(m.m, gWaterCraftForwardAxis.v, local.v);
            angle = acosfApprox(vec3Dot(local.v, dir.v)) * 57.29578f;
            if (angle > 0.001f) {
                maxStep = actor->turnSpeed * (dt * 30.0f);
                if (maxStep < angle) {
                    angle = maxStep;
                }
                vec3Cross(axis.v, local.v, dir.v);
                normalize_vector(axis.v);
                quatFromAxisAngle(quat, axis.v, angle);
                rotateVec3ByQuat(quat, local.v, dir.v);
                axis.v[1] = 0.0f;
                axis.v[0] = dir.v[0];
                axis.v[2] = dir.v[2];
                angle = craftSignedYaw(&axis);
                buildRotationMatrixY(m.m, -angle + SPL_DEF.baseAngle[i]);
                transformVec3ByMat34(m.m, dir.v, axis.v);
                axis.v[0] = 0.0f;
                actor->turretYaw[i] = angle + SPL_DEF.baseAngle[i];
                pitch = craftSignedPitch(&axis);
                actor->turretPitch[i] = pitch + SPL_DEF.baseAngle[i];
                if (SPL_DEF.baseAngle[i] == 0.0f) {
                    if (actor->turretYaw[i] > SPL_DEF.yawMax[i]) {
                        actor->turretYaw[i] = SPL_DEF.yawMax[i];
                    } else if (actor->turretYaw[i] < SPL_DEF.yawMin[i]) {
                        actor->turretYaw[i] = SPL_DEF.yawMin[i];
                    }
                    if (SPL_DEF.pitchMax[i] < actor->turretPitch[i]) {
                        actor->turretPitch[i] = SPL_DEF.pitchMax[i];
                    } else if (actor->turretPitch[i] < SPL_DEF.pitchMin[i]) {
                        actor->turretPitch[i] = SPL_DEF.pitchMin[i];
                    }
                } else {
                    if (actor->turretYaw[i] > 180.0f) {
                        if (SPL_DEF.yawMax[i] < 360.0f - actor->turretYaw[i]) {
                            actor->turretYaw[i] = 360.0f - SPL_DEF.yawMax[i];
                        }
                    } else if (SPL_DEF.yawMax[i] < actor->turretYaw[i]) {
                        actor->turretYaw[i] = SPL_DEF.yawMax[i];
                    }
                    if (actor->turretPitch[i] > 180.0f) {
                        if (SPL_DEF.pitchMax[i] < 360.0f - actor->turretPitch[i]) {
                            actor->turretPitch[i] = 360.0f - SPL_DEF.pitchMax[i];
                        }
                    } else if (-actor->turretPitch[i] < SPL_DEF.pitchMin[i]) {
                        actor->turretPitch[i] = -SPL_DEF.pitchMin[i];
                    }
                }
            }
        } else {
            CraftMat m2;
            SplVec3 rotated;
            SplVec3 restDir;
            SplVec3 flat;
            f32 quat2[4];

            buildRotationMatrixX(m2.m, actor->turretPitch[i]);
            rotateMat34Y(m2.m, actor->turretYaw[i]);
            transformVec3ByMat34(m2.m, gWaterCraftForwardAxis.v, restDir.v);
            angle = acosfApprox(vec3Dot(gWaterCraftForwardAxis.v, restDir.v)) * 57.29578f;
            if (angle > 0.001f) {
                maxStep = actor->turnSpeed * (dt * 30.0f);
                if (maxStep < angle) {
                    angle = maxStep;
                }
                vec3Cross(flat.v, restDir.v, gWaterCraftForwardAxis.v);
                normalize_vector(flat.v);
                quatFromAxisAngle(quat2, flat.v, angle);
                rotateVec3ByQuat(quat2, restDir.v, rotated.v);
                flat.v[1] = 0.0f;
                flat.v[0] = rotated.v[0];
                flat.v[2] = rotated.v[2];
                angle = craftSignedYaw(&flat);
                buildRotationMatrixY(m2.m, -angle);
                transformVec3ByMat34(m2.m, rotated.v, flat.v);
                flat.v[0] = 0.0f;
                actor->turretYaw[i] = angle;
                actor->turretPitch[i] = craftSignedPitch(&flat);
            }
        }
    }
}

#undef SPL_POS
#undef SPL_DEF


static inline void craftBoneBegin(CraftMat *m, struct CraftBone *bone) {
    setMat34Identity(m->m);
    if (bone->flags & 1) {
        translateMat34(m->m, -bone->pivot[0], -bone->pivot[1], -bone->pivot[2]);
    }
    if (bone->flags & 2) {
        applyScaleToMat3x4(m->m, bone->scale[0], bone->scale[1], bone->scale[2]);
    }
    if (bone->flags & 4) {
        rotateMat34ByQuat(m->m, bone->quat);
    }
}

static inline void craftBoneEnd(CraftMat *m, struct CraftBone *bone) {
    if ((bone->flags & 9) == 9) {
        translateMat34(m->m, bone->offset[0] + bone->pivot[0], bone->offset[1] + bone->pivot[1],
                      bone->offset[2] + bone->pivot[2]);
    } else if ((bone->flags & 9) == 8) {
        translateMat34(m->m, bone->offset[0], bone->offset[1], bone->offset[2]);
    } else if (bone->flags & 1) {
        translateMat34(m->m, bone->pivot[0], bone->pivot[1], bone->pivot[2]);
    }
}

/* dt is unused, but npcWaterCraftUpdate passes it (mfc1 a1). */
void poseWaterCraftTurrets(struct CraftActor *actor, f32 dt UNUSED) {
    CraftMat *m;
    struct CraftBone *bone;
    s32 i;

    buildMat34FromFrame(actor->mesh->meshdef0[0].mtx, actor->frame.m, actor->scale);
    if (getNpcCurrentHealth(actor->obj) > 0) {
        for (i = 0; i < 2; i++) {
            if (actor->topNodes[i] != NULL) {
                m = (CraftMat *)((struct meshdef0_inner *)actor->topNodes[i])->mtx;
                bone = actor->topBones[i];
                craftBoneBegin(m, bone);
                rotateMat34Y(m->m, actor->turretYaw[i]);
                craftBoneEnd(m, bone);
            }
            if (actor->barrelNodes[i] != NULL) {
                m = (CraftMat *)((struct meshdef0_inner *)actor->barrelNodes[i])->mtx;
                bone = actor->barrelBones[i];
                craftBoneBegin(m, bone);
                if (actor->recoilNodes[i] == NULL) {
                    translateMat34(m->m, 0.0f, 0.0f, -actor->recoilOffset[i] * gWaterCraftTurretDefs[actor->kind].recoilDistance[i]);
                }
                rotateMat34X(m->m, actor->turretPitch[i]);
                craftBoneEnd(m, bone);
            }
            if (actor->recoilNodes[i] != NULL) {
                m = (CraftMat *)((struct meshdef0_inner *)actor->recoilNodes[i])->mtx;
                bone = actor->recoilBones[i];
                craftBoneBegin(m, bone);
                translateMat34(m->m, 0.0f, 0.0f, -actor->recoilOffset[i] * gWaterCraftTurretDefs[actor->kind].recoilDistance[i]);
                craftBoneEnd(m, bone);
            }
        }
    }
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_water_craft", gWaterCraftExplosionColor);

typedef struct {
    f32 x, y, z;
} CraftVec3;

typedef struct {
    u8 c[4];
} CraftColor;

extern CraftColor gWaterCraftExplosionColor;

#include "fp_asm_helpers.h"

void npcWaterCraftHandleDestruction(struct CraftActor *actor) {
    CraftVec3 debrisPos;
    CraftVec3 debrisVel;
    CraftVec3 pos;
    CraftColor color = gWaterCraftExplosionColor;
    f32 effectScale;
    f32 a;
    f32 b;
    f32 c;
    f32 spread;
    s32 debrisCount;
    s32 i;

    switch (actor->kind) {
    case 0:
        transformMeshPartIntoWorld(actor->mesh, (f32 *)&pos);
        effectScale = actor->scale * 13.333f;
        spawnExplosionSprite(&pos, actor->radius * 2.5f);
        spawnTerrainPointLight(actor->frame.m[0]);
        switch (actor->kind) {
        case 0:
            sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 24.0f, 0.5f, 0, 0x21, 0x7D, 0x50);
            break;
        case 1:
            sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 24.0f, 0.7f, 0, 0x21, 0x7D, 0x50);
            break;
        }
        debrisCount = (s16)((s16)rand() % 3) + 4;
        for (i = 0; i < debrisCount; i++) {
            randomDirectionInCone(&debrisPos.x, &debrisVel.x, actor->radius * 0.5f, 0x3C, 0, 0);
            debrisPos.x += pos.x;
            debrisPos.y += pos.y;
            debrisPos.z += pos.z;
            scaleVec3ByRandomRange(&debrisVel.x, 2.0f, 3.0f);
            spread = ((rand() & 0x7F) - 64.0f) / 12.8f;
            a = fabsfAsm(spread);
            a += 12.0f;
            spread = ((rand() & 0x7F) - 64.0f) * 0.015625f;
            b = fabsfAsm(spread);
            b += 1.0f;
            spread = ((rand() & 0x7F) - 64.0f) / 320.0f;
            c = fabsfAsm(spread);
            c += 0.2f;
            spawnDebris1Npc(&debrisPos, &debrisVel, a, b, c);
        }
        spawnWaterSprayDebrisAndBurst(actor->frame.m[0], effectScale * 1.5f, effectScale * 2.5f, effectScale * 3.0f, effectScale * 6.0f, 1.0f);
        break;
    case 1:
        transformMeshPartIntoWorld(actor->mesh, (f32 *)&pos);
        effectScale = actor->scale * 40.0f;
        spawnExplosionSprite(&pos, actor->radius * 2.5f);
        spawnTerrainPointLight(actor->frame.m[0]);
        switch (actor->kind) {
        case 0:
            sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 24.0f, 0.5f, 0, 0x21, 0x7D, 0x50);
            break;
        case 1:
            sndAddEmitter(0, (struct SndFVector *)actor, (struct SndFVector *)actor->frame.m[3], 24.0f, 0.7f, 0, 0x21, 0x7D, 0x50);
            break;
        }
        spawnOrientedNpc(0x8002, &pos, NULL, NULL, effectScale * 0.75f, effectScale * 1.2f, 1.0f, 0.6f);
        spawnOrientedNpc(0x8001, &pos, NULL, &color, effectScale * 0.5f, effectScale * 0.7f, 1.0f, 0.4f);
        debrisCount = (s16)((s16)rand() % 5) + 10;
        for (i = 0; i < debrisCount; i++) {
            randomDirectionInCone(&debrisPos.x, &debrisVel.x, actor->radius * 0.5f, 0x3C, 0, 0);
            debrisPos.x += pos.x;
            debrisPos.y += pos.y;
            debrisPos.z += pos.z;
            scaleVec3ByRandomRange(&debrisVel.x, 2.0f, 3.0f);
            spread = ((rand() & 0x7F) - 64.0f) / 12.8f;
            a = fabsfAsm(spread);
            a += 12.0f;
            spread = ((rand() & 0x7F) - 64.0f) * 0.03125f;
            b = fabsfAsm(spread);
            b += 2.5f;
            spread = ((rand() & 0x7F) - 64.0f) / 320.0f;
            c = fabsfAsm(spread);
            c += 0.2f;
            spawnDebris1Npc(&debrisPos, &debrisVel, a, b, c);
        }
        spawnWaterSprayDebrisAndBurst(actor->frame.m[0], effectScale * 4.0f, effectScale * 6.0f, effectScale * 5.0f, effectScale * 10.0f, 2.0f);
        break;
    }
}

/* Message 4 (draw). */
struct CraftDrawMsg {
    struct UnkRenderCtx *render;  /* 0x00 */
    s32 unk04;
    struct CraftNode **nodes;     /* 0x08 */
};

/* Message 5 (hit). */
struct CraftHitMsg {
    u16 projectileSlot;           /* 0x00 */
    u16 shooter;                  /* 0x02 */
    u16 hitKind;                  /* 0x04 */
    u16 damage;                   /* 0x06 */
};

/* Message 9: the layout after the first word depends on the sub-kind at 0x18. */
struct CraftSetMsg {
    union {
        s32 asInt;
        f32 asFloat;
    } value;                       /* 0x00: waitTime (sub-kind 1) or detail level (8) */
    union {
        s32 asInt;
        f32 asFloat;
    } arg1;                        /* 0x04: waitCountMin (1) or ramp speed (2) */
    union {
        struct {
            u8 waitCountIdx;
            u8 waitBooleanIdx;
            u8 waitBooleanValue;
        } b;
        f32 asFloat;
    } arg2;                        /* 0x08: setType1ActorParams bytes (1) or ramp min speed (2) */
    f32 rampTime;                    /* 0x0C */
    u8 rampRelative;                     /* 0x10 */
    u8 pad11[7];
    u8 subKind;                   /* 0x18 */
};

void setFrameFromEulerAngles(Mat4x3, f32, f32, f32);
f32 sinf(f32);

/* Bobs the craft up and down on the water. An inline: its locals form one stack chunk that the wake
   matrices reuse afterwards. */
static inline void waterCraftBob(struct CraftActor *ctx, f32 dt) {
    CraftMat frameMtx;
    f32 bobOffset[3];
    f32 worldOffset[3];

    ctx->bobPhase += dt * ctx->bobSpeed;
    if (ctx->bobPhase > 1.0f) {
        ctx->bobPhase -= 2.0f;
    }
    buildMat34FromFrame(frameMtx.m, ctx->frame.m, 1.0f);
    frameMtx.m[3][2] = 0.0f;
    frameMtx.m[3][1] = 0.0f;
    frameMtx.m[3][0] = 0.0f;
    bobOffset[2] = 0.0f;
    bobOffset[0] = 0.0f;
    bobOffset[1] = sinf(ctx->bobPhase * 3.1415927f) * ctx->tmpl->bobAmplitude * 0.25f;
    transformVec3ByMat34(frameMtx.m, bobOffset, worldOffset);
    ctx->frame.m[0][0] += worldOffset[0];
    ctx->frame.m[0][1] += worldOffset[1];
    ctx->frame.m[0][2] += worldOffset[2];
}

s32 npcWaterCraftUpdate(struct NpcContext *self, u16 msg, void *data) {
    struct CraftActor *ctx;
    struct CraftTmpl *tmpl;
    char *meshName;
    struct MeshInstance *mesh;
    char *name;
    f32 invSize;
    f32 dt;
    f32 recoilStep;
    s32 i;
    s32 j;
    f32 trailOffset[3];

    ctx = self->ctx;
    switch (msg) {
    case 1:
        tmpl = data;
        meshName = NULL;
        ctx = rs_malloc(sizeof(*ctx), 0);
        self->ctx = ctx;
        ctx->tmpl = tmpl;
        switch (tmpl->type) {
        case 0x3E:
            ctx->kind = 0;
            meshName = "assault_boat";
            break;
        case 0x40:
            ctx->kind = 1;
            meshName = "waveskimmer";
            break;
        }
        ctx->mesh = instantiateHobObjectByName(meshName);
        /* Read back through a variable that is also used in message 4: CSE then keeps it as the mesh register
           (v1) and the store goes straight from v0. */
        mesh = ctx->mesh;
        if (mesh->object_entry->offs.lod_scan[2] == NULL) {
            mesh->lodDistances = &gWaterCraftLodDistances[0];
        } else {
            mesh->lodDistances = &gWaterCraftLodDistances[1];
        }
        ctx->frame.m[0][0] = tmpl->pos[0];
        ctx->frame.m[0][1] = tmpl->pos[1];
        ctx->frame.m[0][2] = tmpl->pos[2];
        setFrameFromEulerAngles(ctx->frame.m, tmpl->rot[0], tmpl->rot[1], tmpl->rot[2]);
        ctx->frame.m[3][0] = ctx->frame.m[3][1] = ctx->frame.m[3][2] = 0.0f;
        invSize = 1.0f / ctx->mesh->object_entry->afloat;
        ctx->scale = invSize * tmpl->scale[0];
        buildScaleMat34(ctx->mesh->meshdef0[0].mtx, invSize * tmpl->scale[0], invSize * tmpl->scale[1], invSize * tmpl->scale[2]);
        rotateMat34X(ctx->mesh->meshdef0[0].mtx, tmpl->rot[0]);
        rotateMat34Y(ctx->mesh->meshdef0[0].mtx, tmpl->rot[1]);
        rotateMat34Z(ctx->mesh->meshdef0[0].mtx, tmpl->rot[2]);
        translateMat34(ctx->mesh->meshdef0[0].mtx, ctx->frame.m[0][0], ctx->frame.m[0][1], ctx->frame.m[0][2]);
        ctx->radius = ctx->mesh->object_entry->afloat_list[2] * ctx->scale;
        self->frame = ctx;
        self->mesh = (u32)ctx->mesh;
        ctx->outOfRange = 0;
        ctx->bobPhase = ((f32)(rand() & 0x7F) - 64.0f) / 64.064064f;
        ctx->trailTimer = 0.0f;
        ctx->bobSpeed = 1.0f;
        for (i = 0; i < 2; i++) {
            if (gWaterCraftTurretDefs[ctx->kind].topNodeNames[i] != NULL) {
                ctx->topNodes[i] = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, gWaterCraftTurretDefs[ctx->kind].topNodeNames[i],
                                                        (ctx->topBones[i] = 0, (s32 *)&ctx->topBones[i]));
            } else {
                ctx->topNodes[i] = NULL;
            }
            if (gWaterCraftTurretDefs[ctx->kind].barrelNodeNames[i] != NULL) {
                ctx->barrelNodes[i] = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, gWaterCraftTurretDefs[ctx->kind].barrelNodeNames[i],
                                                        (ctx->barrelBones[i] = 0, (s32 *)&ctx->barrelBones[i]));
            } else {
                ctx->barrelNodes[i] = NULL;
            }
            if (gWaterCraftTurretDefs[ctx->kind].recoilNodeNames[i] != NULL) {
                ctx->recoilNodes[i] = findMeshInstanceNodeByName((struct UnkHmtOwner *)ctx->mesh, gWaterCraftTurretDefs[ctx->kind].recoilNodeNames[i],
                                                        (ctx->recoilBones[i] = 0, (s32 *)&ctx->recoilBones[i]));
            } else {
                ctx->recoilNodes[i] = NULL;
            }
        }
        ctx->slot0 = linkNpcIntoChain(gNpcCategoryHeads[14], self);
        ctx->slot1 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0x17 : 0x16], self);
        ctx->slot2 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 7 : 9], self);
        if (tmpl->wantsFourthSlot != 0) {
            ctx->slot3 = linkNpcIntoChain(gNpcCategoryHeads[tmpl->detailLevel == 1 ? 0xD : 0xC], self);
        } else {
            ctx->slot3 = 0xFFFF;
        }
        createAndInitObject((struct ActorObject **)&ctx->obj, 0, self, (void *)initWaterCraftObject, NULL);
        ctx->audioOn = 0;
        /* Integer add: a char * add puts the operands of the addu the other way round. */
        name = (char *)(tmpl->nameOffset + (s32)tmpl);
        if (*name != '-') {
            initActorAsType1(ctx->obj, getLevelDatItemByName(name), ctx->pathSpeed, ctx->tmpl->pathStartTime, ctx->tmpl->pathOffsetDist,
                             ctx->tmpl->pathOffsetAngle, 0.0f);
            updateActorFlags(ctx->obj, 0x14, 0);
            setType1ActorHeightOffset(ctx->obj, ctx->tmpl->pathHeightOffset);
            switch (ctx->kind) {
            case 0:
                ctx->audioOn = 1;
                ctx->engineVolume = 0x78;
                sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 8.0f, 0.6f, 0xF, 0x4C, 1, 0x78, 0);
                break;
            case 1:
                ctx->audioOn = 1;
                ctx->engineVolume = 0x78;
                sndAddEmitterEx((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], 8.0f, 0.6f, 0xF, 0x4C, 1, 0x78, 0);
                break;
            }
        }
        if (gWaterCraftShadowParams[ctx->kind].fadeHeight != 0.0f) {
            ctx->shadow = allocateCraftShadow(gWaterCraftShadowParams[ctx->kind].halfWidth * ctx->scale,
                                                        gWaterCraftShadowParams[ctx->kind].halfLength * ctx->scale,
                                                        gWaterCraftShadowParams[ctx->kind].shadowType);
            ctx->shadow->fadeHeight = gWaterCraftShadowParams[ctx->kind].fadeHeight;
            ctx->shadow->forwardOffset = gWaterCraftShadowParams[ctx->kind].forwardOffset * ctx->scale;
            ctx->shadow->lightShift = gWaterCraftShadowParams[ctx->kind].lightShift;
            ctx->shadow->alphaScale = gWaterCraftShadowParams[ctx->kind].alphaScale;
        } else {
            ctx->shadow = NULL;
        }
        createMeshGlows(&ctx->dat, (void *)ctx->mesh);
        return 1;
    case 2:
        if (ctx->audioOn == 1) {
            ctx->audioOn = 0;
            sndRemoveEmitter((void *)ctx->audio);
        }
        if (ctx->shadow != NULL) {
            rs_free(ctx->shadow);
        }
        initActorRenderDescriptorIfUninit(ctx->obj, getNpcCurrentHealth(ctx->obj) < 1, (void *)ctx->tmpl, 0,
                                          &ctx->tmpl->objective);
        clearPendingAndDestroyChildNpc(&ctx->obj);
        releaseMeshGlows(&ctx->dat, ctx->mesh);
        releaseMeshInstance(ctx->mesh);
        return 1;
    case 3:
        dt = *(f32 *)data;
        recoilStep = dt * 4.0f;
        for (j = 0; j < 2; j++) {
            if (ctx->recoilTimer[j] < 1.0f) {
                ctx->recoilTimer[j] += recoilStep;
                if (ctx->recoilTimer[j] > 1.0f) {
                    ctx->recoilTimer[j] = 1.0f;
                    ctx->recoilOffset[j] = 0.0f;
                } else if (ctx->recoilTimer[j] < 0.2f) {
                    ctx->recoilOffset[j] = ctx->recoilTimer[j] * 5.0f;
                } else {
                    ctx->recoilOffset[j] = 1.0f - (ctx->recoilTimer[j] - 0.2f) * 1.25f;
                }
            }
        }
        switch (ctx->state) {
        case 0:
            ctx->state = 1;
        case 1:
            checkDatTriggerZoneCrossings((void *)ctx, dt, ctx->tmpl->triggerZones);
            dispatchEffectByActorType(ctx->obj, dt);
            waterCraftBob(ctx, dt);
            poseWaterCraftTurrets(ctx, dt);
            switch (ctx->kind) {
            case 0:
                updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, ctx->tmpl->targetAltMode, dt);
                aimWaterCraftTurrets(ctx, dt);
                fireWaterCraftTurretsWhenAimed(ctx, dt);
                ctx->trailTimer -= dt;
                if (ctx->trailTimer <= 0.0f) {
                    if (gCurrentLevel == 3 && gGameSettings.expansionPakPresent == 0) {
                        ctx->trailTimer = 0.2f;
                    } else {
                        ctx->trailTimer = 0.1f;
                    }
                    trailOffset[0] = 0.0f;
                    trailOffset[1] = 0.0f;
                    trailOffset[2] = ctx->scale / 0.05f * -0.7f;
                    spawnSpeedGatedTrailEffect(self->slot, (struct UnkTrailSource *)ctx, ctx->scale / 0.05f * 0.5f, 8.0f, 50.0f, 1.0f, 0.6f,
                                               trailOffset, ctx->scale / 0.05f * 0.8f);
                }
                break;
            case 1:
                updateActorTargetSelection(ctx->obj, ctx->tmpl->targetMode, ctx->tmpl->targetAltMode, dt);
                aimWaterCraftTurrets(ctx, dt);
                fireWaterCraftTurretsWhenAimed(ctx, dt);
                ctx->trailTimer -= dt;
                if (ctx->trailTimer <= 0.0f) {
                    union CraftFrame m;
                    union CraftFrame m1;
                    Mat4x3 extra;

                    ctx->trailTimer = 0.1f;
                    computeAttachPointTransform(ctx->mesh, "wk1", 0, m.m[0], extra, 0);
                    computeAttachPointTransform(ctx->mesh, "wk1", 1, m1.m[0], extra, 1);
                    m.row[3] = ctx->frame.row[3];
                    m1.row[3] = ctx->frame.row[3];
                    m.m[0][1] -= 0.1f;
                    m1.m[0][1] -= 0.1f;
                    trailOffset[0] = ctx->scale / 0.0375f * -1.52f;
                    trailOffset[1] = -0.1f;
                    trailOffset[2] = ctx->scale / 0.0375f * -0.8f;
                    spawnSpeedGatedTrailEffect(self->slot, (struct UnkTrailSource *)&m, ctx->scale / 0.0375f * 0.35f, 12.0f, 50.0f, 1.0f, 0.6f,
                                               trailOffset, ctx->scale / 0.0375f * 0.8f);
                    trailOffset[0] = ctx->scale / 0.0375f * 1.52f;
                    trailOffset[1] = -0.1f;
                    trailOffset[2] = ctx->scale / 0.0375f * -0.8f;
                    spawnSpeedGatedTrailEffect(self->slot, (struct UnkTrailSource *)&m1, ctx->scale / 0.0375f * 0.35f, 12.0f, 50.0f, 1.0f, 0.6f,
                                               trailOffset, ctx->scale / 0.0375f * 0.8f);
                }
                break;
            }
            break;
        case 2:
            npcWaterCraftHandleDestruction(ctx);
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (ctx->tmpl->despawnWhenFar == 0 || isNpcWithinActiveReferenceRange(ctx->frame.m[0]) != 0) {
            ctx->outOfRange = 0;
        } else if (++ctx->outOfRange >= 0x15) {
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        destroyObjectOwnedNpcSlot(ctx->obj);
        if (ctx->dat.glowType != 0xFF) {
            advanceMeshGlowBlink(&ctx->dat, ctx->mesh, *(f32 *)data);
        }
        return 1;
    case 4:
        {
            struct CraftDrawMsg *draw = data;

            if (ctx->audioOn != 0) {
                sndUpdateEmitter((void *)ctx->audio, (void *)ctx, (void *)ctx->frame.m[3], ctx->engineVolume);
            }
            mesh = ctx->mesh; /* see message 1 */
            if (submitMeshInstanceIfVisible(*(struct UnkRenderCtx **)data, mesh, ctx->frame.m[0], ctx->radius) != 0 &&
                ctx->dat.glowType != 0xFF) {
                queueMeshGlowsForDraw(&ctx->dat, (void *)ctx->mesh, data);
            }
            if (ctx->shadow != NULL) {
                updateCraftShadow(draw->nodes, draw->render, &ctx->frame.basis, ctx->shadow);
            }
        }
        return 1;
    case 5:
        {
            struct CraftHitMsg *hit = data;

            if (getNpcCurrentHealth(ctx->obj) > 0) {
                spawnNpcHitImpactEffects(data);
                switch (ctx->kind) {
                case 0:
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 20.0f, 0.5f, 0, 0x2A, 0x7D, 0x50);
                    break;
                case 1:
                    sndAddEmitter(NULL, (void *)ctx, (void *)ctx->frame.m[3], 24.0f, 0.4f, 0, 0x2A, 0x7D, 0x50);
                    break;
                }
                if (getObjectDetailLevel(ctx->obj) == 1 && gCinematicActive == 0) {
                    func_mission_overlay_800EFD6C(500);
                }
                if (dealDamageToNpc(ctx->obj, hit->damage) <= 0) {
                    ctx->state = 2;
                    unregisterAndFreeNpcSlot(ctx->slot0, self);
                    if (ctx->slot3 != 0xFFFF) {
                        unregisterAndFreeNpcSlot(ctx->slot3, self);
                    }
                    {
                        struct CraftTmpl *t = ctx->tmpl;
                        datItemSetObjectiveBooleanCount(t->objective.v[2], t->objective.v[3], t->objective.v[0],
                                                        t->objective.v[1], t->objective.v[4], ctx->tmpl->objective.v[5]);
                    }
                    tallyMidDetailObject(self);
                    clearPendingChildNpc(ctx->obj);
                    setObjectFlagBit4((void *)self);
                    if (ctx->audioOn == 1) {
                        ctx->audioOn = 0;
                        sndRemoveEmitter((void *)ctx->audio);
                    }
                }
            }
            if (hit->projectileSlot != 0xFFFF) {
                destroyNpcSlotByIndex(hit->projectileSlot);
            }
        }
        return 1;
    case 9:
        {
            struct CraftSetMsg *set = data;

            switch (set->subKind) {
            case 1:
                setType1ActorParams(ctx->obj, set->value.asFloat, set->arg2.b.waitBooleanIdx, set->arg2.b.waitBooleanValue,
                                    set->arg2.b.waitCountIdx, set->arg1.asInt);
                return 1;
            case 5:
                updateType1AnimRamp(ctx->obj, set->arg1.asFloat, set->arg2.asFloat, set->rampTime, set->rampRelative);
                return 1;
            case 2: /* no-op cases: five labels make gcc emit the target's jump table */
            case 3:
                break;
            case 8:
                if (getNpcCurrentHealth(ctx->obj) > 0) {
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
                    setObjectDetailLevel(ctx->obj, set->value.asInt);
                }
                return 1;
            }
        }
        break;
    case 7:
        dispatchSlotAction5IfActive(self, data);
        break;
    }
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/npc_water_craft", fake_func_800E71C8);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_water_craft", D_mission_overlay_800A84B8);
