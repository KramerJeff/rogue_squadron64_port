// The probe droid NPC ("probe_droid" model), placed from a level dat item. npcProbeDroid is its message handler
// (spawn, teardown, update, draw, hit, push); Probe is its 0x11C-byte state. It hovers with a bobbing hop, wanders
// to random points within the range of a named dat item (initProbeDroidScatterLaunch), shoots at its target
// (fireProbeDroidShot, the weapon callback) and on death tumbles, falls or explodes.
#include <stdint.h>
#include "common.h"
#include "main/npc_cues_emitters.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "PR/ultratypes.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/dat_file_loading.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/random_effect_npcs.h"
#include "main/random_numbers.h"
#include "mission_overlay/scripted_actor_effects.h"
#include "main/npc_slots.h"
#include "main/explosion_effects.h"
#include "main/math_vec_trig.h"
#include "main/streamed_voices_3d_audio.h"
#include "main/mesh_objects.h"
#include "mission_overlay/object_context_pool.h"
#include "main/debris_npcs.h"
#include "main/craft_npc_spawning.h"
#include "main/dat_npc_setup.h"
#include "mission_overlay/npc_probe_droid.h"
#include "main/random_effect_npcs.h"
#include "main/terrain_sampling.h"
#include "mission_overlay/dat_event_triggers.h"
#include "factor5_list.h"
#include "npc_common.h"

extern s32 gMissionDifficulty;

typedef struct SndFVector ProbeVec3;

/* Probe droid actor state, allocated with rs_malloc(0x11C) in npcProbeDroid. */
typedef struct {
    ProbeVec3 pos;      /* 0x00 */
    f32 fwd[3];         /* 0x0C */
    f32 up[3];          /* 0x18 */
    ProbeVec3 vel;      /* 0x24 */
    struct MeshInstance *mesh; /* 0x30 */
    u8 *rec;            /* 0x34, level dat item */
    void *obj;          /* 0x38 */
    void *ctx;          /* 0x3C */
    f32 scale;          /* 0x40 */
    f32 radius;         /* 0x44 */
    f32 hopHeight;      /* 0x48 */
    f32 hopStep;        /* 0x4C */
    f32 hopRate;        /* 0x50 */
    f32 timer;          /* 0x54 */
    f32 delay;          /* 0x58 */
    ProbeVec3 home;     /* 0x5C */
    f32 range;          /* 0x68 */
    f32 target[3];      /* 0x6C */
    f32 speedScale;     /* 0x78 */
    f32 axis[3];        /* 0x7C */
    f32 spin;           /* 0x88 */
    u16 slot8C;         /* 0x8C */
    u16 slot8E;         /* 0x8E */
    u16 slot90;         /* 0x90 */
    u16 slot92;         /* 0x92 */
    s32 outCount;       /* 0x94 */
    struct SndEmitter audio; /* 0x98 */
    f32 soundTimer;     /* 0xDC */
    u8 audioOn;         /* 0xE0 */
    u8 deathKind;       /* 0xE1 */
    s16 state;          /* 0xE2 */
    struct GlowNode tree; /* 0xE4 */
} Probe;

typedef struct {
    ProbeVec3 pos;
    ProbeVec3 fwd;
    ProbeVec3 up;
    ProbeVec3 unused;
} ProbeFrame;

#include "fp_asm_helpers.h"

s32 fireProbeDroidShot(void *self);

void initProbeDroidObject(struct NpcContext *self, void *unused1 UNUSED, struct UnkObjectSpawnData *unused2 UNUSED) {
    void *selfPtr = self;
    Probe *probe = (Probe *)((struct NpcContext *)selfPtr)->ctx;
    u8 *rec;

    probe->state = 0;
    probe->timer = 0.0f;
    probe->delay = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.03125f) + 1.0f;
    rec = probe->rec;
    setNpcHealth(probe->obj, (s32 *)(rec + 0x6C), rec);
    initActorTargeting(probe->obj, *(f32 *)(rec + gMissionDifficulty * 4 + 0xA0), *(f32 *)(rec + gMissionDifficulty * 4 + 0xA4), *(f32 *)(rec + gMissionDifficulty * 4 + 0xA8), *(f32 *)(rec + gMissionDifficulty * 4 + 0xAC));
    setObjectDetailLevel(probe->obj, *(s32 *)(rec + 0x90));
    initActorGun(probe->obj, *(f32 *)(rec + 0xB0), *(f32 *)(rec + 0xB4), *(f32 *)(rec + 0xB8), *(f32 *)(rec + 0xBC), fireProbeDroidShot, 0, 10.0f, 15.0f, *(f32 *)(rec + gMissionDifficulty * 4 + 0xC0));
    setEffectIntensity(probe->obj, *(f32 *)(rec + 0xC4));
}

struct SndEmitter;
struct SndFVector;

s32 fireProbeDroidShot(void *self) {
    f32 up[3] = { 0.0f, 1.0f, 0.0f };
    f32 dir[3];
    f32 side[3];
    u8 mtx[0x30];
    ProbeFrame frame;
    f32 progress;
    f32 *targetPos;
    Probe *probe;
    s32 fired;

    probe = (Probe *)((struct NpcContext *)self)->ctx;
    targetPos = getObjectMeshTransformOrLocal(probe->obj, mtx);
    dir[0] = targetPos[0] - probe->pos.v[0];
    dir[1] = targetPos[1] - probe->pos.v[1];
    dir[2] = targetPos[2] - probe->pos.v[2];
    vec3Cross(side, up, dir);
    vec3Cross(up, dir, side);
    normalize_vector(up);
    normalize_vector(side);
    normalize_vector(dir);
    frame.fwd = *(ProbeVec3 *)dir;
    frame.up = *(ProbeVec3 *)up;
    frame.pos = probe->pos;
    generatePerpEmitDirectionWithJitter(probe->obj, (f32 *)&frame, 0);
    fired = checkGunLineOfFire(probe->obj, (f32 *)&frame, 0, &progress);
    if (fired == 1) {
        triggerCueWithSlotEffect(probe->obj, 3, (f32 *)&frame, 0, fired, 10.0f, progress);
        sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 20.0f, 0.5f, 0, 0x1D, 0x73, 0);
    }
    return 0;
}


void initProbeDroidScatterLaunch(Probe *probe) {
    f32 offset[3];
    f32 len;
    f32 speed;

    if (probe->range > 0.0f) {
        offset[0] = ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / probe->range);
        offset[1] = ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / probe->range);
        offset[2] = ((f32)(rand() & 0x7F) - 64.0f) / (64.0f / probe->range);
        len = vec3Length(offset);
        if ((probe->range - probe->radius) < len) {
            normalize_vector(offset);
            offset[0] *= probe->range - probe->radius;
            offset[1] *= probe->range - probe->radius;
            offset[2] *= probe->range - probe->radius;
        }
        probe->target[0] = probe->home.v[0] + offset[0];
        probe->target[1] = probe->home.v[1] + offset[1];
        probe->target[2] = probe->home.v[2] + offset[2];
    } else {
        probe->target[0] = probe->pos.v[0];
        probe->target[1] = probe->pos.v[1];
        probe->target[2] = probe->pos.v[2];
    }
    speed = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.0078125f) + 0.25f;
    probe->state = 1;
    probe->speedScale = speed;
}

extern void rs_free(void *);
extern u8 D_main_bss_80138058[];

#define FREE_CTX(o)        \
    if ((o)->ctx != NULL) { \
        rs_free((o)->ctx);  \
        (o)->ctx = NULL;    \
    }

void updateProbeDroidHopState(Probe *probe, f32 dt) {
    f32 toTarget[3];
    f32 flatFwd[3];
    f32 turnQuat[4];
    f32 spinQuat[4];
    f32 angle;
    f32 absAngle;
    f32 step;

    switch (probe->state) {
    case 1:
        toTarget[0] = probe->target[0] - probe->pos.v[0];
        toTarget[1] = probe->target[1] - probe->pos.v[1];
        toTarget[2] = probe->target[2] - probe->pos.v[2];
        vec3NormalizeInto(probe->vel.v, toTarget);
        if (vec3Length(toTarget) > 0.5f) {
            toTarget[1] = 0.0f;
            normalize_vector(toTarget);
            flatFwd[0] = probe->fwd[0];
            flatFwd[1] = 0.0f;
            flatFwd[2] = probe->fwd[2];
            normalize_vector(flatFwd);
            angle = -asinfApprox(vec3Dot(flatFwd, toTarget)) * 57.29578f;
            absAngle = fabsfAsm(angle);
            if (dt * 15.0f < absAngle) {
                angle = angle < 0.0f ? dt * -15.0f : dt * 15.0f;
            }
            if (0.0001f < fabsfAsm(angle)) {
                quatFromAxisAngle(turnQuat, probe->up, angle);
                rotateVec3ByQuat(turnQuat, probe->fwd, probe->fwd);
                orthonormalizeFrame((f32 (*)[3])probe);
            }
            probe->vel.v[0] = probe->vel.v[0] * probe->speedScale;
            probe->vel.v[1] = probe->vel.v[1] * probe->speedScale;
            probe->vel.v[2] = probe->vel.v[2] * probe->speedScale;
            probe->pos.v[0] = probe->pos.v[0] + probe->vel.v[0] * dt;
            probe->pos.v[1] = probe->pos.v[1] + probe->vel.v[1] * dt;
            probe->pos.v[2] = probe->pos.v[2] + probe->vel.v[2] * dt;
        } else {
            probe->state = 0;
            probe->timer = 0.0f;
            probe->delay = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) * 0.03125f) + 1.0f;
            probe->vel.v[0] = 0.0f;
            probe->vel.v[1] = 0.0f;
            probe->vel.v[2] = 0.0f;
        }
        /* fall through */
    case 0:
        if (probe->hopStep > 0.0f) {
            if (probe->hopHeight > 0.5f) {
                probe->hopRate = probe->hopRate * 0.98f;
                if (probe->hopRate < 1.0f) {
                    probe->hopRate = 1.0f;
                }
            }
            step = probe->hopStep * probe->hopRate;
            probe->hopStep = step;
            probe->hopHeight = step;
            if (probe->hopRate == 1.0f || 1.0f <= step) {
                probe->hopStep = 0.0f;
            }
        } else {
            probe->hopHeight = probe->hopHeight * 0.9f;
            if (probe->hopHeight < 0.05f) {
                probe->hopStep = 0.05f;
                probe->hopRate = 1.1f;
            }
        }
        break;
    case 2:
    case 3:
        quatFromAxisAngle(spinQuat, probe->axis, probe->spin * dt * 5.0f);
        rotateVec3ByQuat(spinQuat, probe->fwd, probe->fwd);
        rotateVec3ByQuat(spinQuat, probe->up, probe->up);
        if (probe->state == 3) {
            probe->vel.v[1] = probe->vel.v[1] + dt * 1.2f;
            probe->delay = probe->delay - dt;
            if (probe->delay <= 0.0f) {
                probe->deathKind = 1;
                goto stop;
            }
        } else {
            probe->vel.v[1] = probe->vel.v[1] + dt * 2.2f;
        }
        probe->pos.v[1] = probe->pos.v[1] + probe->vel.v[1] * dt;
        probe->pos.v[0] = probe->pos.v[0] + probe->vel.v[0] * dt;
        probe->pos.v[2] = probe->pos.v[2] + probe->vel.v[2] * dt;
        if (spawnNpcAnchoredEffectSlot((struct UnkType1Actor *)probe->obj, dt, 10) == 1) {
        stop: /* the timeout above shares this block */
            probe->state = 4;
            FREE_CTX(probe);
            break;
        }
        angle = sampleTerrainHeightAtWorldXz(probe->pos.v[0], probe->pos.v[2], D_main_bss_80138058, 0);
        if (angle < probe->pos.v[1]) {
            probe->deathKind = 2;
            probe->pos.v[1] = angle;
            probe->state = !isTerrainCellBlockedAtWorldXz(probe->pos.v[0], probe->pos.v[2], D_main_bss_80138058) ? 4 : 5;
            FREE_CTX(probe);
        }
        break;
    }
}

extern void *rs_malloc(u32, u16);

void setFrameFromEulerAngles(f32 (*)[3], f32, f32, f32);
struct UnkRenderCtx;
struct MeshInstance;
f32 gProbeDroidLodDistances = 5.4f;
u32 D_mission_overlay_8010A604[3] = { 0x00041880, 0x00621821, 0x00032080 };

typedef struct {
    u16 a, b;
    u16 c, d;
    void *e;
} SlotMsg;

s32 npcProbeDroid(struct NpcContext *self, u16 action, void *data) {
    Probe *probe = self->ctx;
    /* one stack slot, used as a vector or as the slot message in case 6 */
    union {
        ProbeVec3 v;
        SlotMsg msg;
    } scratch;
    f32 debrisVel[4];
    f32 debrisPos[4];
    f32 debrisVel2[4];
    f32 dt;
    s32 debrisCount;
    s32 i;
    u8 *rec;
    u8 *hitMsg;
    u8 *pushMsg;
    u8 *renderMsg;
    s32 debrisCount4; /* a separate loop count for case 4 is needed for register allocation */

    switch (action) {
    case 1:
        rec = data;
        probe = rs_malloc(sizeof(*probe), 0);
        self->ctx = probe;
        probe->rec = data;
        probe->mesh = instantiateHobObjectByName("probe_droid");
        probe->mesh->lodDistances = &gProbeDroidLodDistances;
        setFrameFromEulerAngles((f32 (*)[3])probe, *(f32 *)(data + 0x1C), *(f32 *)(data + 0x20), *(f32 *)(data + 0x24));
        probe->pos = *(ProbeVec3 *)(data + 0x10);
        probe->vel.v[0] = probe->vel.v[1] = probe->vel.v[2] = 0.0001f;
        probe->scale = *(f32 *)(data + 0x28);
        if (probe->scale < *(f32 *)(data + 0x2C)) {
            probe->scale = *(f32 *)(data + 0x2C);
        }
        if (*(f32 *)(data + 0x30) > probe->scale) {
            probe->scale = *(f32 *)(data + 0x30);
        }
        buildMat34FromFrame(probe->mesh->meshdef0[0].mtx, (f32 (*)[3])probe, probe->scale);
        self->frame = probe;
        self->mesh = (u32)(uintptr_t)probe->mesh;
        {
            u8 *heads = (u8 *)gNpcCategoryHeads;
            s32 headOffset;

            /* headOffset is a byte offset into the slot table; the do/while(0) is needed to match */
            do {
                headOffset = 0;
                if (*(s32 *)(data + 0x90) == 1) {
                    headOffset = 0xA;
                }
            } while (0);
            probe->slot8E = linkNpcIntoChain(*(u16 *)(headOffset + heads), self);
            if (*(s32 *)(data + 0x94) != 0) {
                headOffset = 0x18;
                if (*(s32 *)(data + 0x90) == 1) {
                    headOffset = 0x1A;
                }
                probe->slot90 = linkNpcIntoChain(*(u16 *)(headOffset + heads), self);
            } else {
                probe->slot90 = 0xFFFF;
            }
        }
        {
            u8 *heads = (u8 *)gNpcCategoryHeads;
            s32 headOffset;
            probe->slot8C = linkNpcIntoChain(*(u16 *)(heads + 0x1C), self);
            headOffset = 0x30;
            if (*(s32 *)(rec + 0x90) == 1) {
                headOffset = 0x32;
            }
            probe->slot92 = linkNpcIntoChain(*(u16 *)(headOffset + heads), self);
        }
        probe->hopStep = 0.0f;
        probe->outCount = 0;
        probe->hopHeight = 1.0f;
        probe->radius = probe->mesh->object_entry->afloat_list[2] * probe->scale;
        createAndInitObject((struct ActorObject **)&probe->obj, 0, self, initProbeDroidObject, 0);
        {
            char *name = (char *)rec + *(s32 *)(rec + 0x8C);
            u8 *item;
            if (*name != '-' && (item = getLevelDatItemByName(name)) != NULL) {
                probe->home = *(ProbeVec3 *)(item + 0x10);
                probe->range = *(f32 *)(item + 0x1C) - probe->radius;
                if (probe->range < 0.0f) {
                    probe->range = 0.0f;
                }
            } else {
                probe->home = probe->pos;
                probe->range = 1.0f;
            }
        }
        probe->ctx = allocateCraftShadow(0.2f, 0.2f, 0xA);
        *(f32 *)((u8 *)probe->ctx + 0x14) = 7.0f;
        *(f32 *)((u8 *)probe->ctx + 0x10) = 0.2f;
        sndAddEmitterEx(&probe->audio, (struct SndFVector *)probe, &probe->vel, 15.0f, 0.8f, 0xF, 0x1E, 1, 0x6E, 0);
        probe->audioOn = 1;
        probe->soundTimer = 0.0f;
        createMeshGlows(&probe->tree, probe->mesh);
        return 1;
    case 2:
        if (probe->audioOn == 1) {
            sndRemoveEmitter(&probe->audio);
        }
        if (probe->ctx != NULL) {
            rs_free(probe->ctx);
        }
        initActorRenderDescriptorIfUninit(probe->obj, probe->state >= 2, (struct UnkActorRenderDesc *)probe->rec, 0, (struct ObjectiveCallArgs *)(probe->rec + 0x70));
        releaseMeshGlows(&probe->tree, probe->mesh);
        clearPendingAndDestroyChildNpc(&probe->obj);
        releaseMeshInstance(probe->mesh);
        return 1;
    case 3:
        dt = *(f32 *)data;
        checkDatTriggerZoneCrossings((struct MovingPoint *)probe, dt, (u16 *)(probe->rec + 0x34));
        switch (probe->state) {
        case 0:
            probe->timer += dt;
            if (probe->delay <= probe->timer) {
                initProbeDroidScatterLaunch(probe);
            }
            updateProbeDroidHopState(probe, dt);
            goto common;
        case 1:
            updateProbeDroidHopState(probe, dt);
            probe->soundTimer -= dt;
            if (probe->soundTimer <= 0.0f) {
                u16 id;
                probe->soundTimer = 5.0f; /* soundTimer; a plain field store schedules differently */
                id = findActiveNpcInSlotChain(gNpcCategoryHeads[1], 0);
                if (id != 0xFFFF) {
                    f32 *p = getNpcFrame(id);
                    scratch.v.v[0] = p[0] - probe->pos.v[0];
                    scratch.v.v[1] = p[1] - probe->pos.v[1];
                    scratch.v.v[2] = p[2] - probe->pos.v[2];
                    if (vec3Length(scratch.v.v) <= 10.0f) {
                        sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 10.0f, 0.2f, 0, 0x1C, 0x78, 0x50);
                    }
                }
            }
        common:
            updateActorTargetSelection(probe->obj, *(s32 *)(probe->rec + 0x98), *(s32 *)(probe->rec + 0x9C), dt);
            if (validateActorTargetLOS(probe->obj)) {
                tickActorGun(probe->obj, dt, 0.0f, 0);
            }
            break;
        case 2:
        case 3:
            updateProbeDroidHopState(probe, dt);
            break;
        case 4:
            if (probe->deathKind != 0) {
                debrisCount4 = (s16)((s16)rand() % 3) + 2;
                for (i = 0; i < debrisCount4; i++) {
                    if (probe->deathKind == 2) {
                        randomDirectionInCone(scratch.v.v, debrisVel, probe->radius * 0.5f, 30, 0, 0);
                    } else {
                        randomDirectionInCone(scratch.v.v, debrisVel, probe->radius * 0.5f, 90, 0, 0);
                    }
                    scratch.v.v[0] += probe->pos.v[0];
                    scratch.v.v[1] += probe->pos.v[1];
                    scratch.v.v[2] += probe->pos.v[2];
                    scaleVec3ByRandomRange(debrisVel, 3.0f, 4.0f);
                    spawnDebris1Npc(&scratch, debrisVel, 60.0f, 0.8f, 0.3f);
                }
                if (probe->deathKind == 2) {
                    spawnOrientedEffectIfBudgetOk((struct UnkVec3 *)probe, 0, 0, 0.5f, 1.0f);
                }
            }
            spawnExplosionSprite((f32 *)probe, probe->radius * 4.0f);
            spawnTerrainPointLight((f32 *)probe);
            sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 24.0f, 0.4f, 0, 0x24, 0x7D, 0x28);
            destroyNpcSlotByIndex(self->slot);
            return 1;
        case 5:
            debrisCount = (s16)((s16)rand() % 3) + 3;
            for (i = 0; i < debrisCount; i++) {
                f32 a, b;
                randomDirectionInCone(debrisPos, debrisVel2, probe->radius * 0.5f, 80, 0, 0);
                debrisPos[0] += probe->pos.v[0];
                debrisPos[1] += probe->pos.v[1];
                debrisPos[2] += probe->pos.v[2];
                scaleVec3ByRandomRange(debrisVel2, 1.0f, 2.5f);
                a = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 12.8f) + 20.0f;
                b = fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 80.0f) + 0.5f;
                spawnDebris1Npc(debrisPos, debrisVel2, a, b, fabsfAsm(((f32)(rand() & 0x7F) - 64.0f) / 320.0f) + 0.2f);
                spawnCameraConeSparkBurst(debrisPos, 0.05f, 0.2f);
            }
            spawnWaterSprayDebrisAndBurst((f32 *)probe, 0.05f, 0.8f, 0.8f, 1.0f, 1.0f);
            spawnTerrainPointLight((f32 *)probe);
            sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 20.0f, 0.4f, 0, 0x73, 0x7D, 0x28);
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        if (isNpcWithinActiveReferenceRange((f32 *)probe) != 0) {
            probe->outCount = 0;
        } else {
            probe->outCount++;
            if (probe->outCount >= 0x15) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
        }
        destroyObjectOwnedNpcSlot(probe->obj);
        if (probe->tree.glowType != 0xFF) {
            advanceMeshGlowBlink(&probe->tree, probe->mesh, *(f32 *)data);
        }
        return 1;
    case 4:
        renderMsg = data; /* the separate copies of data in cases 4 and 6 are needed to match */
        scratch.v = probe->pos;
        probe->pos.v[1] += (probe->hopHeight - 0.5f) * -0.08f;
        if (selectMeshLodAndSubmitForRender(((struct NpcRenderMsg *)data)->ctx, (struct MeshInstance *)probe->mesh, (f32 (*)[3])probe, *(f32 *)(probe->rec + 0x28), 0.02f) != 0 && probe->tree.glowType != 0xFF) {
            queueMeshGlowsForDraw(&probe->tree, (struct UnkDatAttachOwner *)probe->mesh, (struct UnkDatCamera *)data);
        }
        probe->pos = scratch.v;
        if (probe->ctx != NULL) {
            updateCraftShadow(((struct NpcRenderMsg *)renderMsg)->path, ((struct NpcRenderMsg *)renderMsg)->ctx, (struct BankingBasis *)probe, probe->ctx);
        }
        if (probe->audioOn == 1) {
            sndUpdateEmitter(&probe->audio, (struct SndFVector *)probe, &probe->vel, 0x6E);
        }
        return 1;
    case 6:
        pushMsg = data;
        if (probe->state != 2) {
            if (*(u16 *)data != 0xFFFF) {
                f32 *p = getNpcFrame(*(u16 *)data);
                probe->vel.v[0] = probe->pos.v[0] - p[0];
                probe->vel.v[1] = probe->pos.v[1] - p[1];
                probe->vel.v[2] = probe->pos.v[2] - p[2];
                normalize_vector(probe->vel.v);
                probe->state = 2;
                probe->vel.v[0] *= 1.5f;
                probe->vel.v[1] *= 1.5f;
                probe->vel.v[2] *= 1.5f;
                do {
                    probe->axis[0] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    probe->axis[1] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    probe->axis[2] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                } while (vec3Length(probe->axis) == 0.0f);
                normalize_vector(probe->axis);
                probe->spin = ((f32)(rand() & 0x7F) - 64.0f) / 0.35555556f;
                spawnExplosionSprite((f32 *)probe, 0.5f);
                sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 24.0f, 0.6f, 0, 0x4F, 0x7D, 0x50);
                {
                    s32 *h = (s32 *)(probe->rec + gMissionDifficulty * 4);
                    if (h[0x6C / 4] > 0) {
                        u8 *r;
                        h[0x6C / 4] = 0;
                        unregisterAndFreeNpcSlot(probe->slot8C, self);
                        unregisterAndFreeNpcSlot(probe->slot92, self);
                        unregisterAndFreeNpcSlot(probe->slot8E, self);
                        if (probe->slot90 != 0xFFFF) {
                            unregisterAndFreeNpcSlot(probe->slot90, self);
                        }
                        linkNpcIntoChain(gNpcCategoryHeads[10], self);
                        r = probe->rec;
                        datItemSetObjectiveBooleanCount(*(s32 *)(r + 0x78), *(s32 *)(r + 0x7C), *(s32 *)(r + 0x70), *(s32 *)(r + 0x74), *(s32 *)(r + 0x80), *(s32 *)(probe->rec + 0x84));
                        tallyMidDetailObject(self);
                        setObjectFlagBit4(self);
                    }
                }
                scratch.msg.a = 0xFFFF;
                scratch.msg.b = 0xFFFF;
                scratch.msg.d = 0x32;
                scratch.msg.e = NULL;
                scratch.msg.c = 7;
                slotDispatcherIter(*(u16 *)pushMsg, 5, &scratch);
            }
        }
        // original game bug, kept to match: several message 6 senders pass only a 2-byte slot id, so this byte
        // lands past their object (stack padding in every sender checked; audit P8-D1-1).
        pushMsg[2] = 1;
        break;
    case 5:
        hitMsg = data;
        if (getNpcCurrentHealth(probe->obj) > 0) {
            spawnNpcHitImpactEffects(hitMsg);
            sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 24.0f, 0.6f, 0, 0x2A, 0x7D, 0x50);
            if (dealDamageToNpc(probe->obj, *(u16 *)(hitMsg + 6)) <= 0) {
                if (*(u8 **)(hitMsg + 8) != NULL) {
                    probe->vel.v[0] = *(f32 *)(*(u8 **)(hitMsg + 8) + 0xC) * 1.5f;
                    probe->vel.v[1] = *(f32 *)(*(u8 **)(hitMsg + 8) + 0x10) * 1.5f;
                    probe->vel.v[2] = *(f32 *)(*(u8 **)(hitMsg + 8) + 0x14) * 1.5f;
                }
                do {
                    probe->axis[0] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    probe->axis[1] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                    probe->axis[2] = ((f32)(rand() & 0x7F) - 64.0f) * 0.015625f;
                } while (vec3Length(probe->axis) == 0.0f);
                normalize_vector(probe->axis);
                probe->spin = ((f32)(rand() & 0x7F) - 64.0f) / 0.35555556f;
                if (probe->audioOn == 1) {
                    probe->audioOn = 0;
                    sndRemoveEmitter(&probe->audio);
                }
                if (*(u16 *)(hitMsg + 4) != 0xC) {
                    switch (rand() & 3) {
                    case 0:
                        probe->state = 4;
                        probe->deathKind = rand() & 1;
                        buildRandomCameraFacingOrientation(0, debrisVel, 0.0f, 0, 5, 1);
                        spawnOrientedNpc(1, probe, debrisVel, 0, 0.1f, 0.5f, 0.1f, 1.0f);
                        break;
                    case 1:
                        probe->state = 3;
                        probe->delay = 0.5f;
                        probe->vel.v[0] *= 1.5f;
                        probe->vel.v[1] *= 1.5f;
                        probe->vel.v[2] *= 1.5f;
                        spawnRandomScaleEffectDefault(probe);
                        sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 24.0f, 0.4f, 0, 0x24, 0x7D, 0x28);
                        break;
                    case 2:
                        probe->state = 2;
                        spawnRandomScaleEffectDefault(probe);
                        sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 24.0f, 0.4f, 0, 0x24, 0x7D, 0x28);
                        spawnDestructionEffectBurst((f32 *)probe, self->slot, 1.5f, 0.7f, 1.2f, 1.0f);
                        break;
                    case 3:
                        probe->state = 2;
                        spawnRandomScaleEffectDefault(probe);
                        sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 24.0f, 0.4f, 0, 0x24, 0x7D, 0x28);
                        spawnDirectionalDebrisBurst((f32 *)probe, self->slot, 1.5f, 0.4f, 1.2f, 1.0f);
                        break;
                    }
                } else {
                    probe->state = 2;
                    sndAddEmitter(0, (struct SndFVector *)probe, (struct SndFVector *)&probe->vel, 24.0f, 0.4f, 0, 0x24, 0x7D, 0x28);
                }
                unregisterAndFreeNpcSlot(probe->slot8C, self);
                unregisterAndFreeNpcSlot(probe->slot92, self);
                unregisterAndFreeNpcSlot(probe->slot8E, self);
                if (probe->slot90 != 0xFFFF) {
                    unregisterAndFreeNpcSlot(probe->slot90, self);
                }
                linkNpcIntoChain(gNpcCategoryHeads[10], self);
                {
                    u8 *r = probe->rec;
                    datItemSetObjectiveBooleanCount(*(s32 *)(r + 0x78), *(s32 *)(r + 0x7C), *(s32 *)(r + 0x70), *(s32 *)(r + 0x74), *(s32 *)(r + 0x80), *(s32 *)(probe->rec + 0x84));
                }
                tallyMidDetailObject(self);
                setObjectFlagBit4(self);
            }
        }
        if (*(u16 *)hitMsg != 0xFFFF) {
            destroyNpcSlotByIndex(*(u16 *)hitMsg);
        }
        break;
    }
    return 1;
}

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegRlfb);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegRlrb);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegLlrb);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegLlfb);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegRlft);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegRlrt);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegLlrt);

INCLUDE_RODATA("asm/nonmatchings/mission_overlay/npc_probe_droid", strAtAtLegLlft);
