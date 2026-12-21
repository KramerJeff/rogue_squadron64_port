// Guided weapon effects (missiles, torpedoes): the NPC handler guidedEffectNpcHandler spawns the projectile mesh and
// its smoke trail, steers it toward a target slot chain (steerOrientationTowardTarget), plays the lock-on tone and
// the flight sound, detects hits and terrain impact, and on expiry can burst into 7 trail puffs (emitTrailPuffAndCue).
// Main struct: GuidedEffect, the per-NPC context. The 4 flight-sound nodes are a small pool (gGuidedSoundNodes with
// the free stack gGuidedSoundFreeList), reset by initGuidedSoundFreeList.
#include "common.h"

#include "main/guided_effect_npcs.h"
#include "main/npc_slots.h"
#include "main/192E0.h"
#include "main/matrix_frame_math.h"
#include "mission_overlay/npc_actor_helpers.h"
#include "main/npc_cues_emitters.h"
#include "main/math_vec_trig.h"
#include "main/streamed_voices_3d_audio.h"
#include "PR/ultratypes.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/random_effect_npcs.h"
#include "main/grid_cell_mesh.h"
#include "main/mesh_objects.h"
#include "main/terrain_sampling.h"
#include "main/object_collision.h"
#include "main/craft_npc_spawning.h"
#include "main/random_effect_npcs.h"
#include "main/debris_npcs.h"
#include "mission_stats.h"
#include "common_variables.h"
#include "PR/os.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"


#include "fp_asm_helpers.h"

typedef AimConeVec3 GuidedVec3;

/* Rows of the effect's frame: position, forward, up, velocity. */
typedef struct {
    GuidedVec3 pos; /* 0x00 */
    GuidedVec3 dir; /* 0x0C */
    GuidedVec3 up;  /* 0x18 */
    GuidedVec3 vel; /* 0x24 */
} GuidedRows;

typedef union {
    Mat4x3 m;
    GuidedRows r;
} GuidedFrame;

/* A 3D audio node (0x44 bytes). */
typedef struct {
    struct SndEmitter node;     /* 0x00 */
} GuidedAudioNode;

/* The state of a guided weapon effect (missile, torpedo), the context of guidedEffectNpcHandler. */
typedef struct {
    struct MeshInstance *mesh; /* 0x00 */
    GuidedFrame frame;                     /* 0x04 */
    GuidedVec3 scale;                      /* 0x34 */
    f32 age;                               /* 0x40 */
    u16 owner;                             /* 0x44 */
    u16 trail;                             /* 0x46: trail debris NPC slot */
    u16 strength;                          /* 0x48 */
    s16 type;                              /* 0x4A: weapon category */
    u16 targetChain;                       /* 0x4C: slot chain that holds the target */
    u16 targetLink;                        /* 0x4E */
    u8 homing;                             /* 0x50 */
    u8 homingArmed;                        /* 0x51 */
    u8 expired;                            /* 0x52 */
    u8 avoidTerrain;                       /* 0x53 */
    f32 lifetime;                          /* 0x54 */
    f32 speed;                             /* 0x58 */
    f32 accel;                             /* 0x5C */
    f32 steerTimer;                        /* 0x60 */
    f32 steerPeriod;                       /* 0x64 */
    f32 turnRate;                          /* 0x68 */
    f32 maxSpeed;                          /* 0x6C */
    f32 homingDelay;                       /* 0x70 */
    f32 beepTimer;                         /* 0x74 */
    u16 event;                             /* 0x78: spawnTrailNpc NPC, sent action 12 on expiry */
    u8 lockWarning;                        /* 0x7A: the target is the player */
    u8 lockToneOn;                         /* 0x7B */
    GuidedAudioNode lockTone;              /* 0x7C */
    u8 audio;                              /* 0xC0: flight sound node index, 0xFF = none */
    u8 puffOnExpire;                       /* 0xC1: type 0xE: burst into 7 cues when it expires */
    u8 unkC2;                              /* 0xC2: set by message 10 id 5, not read here */
    u8 burst;                              /* 0xC3: aim that burst at NPC targets */
} GuidedEffect; // size 0xC4

/* The pool of flight sound nodes and the stack of free node indices. */
GuidedAudioNode gGuidedSoundNodes[4];
u8 gGuidedSoundFreeCount;
u8 gGuidedSoundFreeList[4];

extern u8 D_main_bss_80138058[];

void steerOrientationTowardTarget(GuidedEffect *s, f32 *target, f32 dt) {
    f32 toTarget[3];
    GuidedVec3 newDir;
    f32 turnAxis[3];
    f32 turnQuat[4];
    f32 probe[3];
    f32 pitchQuat[4];
    f32 flatDir[3];
    f32 worldUp[3];
    f32 pitchAxis[3];
    f32 targetDist;
    f32 lim;
    f32 ang;

    lim = 0.0f;
    s->steerTimer = s->steerTimer - dt;
    if (s->steerTimer <= lim) {
        s->steerTimer = s->steerPeriod;
        toTarget[0] = target[0] - s->frame.r.pos.v[0];
        toTarget[1] = target[1] - s->frame.r.pos.v[1];
        toTarget[2] = target[2] - s->frame.r.pos.v[2];
        if (s->lockWarning != 0) {
            f32 dist = vec3Length(toTarget); /* needed to match: the compare uses the call result, targetDist is a copy */

            targetDist = dist;
            s->beepTimer = s->beepTimer - dt;
            if (dist > 6.0f) {
                if (s->beepTimer <= lim) {
                    if (s->lockToneOn == 1) {
                        s->lockToneOn = 0;
                        sndRemoveEmitter(&s->lockTone.node);
                    }
                    s->beepTimer = targetDist / 25.0f;
                    sndAddEmitter(NULL, (struct SndFVector *)s->frame.m[0],
                                     (struct SndFVector *)s->frame.m[3], 24.0f, 0.1f, 0, 0x40, 0x7F, 0x28);
                }
            } else {
                s->beepTimer = lim;
                if (s->lockToneOn == 0) {
                    s->lockToneOn = 1;
                    sndAddEmitterEx((struct SndEmitter *)&s->lockTone, (struct SndFVector *)s->frame.m[0],
                                            (struct SndFVector *)s->frame.m[3], 24.0f, 0.1f, 7, 0x41, 1, 0x7F, 0x28);
                }
            }
        }
        if (vec3Length(toTarget) < 4.0f) {
            s->avoidTerrain = 0;
        }
        vec3NormalizeInto(newDir.v, toTarget);
        vec3Cross(turnAxis, s->frame.m[1], newDir.v);
        if (vec3Length(turnAxis) > 0.00001f) {
            lim = s->turnRate * 30.0f * dt;
            ang = acosfApprox(vec3Dot(newDir.v, s->frame.m[1])) * 57.29578f;
            if (ang > lim) {
                ang = lim;
            } else if (ang < -lim) {
                ang = -lim;
            }
            quatFromAxisAngleSafe(turnQuat, turnAxis, ang);
            rotateVec3ByQuat(turnQuat, s->frame.m[1], newDir.v);
            s->frame.r.dir = newDir;
            rotateVec3ByQuat(turnQuat, s->frame.m[2], newDir.v);
            s->frame.r.up = newDir;
            orthonormalizeFrame(s->frame.m);
        }
        if (s->avoidTerrain == 1) {
            probe[0] = s->frame.r.pos.v[0] + ((s->frame.r.vel.v[0] == 0.0f) ? 0.0f : 1.0f / s->frame.r.vel.v[0] * 4.0f) * (dt * 30.0f);
            probe[1] = s->frame.r.pos.v[1] + ((s->frame.r.vel.v[1] == 0.0f) ? 0.0f : 1.0f / s->frame.r.vel.v[1] * 4.0f) * (dt * 30.0f);
            probe[2] = s->frame.r.pos.v[2] + ((s->frame.r.vel.v[2] == 0.0f) ? 0.0f : 1.0f / s->frame.r.vel.v[2] * 4.0f) * (dt * 30.0f);
            if (sampleTerrainHeightAtWorldXz(probe[0], probe[2], D_main_bss_80138058, 0) - s->frame.r.pos.v[1] < 0.1f) {
                lim = (s->turnRate + 2.0f) * s->speed * (dt * 30.0f);
                flatDir[0] = s->frame.r.dir.v[0];
                flatDir[1] = 0.0f;
                flatDir[2] = s->frame.r.dir.v[2];
                worldUp[0] = 0.0f;
                worldUp[1] = 1.0f;
                worldUp[2] = 0.0f;
                normalize_vector(flatDir);
                vec3Cross(pitchAxis, worldUp, flatDir);
                if (vec3Length(pitchAxis) > 0.000001f) {
                    if (lim < 0.0f) {
                        ang = -15.0f;
                        quatFromAxisAngleSafe(pitchQuat, pitchAxis, (lim < ang) ? ang : lim);
                        rotateVec3ByQuat(pitchQuat, s->frame.m[1], newDir.v);
                        s->frame.r.dir = newDir;
                        rotateVec3ByQuat(pitchQuat, s->frame.m[2], newDir.v);
                        s->frame.r.up = newDir;
                        orthonormalizeFrame(s->frame.m);
                    } else if (lim > 0.0f) {
                        ang = 15.0f;
                        quatFromAxisAngleSafe(pitchQuat, pitchAxis, (lim > ang) ? ang : lim);
                        rotateVec3ByQuat(pitchQuat, s->frame.m[1], newDir.v);
                        s->frame.r.dir = newDir;
                        rotateVec3ByQuat(pitchQuat, s->frame.m[2], newDir.v);
                        s->frame.r.up = newDir;
                        orthonormalizeFrame(s->frame.m);
                    }
                }
            }
        }
    }
    s->accel = s->accel + 0.4f;
    s->speed = s->speed + s->accel;
    if (s->speed > s->maxSpeed) {
        s->speed = s->maxSpeed;
    }
    s->frame.r.vel.v[0] = s->frame.r.dir.v[0] * s->speed;
    s->frame.r.vel.v[1] = s->frame.r.dir.v[1] * s->speed;
    s->frame.r.vel.v[2] = s->frame.r.dir.v[2] * s->speed;
    s->frame.r.pos.v[0] = s->frame.r.pos.v[0] + s->frame.r.vel.v[0] * dt;
    s->frame.r.pos.v[1] = s->frame.r.pos.v[1] + s->frame.r.vel.v[1] * dt;
    s->frame.r.pos.v[2] = s->frame.r.pos.v[2] + s->frame.r.vel.v[2] * dt;
}

/* Turns the expired effect back toward level flight and lets it fall. */
void levelOrientationToReferenceAxis(GuidedEffect *s, f32 dt) {
    GuidedVec3 worldUp = { { 0.0f, 1.0f, 0.0f } };
    f32 q[4];
    GuidedVec3 cr;
    f32 ang;
    f32 x;
    f32 y;

    ang = acosfApprox(vec3Dot(worldUp.v, s->frame.m[1])) * 57.29578f;
    if (1.0f < fabsfAsm(ang)) {
        vec3Cross(cr.v, s->frame.m[1], worldUp.v);
        if (vec3Length(cr.v) > 0.00001f) {
            if (ang < 0.0f) {
                quatFromAxisAngle(q, cr.v, (ang < -15.0f) ? -15.0f : ang);
            } else if (ang > 0.0f) {
                quatFromAxisAngle(q, cr.v, (ang > 15.0f) ? 15.0f : ang);
            }
            rotateVec3ByQuat(q, s->frame.m[1], cr.v);
            s->frame.r.dir = cr;
            rotateVec3ByQuat(q, s->frame.m[2], cr.v);
            s->frame.r.up = cr;
            orthonormalizeFrame(s->frame.m);
        }
    }
    x = s->frame.r.dir.v[0] * s->speed;
    y = s->frame.r.dir.v[1] * s->speed;
    s->accel = s->accel + 0.4f;
    s->frame.r.vel.v[0] = x;
    s->frame.r.vel.v[1] = y + s->accel;
    s->frame.r.vel.v[2] = s->frame.r.dir.v[2] * s->speed;
    s->frame.r.pos.v[0] = s->frame.r.pos.v[0] + (s->frame.r.vel.v[0] * dt);
    s->frame.r.pos.v[1] = s->frame.r.pos.v[1] + (s->frame.r.vel.v[1] * dt);
    s->frame.r.pos.v[2] = s->frame.r.pos.v[2] + (s->frame.r.vel.v[2] * dt);
}

typedef AimConeVec3 TrailVec3;

typedef struct {
    u8 b[5];
} TrailTargetTypes;

typedef struct {
    s16 cmd;
    u16 arg;
    s32 zero;
    f32 a;
    f32 b;
    f32 c;
    u8 flag;
    u8 pad15[0x20 - 0x15];
} TrailCueCmd;

typedef struct {
    TrailVec3 pos;
    TrailVec3 dir;
    TrailVec3 up;
    TrailVec3 fwd;
} TrailCue;

typedef struct {
    TrailTargetTypes types;
    struct UnkAimCone aim;
} TrailTargetQuery;

f32 gGuidedEffectLodDistances[4] = { 2.0f, 0.5f, 0.5f, 0.5f };

static const TrailTargetTypes kTrailTargetTypes = { { 0x1F, 5, 6, 7, 0xFF } };

static inline s32 findTrailPuffTargets(GuidedEffect *obj, u16 *hits, TrailTargetQuery *query) {
    s32 n;
    s32 i;

    query->types = kTrailTargetTypes;
    {
        f32 *src = obj->frame.r.pos.v;
        query->aim.pos.v[0] = src[0];
        query->aim.pos.v[1] = src[1];
        query->aim.pos.v[2] = src[2];
    }
    query->aim.dir = obj->frame.r.dir;
    query->aim.angleDeg = 35.0f;
    query->aim.maxRange = 35.0f;
    query->aim.minRange = 0.0f;
    query->aim.slotTypes = query->types.b;
    query->aim.self = 0xFFFF;
    query->aim.skipFlagged = 1;
    n = acquireNpcTargetsInAimCone(&query->aim);
    if (n > 0) {
        struct UnkAimCone *aim = &query->aim;

        /* repeat the hits to fill all 7 entries */
        for (i = 0; n < 7; i++, n++) {
            aim->ids[n] = aim->ids[i];
        }
    }
    zmemcpy(hits, query->aim.ids, 0xE);
    return n;
}

s32 emitTrailPuffAndCue(GuidedEffect *obj, f32 dt UNUSED) {
    u16 hits[7];
    s32 i;
    s32 slot;
    /* the target's emit locals reuse the target query's stack space */
    union {
        TrailTargetQuery query;
        struct {
            TrailCueCmd cmd;
            f32 q0[4];
            f32 q1[4];
            f32 q2[4];
            f32 cr[3];
            u8 unused8C[0x1C]; /* frame space the code never touches */
        } emit;
    } u;
    TrailCue cue;

    if (obj->burst == 0 || findTrailPuffTargets(obj, hits, &u.query) == 0) {
        obj->burst = 0;
    }
    u.emit.cmd.zero = 0;
    u.emit.cmd.flag = 1;
    u.emit.cmd.a = 15.0f;
    u.emit.cmd.b = 10.0f;
    u.emit.cmd.c = 7.5f;
    cue.pos = obj->frame.r.pos;
    for (i = 0; i < 7; i++) {
        if (i == 0) {
            cue.dir = obj->frame.r.dir;
            cue.up = obj->frame.r.up;
            cue.fwd = cue.dir;
            vec3Cross(u.emit.cr, obj->frame.r.up.v, obj->frame.r.dir.v);
            quatFromAxisAngle(u.emit.q0, u.emit.cr, 6.25f);
        } else {
            quatFromAxisAngle(u.emit.q1, obj->frame.r.dir.v, i * 60.0f);
            quatMultiply(u.emit.q1, u.emit.q0, u.emit.q2);
            rotateVec3ByQuat(u.emit.q2, obj->frame.r.dir.v, cue.dir.v);
            rotateVec3ByQuat(u.emit.q2, obj->frame.r.up.v, cue.up.v);
            cue.fwd = cue.dir;
        }
        slot = dispatchCueByCategory(0xA, obj->owner, cue.pos.v, &gGuidedEffectLodDistances[1], 0, obj->speed, 1.0f);
        if (obj->burst != 0) {
            u.emit.cmd.cmd = 0;
            u.emit.cmd.arg = hits[i];
            slotDispatcherIter(slot, 0xA, &u.emit.cmd);
        }
        u.emit.cmd.cmd = 5;
        slotDispatcherIter(slot, 0xA, &u.emit.cmd);
    }

    return 1;
}

/* The spawn template dispatchCueByCategory (main/npc_cues_emitters) passes in message 1. */
typedef struct {
    GuidedVec3 scale;    /* 0x00 */
    GuidedFrame *frame;  /* 0x0C: position and orientation of the launcher */
    f32 speed;           /* 0x10 */
    s32 type;            /* 0x14 */
    u16 owner;           /* 0x18 */
    s16 unk1A;           /* 0x1A */
    u16 amount;          /* 0x1C */
} GuidedSpawnTmpl;

/* The template of terrainPointLightNpcHandler (the smoke trail); also its message 0x1000. */
typedef struct {
    f32 posX;
    f32 posY;
    f32 posZ;
    f32 unk0C;
    s16 unk10;
    u8 pad12[2];
    s32 unk14;
    u8 unk18;
    u8 unk19;
    u8 pad1A[2];
    f32 unk1C;
} GuidedTrailTmpl;

typedef struct {
    u8 pad00[0x28];
} GuidedHit;

/* Message 5 sent to the NPC that was hit. */
typedef struct {
    u16 projectile;  /* the projectile NPC slot; set to 0xFFFF by the target to make it explode */
    u16 owner;
    u16 weaponType;
    u16 strength;
    GuidedHit *hit;
} GuidedHitMsg;

/* Message 5 received: hit by a projectile. */
typedef struct {
    u16 projectile; /* 0x00 */
    u8 pad02[6];
    void *hit;      /* 0x08 */
} GuidedHurtMsg;

typedef struct {
    struct UnkRenderCtx *ctx;
} GuidedDrawMsg;

/* Message 10: set a parameter. */
typedef struct {
    s16 id;            /* 0x00 */
    u16 target;        /* 0x02 */
    f32 steerPeriod;   /* 0x04 */
    f32 lifetime;      /* 0x08 */
    f32 maxSpeed;      /* 0x0C */
    f32 turnRate;      /* 0x10 */
    u8 avoidTerrain;   /* 0x14 */
    u8 pad15[3];
    f32 value;         /* 0x18 */
} GuidedSetMsg;

/* Message 11: asks an NPC for its type. */
typedef struct {
    u16 unk0;
    s16 type;
} GuidedTypeQuery;

extern s32 gLightsPalette;
extern f32 gAudioListenerPos[3];

s32 guidedEffectNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    GuidedTrailTmpl tmpl;
    f32 vec[3];
    GuidedHit hit;
    GuidedHitMsg hmsg;
    GuidedEffect *s;

    s = self->ctx;
    switch (msg) {
    case 1: {
        GuidedSpawnTmpl *t = arg;
        GuidedFrame *src;
        u8 *pal;

        s->mesh = instantiateHobObjectByName((char *)weaponHobObjectNames[t->type]);
        s->mesh->lodDistances = gGuidedEffectLodDistances;
        self->frame = &s->frame;
        self->mesh = (u32)s->mesh;
        src = t->frame;
        s->scale = t->scale;
        s->frame.r.dir = src->r.dir;
        s->frame.r.up = src->r.up;
        s->frame.r.vel.v[0] = src->r.dir.v[0] * t->speed;
        s->frame.r.vel.v[1] = src->r.dir.v[1] * t->speed;
        s->frame.r.vel.v[2] = src->r.dir.v[2] * t->speed;
        {
            f32 r = sqrtfAsm(s->mesh->object_entry->afloat_list[3]) * s->scale.v[2];

            s->frame.r.pos.v[0] = src->r.pos.v[0] + src->r.dir.v[0] * r + s->frame.r.vel.v[0] / 30.0f;
            s->frame.r.pos.v[1] = src->r.pos.v[1] + src->r.dir.v[1] * r + s->frame.r.vel.v[1] / 30.0f;
            s->frame.r.pos.v[2] = src->r.pos.v[2] + src->r.dir.v[2] * r + s->frame.r.vel.v[2] / 30.0f;
        }
        s->speed = vec3Length(s->frame.m[3]);
        s->accel = 0.0f;
        s->strength = t->amount;
        s->owner = t->owner;
        s->age = 0.0f;
        s->homingDelay = 0.2f;
        s->type = t->type;
        s->targetChain = 0xFFFF;
        s->homingArmed = 0;
        s->homing = 0;
        s->expired = 0;
        s->steerTimer = 0.0f;
        s->steerPeriod = 0.0f;
        s->avoidTerrain = 1;
        if (s->type == 0xE) {
            s->lifetime = 0.2f;
            s->puffOnExpire = 1;
        } else {
            s->lifetime = 3.0f;
            s->puffOnExpire = 0;
        }
        if (gCinematicActive != 0) {
            s->lifetime = 0.8f;
        }
        s->audio = 0xFF;
        s->unkC2 = 0;
        s->burst = 0;
        s->lockWarning = 0;
        s->lockToneOn = 0;
        s->beepTimer = 0.0f;
        s->maxSpeed = s->turnRate = 5.0f;
        tmpl.posX = s->frame.r.pos.v[0];
        tmpl.posY = s->frame.r.pos.v[1];
        tmpl.posZ = s->frame.r.pos.v[2];
        tmpl.unk0C = 1.3f;
        tmpl.unk14 = gLightsPalette;
        tmpl.unk18 = weaponLightFrameStarts[s->type];
        tmpl.unk19 = weaponLightFrameStarts[s->type] + 0x10;
        tmpl.unk1C = 60.0f;
        tmpl.unk10 = 0x100;
        s->trail = spawnNpcOfType(terrainPointLightNpcHandler, &tmpl, 2, self->priority + 10);
        switch (s->type) {
        case 0xA:
        case 0xE:
            pal = gParticlePalette + 0x140;
            linkNpcIntoChain(gNpcCategoryHeads[3], self);
            break;
        case 0xD:
            pal = gParticlePalette + 0x180;
            linkNpcIntoChain(gNpcCategoryHeads[3], self);
            break;
        default:
            pal = gParticlePalette + 0x160;
            linkNpcIntoChain(gNpcCategoryHeads[4], self);
            break;
        }
        linkNpcIntoChain(gNpcCategoryHeads[0xE], self);
        vec[0] = vec[1] = 0.0f;
        vec[2] = -0.1f;
        s->event = spawnTrailNpc(self->slot, 0.03f, 0xC, vec, pal, 0, 1);
        break;
    }
    case 2:
        if (s->trail != 0xFFFF) {
            destroyNpcSlotByIndex(s->trail);
        }
        if (s->lockToneOn == 1) {
            s->lockToneOn = 0;
            sndRemoveEmitter(&s->lockTone.node);
        }
        if (s->audio != 0xFF) {
            sndRemoveEmitter(&gGuidedSoundNodes[s->audio].node);
            gGuidedSoundFreeList[gGuidedSoundFreeCount++] = s->audio;
        }
        if (s->homing == 1 && s->targetChain != 0xFFFF && findActiveNpcInSlotChain(s->targetChain, NULL) != 0xFFFF) {
            unregisterAndFreeNpcSlot(s->targetLink, getNpcContextByIndex(s->targetLink));
        }
        releaseMeshInstance(s->mesh);
        return 1;
    case 3: {
        f32 dt = *(f32 *)arg;
        u16 found;
        u16 idx;

        s->age += dt;
        if (s->homingDelay <= s->age && s->homingArmed == 1) {
            s->homing = 1;
        }
        if (s->expired == 0) {
            if (s->age >= s->lifetime) {
                s->expired = 1;
                s->accel = 0.0f;
                if (s->lockToneOn == 1) {
                    s->lockToneOn = 0;
                    sndRemoveEmitter(&s->lockTone.node);
                }
                if (s->event != 0xFFFF) {
                    sendSlotActionTwelve(s->event);
                }
                if (s->puffOnExpire != 0) {
                    emitTrailPuffAndCue(s, dt);
                    destroyNpcSlotByIndex(self->slot);
                    return 1;
                }
            }
            if (s->homing == 0 || s->targetChain == 0xFFFF) {
            integrate:
                s->frame.r.pos.v[0] += s->frame.r.vel.v[0] * dt;
                s->frame.r.pos.v[1] += s->frame.r.vel.v[1] * dt;
                s->frame.r.pos.v[2] += s->frame.r.vel.v[2] * dt;
            } else if ((idx = findActiveNpcInSlotChain(s->targetChain, NULL)) != 0xFFFF) {
                struct NpcContext *npc = getNpcContextByIndex(idx);

                if (npc->mesh != 0) {
                    GuidedFrame blk = *(GuidedFrame *)npc->frame;

                    transformMeshPartIntoWorld((struct MeshInstance *)npc->mesh, blk.m[0]);
                    steerOrientationTowardTarget(s, blk.m[0], dt);
                } else {
                    steerOrientationTowardTarget(s, npc->frame, dt);
                }
            } else {
                /* The target is gone: fly straight on. This block between the steering calls and the join keeps
                 * jump2 from cross-jumping the two steerOrientationTowardTarget calls. */
                s->homing = 0;
                goto integrate;
            }
            found = findNpcHitAlongVelocityExcluding(s->frame.m[0], self->slot, dt,
                                                          s->age < 1.0f ? s->owner : -1, gNpcCategoryHeads[0xE], &hit);
            if (found != 0xFFFF) {
                if (s->owner == getPlayerNpcSlot(0)) {
                    missionStats.shots_landed++;
                }
                hmsg.projectile = self->slot;
                hmsg.owner = s->owner;
                hmsg.weaponType = s->type;
                hmsg.strength = s->strength;
                hmsg.hit = &hit;
                slotDispatcherIter(found, 5, &hmsg);
                if (hmsg.projectile == 0xFFFF) {
                    goto explode;
                }
            }
        } else {
            levelOrientationToReferenceAxis(s, dt);
        }
        {
            f32 h = sampleTerrainHeightAtWorldXz(s->frame.r.pos.v[0], s->frame.r.pos.v[2], D_main_bss_80138058, 0);

            if (h <= s->frame.r.pos.v[1]) {
                f32 v[3];

                s->frame.r.pos.v[1] = h;
            explode:
                v[0] = 0.0f;
                v[1] = 0.0f;
                v[2] = 0.0f;
                spawnRandomScaleEffectDefault(s->frame.m[0]);
                sndAddEmitter(NULL, (struct SndFVector *)s->frame.m[0], (struct SndFVector *)v, 24.0f, 0.5f, 0,
                                 0x21, 0x7D, 0x50);
                spawnTerrainPointLight(s->frame.m[0]);
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
        }
        if (s->trail != 0xFFFF) {
            tmpl.posX = s->frame.r.pos.v[0];
            tmpl.posY = s->frame.r.pos.v[1];
            tmpl.posZ = s->frame.r.pos.v[2];
            tmpl.unk0C = 1.3f;
            tmpl.unk10 = 1;
            slotDispatcherIter(s->trail, 0x1000, &tmpl);
        }
        {
            f32 d;
            f32 d2;

            d = s->frame.r.pos.v[0] - gAudioListenerPos[0];
            d2 = d * d;
            d = s->frame.r.pos.v[1] - gAudioListenerPos[1];
            d2 += d * d;
            d = s->frame.r.pos.v[2] - gAudioListenerPos[2];
            d2 += d * d;

            if (s->audio != 0xFF) {
                if (d2 > 2.25f) {
                    sndRemoveEmitter(&gGuidedSoundNodes[s->audio].node);
                    gGuidedSoundFreeList[gGuidedSoundFreeCount++] = s->audio;
                    s->audio = 0xFF;
                } else {
                    sndUpdateEmitter((struct SndEmitter *)&gGuidedSoundNodes[s->audio],
                                              (struct SndFVector *)s->frame.m[0], (struct SndFVector *)s->frame.m[3], 0x50);
                    return 1;
                }
            } else if (gGuidedSoundFreeCount != 0 && d2 < 2.25f) {
                s->audio = gGuidedSoundFreeList[--gGuidedSoundFreeCount];
                sndAddEmitterEx((struct SndEmitter *)&gGuidedSoundNodes[s->audio],
                                        (struct SndFVector *)s->frame.m[0], (struct SndFVector *)s->frame.m[3],
                                        1.5f, 0.5f, 0xF, 0x33, 0xA, 0x50, 0x14);
                return 1;
            }
        }
        break;
    }
    case 4:
        buildMat34FromFrameScaled3(s->mesh->meshdef0[0].mtx, s->frame.m, s->scale.v);
        submitMeshInstanceIfVisible(((GuidedDrawMsg *)arg)->ctx, s->mesh, s->frame.m[0], 1.0f);
        if (s->lockToneOn != 0) {
            sndUpdateEmitter((struct SndEmitter *)&s->lockTone, (struct SndFVector *)s->frame.m[0],
                                      (struct SndFVector *)s->frame.m[3], 0x28);
            return 1;
        }
        break;
    case 10: {
        GuidedSetMsg *m = arg;

        switch (m->id) {
        case 0:
            if (s->type == 0xE) {
                s->burst = 1;
                break;
            }
            if (m->target != 0xFFFF) {
                if (s->targetChain == 0xFFFF) {
                    s->targetChain = allocateNpcSlot(self);
                }
                if (s->targetChain != 0xFFFF) {
                    s->targetLink = linkNpcIntoChain(s->targetChain, getNpcContextByIndex(m->target));
                    if (s->targetLink == 0xFFFF) {
                        break;
                    }
                    s->homingArmed = 1;
                    s->steerPeriod = m->steerPeriod;
                    if (m->lifetime != 0.0f) {
                        s->lifetime = m->lifetime;
                    } else {
                        s->lifetime = 12.0f;
                    }
                    if (m->avoidTerrain < 2) {
                        s->avoidTerrain = m->avoidTerrain;
                    } else {
                        s->avoidTerrain = 1;
                    }
                    if (m->maxSpeed > 0.0f) {
                        s->maxSpeed = m->maxSpeed;
                    }
                    if (m->turnRate >= 0.0f) {
                        s->turnRate = m->turnRate;
                    }
                    if (m->target == getPlayerNpcSlot(0)) {
                        s->lockWarning = 1;
                        break;
                    }
                }
            }
            return 1;
        case 3:
            s->maxSpeed = m->value;
        case 1: {
            f32 val = s->strength * m->value;

            if (val > 65535.0f) {
                val = 65535.0f;
            }
            s->strength = val;
            break;
        }
        case 4:
            s->homingDelay = m->value;
            break;
        case 5:
            s->unkC2 = 1;
            break;
        }
        break;
    }
    case 5:
        if (s->type == 0xB) {
            GuidedHurtMsg *m = arg;

            if (m->hit != NULL) {
                spawnExplosionSprite(m->hit, 0.4f);
            }
            sndAddEmitter(NULL, (struct SndFVector *)s->frame.m[0], (struct SndFVector *)s->frame.m[0], 20.0f,
                             0.4f, 0, 0x22, 0x78, 0x50);
            if (m->projectile != 0xFFFF) {
                destroyNpcSlotByIndex(m->projectile);
            }
            /* needed to match: break here, return 1 at the two other destroy sites in message 3. With all three
             * the same, jump2 merges this copy into the first one; this way the other two merge into this one. */
            destroyNpcSlotByIndex(self->slot);
            break;
        }
        return 1;
    case 11:
        switch (s->type) {
        case 0xA:
        case 0xB:
            ((GuidedTypeQuery *)arg)->type = 0x1002;
            break;
        case 0xD:
            ((GuidedTypeQuery *)arg)->type = 0x1003;
            break;
        case 0xE:
            ((GuidedTypeQuery *)arg)->type = 0x1004;
            break;
        default:
            return 1;
        }
        break;
    }
    return 1;
}

void initGuidedSoundFreeList(void) {
    s32 i;
    u8 *entry;

    i = 3;
    entry = &gGuidedSoundFreeList[i];
    for (; i >= 0; i--) {
        *entry-- = i;
    }
    gGuidedSoundFreeCount = 4;
}

/* garbage words in the alignment padding after the last literal */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        ".word 0x8E420030, 0x8E630010\n"
        ".section .text\n");
#endif
