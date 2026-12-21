// Weapon cues: the shots (lasers, missiles, torpedoes, spray bolts) that dispatchCueByCategory spawns as NPCs.
// weaponCueNpcHandler moves a cue (struct CueTracker), homes it (steerHomingCueToTarget), tests it against the
// collision chain every third frame, explodes it and lends it one of four 3D sound nodes; sprayEffectEmitterNpcHandler
// is the sprite-drawn variant. Also the weapon asset loading (loadWeaponsHobObjects: HOBs, lights palette,
// weapon_info), the collision queries (findNpcHitAlongVelocity*, findNpcAlongDirectionRay) and the point light
// spawners (spawnTerrainPointLight*).
#include <stddef.h>
#include "common.h"
#include "main/streamed_voices_3d_audio.h"
#include "PR/ultratypes.h"

struct object_entry;

struct CueAudioNode {
    struct SndEmitter node;
};

u16 gNpcCategoryHeads[0x20];
f32 gRayProbeStep[4];
f32 gRayProbeHit[12];
struct object_entry *gWeaponHobObjects[0xF];
void *gWeaponInfo;
struct CueAudioNode gCueAudioNodes[4];
u8 gCueAudioFreeCount;
u8 gCueAudioFreeStack[4];
u16 gTieBombSprite;
u8 gCueCollisionPhase;
f32 gHomingShotMaxSpeed;
s32 gLightsPalette;

#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"

#include "main/asset_subchunk_loading.h"
#include "main/npc_cues_emitters.h"
#include "main/npc_slots.h"
#include "PR/os.h"
#include "main/math_vec_trig.h"
#include "main/craft_npc_spawning.h"
#include "main/mesh_objects.h"
#include "main/explosion_effects.h"
#include "main/string_utils.h"
#include "main/random_effect_npcs.h"
#include "mission_overlay/song_slots_cues.h"
#include "main/terrain_sampling.h"
#include "main/grid_cell_mesh.h"
#include "factor5_list.h"
#include "levels.h"
#include "main/object_collision.h"
#include "hmp.h"
#include "main/grid_layer.h"
#include "main/player_struct_init.h"
#include "main/dat_file_loading.h"
#include "main/grid_cell_cache.h"
#include "mission_stats.h"
#include "main/matrix_frame_math.h"
#include "main/192E0.h"
#include "main/asset_dma_manifest.h"


u8 weaponLightFrameStarts[16] = {
    0x20,
    0x20,
    0x10,
    0x20,
    0x10,
    0x20,
    0x20,
    0x00,
    0x30,
    0x30,
    0x50,
    0x40,
    0x30,
    0x60,
    0x20,
    0x00,
};

char *weaponHobObjectNames[15] = {
    "red_laser",
    "red_laser",
    "green_laser",
    "red_laser",
    "green_laser",
    "red_laser",
    "red_laser",
    NULL,
    NULL,
    NULL,
    "i_missile",
    "i_missile",
    "ion_laser",
    "ph_torp",
    "i_missile",
};

f32 weaponCueLodDistances[] ={
    0.7f,
    1.2f,
    2.0f,
    4.0f,
    0.0f,
    1.0f,
    0.0f,
};

// DO NOT DELTE ME I AM REQUIRED FOR MATCHING
u32 data_pad_5D220[] = {
    0xC4400000,
    0xC4620000,
};

struct Vec3s {
    f32 x, y, z;
};

struct Blk30 {
    u32 w[12];
};

/* Rows of a cue's frame: position, forward, up, velocity. */
struct CueRows {
    struct Vec3s pos; /* 0x00 */
    struct Vec3s fwd; /* 0x0C */
    struct Vec3s up;  /* 0x18 */
    struct Vec3s vel; /* 0x24 */
};

union CueFrame {
    Mat4x3 m;
    struct CueRows r;
};

/* The state of a weapon cue (laser bolt, missile, torpedo), rs_malloc'ed in message 1. */
struct CueTracker {
    struct MeshInstance mesh; /* 0x00 */
    union CueFrame frame;                 /* 0xB4 */
    f32 scale[3];                         /* 0xE4 */
    f32 age;                              /* 0xF0 */
    f32 lifetime;                         /* 0xF4 */
    u16 owner;                            /* 0xF8 */
    u16 light;                            /* 0xFA: light debris NPC slot */
    u16 strength;                         /* 0xFC */
    u8 kind;                              /* 0xFE: weapon category, 0x40/0x80 flags */
    u8 audio;                             /* 0xFF: audio node index, 0xFF = none */
    struct Vec3s lockFwd;                  /* 0x100 */
    f32 speed;                            /* 0x10C */
    f32 lockConeCos;                           /* 0x110 */
    f32 turnRate;                         /* 0x114 */
    u16 slot;                             /* 0x118 */
    u16 target;                           /* 0x11A */
    u8 active;                            /* 0x11C */
}; // size 0x120


void steerHomingCueToTarget(struct CueTracker *cue, f32 dt) {
    struct Blk30 blk;
    struct Vec3s d;
    f32 axis[3];
    f32 quat[4];
    struct NpcContext *ctx;
    u16 idx;
    f32 lim;
    f32 ang;

    if (cue->active == 1) {
        idx = findActiveNpcInSlotChain(cue->slot, NULL);
        if (idx != 0xFFFF) {
            ctx = getNpcContextByIndex(idx);
            blk = *(struct Blk30 *)ctx->frame;
            if (ctx->mesh != 0) {
                transformMeshPartIntoWorld((struct MeshInstance *)ctx->mesh, (f32 *)&blk);
            }
            d.x = ((f32 *)&blk)[0] - cue->frame.r.pos.x;
            d.y = ((f32 *)&blk)[1] - cue->frame.r.pos.y;
            d.z = ((f32 *)&blk)[2] - cue->frame.r.pos.z;
            vec3Cross(axis, cue->frame.m[1], (f32 *)&d);
            if (vec3Length(axis) > 0.00001f) {
                lim = cue->turnRate * 30.0f * dt;
                normalize_vector((f32 *)&d);
                ang = acosfApprox(vec3Dot((f32 *)&d, cue->frame.m[1])) * 57.29578f;
                if (lim < ang) {
                    ang = lim;
                } else if (ang < -lim) {
                    ang = -lim;
                }
                quatFromAxisAngleSafe(quat, axis, ang);
                rotateVec3ByQuat(quat, cue->frame.m[1], (f32 *)&d);
                cue->frame.r.fwd = d;
                rotateVec3ByQuat(quat, cue->frame.m[2], (f32 *)&d);
                cue->frame.r.up = d;
                orthonormalizeFrame(cue->frame.m);
                if (vec3Dot((f32 *)&cue->lockFwd, cue->frame.m[1]) <= cue->lockConeCos) {
                    cue->active = 0;
                }
            }
            cue->frame.r.vel.x = cue->frame.r.fwd.x * cue->speed;
            cue->frame.r.vel.y = cue->frame.r.fwd.y * cue->speed;
            cue->frame.r.vel.z = cue->frame.r.fwd.z * cue->speed;
        } else {
            cue->active = 0;
        }
    }
}

#include "fp_asm_helpers.h"

struct SprayHit {
    u8 pad00[0x18];
    f32 dist;
    u8 pad1C[0xC];
};

struct SprayHitMsg {
    u16 source;
    u16 owner;
    u16 kind;
    u16 damage;
    void *hit;
};

struct PointLightSpawnMsg {
    f32 x;
    f32 y;
    f32 z;
    f32 radius;
    s16 flags;
    u8 pad12[2];
    s32 frames;
    u8 frameStart;
    u8 frameEnd;
    u8 pad1A[2];
    f32 rate;
};

struct CueSpawnTmpl {
    f32 scale[3];           /* 0x00 */
    union CueFrame *frame;  /* 0x0C: position and orientation of the cue */
    f32 speed;              /* 0x10 */
    s32 type;               /* 0x14 */
    u16 owner;              /* 0x18 */
    s16 withLight;          /* 0x1A: non-zero spawns a point light that follows the cue */
    u16 amount;             /* 0x1C */
};

/* Message 0xB: asks an NPC for its type. */
struct CueTypeQuery {
    u16 unk0;
    s16 type;
    s32 health;
};

struct CueDrawMsg {
    struct UnkRenderCtx *ctx;
};

/* Message 10: set a parameter. */
struct CueSetMsg {
    s16 id;        /* 0x00 */
    u16 target;    /* 0x02 */
    u8 pad04[8];
    f32 turnRate;  /* 0x0C */
    f32 angle;     /* 0x10 */
    u8 pad14[4];
    f32 value;     /* 0x18 */
    u8 flag;       /* 0x1C */
};



extern f32 gAudioListenerPos[3];
extern u8 D_main_bss_80138058[];
void *rs_malloc(u32, u16);
f32 cosf(f32);
void spawnTerrainPointLightColored(f32 *pos, u8 firstFrame);

static inline s32 findNpcInScaledBoxRegionInl(f32 *frame, f32 scale, u16 exclude, u16 chain, f32 *hit) {
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 box[3];
    u16 idx;
    u16 best;
    f32 bestDist;
    u32 obj;

    box[0] = frame[9] * scale;
    box[1] = frame[10] * scale;
    box[2] = frame[11] * scale;
    best = 0xFFFF;
    bestDist = 2.0f;
    idx = findActiveNpcInSlotChain(chain, &iter);
    // original game bug, kept to match: every candidate writes its hit into the caller's buffer hit, so a later,
    // farther hit overwrites the nearest one and the caller pairs `best` with another NPC's hit and part
    // (audit P8-D1-2).
    while (idx != 0xFFFF) {
        if (exclude == 0xFFFF || exclude != idx) {
            obj = getNpcContextByIndex(idx)->mesh;
            if (obj != 0 && findSegmentObjectSphereHit((struct MeshInstance *)obj, (struct Struct3f *)frame, box, (struct SegmentSphereHit *)hit)) {
                if (hit[6] < bestDist) {
                    bestDist = hit[6];
                    best = idx;
                }
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
    return best;
}

s32 weaponCueNpcHandler(struct NpcContext *self, u16 msgId, void *msgData) {
    struct PointLightSpawnMsg tmpl;
    struct SprayHitMsg hmsg;
    struct SprayHit hit;
    struct CueTracker *s;

    s = self->ctx;
    switch (msgId) {
    case 1: {
        struct CueSpawnTmpl *t = msgData;
        u16 player = getPlayerNpcSlot(0);

        switch (gCueCollisionPhase) {
        case 1:
            self->flags |= 0x200;
            break;
        case 2:
            self->flags |= 0x400;
            break;
        }
        gCueCollisionPhase = (gCueCollisionPhase + 1) % 3;
        t->type &= 0x1F;
        switch (t->type) {
        case 1:
        case 4:
        case 5:
            s = self->ctx = rs_malloc(sizeof(*s), 0);
            break;
        }
        createMeshInstanceFromSource(gWeaponHobObjects[t->type], &s->mesh);
        if (t->owner == player) {
            s->mesh.lodDistances = &weaponCueLodDistances[2];
        } else {
            s->mesh.lodDistances = weaponCueLodDistances;
        }
        s->frame = *t->frame;
        s->frame.r.vel.x = s->frame.r.fwd.x * t->speed;
        s->frame.r.vel.y = s->frame.r.fwd.y * t->speed;
        s->frame.r.vel.z = s->frame.r.fwd.z * t->speed;
        s->scale[0] = t->scale[0];
        s->scale[1] = t->scale[1];
        s->scale[2] = t->scale[2];
        self->frame = &s->frame;
        {
            f32 r = sqrtfAsm(s->mesh.object_entry->afloat_list[3]) * s->scale[2];

            s->frame.r.pos.x = t->frame->r.pos.x + s->frame.r.fwd.x * r + s->frame.r.vel.x / 30.0f;
            s->frame.r.pos.y = t->frame->r.pos.y + s->frame.r.fwd.y * r + s->frame.r.vel.y / 30.0f;
            s->frame.r.pos.z = t->frame->r.pos.z + s->frame.r.fwd.z * r + s->frame.r.vel.z / 30.0f;
        }
        s->strength = t->amount;
        s->owner = t->owner;
        s->age = 0.0f;
        s->lifetime = 1.5f;
        if (s->owner == player) {
            s->lifetime = 1.875f;
        }
        s->audio = 0xFF;
        s->kind = t->type;
        switch (s->kind) {
        case 1:
        case 4:
        case 5:
            s->slot = 0xFFFF;
            s->active = 0;
            s->speed = t->speed;
        case 2:
        case 3:
        case 6:
            linkNpcIntoChain(gNpcCategoryHeads[4], self);
            break;
        default:
            linkNpcIntoChain(gNpcCategoryHeads[3], self);
            break;
        }
        if (gCurrentLevel == LEVEL_TALORAAN) {
            t->withLight = 0;
        }
        if (t->withLight != 0) {
            if (s->owner != player && vec3Dot(&weaponCueLodDistances[4], s->frame.m[1]) <= -0.17364810f) {
                struct CueTypeQuery q;

                q.unk0 = 0xFFFF;
                q.type = -1;
                slotDispatcherIter(s->owner, 0xB, &q);
                if (q.type == 0xD) {
                    spawnTerrainPointLightColored(s->frame.m[0], 0xB0);
                }
                s->light = 0xFFFF;
            } else {
                tmpl.x = s->frame.r.pos.x;
                tmpl.y = s->frame.r.pos.y;
                tmpl.z = s->frame.r.pos.z;
                tmpl.radius = 1.3f;
                tmpl.frames = gLightsPalette;
                tmpl.frameStart = weaponLightFrameStarts[s->kind];
                tmpl.frameEnd = weaponLightFrameStarts[s->kind] + 0x10;
                tmpl.rate = 60.0f;
                tmpl.flags = 0x100;
                s->light = spawnNpcOfType(terrainPointLightNpcHandler, &tmpl, 2, self->priority + 10);
            }
        } else {
            s->light = 0xFFFF;
        }
        break;
    }
    case 2:
        switch (s->kind & 0x1F) {
        case 1:
        case 4:
        case 5:
            if (s->slot != 0xFFFF && findActiveNpcInSlotChain(s->slot, NULL) != 0xFFFF) {
                unregisterAndFreeNpcSlot(s->target, getNpcContextByIndex(s->target));
            }
            break;
        }
        if (s->light != 0xFFFF) {
            destroyNpcSlotByIndex(s->light);
        }
        if (s->audio != 0xFF) {
            sndRemoveEmitter(&gCueAudioNodes[s->audio].node);
            gCueAudioFreeStack[gCueAudioFreeCount++] = s->audio;
        }
        break;
    case 3: {
        f32 *dt = msgData;
        u8 explode = 0;
        u8 big = 0;
        u16 found;
        u32 phase;
        s32 k;
        f32 step; /* case-level, not per block: a block-local step changes the float registers */
        s16 excl; /* s16 so the -1 reaches the inline unconverted (li -1, andi hoisted to the loop) */

        s->age += *dt;
        if (s->lifetime <= s->age) {
            if (s->kind & 0x40) {
                /* jumps onto the explode = 1 below: reorg turns this into bnezl with the store in the slot */
                goto boom;
            }
            s->kind &= 0x1F;
            if (s->light != 0xFFFF) {
                destroyNpcSlotByIndex(s->light);
                s->light = 0xFFFF;
            }
            s->scale[2] -= 0.2f;
            if (s->strength >= 2) {
                s->strength--;
            }
            if (s->scale[2] <= 0.0f) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
        }
        phase = gFrameCounter % 3;
        if (phase == 0 && (self->flags & 0x600) == 0) {
            step = *dt * 3.5f;
            excl = s->age < 1.0f ? s->owner : -1;
            found = findNpcInScaledBoxRegionInl(s->frame.m[0], step, excl, gNpcCategoryHeads[0xE], (f32 *)&hit);
            if (found != 0xFFFF) {
                if (hit.dist <= 0.34f) {
                } else if (hit.dist <= 0.67f) {
                    self->flags |= 0x200;
                    found = 0xFFFF;
                } else {
                    self->flags |= 0x400;
                    found = 0xFFFF;
                }
            }
        } else if (phase == 1 && (self->flags & 0x600) == 0x200) {
            step = *dt * 3.5f;
            excl = s->age < 1.0f ? s->owner : -1;
            found = findNpcInScaledBoxRegionInl(s->frame.m[0], step, excl, gNpcCategoryHeads[0xE], (f32 *)&hit);
            if (found != 0xFFFF) {
                if (hit.dist <= 0.34f) {
                } else if (hit.dist <= 0.67f) {
                    self->flags = (self->flags & ~0x200) | 0x400;
                    found = 0xFFFF;
                } else {
                    self->flags &= ~0x600;
                    found = 0xFFFF;
                }
            }
        } else if (phase == 2 && (self->flags & 0x600) == 0x400) {
            step = *dt * 3.5f;
            excl = s->age < 1.0f ? s->owner : -1;
            found = findNpcInScaledBoxRegionInl(s->frame.m[0], step, excl, gNpcCategoryHeads[0xE], (f32 *)&hit);
            if (found != 0xFFFF) {
                if (hit.dist <= 0.34f) {
                } else if (hit.dist <= 0.67f) {
                    self->flags &= ~0x600;
                    found = 0xFFFF;
                } else {
                    self->flags = (self->flags | 0x200) & ~0x400;
                    found = 0xFFFF;
                }
            }
        } else {
            found = 0xFFFF; /* set here, not before the chain, so found and phase share a0 */
        }
        if (found != 0xFFFF) {
            if (s->owner == getPlayerNpcSlot(0)) {
                missionStats.shots_landed++;
            }
            hmsg.source = self->slot;
            hmsg.owner = s->owner;
            hmsg.kind = s->kind & 0x1F;
            hmsg.damage = s->strength;
            hmsg.hit = &hit;
            slotDispatcherIter(found, 5, &hmsg);
            if (hmsg.source == 0xFFFF) {
                spawnRandomScaleEffectDefault(&hit);
                goto sound;
            }
        }
        if (!(s->kind & 0x80)) {
            if (sampleTerrainHeightAtWorldXz(s->frame.r.pos.x, s->frame.r.pos.z, D_main_bss_80138058, 0) <=
                s->frame.r.pos.y) {
            boom:
                explode = 1;
            } else {
                explode = 0;
            }
        }
        if (explode) {
            f32 v[3];

            v[0] = s->frame.r.pos.x - s->frame.r.vel.x * *dt;
            v[1] = s->frame.r.pos.y - s->frame.r.vel.y * *dt;
            v[2] = s->frame.r.pos.z - s->frame.r.vel.z * *dt;
            big = triggerObjectDestructionEffects(v, s->frame.m[1], s->owner, 0);
        sound:
            v[0] = 0.0f;
            v[1] = 0.0f;
            v[2] = 0.0f;
            if (big == 0) {
                sndAddEmitter(NULL, (void *)s->frame.m[0], (void *)v, 24.0f, 0.5f, 0, 0xC, 0x78, 0x1E);
            } else {
                sndAddEmitter(NULL, (void *)s->frame.m[0], (void *)v, 18.0f, 0.5f, 0, 0x74, 0x78, 0x1E);
            }
            destroyNpcSlotByIndex(self->slot);
            return 1;
        }
        k = s->kind & 0x1F;
        if (k == 4 || k == 5 || k == 1) {
            steerHomingCueToTarget(s, *dt);
        }
        s->frame.r.pos.x += s->frame.r.vel.x * *dt;
        s->frame.r.pos.y += s->frame.r.vel.y * *dt;
        s->frame.r.pos.z += s->frame.r.vel.z * *dt;
        if (s->light != 0xFFFF) {
            tmpl.x = s->frame.r.pos.x;
            tmpl.y = s->frame.r.pos.y;
            tmpl.z = s->frame.r.pos.z;
            tmpl.radius = 1.3f;
            tmpl.flags = 1;
            slotDispatcherIter(s->light, 0x1000, &tmpl);
        }
        {
            f32 d;
            f32 d2;

            /* one difference temporary reused for all three axes (register choice) */
            d = s->frame.r.pos.x - gAudioListenerPos[0];
            d2 = d * d;
            d = s->frame.r.pos.y - gAudioListenerPos[1];
            d2 += d * d;
            d = s->frame.r.pos.z - gAudioListenerPos[2];
            d2 += d * d;

            if (s->audio != 0xFF) {
                if (d2 > 2.25f) {
                    sndRemoveEmitter(&gCueAudioNodes[s->audio].node);
                    gCueAudioFreeStack[gCueAudioFreeCount++] = s->audio;
                    s->audio = 0xFF;
                } else {
                    sndUpdateEmitter((void *)&gCueAudioNodes[s->audio], (void *)s->frame.m[0],
                                              (void *)s->frame.m[3], 0x50);
                    return 1;
                }
            } else if (gCueAudioFreeCount != 0 && d2 < 2.25f) {
                s->audio = gCueAudioFreeStack[--gCueAudioFreeCount];
                sndAddEmitterEx((void *)&gCueAudioNodes[s->audio], (void *)s->frame.m[0],
                                        (void *)s->frame.m[3], 1.5f, 0.5f, 0xF, 0x29, 0xA, 0x50, 0x14);
                return 1;
            }
        }
        break;
    }
    case 4:
        buildMat34FromFrameScaled3(s->mesh.meshdef0[0].mtx, s->frame.m, s->scale);
        submitMeshInstanceIfVisible(((struct CueDrawMsg *)msgData)->ctx, &s->mesh, s->frame.m[0], 1.0f);
        return 1;
    case 10: {
        struct CueSetMsg *msg = msgData;

        switch (msg->id) {
        case 1: {
            f32 val = s->strength * msg->value;
            if (val > 65535.0f) {
                val = 65535.0f;
            }
            s->strength = val;
            break;
        }
        case 2:
            if (msg->value != 0.0f) {
                s->lifetime = msg->value / vec3Length(s->frame.m[3]);
            }
            if (msg->flag != 0) {
                s->kind |= 0x80;
                if (msg->flag == 1) {
                    s->kind |= 0x40;
                }
            }
            return 1;
        case 0: {
            s32 kk = s->kind & 0x1F;

            if (kk == 4 || kk == 5 || kk == 1) {
                s->active = 0;
                if (msg->target != 0xFFFF && msg->angle != 0.0f) {
                    if (s->slot == 0xFFFF) {
                        s->slot = allocateNpcSlot(self);
                    }
                    if (s->slot != 0xFFFF) {
                        s->target = linkNpcIntoChain(s->slot, getNpcContextByIndex(msg->target));
                        if (s->target != 0xFFFF) {
                            s->active = 1;
                            s->lockFwd = s->frame.r.fwd;
                            s->lockConeCos = cosf(msg->angle * 0.017453292f);
                            s->turnRate = msg->turnRate;
                        }
                    }
                }
            }
            return 1;
        }
        default:
            return 1;
        }
        break;
    }
    case 11:
        if ((s->kind & 0x1F) == 0xC) {
            ((struct CueTypeQuery *)msgData)->type = 0x1001;
        } else {
            ((struct CueTypeQuery *)msgData)->type = 0x1000;
        }
        break;
    }
    return 1;
}

struct EffectSource {
    u8 pad00[0x90];
    f32 pos[3];
    u8 pad9C[0xD0 - 0x9C];
    f32 radius;
    u8 padD4[2];
    u16 strength;
};

struct NpcEffectMsg {
    u16 source;
    u16 owner;
    u16 kind;
    u16 damage;
    void *hit;
};


void damageNpcsInRadius(struct EffectSource *src, u16 exclude) {
    struct findActiveNpcInSlotChain_arg1 iter;
    struct NpcEffectMsg msg;
    f32 d[3];
    u16 idx;
    u32 obj;
    f32 distSq;
    f32 r;

    msg.source = 0xFFFF;
    msg.owner = 0xFFFF;
    msg.kind = 9;
    msg.hit = 0;
    idx = findActiveNpcInSlotChain(gNpcCategoryHeads[0xE], &iter);
    while (idx != 0xFFFF) {
        if (idx != exclude) {
            obj = getNpcContextByIndex(idx)->mesh;
            if (obj != 0) {
                transformMeshPartIntoWorld((struct MeshInstance *)obj, d);
                d[0] -= src->pos[0];
                d[1] -= src->pos[1];
                d[2] -= src->pos[2];
                r = src->radius;
                distSq = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                if (distSq <= r * r) {
                    msg.damage = src->strength * sqrtfAsm((r - sqrtfAsm(distSq)) / r);
                    slotDispatcherIter(idx, 5, (void *)&msg);
                }
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
}

struct SprayLink {
    struct SprayLink *next;
    struct SprayLink *prev;
};

struct SpraySeg {
    struct SprayLink link; /* 0x00 */
    s16 off[3];            /* 0x08 */
    u8 pad0E[2];
    u16 unk10;             /* 0x10 */
    u16 sprite;             /* 0x12 */
    u8 pad14[0xC];
    f32 sizeX;             /* 0x20 */
    f32 sizeY;             /* 0x24 */
    u16 unk28;             /* 0x28 */
    u16 unk2A;             /* 0x2A */
    u8 r, g, b, a;         /* 0x2C */
}; // size 0x30

struct SprayState {
    struct SpraySeg seg0;    /* 0x00 */
    struct SpraySeg tail[2]; /* 0x30 */
    struct Vec3s pos;        /* 0x90 */
    struct Vec3s trail[2];   /* 0x9C */
    struct Vec3s vel;        /* 0xB4 */
    f32 unkC0[3];            /* 0xC0 */
    f32 age;     /* 0xCC */
    f32 radius;              /* 0xD0 */
    u16 owner;               /* 0xD4 */
    u16 strength;            /* 0xD6 */
    u8 kind;                 /* 0xD8 */
    u8 done;                 /* 0xD9 */
}; // size 0xDC

struct SpraySrc {
    struct Vec3s pos;
    u8 pad0C[0x24 - 0x0C];
    struct Vec3s vel;
};

struct SprayInitMsg {
    f32 size;                /* 0x00 */
    u8 pad04[8];
    struct SpraySrc *src;    /* 0x0C */
    u8 pad10[7];
    u8 kind;                 /* 0x17 */
    u16 owner;               /* 0x18 */
    u8 pad1A[2];
    u16 strength;            /* 0x1C */
};

struct SprayListOwner {
    u8 pad00[offsetof(struct meshdef1, facegroup_pointer)];
    struct SprayLink *head;
};

struct SprayDrawMsg {
    void *ctx;
    void *pad04[5];
    f32 cam[3];                  /* 0x18 */
    u8 pad24[0x48 - 0x24];
    struct SprayListOwner *list; /* 0x48 */
};

struct SprayParamMsg {
    s16 id;
    u16 type;
    u8 pad04[0x14];
    f32 value; /* 0x18 */
};

struct SprayProbe {
    struct Vec3s pos;
    s32 unk0C;
    s32 unk10;
    f32 unk14;
    s32 unk18;
    s32 unk1C;
    s32 unk20;
    struct Vec3s dir;
};

extern u8 gCinematicActive;

/*
 * Case 1 reads gTieBombSprite and gNpcCategoryHeads[4] through a one-member struct cast. The target orders
 * these loads as if they could alias the stores to the new state block (gcc's MEM_IN_STRUCT rule): they are
 * aggregate members in the original. gNpcCategoryHeads[4] is the NPC slot pool element
 * (formerly D_main_bss_80139568); gTieBombSprite sits in
 * this file's cue state block at 0x80139730..0x80139743.
 */
s32 sprayEffectEmitterNpcHandler(struct NpcContext *self, u16 msgId, void *msgData) {
    struct SprayHit hit;
    f32 v[3];
    struct SprayProbe probe;
    struct SprayState *s;
    s16 excl;
    u16 found;
    s32 i;

    s = (struct SprayState *)self->ctx;
    switch (msgId) {
    case 1: {
        struct SprayInitMsg *msg = msgData;

        s = self->ctx = rs_malloc(sizeof(*s), 0);
        s->seg0.unk10 = 0x300;
        s->seg0.r = 0xFF;
        s->seg0.g = 0xFF;
        s->seg0.b = 0xFF;
        s->seg0.a = 0xFF;
        s->seg0.off[0] = s->seg0.off[1] = s->seg0.off[2] = 0;
        s->seg0.unk28 = s->seg0.unk2A = 0;
        s->seg0.sprite = ((struct { u16 v; } *)&gTieBombSprite)->v;
        s->seg0.sizeX = s->seg0.sizeY = msg->size;
        s->vel = msg->src->vel;
        s->unkC0[0] = msg->size;
        s->pos.x = msg->src->pos.x + s->vel.x / 30.0f;
        s->pos.y = msg->src->pos.y + s->vel.y / 30.0f;
        s->pos.z = msg->src->pos.z + s->vel.z / 30.0f;
        s->tail[0] = s->seg0;
        s->tail[1] = s->seg0;
        s->trail[0] = s->pos;
        s->trail[1] = s->pos;
        s->tail[0].sizeX = s->seg0.sizeX * 1.1f;
        s->tail[0].sizeY = s->seg0.sizeY * 1.1f;
        s->tail[0].a = 0xC0;
        s->unkC0[1] = s->unkC0[0];
        s->tail[1].sizeX = s->seg0.sizeX * 1.2f;
        s->tail[1].sizeY = s->seg0.sizeY * 1.2f;
        s->tail[1].a = 0x60;
        s->unkC0[2] = s->unkC0[0];
        s->strength = msg->strength;
        s->owner = msg->owner;
        s->age = 0.0f;
        s->kind = msg->kind;
        s->radius = 2.5f;
        s->done = 0;
        linkNpcIntoChain(((struct { u16 v; } *)&gNpcCategoryHeads[4])->v, self);
        return 1;
    }
    case 2:
        if (s->done) {
            rs_memset(v, 0, 0xC);
            spawnScaledOrientedEffectTriple((f32 *)&s->pos, 1.0f);
            if (s->kind == 8) {
                sndAddEmitter(0, (struct SndFVector *)&s->pos, (struct SndFVector *)v, 24.0f, 0.4f, 0, 0x21, 0x78, 0x50);
            } else {
                sndAddEmitter(0, (struct SndFVector *)&s->pos, (struct SndFVector *)v, 24.0f, 0.4f, 0, 0x6E, 0x78, 0x50);
            }
            return 1;
        }
        break;
    case 3: {
        f32 dt = *(f32 *)msgData;

        s->pos.x += s->vel.x * dt;
        s->pos.y += s->vel.y * dt;
        s->pos.z += s->vel.z * dt;
        v[0] = s->trail[0].x - s->pos.x;
        v[1] = s->trail[0].y - s->pos.y;
        v[2] = s->trail[0].z - s->pos.z;
        s->trail[0].x = s->pos.x + v[0] * 0.1f;
        s->trail[0].y = s->pos.y + v[1] * 0.1f;
        s->trail[0].z = s->pos.z + v[2] * 0.1f;
        v[0] = s->trail[1].x - s->trail[0].x;
        v[1] = s->trail[1].y - s->trail[0].y;
        v[2] = s->trail[1].z - s->trail[0].z;
        s->trail[1].x = s->trail[0].x + v[0] * 0.1f;
        s->trail[1].y = s->trail[0].y + v[1] * 0.1f;
        s->trail[1].z = s->trail[0].z + v[2] * 0.1f;
        s->vel.y += dt * 12.0f;
        probe.pos = s->pos;
        probe.dir = s->vel;
        probe.unk18 = 0;
        probe.unk1C = 0;
        probe.unk20 = 0;
        probe.unk0C = 0;
        probe.unk10 = 0;
        probe.unk14 = 1.0f;
        excl = -1;
        if (s->age < 1.0f) {
            excl = s->owner;
        }
        found = findNpcInScaledBoxRegionInl((f32 *)&probe, *(f32 *)msgData, excl, gNpcCategoryHeads[0xE], (f32 *)&hit);
        if (found != 0xFFFF) {
            struct SprayHitMsg hmsg;

            if (gCinematicActive == 0 && s->owner == getPlayerNpcSlot(0)) {
                missionStats.shots_landed++;
            }
            hmsg.source = self->slot;
            hmsg.owner = s->owner;
            hmsg.kind = s->kind;
            hmsg.damage = s->strength;
            hmsg.hit = &hit;
            slotDispatcherIter(found, 5, &hmsg);
            s->done = 1;
        } else {
            f32 h = sampleTerrainHeightAtWorldXz(s->pos.x, s->pos.z, D_main_bss_80138058, 0);

            if (!(h <= s->pos.y)) {
                break;
            }
            s->pos.y = h;
            if (isTerrainCellBlockedAtWorldXz(s->pos.x, s->pos.z, D_main_bss_80138058) == 1) {
                spawnWaterSprayDebrisAndBurst((f32 *)&s->pos, 0.6f, 1.2f, 1.0f, 2.0f, 0.5f);
            }
        }
        if (s->radius > 0.0f) {
            damageNpcsInRadius((struct EffectSource *)s, found);
        }
        s->done = 1;
        destroyNpcSlotByIndex(self->slot);
        return 1;
    }
    case 4: {
        struct SprayDrawMsg *msg = msgData;

        if (isSphereInViewFrustum(msg->ctx, 0, &s->pos, 0.5f, NULL)) {
            s->seg0.off[0] = (s->pos.x - msg->cam[0]) * 256.0f;
            s->seg0.off[1] = (s->pos.y - msg->cam[1]) * 256.0f;
            s->seg0.off[2] = (s->pos.z - msg->cam[2]) * 256.0f;
            {
                struct SprayLink *head = msg->list->head;
                s->seg0.link.next = head;
                if (head != NULL) {
                    head->prev = &s->seg0.link;
                }
                s->seg0.link.prev = NULL;
                msg->list->head = &s->seg0.link;
            }
            for (i = 0; i < 2; i++) {
                s->tail[i].off[0] = (s->trail[i].x - msg->cam[0]) * 256.0f;
                s->tail[i].off[1] = (s->trail[i].y - msg->cam[1]) * 256.0f;
                s->tail[i].off[2] = (s->trail[i].z - msg->cam[2]) * 256.0f;
                {
                    struct SprayLink *head = msg->list->head;
                    s->tail[i].link.next = head;
                    if (head != NULL) {
                        head->prev = (struct SprayLink *)&s->tail[i];
                    }
                    s->tail[i].link.prev = NULL;
                    msg->list->head = (struct SprayLink *)&s->tail[i];
                }
            }
        }
        return 1;
    }
    case 10: {
        struct SprayParamMsg *msg = msgData;

        switch (msg->id) {
        case 1: {
            f32 val = s->strength * msg->value;
            if (val > 65535.0f) {
                val = 65535.0f;
            }
            s->strength = val;
            break;
        }
        case 6:
            s->radius = msg->value;
            break;
        default:
            return 1;
        }
        break;
    }
    case 11:
        ((struct SprayParamMsg *)msgData)->type = 0x1005;
        break;
    }
    return 1;
}

extern u8 gCinematicActive;
extern s32 gMissionDifficulty;
s32 guidedEffectNpcHandler(struct NpcContext *, u16, void *);
s32 sprayEffectEmitterNpcHandler(struct NpcContext *, u16, void *);
s32 weaponCueNpcHandler(struct NpcContext *, u16, void *);

#define CUE_TBL(n) (((u16 *)gWeaponInfo)[gMissionDifficulty + (n)])

s32 dispatchCueByCategory(s32 kind, u16 owner, f32 *frame, f32 *scale, s32 withLight, f32 speed, f32 amountScale) {
    struct CueSpawnTmpl tmpl;
    npc_update handler;
    u16 ret;
    u8 cat;

    if (gCinematicActive == 0 && owner == getPlayerNpcSlot(0)) {
        missionStats.shots_fired++;
    }
    tmpl.speed = speed;
    tmpl.frame = (union CueFrame *)frame;
    tmpl.type = kind;
    tmpl.owner = owner;
    tmpl.withLight = withLight;
    /* The `if (gCinematicActive == 0) func_mission_overlay_800EFD6C(0xFA)` in cases 9, 6, 11 and 2-5 is
       repeated in the source: the target has four separate calls, each falling into its own case's setup. */
    switch (kind) {
    case 9:
        if (gCinematicActive == 0) {
            func_mission_overlay_800EFD6C(0xFA);
        }
    case 8:
        tmpl.amount = CUE_TBL(8);
        tmpl.scale[0] = tmpl.scale[1] = tmpl.scale[2] = 0.1f;
        break;
    case 6:
        if (gCinematicActive == 0) {
            func_mission_overlay_800EFD6C(0xFA);
        }
        tmpl.scale[0] = scale[0] * 0.25f;
        tmpl.scale[1] = scale[1] * 0.25f;
        tmpl.scale[2] = scale[2] * 0.25f;
        tmpl.amount = CUE_TBL(4);
        break;
    case 11:
        if (gCinematicActive == 0) {
            func_mission_overlay_800EFD6C(0xFA);
        }
    case 10:
        tmpl.amount = CUE_TBL(0xC);
        tmpl.scale[0] = tmpl.scale[1] = tmpl.scale[2] = 0.25f;
        break;
    case 14:
        tmpl.amount = CUE_TBL(0xC);
        tmpl.scale[0] = scale[0] * 0.25f;
        tmpl.scale[1] = scale[1] * 0.25f;
        tmpl.scale[2] = scale[2] * 0.25f;
        break;
    case 13:
        tmpl.amount = CUE_TBL(0x14);
        tmpl.scale[0] = tmpl.scale[1] = tmpl.scale[2] = 0.25f;
        break;
    case 12:
        tmpl.amount = CUE_TBL(0x10);
        goto common;
    case 2:
    case 3:
    case 4:
    case 5:
        if (gCinematicActive == 0) {
            func_mission_overlay_800EFD6C(0xFA);
        }
    default:
        if (owner == getPlayerNpcSlot(0)) {
            tmpl.amount = CUE_TBL(0x1C);
        } else {
            tmpl.amount = CUE_TBL(0);
        }
    common:
        if (scale != NULL) {
            tmpl.scale[0] = scale[0] * 0.25f;
            tmpl.scale[1] = scale[1] * 0.25f;
            tmpl.scale[2] = scale[2] * 0.25f;
        } else {
            tmpl.scale[0] = tmpl.scale[1] = tmpl.scale[2] = 0.25f;
        }
        break;
    }
    tmpl.amount = tmpl.amount * amountScale;
    switch (kind) {
    case 11:
        ret = spawnNpcOfType(guidedEffectNpcHandler, &tmpl, 2, 0xC);
        break;
    case 10:
    case 13:
    case 14:
        ret = spawnNpcOfType(guidedEffectNpcHandler, &tmpl, 2, 0x23);
        break;
    case 9:
        ret = spawnNpcOfType(sprayEffectEmitterNpcHandler, &tmpl, 4, 0xC);
        break;
    case 8:
        ret = spawnNpcOfType(sprayEffectEmitterNpcHandler, &tmpl, 4, 0x23);
        break;
    case 12:
        ret = spawnNpcOfType(weaponCueNpcHandler, &tmpl, 2, 0x23);
        break;
    case 4:
    case 5:
        ret = spawnNpcOfType(weaponCueNpcHandler, &tmpl, 4, 0xC);
        break;
    case 1:
        ret = spawnNpcOfType(weaponCueNpcHandler, &tmpl, 4, 0x23);
        break;
    default:
        cat = 0xC;
        handler = weaponCueNpcHandler;
        if (kind == 0) {
            cat = 0x23;
        }
        ret = spawnNpcOfType(handler, &tmpl, 2, cat);
        break;
    }
    return ret;
}

INCLUDE_RODATA("asm/nonmatchings/main/npc_cues_emitters", tieBombSpriteName);

extern char tieBombSpriteName[];
extern s32 gDataManifestSlot;
void rs64_weapon_info_swap(void *info, u32 size);
extern OSId gMainLoopWorkerId;
void *rs_malloc(u32, u16);
void initGuidedSoundFreeList(void);
void *load_asset(char *);

void loadWeaponsHobObjects(void) {
    s32 i;
    s32 asset;
    u8 *p;

    load_hmt_and_hob("weapons", NULL, 0, 0);
    for (i = 0; i < 15; i++) {
        if (weaponHobObjectNames[i] != NULL) {
            gWeaponHobObjects[i] = getHobObjectByName((char *)weaponHobObjectNames[i]);
            gWeaponHobObjects[i]->meshdef0->inner.meshdef1_pointer->flags |= 0x10000;
        } else {
            gWeaponHobObjects[i] = NULL;
        }
    }
    gTieBombSprite = loadAndRelocateAsset(tieBombSpriteName, NULL, 0);
    loadExplosionTextures();
    gLightsPalette = (s32)rs_malloc(0x400, 0);
    asset = findAssetAcrossSegments(gMainLoopWorkerId, NULL, gDataManifestSlot, "lights_PAL", 1);
    setupAssetDma(gMainLoopWorkerId, NULL, (void *)asset, 0, 0x400, (void *)gLightsPalette);
    teardownAssetDma(gMainLoopWorkerId, (void *)asset);
    i = 3;
    p = &gCueAudioFreeStack[i];
    do {
        *p-- = i--;
    } while (i >= 0);
    i = 4;
    gCueAudioFreeCount = i;
    initGuidedSoundFreeList();
    gWeaponInfo = load_asset("weapon_info");
    rs64_weapon_info_swap(gWeaponInfo, get_asset_size_extra(gDataManifestSlot, "weapon_info"));
    gCueCollisionPhase = 0;
    gHomingShotMaxSpeed = 0.5f;
}

u16 findNpcHitAlongVelocity(f32 *frame, f32 scale, u16 exclude, u16 chain, f32 *hit) {
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 box[3];
    u16 idx;
    u16 best;
    f32 bestDist;
    u32 obj;

    box[0] = frame[9] * scale;
    box[1] = frame[10] * scale;
    box[2] = frame[11] * scale;
    best = 0xFFFF;
    bestDist = 2.0f;
    idx = findActiveNpcInSlotChain(chain, &iter);
    // original game bug, kept to match: every candidate writes its hit into the caller's buffer hit, so a later,
    // farther hit overwrites the nearest one and the caller pairs `best` with another NPC's hit and part
    // (audit P8-D1-2).
    while (idx != 0xFFFF) {
        if (exclude == 0xFFFF || exclude != idx) {
            obj = getNpcContextByIndex(idx)->mesh;
            if (obj != 0 && findSegmentObjectSphereHit((struct MeshInstance *)obj, (struct Struct3f *)frame, box, (struct SegmentSphereHit *)hit)) {
                if (hit[6] < bestDist) {
                    bestDist = hit[6];
                    best = idx;
                }
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
    return best;
}

u16 findNpcHitAlongVelocityExcluding(f32 *frame, u16 skip, f32 scale, s32 exclude, u16 chain, void *hit) {
    u16 excl = exclude; /* callers pass the excluded index as an int */
    struct findActiveNpcInSlotChain_arg1 iter;
    f32 box[3];
    u16 idx;
    u32 obj;

    box[0] = frame[9] * scale;
    box[1] = frame[10] * scale;
    box[2] = frame[11] * scale;
    idx = findActiveNpcInSlotChain(chain, &iter);
    while (idx != 0xFFFF) {
        if (idx != skip && (excl == 0xFFFF || excl != idx)) {
            obj = getNpcContextByIndex(idx)->mesh;
            if (obj != 0 && findSegmentObjectSphereHit((struct MeshInstance *)obj, (struct Struct3f *)frame, box, hit)) {
                return idx;
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
    return 0xFFFF;
}

void rs_free(void *);

void freeEffectAssetBuffers(void) {
    rs_free(gWeaponInfo);
    rs_free((void *)gLightsPalette);
}

void spawnTerrainPointLight(f32 *pos) {
    struct PointLightSpawnMsg tmpl;

    tmpl.x = pos[0];
    tmpl.y = pos[1] - 1.0f;
    tmpl.z = pos[2];
    tmpl.frames = gLightsPalette;
    tmpl.frameEnd = 0x10;
    tmpl.radius = 6.0f;
    tmpl.frameStart = 0;
    tmpl.flags = 0x300;
    tmpl.rate = 20.0f;
    spawnNpcOfType(terrainPointLightNpcHandler, &tmpl, 2, 15);
}

void spawnTerrainPointLightColored(f32 *pos, u8 firstFrame) {
    struct PointLightSpawnMsg tmpl;

    tmpl.x = pos[0];
    tmpl.y = pos[1] - 1.0f;
    tmpl.z = pos[2];
    tmpl.frameStart = firstFrame;
    tmpl.frames = gLightsPalette;
    tmpl.frameEnd = firstFrame + 0x10;
    tmpl.radius = 6.0f;
    tmpl.flags = 0x300;
    tmpl.rate = 20.0f;
    spawnNpcOfType(terrainPointLightNpcHandler, &tmpl, 2, 15);
}

void loadTieBombSprite(void) {
    gTieBombSprite = loadAndRelocateAsset(tieBombSpriteName, NULL, 0U);
}

struct RayCaster {
    u8 pad00[4];
    f32 pos[3];
    f32 dir[3];
    u8 pad1C[0xB6 - 0x1C];
    u16 selfIdx;
};


s32 findNpcAlongDirectionRay(struct RayCaster *ray, s32 unused UNUSED, f32 *hitPos, u16 chain) {
    struct findActiveNpcInSlotChain_arg1 iter;
    u16 idx;
    u32 obj;

    gRayProbeStep[0] = ray->dir[0] * 0.5f;
    gRayProbeStep[1] = ray->dir[1] * 0.5f;
    gRayProbeStep[2] = ray->dir[2] * 0.5f;
    if (gRayProbeStep[0] == 0.0f && gRayProbeStep[1] == 0.0f && gRayProbeStep[2] == 0.0f) {
        return 0;
    }
    idx = findActiveNpcInSlotChain(chain, &iter);
    while (idx != 0xFFFF) {
        if (ray->selfIdx != idx) {
            obj = getNpcContextByIndex(idx)->mesh;
            if (obj != 0 && findSegmentObjectSphereHit((struct MeshInstance *)obj, (struct Struct3f *)ray->pos, gRayProbeStep, (struct SegmentSphereHit *)gRayProbeHit)) {
                hitPos[0] = gRayProbeHit[3];
                hitPos[1] = gRayProbeHit[4];
                hitPos[2] = gRayProbeHit[5];
                return 1;
            }
        }
        idx = revalidateNpcSlotIterator(&iter);
    }
    return 0;
}

INCLUDE_ASM("asm/nonmatchings/main/npc_cues_emitters", fake_func_8005EE64);
