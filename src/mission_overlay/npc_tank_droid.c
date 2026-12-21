// The tank droid NPC ("tankdroid" model), placed from a level dat item. npcTankDroidUpdate is its message
// handler; its state is still read by byte offset (TankDroidState names the fields initTankDroidObject sets). It
// turns its top ("toptrns", yaw) and barrel ("barreltr", pitch) toward its target (npcTankDroidComputeAimMotion)
// and fires two weapons, from attach points "a" and "b" (fireTankDroidWeaponA/B); the main gun recoils the barrel.
#include "common.h"

#include <stddef.h>
#include <stdint.h>

#include "factor5_list.h"
#include "main/npc_cues_emitters.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"

#include "PR/ultratypes.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/craft_npc_spawning.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/random_effect_npcs.h"
#include "main/random_numbers.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "main/math_vec_trig.h"
#include "main/dat_file_loading.h"
#include "main/streamed_voices_3d_audio.h"
#include "mission_overlay/object_context_pool.h"
#include "main/explosion_effects.h"
#include "main/debris_npcs.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/npc_tank_droid.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/song_slots_cues.h"
#include "mission_overlay/slot_action_dispatch.h"
#include "mission_overlay/dat_event_triggers.h"

s32 fireTankDroidWeaponA(u8 *, s32);
s32 fireTankDroidWeaponB(u8 *, s32);
extern s32 gMissionDifficulty;

typedef union { struct { f32 x, y, z; } s; f32 w[3]; } AimV3;
typedef union { AimV3 v; f32 w[4]; } AimV4;

f32 gTankDroidLodDistances[1] = { 12.0f };
AimV3 gTankDroidForwardAxis = { { 0.0f, 0.0f, 1.0f } };
f32 gTankDroidShotScaleA[3] = { 1.0f, 1.0f, 1.5f };
f32 gTankDroidShotScaleB[3] = { 0.5f, 0.5f, 0.9f };
u32 D_mission_overlay_8010A8A8[2] = { 0xB8480003, 0x8FC30088 };

struct TankDroid {
    f32 frame[12];
    struct MeshInstance *mesh;
    u8 *tmpl;
    struct ActorObject *obj;
    struct meshdef0_inner *topNode;
    struct meshdef0_inner *barrelNode;
    u8 *topBone;
    u8 *barrelBone;
    f32 radius;
    f32 scale;
    f32 yaw;
    f32 pitch;
    f32 height;
    u16 slot60;
    u16 slot62;
    u16 slot64;
    u16 slot66;
    u8 turretAudioNode[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 engineAudioNode[sizeof(struct SndEmitter)] __attribute__((aligned(8)));
    u8 turretAudio;
    u8 engineAudio;
    s8 outOfRange;
    u8 state;
    f32 turnSpeed;
    f32 recoilTimer;
    f32 recoilOffset;
};

#define TD(p) ((struct TankDroid *)(p))

typedef struct TankDroid TankDroidState;
typedef struct { u8 pad0[4]; TankDroidState *droid; } TankDroidOwner;

void initTankDroidObject(struct NpcContext *self, void *unused1 UNUSED, struct UnkObjectSpawnData *unused2 UNUSED) {
    void *selfPtr = self;
    TankDroidState *droid = ((TankDroidOwner *)selfPtr)->droid;
    u8 *tmpl;
    u8 *tmplByDifficulty;

    droid->state = 0;
    droid->recoilTimer = 1.0f;
    tmpl = droid->tmpl;
    droid->recoilOffset = 0;
    droid->turnSpeed = *(f32 *)(gMissionDifficulty * 4 + (uintptr_t)droid->tmpl + 0xB8);
    setNpcHealth(droid->obj, (s32 *)(droid->tmpl + 0x6C), droid->tmpl);
    tmplByDifficulty = (u8 *)(gMissionDifficulty * 4 + (uintptr_t)droid->tmpl);
    initActorTargeting(droid->obj, *(f32 *)(tmplByDifficulty + 0xB0), *(f32 *)(tmplByDifficulty + 0xB4), *(f32 *)(tmplByDifficulty + 0xBC), *(f32 *)(tmplByDifficulty + 0xC0));
    initActorGun(droid->obj, *(f32 *)(tmpl + 0xC4), *(f32 *)(tmpl + 0xC8), *(f32 *)(tmpl + 0xCC), *(f32 *)(tmpl + 0xD0), fireTankDroidWeaponA, 0, 10.0f, 15.0f, 0);
    initActorGun(droid->obj, *(f32 *)(tmpl + 0xC4), *(f32 *)(tmpl + 0xC8), *(f32 *)(tmpl + 0xCC), *(f32 *)(tmpl + 0xD0), fireTankDroidWeaponB, 1, 10.0f, 15.0f, 0);
    setObjectDetailLevel(droid->obj, *(s32 *)(droid->tmpl + 0xA0));
}

typedef struct { f32 m[12]; } TickMtx;
struct SndEmitter;
struct SndFVector;

s32 fireTankDroidWeapon(u8 *self, s32 unused UNUSED, s32 weapon) {
    Mat4x3 muzzle;
    struct { s16 h58; u8 pad5A[0x16]; f32 f70; s8 b74; } cueMsg;
    f32 progress;
    f32 value;
    u8 fired;
    u8 *npc = (u8 *)((struct NpcContext *)self)->ctx;

    if (weapon == 0) {
        computeAttachPointTransform(*(void **)&TD(npc)->mesh, "a", 0, muzzle[0], 0, 0);
        fired = checkGunLineOfFire(*(void **)&TD(npc)->obj, muzzle[0], 0, &progress);
        if (fired == 1) {
            value = ((f32 *)(*(u8 **)&TD(npc)->tmpl + 0xC0))[gMissionDifficulty];
            value = (value + 10.0f) * 0.25f;
            cueMsg.b74 = 0;
            cueMsg.f70 = value;
            if (value > 50.0f) {
                cueMsg.f70 = 50.0f;
            }
            cueMsg.h58 = 2;
            *(s32 *)&TD(npc)->recoilTimer = 0;
            slotDispatcherIter(triggerCueWithSlotEffect(*(void **)&TD(npc)->obj, 2, muzzle[0], gTankDroidShotScaleA, fired, 10.0f, progress), 0xA, (s16 *)&cueMsg);
            sndAddEmitter(0, (struct SndFVector *)npc, (struct SndFVector *)&TD(npc)->frame[9], 10.0f, 0.3f, 0, 0xD, 0x7D, 0x28);
        }
    } else {
        computeAttachPointTransform(*(void **)&TD(npc)->mesh, "b", 0, muzzle[0], 0, 0);
        value = ((f32 *)(*(u8 **)&TD(npc)->tmpl + 0xD4))[gMissionDifficulty];
        if (value != 0.0f) {
            resolveNpcAttachmentPos(*(struct ActorObject **)&TD(npc)->obj, muzzle, 10.0f, value);
        }
        fired = checkGunLineOfFire(*(void **)&TD(npc)->obj, muzzle[0], 1, &progress);
        if (fired == 1) {
            triggerCueWithSlotEffect(*(void **)&TD(npc)->obj, 2, muzzle[0], gTankDroidShotScaleB, fired, 10.0f, progress);
            sndAddEmitter(0, (struct SndFVector *)npc, (struct SndFVector *)&TD(npc)->frame[9], 10.0f, 0.1f, 0, 0x1D, 0x78, 0x28);
        }
    }
    return 0;
}


void npcTankDroidComputeAimMotion(u8 *npc, f32 dt) {
    Mat4x3 frameMtx;
    Mat4x3 invMtx;
    AimV3 toTarget;
    AimV3 dir;
    Mat4x3 meshBuf;
    f32 *targetPos;
    f32 angle;
    f32 pitch;
    f32 maxStep;
    u8 hasTarget;
    s32 los;

    hasTarget = isPendingChildNpcActive(*(struct ActorObject **)&TD(npc)->obj);
    if (hasTarget == 1 && (los = computeActorAnchorDeltaAfterLOS(*(struct ActorObject **)&TD(npc)->obj)) == hasTarget) {
        targetPos = getObjectMeshTransformOrLocal(*(void **)&TD(npc)->obj, meshBuf);
        buildMat34FromFrame(frameMtx, (f32 (*)[3])npc, 1.0f);
        mat3x3InverseInto(invMtx, frameMtx);
        transformVec3ByMat34(invMtx, targetPos, dir.w);
        dir.s.y -= *(f32 *)&TD(npc)->height;
        vec3NormalizeInto(toTarget.w, dir.w);
        buildRotationMatrixX(frameMtx, *(f32 *)&TD(npc)->pitch);
        rotateMat34Y(frameMtx, *(f32 *)&TD(npc)->yaw);
        transformVec3ByMat34(frameMtx, gTankDroidForwardAxis.w, dir.w);
        angle = acosfApprox(vec3Dot(dir.w, toTarget.w)) * 57.29578f;
        if (angle > 0.001f) {
            AimV3 axis;
            f32 q[4];
            /* Matching artifact: c is padded to four words (stack layout); only x, y, z are used. */
            AimV4 c;
            AimV4 a;
            AimV4 b;
            if (angle > 10.0f && TD(npc)->turretAudio == 0) {
                TD(npc)->turretAudio = los; /* los == 1 here; reusing it is a matching artifact */
                sndAddEmitterEx((struct SndEmitter *)&TD(npc)->turretAudioNode, (struct SndFVector *)npc, (struct SndFVector *)&TD(npc)->frame[9], 8.0f, 0.1f, 7, 0x4A, los, 0x6E, 0x28);
            }
            maxStep = *(f32 *)&TD(npc)->turnSpeed * (dt * 30.0f);
            if (maxStep < angle) {
                angle = maxStep;
            }
            vec3Cross(axis.w, dir.w, toTarget.w);
            normalize_vector(axis.w);
            quatFromAxisAngle(q, axis.w, angle);
            rotateVec3ByQuat(q, dir.w, toTarget.w);
            axis.s.x = toTarget.s.x;
            axis.s.y = 0.0f;
            axis.s.z = toTarget.s.z;
            angle = acosfApprox(vec3Dot(gTankDroidForwardAxis.w, axis.w) / (vec3Length(gTankDroidForwardAxis.w) * vec3Length(axis.w))) * 57.29578f;
            a.v = gTankDroidForwardAxis;
            a.v.s.y = 0.0f;
            b.v = axis;
            b.v.s.y = 0.0f;
            vec3Cross(c.w, a.w, b.w);
            if (!(c.v.s.y >= 0.0f)) {
                angle = -angle;
            }
            buildRotationMatrixY(frameMtx, -angle);
            transformVec3ByMat34(frameMtx, toTarget.w, axis.w);
            axis.s.x = 0.0f;
            *(f32 *)&TD(npc)->yaw = angle;
            pitch = acosfApprox(vec3Dot(gTankDroidForwardAxis.w, axis.w) / (vec3Length(gTankDroidForwardAxis.w) * vec3Length(axis.w))) * 57.29578f;
            if (!(axis.s.y <= 0.0f)) {
                pitch = -pitch;
            }
            *(f32 *)&TD(npc)->pitch = pitch;
            if (pitch > 35.0f) {
                *(f32 *)&TD(npc)->pitch = 35.0f;
            } else if (pitch < -10.0f) {
                *(f32 *)&TD(npc)->pitch = -10.0f;
            }
        } else if (TD(npc)->turretAudio == los) {
            TD(npc)->turretAudio = 0;
            sndRemoveEmitter((struct SndEmitter *)&TD(npc)->turretAudioNode);
        }
    } else {
        Mat4x3 mtx;
        AimV3 turned;
        AimV3 curDir;

        buildRotationMatrixX(mtx, *(f32 *)&TD(npc)->pitch);
        rotateMat34Y(mtx, *(f32 *)&TD(npc)->yaw);
        transformVec3ByMat34(mtx, gTankDroidForwardAxis.w, curDir.w);
        angle = acosfApprox(vec3Dot(gTankDroidForwardAxis.w, curDir.w)) * 57.29578f;
        if (angle > 0.001f) {
            AimV3 axis;
            f32 q[4];
            AimV3 c;
            AimV3 a;
            AimV3 b;
            if (angle > 10.0f && TD(npc)->turretAudio == 0) {
                TD(npc)->turretAudio = 1;
                sndAddEmitterEx((struct SndEmitter *)&TD(npc)->turretAudioNode, (struct SndFVector *)npc, (struct SndFVector *)&TD(npc)->frame[9], 8.0f, 0.1f, 7, 0x4A, 1, 0x6E, 0x28);
            }
            maxStep = *(f32 *)&TD(npc)->turnSpeed * (dt * 30.0f);
            if (maxStep < angle) {
                angle = maxStep;
            }
            vec3Cross(axis.w, curDir.w, gTankDroidForwardAxis.w);
            normalize_vector(axis.w);
            quatFromAxisAngle(q, axis.w, angle);
            rotateVec3ByQuat(q, curDir.w, turned.w);
            axis.s.x = turned.s.x;
            axis.s.y = 0.0f;
            axis.s.z = turned.s.z;
            angle = acosfApprox(vec3Dot(gTankDroidForwardAxis.w, axis.w) / (vec3Length(gTankDroidForwardAxis.w) * vec3Length(axis.w))) * 57.29578f;
            a = gTankDroidForwardAxis;
            a.s.y = 0.0f;
            b = axis;
            b.s.y = 0.0f;
            vec3Cross(c.w, a.w, b.w);
            if (!(c.s.y >= 0.0f)) {
                angle = -angle;
            }
            buildRotationMatrixY(mtx, -angle);
            transformVec3ByMat34(mtx, turned.w, axis.w);
            axis.s.x = 0.0f;
            *(f32 *)&TD(npc)->yaw = angle;
            pitch = acosfApprox(vec3Dot(gTankDroidForwardAxis.w, axis.w) / (vec3Length(gTankDroidForwardAxis.w) * vec3Length(axis.w))) * 57.29578f;
            if (!(axis.s.y <= 0.0f)) {
                pitch = -pitch;
            }
            *(f32 *)&TD(npc)->pitch = pitch;
            return;
        }
        if (TD(npc)->turretAudio == 1) {
            TD(npc)->turretAudio = 0;
            sndRemoveEmitter((struct SndEmitter *)&TD(npc)->turretAudioNode);
        }
    }
}

typedef struct {
    u8 pad0[offsetof(struct meshdef0, flags)];
    u32 flags;
    f32 pivotX, pivotY, pivotZ;
    f32 scaleX, scaleY, scaleZ;
    f32 quat[4];
    f32 offsetX, offsetY, offsetZ;
} TankDroidBone;

extern u8 gCinematicActive;
void setFrameFromEulerAngles(f32 (*)[3], f32, f32, f32);

#include "fp_asm_helpers.h"

/* Matching artifact: these pass-through inlines make each call rebuild the matrix address instead of
   keeping it in a saved register. */
static __inline__ void tankDroidRotateX(Mat4x3 m, f32 a) {
    buildRotationMatrixX(m, a);
}

static __inline__ void tankDroidRotateY(Mat4x3 m, f32 a) {
    rotateMat34Y(m, a);
}

static __inline__ void tankDroidTransform(Mat4x3 m, void *a, void *b) {
    transformVec3ByMat34(m, a, b);
}

s32 npcTankDroidUpdate(u8 *self, u16 action, u8 *data) {
    u8 *droid = (u8 *)((struct NpcContext *)self)->ctx;
    /* Matching artifact: the union gives the two cases the same stack slots. */
    union {
        struct {
            TickMtx save;
            Mat4x3 m;
        } a;
        struct {
            f32 p[4];
            f32 v[4];
        } b;
    } scratch;
    f32 dt;

    switch (action) {
    case 1:
        {
        u8 *rec = data;
        f32 invSize;
        *(u8 **)&TD(droid)->tmpl = data;
        *(void **)&TD(droid)->mesh = instantiateHobObjectByName("tankdroid");
        TD(droid)->mesh->lodDistances = (void *)gTankDroidLodDistances;
        *(f32 *)&TD(droid)->frame[0] = *(f32 *)(data + 0x10);
        *(f32 *)&TD(droid)->frame[1] = *(f32 *)(data + 0x14);
        *(f32 *)&TD(droid)->frame[2] = *(f32 *)(data + 0x18);
        setFrameFromEulerAngles((f32 (*)[3])droid, *(f32 *)(data + 0x1C), *(f32 *)(data + 0x20), *(f32 *)(data + 0x24));
        *(f32 *)&TD(droid)->frame[9] = *(f32 *)&TD(droid)->frame[10] = *(f32 *)&TD(droid)->frame[11] = 0.0f;
        invSize = 1.0f / TD(droid)->mesh->object_entry->afloat;
        *(f32 *)&TD(droid)->scale = invSize * *(f32 *)(data + 0x28);
        buildScaleMat34(TD(droid)->mesh->meshdef0[0].mtx, invSize * *(f32 *)(data + 0x28), invSize * *(f32 *)(data + 0x2C), invSize * *(f32 *)(data + 0x30));
        rotateMat34X(TD(droid)->mesh->meshdef0[0].mtx, *(f32 *)(data + 0x1C));
        rotateMat34Y(TD(droid)->mesh->meshdef0[0].mtx, *(f32 *)(data + 0x20));
        rotateMat34Z(TD(droid)->mesh->meshdef0[0].mtx, *(f32 *)(data + 0x24));
        translateMat34(TD(droid)->mesh->meshdef0[0].mtx, *(f32 *)&TD(droid)->frame[0], *(f32 *)&TD(droid)->frame[1], *(f32 *)&TD(droid)->frame[2]);
        ((struct NpcContext *)self)->frame = (void *)droid;
        ((struct NpcContext *)self)->mesh = (u32)(uintptr_t)TD(droid)->mesh;
        {
            u8 *heads = (u8 *)gNpcCategoryHeads;
            s32 headOffset;
            *(u16 *)&TD(droid)->slot60 = linkNpcIntoChain(*(u16 *)(heads + 0x1C), (struct NpcContext *)self);
            headOffset = 0x2C;
            if (*(s32 *)(data + 0xA0) == 1) {
                headOffset = 0x2E;
            }
            *(u16 *)&TD(droid)->slot62 = linkNpcIntoChain(*(u16 *)(headOffset + heads), (struct NpcContext *)self);
            *(f32 *)&TD(droid)->height = (*(f32 *)&TD(droid)->scale / 0.075f) * -0.54f;
            *(void **)&TD(droid)->topNode = findMeshInstanceNodeByName(*(void **)&TD(droid)->mesh, "toptrns", (TD(droid)->topBone = 0, (s32 *)&TD(droid)->topBone));
            *(void **)&TD(droid)->barrelNode = findMeshInstanceNodeByName(*(void **)&TD(droid)->mesh, "barreltr", (TD(droid)->barrelBone = 0, (s32 *)&TD(droid)->barrelBone));
            headOffset = 0x12;
            if (*(s32 *)(data + 0xA0) == 1) {
                headOffset = 0xE;
            }
            *(u16 *)&TD(droid)->slot64 = linkNpcIntoChain(*(u16 *)(headOffset + heads), (struct NpcContext *)self);
            if (*(s32 *)(data + 0xA4) != 0) {
                headOffset = 0x18;
                if (*(s32 *)(data + 0xA0) == 1) {
                    headOffset = 0x1A;
                }
                *(u16 *)&TD(droid)->slot66 = linkNpcIntoChain(*(u16 *)(headOffset + heads), (struct NpcContext *)self);
            } else {
                *(u16 *)&TD(droid)->slot66 = 0xFFFF;
            }
        }
        *(f32 *)&TD(droid)->radius = TD(droid)->mesh->object_entry->afloat_list[2] * *(f32 *)&TD(droid)->scale;
        *(f32 *)&TD(droid)->yaw = 0.0f;
        *(f32 *)&TD(droid)->pitch = 0.0f;
        TD(droid)->outOfRange = 0;
        TD(droid)->turretAudio = 0;
        TD(droid)->engineAudio = 0;
        createAndInitObject((struct ActorObject **)&TD(droid)->obj, 0, (struct NpcContext *)self, initTankDroidObject, 0);
        {
            char *name = ((char *)rec + *(s32 *)(rec + 0x8C));
            if (*name != '-') {
                void *item = getLevelDatItemByName(name);
                initActorAsType1((struct UnkType1Actor *)*(void **)&TD(droid)->obj, (struct UnkType1Src *)item, ((f32 *)(*(u8 **)&TD(droid)->tmpl + 0x90))[gMissionDifficulty], 0.0f, 0.0f, 0.0f, 0.0f);
                updateActorFlags(*(void **)&TD(droid)->obj, 7, 0);
                TD(droid)->engineAudio = 1;
                sndAddEmitterEx((struct SndEmitter *)&TD(droid)->engineAudioNode, (struct SndFVector *)droid, (struct SndFVector *)&TD(droid)->frame[9], 12.0f, 0.5f, 0xF, 0x3B, 1, 0x78, 0);
            }
        }
        }
        return 1;
    case 2:
        if (TD(droid)->turretAudio == 1) {
            TD(droid)->turretAudio = 0;
            sndRemoveEmitter((struct SndEmitter *)&TD(droid)->turretAudioNode);
        }
        if (TD(droid)->engineAudio == 1) {
            TD(droid)->engineAudio = 0;
            sndRemoveEmitter((struct SndEmitter *)&TD(droid)->engineAudioNode);
        }
        initActorRenderDescriptorIfUninit(*(void **)&TD(droid)->obj, getNpcCurrentHealth(*(void **)&TD(droid)->obj) < 1, *(void **)&TD(droid)->tmpl, 0, (struct ObjectiveCallArgs *)(*(u8 **)&TD(droid)->tmpl + 0x70));
        clearPendingAndDestroyChildNpc((void **)&TD(droid)->obj);
        releaseMeshInstance(*(void **)&TD(droid)->mesh);
        return 1;
    case 3:
        dt = *(f32 *)data;
        {
        f32 recoilStep = dt * 4.0f;
        if (*(f32 *)&TD(droid)->recoilTimer < 1.0f) {
            *(f32 *)&TD(droid)->recoilTimer += recoilStep;
            if (*(f32 *)&TD(droid)->recoilTimer > 1.0f) {
                *(f32 *)&TD(droid)->recoilTimer = 1.0f;
                *(f32 *)&TD(droid)->recoilOffset = 0.0f;
            } else if (*(f32 *)&TD(droid)->recoilTimer < 0.2f) {
                *(f32 *)&TD(droid)->recoilOffset = *(f32 *)&TD(droid)->recoilTimer * 5.0f;
            } else {
                *(f32 *)&TD(droid)->recoilOffset = 1.0f - (*(f32 *)&TD(droid)->recoilTimer - 0.2f) * 1.25f;
            }
        }
        }
        switch (TD(droid)->state) {
        case 0:
            TD(droid)->state = 1;
        case 1:
            checkDatTriggerZoneCrossings((struct MovingPoint *)droid, dt, (u16 *)(*(u8 **)&TD(droid)->tmpl + 0x34));
            dispatchEffectByActorType(*(void **)&TD(droid)->obj, dt);
            if (updateActorTargetSelection(*(void **)&TD(droid)->obj, *(s32 *)(*(u8 **)&TD(droid)->tmpl + 0xA8), *(s32 *)(*(u8 **)&TD(droid)->tmpl + 0xAC), dt) != 0) {
                TD(droid)->state = 1;
            }
            npcTankDroidComputeAimMotion(droid, dt);
            if (isPendingChildNpcActive(*(struct ActorObject **)&TD(droid)->obj) == 1) {
                scratch.a.save = *(TickMtx *)droid;
                tankDroidRotateX(scratch.a.m, *(f32 *)&TD(droid)->pitch);
                tankDroidRotateY(scratch.a.m, *(f32 *)&TD(droid)->yaw);
                tankDroidTransform(scratch.a.m, &scratch.a.save.m[3], (u8 *)&TD(droid)->frame[3]);
                tankDroidTransform(scratch.a.m, &scratch.a.save.m[6], (u8 *)&TD(droid)->frame[6]);
                if (validateActorTargetLOS(*(struct ActorObject **)&TD(droid)->obj) == 1) {
                    tickActorGun(*(struct ActorObject **)&TD(droid)->obj, dt, 0.0f, 0);
                }
                if (evaluateTargetTrackingVisibility(*(struct ActorObject **)&TD(droid)->obj, 80.0f, ((f32 *)(*(u8 **)&TD(droid)->tmpl + 0xD4))[gMissionDifficulty]) == 1) {
                    tickActorGun(*(struct ActorObject **)&TD(droid)->obj, dt, 0.0f, 1);
                }
                *(TickMtx *)droid = scratch.a.save;
            }
            break;
        case 2:
            {
            s32 i;
            s32 debrisCount;
            debrisCount = (s16)((s16)rand() % 2) + 3;
            for (i = 0; i < debrisCount; i++) {
                f32 a, b;
                randomDirectionInCone(scratch.b.p, scratch.b.v, *(f32 *)&TD(droid)->radius * 0.5f, 0x5A, 0, 0);
                scratch.b.p[0] += *(f32 *)&TD(droid)->frame[0];
                scratch.b.p[1] += *(f32 *)&TD(droid)->frame[1];
                scratch.b.p[2] += *(f32 *)&TD(droid)->frame[2];
                scaleVec3ByRandomRange(scratch.b.v, 3.0f, 4.0f);
                a = fabsfAsm(((f32)((s16)rand() & 0x7F) - 64.0f) / 12.8f) + 27.0f;
                b = fabsfAsm(((f32)((s16)rand() & 0x7F) - 64.0f) / 91.42857f) + 0.6f;
                spawnDebris1Npc(scratch.b.p, scratch.b.v, a, b, fabsfAsm(((f32)((s16)rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
            }
            spawnDestructionEffectBurst((f32 *)droid, 0xFFFF, 1.0f, 0.7f, 1.2f, 0.5f);
            spawnStaticShadowNpc(droid, *(f32 *)&TD(droid)->scale * 8.0f, *(f32 *)&TD(droid)->scale * 10.0f, 0xC);
            spawnExplosionSprite(droid, *(f32 *)&TD(droid)->radius * 5.0f);
            spawnTerrainPointLight((f32 *)droid);
            sndAddEmitter(0, (struct SndFVector *)droid, (struct SndFVector *)&TD(droid)->frame[9], 24.0f, 0.7f, 0, 0x21, 0x7D, 0x50);
            }
            destroyNpcSlotByIndex(((struct NpcContext *)self)->slot);
            return 1;
        }
        if (isNpcWithinActiveReferenceRange((f32 *)droid) == 0) {
            if (++*(s8 *)&TD(droid)->outOfRange >= 0x15) {
                destroyNpcSlotByIndex(((struct NpcContext *)self)->slot);
                return 1;
            }
        } else {
            TD(droid)->outOfRange = 0;
        }
        destroyObjectOwnedNpcSlot(*(void **)&TD(droid)->obj);
        return 1;
    case 4:
        {
        u8 *bone;
        f32 (*nodeMtx)[3];
        bone = *(u8 **)&TD(droid)->topBone;
        nodeMtx = TD(droid)->topNode->mtx;
        setMat34Identity(nodeMtx);
        if (((TankDroidBone *)bone)->flags & 1) {
            translateMat34(nodeMtx, -((TankDroidBone *)bone)->pivotX, -((TankDroidBone *)bone)->pivotY, -((TankDroidBone *)bone)->pivotZ);
        }
        if (((TankDroidBone *)bone)->flags & 2) {
            applyScaleToMat3x4(nodeMtx, ((TankDroidBone *)bone)->scaleX, ((TankDroidBone *)bone)->scaleY, ((TankDroidBone *)bone)->scaleZ);
        }
        if (((TankDroidBone *)bone)->flags & 4) {
            rotateMat34ByQuat(nodeMtx, ((TankDroidBone *)bone)->quat);
        }
        rotateMat34Y(nodeMtx, *(f32 *)&TD(droid)->yaw);
        {
        u32 boneFlags = ((TankDroidBone *)bone)->flags;
        if ((boneFlags & 9) == 9) {
            translateMat34(nodeMtx, ((TankDroidBone *)bone)->offsetX + ((TankDroidBone *)bone)->pivotX, ((TankDroidBone *)bone)->offsetY + ((TankDroidBone *)bone)->pivotY, ((TankDroidBone *)bone)->offsetZ + ((TankDroidBone *)bone)->pivotZ);
        } else if ((boneFlags & 9) == 8) {
            translateMat34(nodeMtx, ((TankDroidBone *)bone)->offsetX, ((TankDroidBone *)bone)->offsetY, ((TankDroidBone *)bone)->offsetZ);
        } else if (boneFlags & 1) {
            translateMat34(nodeMtx, ((TankDroidBone *)bone)->pivotX, ((TankDroidBone *)bone)->pivotY, ((TankDroidBone *)bone)->pivotZ);
        }
        }
        bone = *(u8 **)&TD(droid)->barrelBone;
        nodeMtx = TD(droid)->barrelNode->mtx;
        setMat34Identity(nodeMtx);
        if (((TankDroidBone *)bone)->flags & 1) {
            translateMat34(nodeMtx, -((TankDroidBone *)bone)->pivotX, -((TankDroidBone *)bone)->pivotY, -((TankDroidBone *)bone)->pivotZ);
        }
        if (((TankDroidBone *)bone)->flags & 2) {
            applyScaleToMat3x4(nodeMtx, ((TankDroidBone *)bone)->scaleX, ((TankDroidBone *)bone)->scaleY, ((TankDroidBone *)bone)->scaleZ);
        }
        if (((TankDroidBone *)bone)->flags & 4) {
            rotateMat34ByQuat(nodeMtx, ((TankDroidBone *)bone)->quat);
        }
        translateMat34(nodeMtx, 0.0f, 0.0f, -*(f32 *)&TD(droid)->recoilOffset * 1.2f);
        rotateMat34X(nodeMtx, *(f32 *)&TD(droid)->pitch);
        {
        u32 boneFlags = ((TankDroidBone *)bone)->flags;
        if ((boneFlags & 9) == 9) {
            translateMat34(nodeMtx, ((TankDroidBone *)bone)->offsetX + ((TankDroidBone *)bone)->pivotX, ((TankDroidBone *)bone)->offsetY + ((TankDroidBone *)bone)->pivotY, ((TankDroidBone *)bone)->offsetZ + ((TankDroidBone *)bone)->pivotZ);
        } else if ((boneFlags & 9) == 8) {
            translateMat34(nodeMtx, ((TankDroidBone *)bone)->offsetX, ((TankDroidBone *)bone)->offsetY, ((TankDroidBone *)bone)->offsetZ);
        } else if (boneFlags & 1) {
            translateMat34(nodeMtx, ((TankDroidBone *)bone)->pivotX, ((TankDroidBone *)bone)->pivotY, ((TankDroidBone *)bone)->pivotZ);
        }
        }
        if (TD(droid)->turretAudio != 0) {
            sndUpdateEmitter((struct SndEmitter *)&TD(droid)->turretAudioNode, (struct SndFVector *)droid, (struct SndFVector *)&TD(droid)->frame[9], 0x64);
        }
        buildMat34FromFrame(TD(droid)->mesh->meshdef0[0].mtx, (f32 (*)[3])droid, *(f32 *)&TD(droid)->scale);
        submitMeshInstanceIfVisible(((struct NpcRenderMsg *)data)->ctx, *(void **)&TD(droid)->mesh, (f32 *)droid, *(f32 *)&TD(droid)->radius);
        }
        return 1;
    case 5:
        {
        u8 *hitMsg = data;
        if (getNpcCurrentHealth(*(void **)&TD(droid)->obj) > 0) {
            spawnNpcHitImpactEffects(data);
            sndAddEmitter(0, (struct SndFVector *)droid, (struct SndFVector *)&TD(droid)->frame[9], 24.0f, 0.5f, 0, 0x2A, 0x7D, 0x50);
            if (getObjectDetailLevel(*(void **)&TD(droid)->obj) == 1 && gCinematicActive == 0) {
                func_mission_overlay_800EFD6C(0x1F4);
            }
            if (dealDamageToNpc(*(void **)&TD(droid)->obj, *(u16 *)(hitMsg + 6)) <= 0) {
                TD(droid)->state = 2;
                unregisterAndFreeNpcSlot(*(u16 *)&TD(droid)->slot60, (struct NpcContext *)self);
                unregisterAndFreeNpcSlot(*(u16 *)&TD(droid)->slot62, (struct NpcContext *)self);
                unregisterAndFreeNpcSlot(*(u16 *)&TD(droid)->slot64, (struct NpcContext *)self);
                if (*(u16 *)&TD(droid)->slot66 != 0xFFFF) {
                    unregisterAndFreeNpcSlot(*(u16 *)&TD(droid)->slot66, (struct NpcContext *)self);
                }
                linkNpcIntoChain(gNpcCategoryHeads[10], (struct NpcContext *)self);
                {
                    u8 *r = *(u8 **)&TD(droid)->tmpl;
                    datItemSetObjectiveBooleanCount(*(s32 *)(r + 0x78), *(s32 *)(r + 0x7C), *(s32 *)(r + 0x70), *(s32 *)(r + 0x74), *(s32 *)(r + 0x80), *(s32 *)(*(u8 **)&TD(droid)->tmpl + 0x84));
                }
                tallyMidDetailObject((struct NpcContext *)self);
                clearPendingChildNpc(*(void **)&TD(droid)->obj);
                setObjectFlagBit4((struct NpcContext *)self);
                if (TD(droid)->turretAudio == 1) {
                    TD(droid)->turretAudio = 0;
                    sndRemoveEmitter((struct SndEmitter *)&TD(droid)->turretAudioNode);
                }
                if (TD(droid)->engineAudio == 1) {
                    TD(droid)->engineAudio = 0;
                    sndRemoveEmitter((struct SndEmitter *)&TD(droid)->engineAudioNode);
                }
            }
        }
        if (*(u16 *)hitMsg != 0xFFFF) {
            destroyNpcSlotByIndex(*(u16 *)hitMsg);
        }
        return 1;
        }
    case 9:
        {
        u8 *setMsg = data;
        switch (data[0x18]) {
        case 1:
            setType1ActorParams((struct UnkType1Actor *)*(void **)&TD(droid)->obj, *(f32 *)data, data[9], data[0xA], data[8], *(s32 *)(data + 4));
            return 1;
        case 2:
        case 3:
            break;
        case 8:
            if (getNpcCurrentHealth(*(void **)&TD(droid)->obj) > 0) {
                u8 *heads;
                s32 headOffset;
                unregisterAndFreeNpcSlot(*(u16 *)&TD(droid)->slot62, (struct NpcContext *)self);
                heads = (u8 *)gNpcCategoryHeads;
                headOffset = 0x2C;
                if (*(s32 *)data == 1) {
                    headOffset = 0x2E;
                }
                *(u16 *)&TD(droid)->slot62 = linkNpcIntoChain(*(u16 *)(headOffset + heads), (struct NpcContext *)self);
                unregisterAndFreeNpcSlot(*(u16 *)&TD(droid)->slot64, (struct NpcContext *)self);
                headOffset = 0x12;
                if (*(s32 *)data == 1) {
                    headOffset = 0xE;
                }
                *(u16 *)&TD(droid)->slot64 = linkNpcIntoChain(*(u16 *)(headOffset + heads), (struct NpcContext *)self);
                if (*(u16 *)&TD(droid)->slot66 != 0xFFFF) {
                    unregisterAndFreeNpcSlot(*(u16 *)&TD(droid)->slot66, (struct NpcContext *)self);
                    if (*(s32 *)(*(u8 **)&TD(droid)->tmpl + 0xA4) != 0) {
                        headOffset = 0x18;
                        if (*(s32 *)data == 1) {
                            headOffset = 0x1A;
                        }
                        *(u16 *)&TD(droid)->slot66 = linkNpcIntoChain(*(u16 *)(headOffset + heads), (struct NpcContext *)self);
                    }
                }
                setObjectDetailLevel(*(void **)&TD(droid)->obj, *(s32 *)setMsg);
            }
            return 1;
        }
        }
        break;
    case 7:
        dispatchSlotAction5IfActive(self, (struct UnkSlotAction5Source *)data);
        break;
    }
    return 1;
}

s32 fireTankDroidWeaponA(u8 *self, s32 unused) {
    return fireTankDroidWeapon(self, unused, 0);
}

s32 fireTankDroidWeaponB(u8 *self, s32 unused) {
    return fireTankDroidWeapon(self, unused, 1);
}
