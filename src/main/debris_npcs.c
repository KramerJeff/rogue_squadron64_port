// Effect NPCs and mesh glows. npcDebris1Update is a bouncing "debris1" chunk with a smoke emitter
// (spawnDebris1Npc, spawnDebrisSmokeEmitter); shockwaveNpcHandler a growing, spinning, fading shockwave mesh
// (shockwaveMeshNames; spawnOrientedNpc and its wrappers); trailNpcHandler a ribbon trail of up to 8
// segments behind an NPC (spawnTrailNpc, spawnAttachPointTrailNpc; gTrailRenderNodeTemplate).
// The GlowNode functions (createMeshGlows, advanceMeshGlowBlink, queueMeshGlowsForDraw, releaseMeshGlows) put
// blinking light glows on a mesh's "glw*" attach points. loadSfxAsset sets up the trail template and glow tables.
#include "common.h"
#include "game_settings.h"
#include "main/display_list_builder.h"

#include "main/random_numbers.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/debris_npcs.h"
#include "PR/os.h"
#include "PR/ultratypes.h"
#include "main/main_game_loop.h"
#include "main/npc_spawn_groups.h"
#include "common_types.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/scene_slots.h"
#include "levels.h"
#include "main/random_effect_npcs.h"
#include "main/mesh_objects.h"
#include "main/craft_npc_spawning.h"
#include "main/npc_spawn_groups.h"
#include "main/explosion_effects.h"
#include "main/terrain_sampling.h"
#include "main/192E0.h"
#include "main/matrix_frame_math.h"
#include "player.h"

void rs_free(void *);
void *rs_malloc(u32, u16);

#include "npc_common.h"

extern struct UnkSfxRoot gTrailRenderNodeTemplate;
extern s32 gActiveTrailCount;
extern u8 gGlowMatrixFreeCount;
extern u8 *gGlowMatrixFreeList;
extern void *gGlowMatrixCache;
extern u16 glowBlinkPhaseRates[][4];

struct UnkBurstVec3 {
    f32 x, y, z;
};

struct UnkBurstVariantTemplate {
    f32 cullRadius;
    struct UnkBurstVec3 pos;
    f32 velX;
    f32 velY;
    f32 velZ;
    f32 speedJitter;
    f32 spreadAxisAX;
    f32 spreadAxisAY;
    f32 spreadAxisAZ;
    f32 spreadAxisBX;
    f32 spreadAxisBY;
    f32 spreadAxisBZ;
    f32 posSpread;
    s16 spreadAngleA;
    s16 spreadAngleB;
    f32 spawnRate;
    f32 spawnRateJitter;
    f32 spawnRateDecay;
    f32 lifetime;
    f32 lifetimeJitter;
    f32 drag;
    f32 unk58;
    f32 unk5C;
    s32 childHandler;
    u32 sprites;
    u32 palette;
    u8 spriteCount;
    u8 paletteCount;
    s16 animRate;
    s16 startSize;
    s16 endSize;
    s16 particleCount;
    s32 meshFlags;
    u16 flags;
};


u16 spawnDebrisSmokeEmitter(u16 attachSlot, void *origin, f32 arg2, f32 arg3, f32 arg4) {
    struct UnkBurstVariantTemplate tmpl;
    struct UnkBurstVec3 target;
    u16 idx;
    f32 zero;

    initEmitterTemplate((struct NpcCtxInit *)&tmpl, origin, 0);
    tmpl.sprites = (u32)(uintptr_t)(gExplosionTextures);
    tmpl.spriteCount = 11;
    tmpl.animRate = 0x1E00;
    tmpl.paletteCount = 0x10;
    tmpl.palette = (u32)(uintptr_t)(gParticlePalette + 0x40);
    tmpl.flags |= 0x18;
    if (arg2 < 0.0f) {
        tmpl.spriteCount = 20;
        arg2 = -arg2;
        tmpl.animRate = 0;
        tmpl.palette = 0;
        tmpl.paletteCount = 0;
        tmpl.flags &= ~0x10;
    }
    tmpl.startSize = (u32)(arg4 * 0.125f * 256.0f);
    tmpl.endSize = (u32)(arg4 / 6.0f * 256.0f);
    tmpl.spreadAngleA = 0;
    tmpl.spreadAngleB = 0;
    tmpl.spawnRate = arg3;
    tmpl.lifetime = arg2;
    tmpl.unk58 = 1.0f;
    zero = 0.0f;
    tmpl.velZ = zero;
    tmpl.velX = zero;
    tmpl.velY = zero;
    tmpl.posSpread = zero;
    tmpl.drag = 0.8f;
    tmpl.meshFlags |= 0x09000000;
    idx = spawnParticleEmitter(&tmpl);
    if (attachSlot != 0xFFFF) {
        target.x = zero;
        target.z = zero;
        target.y = zero;
        attachEmitterToNpc(idx, attachSlot, (struct UnkTargetVec3Words *)&target, zero);
    }
    return idx;
}

struct DebrisVec3 {
    f32 v[3];
};

struct Debris1Args {
    struct DebrisVec3 *pos;
    struct DebrisVec3 *vel;
    f32 smokeLifetime;
    f32 smokeRate;
    f32 size;
};


struct Debris1State {
    struct DebrisVec3 pos;
    struct DebrisVec3 fwd;
    struct DebrisVec3 up;
    struct DebrisVec3 vel;
    struct MeshInstance *mesh;
    struct DebrisVec3 axis;
    f32 spin;
    f32 airTime;
    f32 bounce;
    f32 gravity;
    f32 drag;
    f32 lifetime;
    f32 meshScale;
    u16 emitter;
};

struct DebrisGroundInfo {
    f32 point[3];
    Vec3f normal;
    u8 pad18[0x10];
};

struct DebrisVisArg {
    struct UnkRenderCtx *renderCtx;
};

extern u8 D_main_bss_80138058[];

s32 npcDebris1Update(struct NpcContext *self, u16 msg, void *arg) {
    struct Debris1State *s;
    struct DebrisVec3 dir;
    struct DebrisGroundInfo ground;
    Vec4f q;
    f32 dt;
    f32 e;
    f32 speed;
    f32 dot;
    f32 twiceDot;
    f32 f;

    s = (struct Debris1State *)self->ctx;
    switch (msg) {
        case 1:
            s->pos = *((struct Debris1Args *)arg)->pos;
            s->vel = *((struct Debris1Args *)arg)->vel;
            s->fwd = s->vel;
            f = *(volatile f32 *)s->fwd.v; // volatile pair keeps the fwd.x load above the fwd.z store (needed to match)
            *(volatile f32 *)&s->fwd.v[2] = 0.0f;
            speed = s->fwd.v[2]; // reusing speed here gives it the priority it needs for $f4 in case 3 (needed to match)
            if (f == speed) {
                s->fwd.v[0] = speed;
                s->fwd.v[1] = speed;
                s->fwd.v[2] = 1.0f;
                s->spin = 360.0f;
            } else {
                s->spin = normalize_vector(s->fwd.v) * 360.0f;
            }
            s->up.v[0] = 0.0f;
            s->up.v[2] = 0.0f;
            s->up.v[1] = 1.0f;
            self->frame = (void *)s;
            s->axis.v[0] = -s->vel.v[2];
            s->axis.v[1] = 0.0f;
            s->axis.v[2] = s->vel.v[0];
            if (s->axis.v[0] == 0.0f && s->axis.v[2] == 0.0f) {
                s->axis.v[0] = 1.0f;
            }
            normalize_vector(s->axis.v);
            s->drag = 0.0f;
            s->airTime = 0.0f;
            s->gravity = 4.0f;
            s->bounce = 0.5f;
            s->lifetime = 2.0f;
            s->meshScale = ((struct Debris1Args *)arg)->size * 0.05f;
            if (s->meshScale < 0.0f || !(rand() & 3)) {
                if (s->meshScale < 0.0f) {
                    ((struct Debris1Args *)arg)->size = -((struct Debris1Args *)arg)->size;
                }
                s->gravity = 0.0f;
                s->mesh = NULL;
                s->drag = 0.8f;
                s->lifetime *= 0.5f;
            } else {
                s->mesh = instantiateHobObjectByName("debris1");
            }
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            f = ((struct Debris1Args *)arg)->smokeLifetime;
            s->emitter = spawnDebrisSmokeEmitter(self->slot, self->frame, s->mesh == NULL ? -f : f, ((struct Debris1Args *)arg)->smokeRate,
                                              ((struct Debris1Args *)arg)->size);
            break;
        case 2:
            if (s->mesh != NULL) {
                releaseMeshInstance(s->mesh);
            }
            return 1;
        case 3:
            dt = *(f32 *)arg;
            if (s->lifetime >= 0.0f) {
                s->lifetime -= dt;
                if (s->lifetime < 0.0f) {
                    destroyNpcSlotByIndex(self->slot);
                    return 1;
                }
            }
            s->airTime += dt;
            if (sampleTerrainHeightAtWorldXz(s->pos.v[0], s->pos.v[2], D_main_bss_80138058, (f32 *)&ground) < s->pos.v[1]) {
                if (isTerrainCellBlockedAtWorldXz(s->pos.v[0], s->pos.v[2], 0) == 1) {
                    triggerObjectDestructionEffects(s->pos.v, s->fwd.v, 0xFFFF, 0);
                    s->lifetime = 0.0f;
                    break;
                }
                speed = vec3NormalizeInto(dir.v, s->vel.v);
                dot = dir.v[0] * ground.normal[0] + dir.v[1] * ground.normal[1] + dir.v[2] * ground.normal[2];
                twiceDot = dot + dot;
                e = 0.0f;
                if (twiceDot > e) {
                    if (s->airTime < 0.25f && s->vel.v[0] * s->vel.v[0] + s->vel.v[2] * s->vel.v[2] < 0.2f * 0.2f) {
                        speed = e;
                    }
                    speed *= s->bounce;
                    s->airTime = 0.0f;
                    if (speed < 0.01f) {
                        s->vel.v[0] = s->vel.v[1] = s->vel.v[2] = s->airTime;
                    } else if (s->lifetime < s->airTime && (e = s->airTime) <= (s->lifetime += 1.0f)) {
                        s->lifetime = e;
                        break;
                    } else {
                        s->vel.v[0] = (dir.v[0] - twiceDot * ground.normal[0]) * speed;
                        s->vel.v[1] = (dir.v[1] - twiceDot * ground.normal[1]) * speed;
                        s->vel.v[2] = (dir.v[2] - twiceDot * ground.normal[2]) * speed;
                    }
                }
            }
            s->pos.v[0] += s->vel.v[0] * dt;
            s->pos.v[1] += s->vel.v[1] * dt;
            s->pos.v[2] += s->vel.v[2] * dt;
            s->vel.v[1] += s->gravity * dt;
            s->vel.v[0] -= s->vel.v[0] * s->drag * dt;
            s->vel.v[1] -= s->vel.v[1] * s->drag * dt;
            s->vel.v[2] -= s->vel.v[2] * s->drag * dt;
            quatFromAxisAngle(q, s->axis.v, s->spin * dt);
            dir = s->fwd;
            rotateVec3ByQuat(q, dir.v, s->fwd.v);
            dir = s->up;
            rotateVec3ByQuat(q, dir.v, s->up.v);
            orthonormalizeFrame((f32 (*)[3])s);
            return 1;
        case 4:
            if (s->mesh != NULL) {
                buildMat34FromFrame(s->mesh->meshdef0[0].mtx, (f32 (*)[3])s, s->meshScale);
                submitMeshInstanceIfVisible(((struct DebrisVisArg *)arg)->renderCtx, s->mesh, s->pos.v, 1.0f);
            }
            break;
    }
    return 1;
}

char *shockwaveMeshNames[4] = {
    "shock_sml",
    "shock_big",
    "shock_sph",
    "shock_sph",
};
u16 glowBlinkPhaseRates[19][4] = {
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x0800, 0x0C00, 0x0180, 0x0C00 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x1000, 0x0C00, 0x0100, 0x0C00 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000 },
};
struct Color4b glowColors[19] = {
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0x3C, 0x3C, 0xFF },
    { 0xFF, 0x3C, 0x3C, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0x3C, 0x3C, 0xFF },
    { 0xBE, 0xFF, 0xBE, 0xFF },
    { 0xFF, 0xFF, 0x00, 0xFF },
    { 0xFF, 0x3C, 0x3C, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xF5, 0xF5, 0xFF, 0xFF },
    { 0xFF, 0xFF, 0x3C, 0xFF },
    { 0xF5, 0xF5, 0xFF, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0x3C, 0x3C, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
    { 0xFF, 0xFF, 0xFF, 0xFF },
};
f32 glowScales[19] = {
    0.8f,
    0.1875f,
    0.1875f,
    0.25f,
    0.25f,
    0.1875f,
    0.5f,
    0.25f,
    0.25f,
    0.5f,
    0.6f,
    9.0f,
    0.25f,
    2.1f,
    0.25f,
    0.1875f,
    0.9f,
    0.03f,
    0.3f,
};
f32 glowCameraOffsets[19] = {
    0.3f,
    0.1f,
    0.0f,
    0.1f,
    0.3f,
    0.3f,
    0.1f,
    0.3f,
    0.3f,
    0.3f,
    0.3f,
    1.0f,
    0.1f,
    1.0f,
    0.3f,
    0.3f,
    0.4f,
    0.1f,
    0.3f,
};

struct UnkMtxBlock {
    Mat4x3 m;
};

struct UnkOrientedNpcArgs {
    struct UnkMtxBlock *frame;
    struct Color4b *color;
    s32 flags;
    f32 startScale;
    f32 endScale;
    f32 duration;
};


struct UnkOrientedNpcState {
    struct MeshInstance *mesh;
    struct UnkMtxBlock frame;
    struct Color4b color;
    s32 flags;
    f32 baseScale;
    f32 scaleRange;
    f32 life;
    f32 fadeRate;
    f32 spinRate;
    f32 spinAngle;
};

struct UnkVisBucketArg {
    struct UnkRenderCtx *renderCtx;
};


f32 sinf(f32);

#define ONH_ARG ((struct UnkOrientedNpcArgs *)arg)

s32 shockwaveNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    struct UnkOrientedNpcState *s;
    struct UnkVisBucketArg *vis;
    Vec3f pos;
    Mat4x3 rot;
    f32 (*r)[3];
    f32 dt;
    f32 scale;

    s = (struct UnkOrientedNpcState *)self->ctx;
    switch (msg) {
        case 1:
            s->frame = *ONH_ARG->frame;
            self->frame = (void *)&s->frame;
            s->flags = ONH_ARG->flags;
            s->mesh = instantiateNamedMeshInstance(shockwaveMeshNames[s->flags & 0xFF]);
            s->mesh->meshdef1[0].flags = (s->mesh->meshdef1[0].flags & 0xF03FFFFF) | 0x09000000;
            s->baseScale = ONH_ARG->startScale;
            s->scaleRange = ONH_ARG->endScale - ONH_ARG->startScale;
            s->life = 1.0f;
            s->spinRate = 640.0f;
            s->spinAngle = 0.0f;
            s->fadeRate = 1.0f / ONH_ARG->duration;
            if (ONH_ARG->color == NULL) {
                s->color.r = 0xFF;
                s->color.g = 0xFF;
                s->color.b = 0xFF;
            } else {
                s->color = *ONH_ARG->color;
            }
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            return 1;
        case 2:
            releaseMeshInstance(s->mesh);
            return 1;
        case 3:
            dt = *(f32 *)arg;
            s->life -= dt * s->fadeRate;
            if (s->life <= 0.0f) {
                destroyNpcSlotByIndex(self->slot);
                return 1;
            }
            s->spinAngle += s->spinRate * dt;
            break;
        case 4:
            vis = arg;
            s->color.a = s->life * 255.0f;
            applyRgbaTintToMeshVertices(s->mesh, (struct rgba *)&s->color);
            if ((s->flags & 0xFF) == 2) {
                u16 *tex = (u16 *)gExplosionTextures;
                remapMeshFaceMaterial(s->mesh->meshdef1, 0xFFFF,
                                              tex[(s32)((1.0f - s->life) * 20.0f)]);
            } else if ((s->flags & 0xFF) == 3) {
                remapMeshFaceMaterial(s->mesh->meshdef1, 0xFFFF,
                                              gIonExplosionTextures[(s32)((1.0f - s->life) * 6.0f)]);
            }
            if (!(s->flags & 0x8000)) {
                scale = s->baseScale + sinf((1.0f - s->life) * 3.1415927f * 0.5f) * s->scaleRange;
            } else if (s->life > 0.5f) {
                scale = s->baseScale + sinf((1.0f - s->life) * 3.1415927f) * s->scaleRange;
            } else {
                scale = sinf((1.0f - s->life) * 3.1415927f) * (s->baseScale + s->scaleRange);
            }
            pos[0] = s->frame.m[3][0] * scale;
            pos[1] = s->frame.m[3][1] * scale;
            pos[2] = s->frame.m[3][2] * scale;
            buildMat34FromFrameScaled3(s->mesh->meshdef0[0].mtx, s->frame.m, pos);
            r = rot;
            buildRotationMatrixY(r, s->spinAngle);
            mat3x4Multiply(s->mesh->meshdef0[0].mtx, r, s->mesh->meshdef0[0].mtx);
            submitMeshInstanceIfVisible(vis->renderCtx, s->mesh, s->frame.m[0], scale + scale);
            break;
    }
    return 1;
}

/* One quad of a trail ribbon: four indices into the owner's vertex buffer, texture coordinates and colours. */
struct UnkSfxQuad {
    s32 flags;
    s32 stuffedData;
    s32 material;
    u16 vertexIndex0;
    u16 vertexIndex1;
    u16 vertexIndex2;
    u16 vertexIndex3;
    s16 st[4][2];
    struct Color4b col[4];
}; // size = 0x34

/* The sfx render node (gTrailRenderNodeTemplate is the template; trailNpcHandler copies it). */
struct UnkSfxRoot {
    struct UnkSfxRoot *next; /* draw list link: next */
    struct UnkSfxRoot *prev; /* draw list link: prev */
    struct meshdef0 *parent;
    struct meshdef0 *firstChild;
    void *meshdef1Pointer;
    s32 twoFloats;
    u8 pad18[4];
    Mat4x3 mtx;
    struct meshdef1 *nextMeshdef1;
    struct meshdef1 *prevMeshdef1;
    struct meshdef1 *sourceMesh;
    s32 meshdef1Flags;
    void *meshdef1Unk10;
    s32 vertexCount; /* vertex count */
    s32 vertexCount2;
    s32 someFloat;
    void *facegroupPointer;
    void *vertexBuffer; /* vertex buffer */
    void *vertexPointer1;
    u32 pad78;
    s32 pad7C;
    void *pad80[10];
    struct facegroup *nextFacegroup;
    struct facegroup *prevFacegroup;
    void *faceOffset;
    s32 quadCount; /* quad count */
    struct UnkSfxQuad quads[7];
}; // size = 0x224
_Static_assert(offsetof(struct UnkSfxRoot, nextMeshdef1) == sizeof(struct meshdef0_inner), "UnkSfxRoot mesh");
_Static_assert(offsetof(struct UnkSfxRoot, nextFacegroup) == sizeof(struct meshdef0_inner) + sizeof(struct meshdef1), "UnkSfxRoot facegroup");

struct UnkSfxRoot gTrailRenderNodeTemplate;
s32 gActiveTrailCount;
u8 gGlowMatrixFreeCount;
u8 *gGlowMatrixFreeList;
void *gGlowMatrixCache;

struct MeVec3 {
    f32 v[3];
};

union MeFrame {
    Mat4x3 m;
    struct MeVec3 row[4];
};

struct MeVtx {
    s16 x, y, z, pad;
};

/* spawnTrailNpc / spawnAttachPointTrailNpc build this. */
struct UnkMultiEventTemplate {
    u16 npc;                 /* npc slot to follow */
    s16 lifetime;                 /* lifetime in 1/210 s steps */
    u8 attachIdx;                  /* attach point index */
    u8 pad05[3];
    s32 attachId;                 /* attach point id, -1 for none */
    f32 halfWidth;                 /* half width */
    struct MeVec3 *offset;      /* offset in the npc frame */
    struct Color4b *color;  /* colour, or a colour per segment if colorPerSegment */
    u8 directTarget;
    u8 colorPerSegment;
};

/* trailNpcHandler's context (rs_malloc'd, 0x2E0): a trail of up to 8 segments. */
struct MultiEventState {
    u16 key;                    /* 0x00 */
    u16 npc;                    /* 0x02 */
    u16 count;                  /* 0x04: segments written */
    u16 life;                   /* 0x06 */
    u8 active;                  /* 0x08 */
    u8 done;                    /* 0x09 */
    u8 fade;                    /* 0x0A */
    u8 attachIdx;               /* 0x0B */
    s32 attachId;               /* 0x0C */
    f32 width;                  /* 0x10 */
    f32 accum;                  /* 0x14 */
    f32 rate;                   /* 0x18 */
    struct MeVec3 last;         /* 0x1C */
    struct MeVec3 offset;       /* 0x28 */
    struct Color4b color;    /* 0x34 */
    struct Color4b *colors;  /* 0x38 */
    struct UnkSfxRoot root;     /* 0x3C */
    struct MeVtx verts[16];     /* 0x260: two per segment */
}; // size = 0x2E0

struct MeCamera {
    u8 pad00[4];
    u16 viewMode;
    u8 pad06[0x46];
    f32 pos[3];
};

struct MeDrawList {
    struct UnkSfxRoot *head;
};

struct MeDrawMsg {
    struct MeDrawList *list;
};

#define ME_CAMERA ((struct MeCamera *)gSceneViewSlots[0].camera)



/* The npc the trail follows. A macro, not an inline: `ME_TARGET(d) != player` must fold into a compare in each arm. */
#define ME_TARGET(d) ((d)->key != 0xFFFF ? getNextNpcIndexInChain((d)->key) : (d)->npc)

/* The mesh the attach point belongs to. Written with the load in each arm (not as ME_TARGET): the inline's return
 * label puts a block boundary between the `lw a0,12(v0)` and the argument setup, which is what keeps the load
 * above `move a1,zero` (needed to match; cross-jumping merges the two arms afterwards). */
static inline void *meAttachOwner(struct MultiEventState *d) {
    if (d->key != 0xFFFF) {
        return (void *)getNpcContextByIndex(getNextNpcIndexInChain(d->key))->mesh;
    }
    return (void *)getNpcContextByIndex(d->npc)->mesh;
}

#define MEH_TMPL ((struct UnkMultiEventTemplate *)arg)

s32 trailNpcHandler(struct NpcContext *self, u16 msg, void *arg) {
    union MeFrame mtx;
    struct MeVtx prev[2];
    struct MeVec3 pos;
    f32 side[3];
    Mat4x3 mat;
    struct MultiEventState *data;
    struct MeDrawMsg *vis;
    union MeFrame *frame;
    struct UnkSfxQuad *q;
    struct MeVtx *v;
    struct Color4b *c;
    struct UnkSfxRoot *head;
    f32 t;
    f32 r;
    s32 i;
    s32 j;
    s32 n;
    s32 cur;
    s32 k;
    s16 step; /* s16: separate `li 4096` for the dividend and `st`, and the `move t1,v0` step copy (needed to match) */
    s16 st;
    s16 key; /* s16 temp: the 0xFFFF arm is `li -1` and the call result is stored unextended (needed to match) */

    data = (struct MultiEventState *)self->ctx;
    switch (msg) {
        case 1:
            data = rs_malloc(sizeof(*data), 0);
            self->ctx = data;
            key = MEH_TMPL->directTarget == 0 ? createNpcReference(0xFFFF, MEH_TMPL->npc) : -1;
            data->key = key;
            data->npc = MEH_TMPL->npc;
            zmemcpy(&data->root, &gTrailRenderNodeTemplate, sizeof(struct UnkSfxRoot));
            data->root.meshdef1Pointer = &data->root.nextMeshdef1;
            data->root.facegroupPointer = &data->root.nextFacegroup;
            data->root.vertexBuffer = data->verts;
            data->root.faceOffset = data->root.quads;
            if (MEH_TMPL->color == NULL) {
                data->color.r = data->color.g = data->color.b = 0xFF;
                data->color.a = 0x80;
            } else {
                data->color = *MEH_TMPL->color;
            }
            q = data->root.quads;
            for (i = 0; i < 7; i++) {
                q->col[0] = data->color;
                q->col[1] = data->color;
                q->col[2] = data->color;
                q->col[3] = data->color;
                q++;
            }
            data->active = 0;
            data->done = 0;
            data->fade = 0;
            data->colors = MEH_TMPL->colorPerSegment != 0 ? MEH_TMPL->color : NULL;
            data->count = 0;
            data->life = 6;
            data->width = MEH_TMPL->halfWidth;
            data->attachId = MEH_TMPL->attachId;
            data->attachIdx = MEH_TMPL->attachIdx;
            if (MEH_TMPL->offset != NULL) {
                data->offset = *MEH_TMPL->offset;
            }
            data->accum = 0.0f;
            data->rate = 210.0f / MEH_TMPL->lifetime;
            linkNpcIntoChain(gNpcCategoryHeads[10], self);
            gActiveTrailCount++;
            break;
        case 2:
            destroyNpcSlotChain(data->key);
            gActiveTrailCount--;
            break;
        case 12:
            data->fade = 0x80;
            break;
        case 3:
            if (data->done != 0 || (data->key != 0xFFFF && getNextNpcIndexInChain(data->key) == 0xFFFF)) {
                if (--data->life == 0) {
                    destroyNpcSlotByIndex(self->slot);
                    return 1;
                }
                return 1;
            }
            data->active = 1;
            data->accum += data->rate * *(f32 *)arg;
            if (data->fade != 0) {
                t = data->fade * 2.0f * *(f32 *)arg; /* `t` reused for the fade step: it is $f6 here as in msg 4 */
                if (data->root.quads[0].col[0].a <= t) {
                    destroyNpcSlotByIndex(self->slot);
                    return 1;
                }
                q = data->root.quads;
                for (i = 7; i > 0; i--) {
                    q->col[0].a -= t;
                    q->col[1].a -= t;
                    q->col[2].a -= t;
                    q->col[3].a -= t;
                    q++;
                }
                return 1;
            }
            break;
        case 4:
            vis = arg;
            if (data->active != 0 && (data->key == 0xFFFF || getNextNpcIndexInChain(data->key) != 0xFFFF)) {
                frame = getNpcFrame(ME_TARGET(data));
                if (frame != NULL) {
                    if (data->count == 0) {
                        data->last = frame->row[0];
                        buildTranslationMat34(data->root.mtx, data->last.v[0], data->last.v[1], data->last.v[2]);
                    }
                    if (data->attachId >= 0) {
                        computeNamedAttachPointTransform(meAttachOwner(data), 0, data->attachIdx, &data->attachId,
                                                         (f32 *)mtx.m, 0, 0);
                        vec3Cross(side, mtx.m[1], mtx.m[2]);
                        pos = mtx.row[0];
                    } else {
                        buildMat34FromFrame(mat, frame->m, 1.0f);
                        transformVec3ByMat34(mat, data->offset.v, pos.v);
                        side[0] = pos.v[0] - ME_CAMERA->pos[0];
                        side[1] = pos.v[1] - ME_CAMERA->pos[1];
                        side[2] = pos.v[2] - ME_CAMERA->pos[2];
                        vec3Cross(side, frame->m[1], side);
                        normalize_vector(side);
                        if (side[0] > 0.0f) {
                            side[0] = -side[0];
                            side[1] = -side[1];
                            side[2] = -side[2];
                        }
                    }
                    pos.v[0] -= data->last.v[0];
                    pos.v[1] -= data->last.v[1];
                    pos.v[2] -= data->last.v[2];
                    if (pos.v[0] * pos.v[0] + pos.v[1] * pos.v[1] + pos.v[2] * pos.v[2] > 4096.0f) {
                        mtx.m[0][0] = (frame->m[0][0] - data->last.v[0]) * 256.0f;
                        mtx.m[0][1] = (frame->m[0][1] - data->last.v[1]) * 256.0f;
                        mtx.m[0][2] = (frame->m[0][2] - data->last.v[2]) * 256.0f;
                        pos.v[0] -= frame->m[0][0] - data->last.v[0];
                        pos.v[1] -= frame->m[0][1] - data->last.v[1];
                        pos.v[2] -= frame->m[0][2] - data->last.v[2];
                        data->last = frame->row[0];
                        v = data->verts;
                        buildTranslationMat34(data->root.mtx, data->last.v[0], data->last.v[1], data->last.v[2]);
                        for (j = 16; j > 0; j--) {
                            v->x -= mtx.m[0][0];
                            v->y -= mtx.m[0][1];
                            v->z -= mtx.m[0][2];
                            v++;
                        }
                    }
                    side[0] *= data->width;
                    side[1] *= data->width;
                    side[2] *= data->width;
                    if (data->count == 0) {
                        v = data->verts;
                        v[0].x = (pos.v[0] - side[0]) * 256.0f;
                        v[0].y = (pos.v[1] - side[1]) * 256.0f;
                        v[0].z = (pos.v[2] - side[2]) * 256.0f;
                        v[1].x = (pos.v[0] + side[0]) * 256.0f;
                        v[1].y = (pos.v[1] + side[1]) * 256.0f;
                        v[1].z = (pos.v[2] + side[2]) * 256.0f;
                        data->accum = 0.0f;
                        data->count++;
                    } else if (data->accum > 1.0f) {
                        prev[0] = data->verts[((data->count - 1) % 8) * 2];
                        prev[1] = data->verts[((data->count - 1) % 8) * 2 + 1];
                        mtx.m[1][0] = (pos.v[0] - side[0]) * 256.0f - prev[0].x;
                        mtx.m[1][1] = (pos.v[1] - side[1]) * 256.0f - prev[0].y;
                        mtx.m[1][2] = (pos.v[2] - side[2]) * 256.0f - prev[0].z;
                        mtx.m[2][0] = (pos.v[0] + side[0]) * 256.0f - prev[1].x;
                        mtx.m[2][1] = (pos.v[1] + side[1]) * 256.0f - prev[1].y;
                        mtx.m[2][2] = (pos.v[2] + side[2]) * 256.0f - prev[1].z;
                        for (t = 1.0f; data->accum - t > 0.0f; t += 1.0f) {
                            r = t / data->accum;
                            v = &data->verts[(data->count % 8) * 2];
                            v[0].x = prev[0].x + mtx.m[1][0] * r;
                            v[0].y = prev[0].y + mtx.m[1][1] * r;
                            v[0].z = prev[0].z + mtx.m[1][2] * r;
                            v[1].x = prev[1].x + mtx.m[2][0] * r;
                            v[1].y = prev[1].y + mtx.m[2][1] * r;
                            v[1].z = prev[1].z + mtx.m[2][2] * r;
                            data->count++;
                        }
                        data->accum -= t - 1.0f;
                    }
                    if (data->accum > 0.0f) {
                        v = &data->verts[(data->count % 8) * 2];
                        v[0].x = (pos.v[0] - side[0]) * 256.0f;
                        v[0].y = (pos.v[1] - side[1]) * 256.0f;
                        v[0].z = (pos.v[2] - side[2]) * 256.0f;
                        v[1].x = (pos.v[0] + side[0]) * 256.0f;
                        v[1].y = (pos.v[1] + side[1]) * 256.0f;
                        v[1].z = (pos.v[2] + side[2]) * 256.0f;
                    }
                    data->active = 0;
                }
            }
            if (data->count >= 2 || (data->count != 0 && data->accum > 0.0f)) {
                /* `i` segments to draw starting at segment `j`. Each branch keeps the unclamped count in its own
                 * variable (k / n): the target holds them in a0 / v1 (needed to match). */
                if (data->accum > 0.0f) {
                    k = data->count;
                    i = k;
                    if (data->life + 1 < i) {
                        i = data->life + 1;
                    }
                    j = k - i;
                    cur = data->count % 8;
                } else {
                    n = data->count - 1;
                    i = n;
                    if (data->life < i) {
                        i = data->life;
                    }
                    j = n - i;
                    cur = n % 8;
                }
                v = &data->verts[cur * 2];
                j %= 8;
                pos.v[0] = (data->verts[j * 2].x - v->x) * 0.001953125f;
                pos.v[1] = (data->verts[j * 2].y - v->y) * 0.001953125f;
                pos.v[2] = (data->verts[j * 2].z - v->z) * 0.001953125f;
                side[0] = v->x * 0.00390625f + data->last.v[0] + pos.v[0];
                side[1] = v->y * 0.00390625f + data->last.v[1] + pos.v[1];
                side[2] = v->z * 0.00390625f + data->last.v[2] + pos.v[2];
                if (isSphereInViewFrustum(vis->list, NULL, side,
                                                     sqrtfAsm(pos.v[0] * pos.v[0] + pos.v[1] * pos.v[1] + pos.v[2] * pos.v[2]), NULL)) {
                    q = data->root.quads;
                    c = data->colors;
                    data->root.quadCount = i;
                    data->root.vertexCount = data->count <= 8 ? data->count * 2 : 16;
                    step = 0x1000 / i;
                    st = 0x1000;
                    for (; i > 0; i--) {
                        q->vertexIndex0 = j * 2;
                        q->vertexIndex1 = j * 2 + 1;
                        j = (j + 1) % 8;
                        q->st[0][0] = q->st[1][0] = st;
                        q->vertexIndex3 = j * 2;
                        q->vertexIndex2 = j * 2 + 1;
                        q->st[2][0] = q->st[3][0] = st - step;
                        st -= step;
                        if (c != NULL) {
                            q->col[0].r = q->col[1].r = c->r;
                            q->col[0].g = q->col[1].g = c->g;
                            q->col[0].b = q->col[1].b = c->b;
                            c++;
                            q->col[2].r = q->col[3].r = c->r;
                            q->col[2].g = q->col[3].g = c->g;
                            q->col[2].b = q->col[3].b = c->b;
                        }
                        q++;
                    }
                    if (ME_TARGET(data) == getPlayerNpcSlot(0) &&
                        ((gPlayers[0].inner.stateFlags.flags & 0x100) || ME_CAMERA->viewMode == 3)) {
                        break;
                    }
                    head = vis->list->head;
                    data->root.next = head;
                    if (head != NULL) {
                        head->prev = &data->root;
                    }
                    vis->list->head = &data->root;
                    data->root.prev = NULL;
                }
            }
            break;
    }
    return 1;
}

void *rs_malloc(u32, u16);
extern struct Color4b glowColors[];
extern f32 glowScales[];

s32 addMeshGlowsAtAttachPoint(struct GlowNode *node, void *mesh, void *attachName, s32 glowType, s32 pointIdx, s32 startProgress) {
    s32 idx;
    s32 count;
    f32 scale;

    count = rs64_ship_glows(((struct MeshInstance *)mesh)->object_entry->object_name, findAttachPointByName(mesh, attachName, &idx));
    if (count > 0) {
        if ((count >= 2 || (glowType & 0x80)) && pointIdx < 0) {
            if (node->glowType == 0xFF) {
                node->glowType = 0x80;
                node->childCountOrEntry = 0;
                node->children = rs_malloc(12 * sizeof(*node->children), 0);
            }
            for (idx = 0; node->childCountOrEntry < 12 && idx < count; idx++, node->childCountOrEntry++) {
                node->children[node->childCountOrEntry].glowType = 0xFF;
                addMeshGlowsAtAttachPoint(&node->children[node->childCountOrEntry], mesh, attachName, glowType & ~0x80, idx, startProgress);
            }
            return 1;
        }
        if (node->glowType != 0xFF && (node->glowType & 0x80)) {
            if (node->childCountOrEntry >= 12) {
                return 0;
            }
            node->childCountOrEntry++;
            node = &node->children[node->childCountOrEntry - 1];
        }
        node->glowType = glowType;
        node->blinkPhase = 0;
        node->blinkProgress = startProgress;
        node->childCountOrEntry = idx;
        if (pointIdx >= 0) {
            node->attachPoint = pointIdx;
        } else {
            node->attachPoint = 0;
        }
        node->spriteFlags = 0x301;
        node->matrixSlot = 0;
        node->unk32 = 0;
        node->unk30 = 0;
        node->spriteAngle = 45.0f;
        scale = glowScales[glowType & 0x1F];
        if (scale <= 0.5f) {
            node->scaleX = node->scaleY = scale * ((gGameSettings.unlockAndSettingsFlags[1] & 1) ? 1.1f : 1.3f);
        } else {
            node->scaleX = node->scaleY = scale;
        }
        node->color = glowColors[glowType & 0x1F];
        node->textureId = *(u16 *)(gParticleSprites + 0x24);
    } else {
        node->glowType = 0xFF;
    }
    return 0;
}

struct UnkDatMeshInfo {
    u8 pad00[offsetof(struct meshdef0_inner, two_floats) + 4];
    s32 flags;
};

struct UnkDatMesh {
    u8 pad00[offsetof(struct object_entry, meshdef0)];
    struct UnkDatMeshInfo *info;
};

s32 createMeshGlowsFrom(struct GlowNode *node, struct MeshInstance *inst, s32 startProgress) {
    struct UnkDatMesh **mesh = (struct UnkDatMesh **)inst;
    s32 ret;
    s32 flags;

    ret = 0;
    node->glowType = 0xFF;
    flags = (*mesh)->info->flags;
    if (flags & 0xFFFFF) {
        if (flags & 1) {
            ret = (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 0, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x200) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 11, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x20) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 5, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x4000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 15, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x2) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwb", 3, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x400) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwb", 12, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x4) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 0x81, -1, startProgress);
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwb", 0x81, -1, startProgress);
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwc", 0x81, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x8) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 4, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x10) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 6, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x40) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 7, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x80) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwb", 0, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x100) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 0x8A, -1, startProgress);
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwb", 0xC9, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x800) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 12, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x1000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 13, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x2000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 14, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x8000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 0x50, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x10000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwb", 2, -1, startProgress);
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 12, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x20000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 0x11, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x40000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwa", 0x12, -1, startProgress);
        }
        if ((*mesh)->info->flags & 0x80000) {
            ret |= (u8)addMeshGlowsAtAttachPoint(node, mesh, "glwb", 0x12, -1, startProgress);
        }
        return ret > 0;
    }
    return 0;
}

s32 createMeshGlows(struct GlowNode *node, struct MeshInstance *inst) {
    return createMeshGlowsFrom(node, inst, rand() & 0x7FF);
}

struct DatLink {
    struct DatLink *next;
    struct DatLink *prev;
};

struct UnkDatListOwner {
    u8 pad00[offsetof(struct meshdef1, facegroup_pointer)];
    struct DatLink *glowDrawListHead;
};

struct UnkDatCamera {
    void *pad00[6];
    Vec3f pos;
    Vec3f dir;
    u8 pad30[0x18];
    struct UnkDatListOwner *sceneNode;
};

struct UnkDatAttachOwner {
    u8 pad00[offsetof(struct MeshInstance, flags)];
    u16 flags;
};

extern f32 glowCameraOffsets[];

void queueMeshGlowsForDraw(struct GlowNode *node, struct UnkDatAttachOwner *owner, struct UnkDatCamera *camera) {
    Mat4x3 localMtx;
    Vec3f dir;
    Vec3f fromCamera;
    s32 idx;
    f32 *mtx;
    f32 t;
    f32 cameraOffset;
    struct DatLink *head;

    idx = node->childCountOrEntry;
    if (node->glowType & 0x80) {
        for (idx = 0; idx < node->childCountOrEntry; idx++) {
            queueMeshGlowsForDraw(&node->children[idx], owner, camera);
        }
        return;
    }
    if (node->matrixSlot != 0) {
        mtx = (f32 *)((u8 *)gGlowMatrixCache + node->matrixSlot * 0x30);
    } else if ((owner->flags & 0x20) && gGlowMatrixFreeCount != 0) {
        node->matrixSlot = gGlowMatrixFreeList[--gGlowMatrixFreeCount];
        mtx = (f32 *)((u8 *)gGlowMatrixCache + node->matrixSlot * 0x30);
        computeNamedAttachPointTransform((struct MeshInstance *)owner, 0, node->attachPoint, &idx, mtx, 0, 0);
    } else {
        mtx = localMtx[0];
        computeNamedAttachPointTransform((struct MeshInstance *)owner, 0, node->attachPoint, &idx, mtx, 0, 0);
    }
    mtx = rs64_ship_glow(((struct MeshInstance *)owner)->object_entry->object_name, node->attachPoint,
                         ((struct MeshInstance *)owner)->meshdef0[0].mtx, mtx, localMtx[0]);
    if (mtx == NULL) {
        return;
    }
    fromCamera[0] = mtx[0] - camera->pos[0];
    fromCamera[1] = mtx[1] - camera->pos[1];
    fromCamera[2] = mtx[2] - camera->pos[2];
    vec3NormalizeInto(dir, fromCamera);
    t = -(mtx[3] * dir[0] + mtx[4] * dir[1] + mtx[5] * dir[2]);
    if (!(node->glowType & 0x40)) {
        t += 0.6f;
    } else {
        t += 0.95f;
    }
    if (t < 0.0f) {
        t = 0.0f;
    } else if (t > 1.0f) {
        t = 1.0f;
    }
    switch (node->blinkPhase) {
        case 0:
            break;
        case 1:
            t *= (0x100 - node->blinkProgress) * 0.00390625f;
            break;
        case 2:
            t = 0.0f;
            break;
        case 3:
            t *= node->blinkProgress * 0.00390625f;
            break;
    }
    node->color.a = glowColors[node->glowType & 0x1F].a * t;
    if (node->color.a < 4) {
        return;
    }
    t = dir[0] * camera->dir[0] + dir[1] * camera->dir[1] + dir[2] * camera->dir[2];
    node->spriteAngle = t * 180.0f;
    cameraOffset = glowCameraOffsets[node->glowType & 0x1F];
    node->relX = (fromCamera[0] - dir[0] * cameraOffset) * 256.0f;
    node->relY = (fromCamera[1] - dir[1] * cameraOffset) * 256.0f;
    node->relZ = (fromCamera[2] - dir[2] * cameraOffset) * 256.0f;
    head = camera->sceneNode->glowDrawListHead;
    ((struct DatLink *)&node->children)->next = head;
    if (head != NULL) {
        head->prev = (struct DatLink *)&node->children;
    }
    ((struct DatLink *)&node->children)->prev = NULL;
    camera->sceneNode->glowDrawListHead = (struct DatLink *)&node->children;
}

struct UnkSfxMeshFlag {
    char *name;
    s32 flags;
};

struct UnkSfxMesh {
    u8 pad00[0x10];
    struct UnkSfxMeshSub {
        u8 pad00[offsetof(struct meshdef0_inner, two_floats) + sizeof(f32)];
        s32 glowFlags;
    } *rootNode;
};

struct UnkSfxMeshFlag hobGlowFlags[41] = {
    { "i_ltsrc_hi", 0x1 },
    { "i_lnd_hi", 0x401 },
    { "imp_shuttle", 0x4 },
    { "b_lrsp", 0x10 },
    { "b_cr2_hi", 0x2000 },
    { "b_cr4_hi", 0x800 },
    { "b_cr5_hi", 0x2000 },
    { "b_cr6_hi", 0x800 },
    { "b_cr7_hi", 0x2000 },
    { "b_cr8_hi", 0x800 },
    { "b_20sb_hi", 0x8 },
    { "b_tec_hi", 0x2 },
    { "b_km1_hi", 0x20 },
    { "b_km2_hi", 0x20 },
    { "b_km3_hi", 0x8 },
    { "b_km4_hi", 0x20 },
    { "b_km5new_hi", 0x20 },
    { "b_km6_hi", 0x20 },
    { "b_km7_hi", 0x20 },
    { "i_trd2_hi", 0x8 },
    { "b_gs1_hi", 0x20 },
    { "b_gs2_hi", 0x8 },
    { "i_rfc_hi", 0x8 },
    { "b_me5_hi", 0x8 },
    { "b_med_hi", 0x8 },
    { "b_pwrtran_hi", 0x202 },
    { "waveskimmer", 0x8 },
    { "v_hls_hi", 0x4 },
    { "wrld_dvstr", 0x100 },
    { "reb_transport", 0x800 },
    { "raptor", 0x80800 },
    { "b_trp_hi", 0x100 },
    { "b_tsp_hi", 0x100 },
    { "r_blk_hi", 0x1000 },
    { "b_thcap_hi", 0x800 },
    { "r_tr_pillar", 0x8000 },
    { "v_crs_hi", 0x10000 },
    { "probe_droid", 0x20000 },
    { "v_ya2_hi", 0x40000 },
    { "v_ya4_hi", 0x40000 },
    { NULL, 0x0 },
};
u32 D_main_800A0D64[3] = { 0x00402021, 0x00041840, 0x00621821 };


void loadSfxAsset(void) {
    struct UnkSfxQuad *q;
    s32 v;
    struct UnkSfxMesh **m;
    s32 i;

    load_hmt_and_hob("gnrc_stuff/sfx", 0, 0, 0);
    gTrailRenderNodeTemplate.firstChild = 0;
    gTrailRenderNodeTemplate.parent = 0;
    gTrailRenderNodeTemplate.prev = 0;
    gTrailRenderNodeTemplate.next = 0;
    gTrailRenderNodeTemplate.meshdef1Pointer = &gTrailRenderNodeTemplate.nextMeshdef1;
    gTrailRenderNodeTemplate.twoFloats = 0;
    setMat34Identity(gTrailRenderNodeTemplate.mtx);
    gTrailRenderNodeTemplate.meshdef1Flags = 0x100000;
    gTrailRenderNodeTemplate.prevMeshdef1 = 0;
    gTrailRenderNodeTemplate.nextMeshdef1 = 0;
    gTrailRenderNodeTemplate.sourceMesh = 0;
    gTrailRenderNodeTemplate.someFloat = 0;
    gTrailRenderNodeTemplate.meshdef1Unk10 = 0;
    gTrailRenderNodeTemplate.vertexCount = 0;
    gTrailRenderNodeTemplate.vertexCount2 = 0;
    gTrailRenderNodeTemplate.facegroupPointer = &gTrailRenderNodeTemplate.nextFacegroup;
    gTrailRenderNodeTemplate.vertexBuffer = 0;
    gTrailRenderNodeTemplate.vertexPointer1 = 0;
    resetMeshFrameStamp((struct meshdef1 *)&gTrailRenderNodeTemplate.nextMeshdef1);
    gTrailRenderNodeTemplate.prevFacegroup = 0;
    gTrailRenderNodeTemplate.nextFacegroup = 0;
    gTrailRenderNodeTemplate.faceOffset = gTrailRenderNodeTemplate.quads;
    q = gTrailRenderNodeTemplate.faceOffset;
    gTrailRenderNodeTemplate.quadCount = 0;
    v = *(u16 *)(gParticleSprites + 0x22) << 16;
    for (i = 0; i < 7; i++) {
        q->flags = 0x9E;
        q->stuffedData = 0x0D0C9005;
        q->material = v;
        q->st[0][1] = q->st[3][1] = 0;
        q->st[0][0] = q->st[1][0] = ((7 - i) << 12) / 7;
        q->st[2][0] = q->st[3][0] = ((6 - i) << 12) / 7;
        q->st[1][1] = q->st[2][1] = 0x1000;
        q->col[0].r = 0xFF;
        q->col[0].g = 0xFF;
        q->col[0].b = 0xFF;
        q->col[0].a = 0xFF;
        q->col[1].r = 0xFF;
        q->col[1].g = 0xFF;
        q->col[1].b = 0xFF;
        q->col[1].a = 0xFF;
        q->col[2].r = 0xFF;
        q->col[2].g = 0xFF;
        q->col[2].b = 0xFF;
        q->col[2].a = 0xFF;
        q->col[3].r = 0xFF;
        q->col[3].g = 0xFF;
        q->col[3].b = 0xFF;
        q->col[3].a = 0xFF;
        q++;
    }
    gActiveTrailCount = 0;
    for (i = 0; hobGlowFlags[i].name != NULL; i++) {
        if (isHobObjectLoaded(hobGlowFlags[i].name)) {
            m = (struct UnkSfxMesh **)instantiateHobObjectByName(hobGlowFlags[i].name);
            (*m)->rootNode->glowFlags |= hobGlowFlags[i].flags;
            releaseMeshInstance((struct MeshInstance *)m);
        }
    }
    if (gGameSettings.expansionPakPresent != 0) {
        gGlowMatrixFreeCount = 0xFF;
    } else {
        switch ((s32)gCurrentLevel) {
            case 0:
            case 4:
            case 9:
            case 10:
                gGlowMatrixFreeCount = 0xAA;
                break;
            default:
                gGlowMatrixFreeCount = 0;
                break;
        }
    }
    if (gGlowMatrixFreeCount != 0) {
        gGlowMatrixFreeList = rs_malloc(gGlowMatrixFreeCount, 0);
        gGlowMatrixCache = rs_malloc(gGlowMatrixFreeCount * 0x30, 0);
        for (i = 0; i < gGlowMatrixFreeCount; i++) {
            gGlowMatrixFreeList[i] = i;
        }
    }
}

void randomDirectionInCone(Vec3f outVec, Vec3f outDir, f32 length, s32 pitchSpread, s32 extraPitch, s32 extraYaw) {
    Mat4x3 m;

    buildRotationMatrixX(m, pitchSpread != 0 ? (f32)((s16)rand() % pitchSpread) : 0.0f);
    rotateMat34Y(m, (s16)rand());
    if (extraPitch != 0) {
        rotateMat34X(m, extraPitch);
    }
    if (extraYaw != 0) {
        rotateMat34Y(m, extraYaw);
    }
    outDir[0] = -m[0][1];
    outDir[1] = -m[1][1];
    outDir[2] = -m[2][1];
    outVec[0] = outDir[0] * length;
    outVec[1] = outDir[1] * length;
    outVec[2] = outDir[2] * length;
}

void composeRandomRotationMatrixVariant(Vec3f outVec, Vec3f outDir, f32 length, s32 pitchSpread, s32 basePitch, s32 extraPitch, s32 extraYaw) {
    Mat4x3 m;

    buildRotationMatrixX(m, pitchSpread != 0 ? basePitch + (s16)rand() % pitchSpread : basePitch);
    rotateMat34Y(m, (s16)rand());
    if (extraPitch != 0) {
        rotateMat34X(m, extraPitch);
    }
    if (extraYaw != 0) {
        rotateMat34Y(m, extraYaw);
    }
    outDir[0] = -m[0][1];
    outDir[1] = -m[1][1];
    outDir[2] = -m[2][1];
    outVec[0] = outDir[0] * length;
    outVec[1] = outDir[1] * length;
    outVec[2] = outDir[2] * length;
}

void scaleVec3ByRandomRange(Vec3f vec, f32 minScale, f32 maxScale) {
    f32 factor;

    factor = (((rand() % 4096) * (maxScale - minScale)) / 4095.0f) + minScale;
    vec[0] *= factor;
    vec[1] *= factor;
    vec[2] *= factor;
}

struct UnkDebris1Template {
    void *pos; /* position */
    void *vel; /* direction */
    f32 smokeLifetime;
    f32 smokeRate;
    f32 size;
    u8 pad14[4];
};

u32 findLargestFreeHeapChunk(void);

void spawnDebris1Npc(void *pos, void *vel, f32 arg2, f32 arg3, f32 arg4) {
    struct UnkDebris1Template tmpl;

    if (gGameSettings.expansionPakPresent != 0 || findLargestFreeHeapChunk() >= 15000) {
        tmpl.pos = pos;
        tmpl.vel = vel;
        tmpl.size = arg3;
        tmpl.smokeRate = arg2;
        tmpl.smokeLifetime = arg4;
        spawnNpcOfType(npcDebris1Update, &tmpl, 1, 15);
    }
}

struct UnkOrientedNpcTemplate {
    void *frame; /* frame */
    void *color; /* colour */
    s32 flags;
    f32 startScale;
    f32 endScale;
    f32 duration;
};

struct UnkVec3 {
    f32 x, y, z;
};

struct UnkOrientFrame {
    struct UnkVec3 pos;
    struct UnkVec3 side;
    struct UnkVec3 up;
    struct UnkVec3 scale;
};


void spawnOrientedEffectIfBudgetOk(struct UnkVec3 *pos, struct UnkVec3 *up, void *color, f32 endScale, f32 duration) {
    struct UnkOrientFrame frame;
    struct UnkOrientedNpcTemplate tmpl;
    struct UnkOrientFrame *fp;
    f32 k = 0.0001f;

    frame.pos = *pos;
    if (up != NULL) {
        frame.up = *up;
    } else {
        frame.up.x = 0.0f;
        frame.up.z = 0.0f;
        frame.up.y = 1.0f;
    }
    frame.side.x = 1.0f - frame.up.x;
    frame.side.y = 1.0f - frame.up.y;
    frame.side.z = 1.0f - frame.up.z;
    frame.scale.z = 1.0f;
    frame.scale.y = 1.0f;
    frame.scale.x = 1.0f;
    orthonormalizeFrame((f32 (*)[3])&frame);
    fp = &frame;
    if (gGameSettings.expansionPakPresent != 0 || (findLargestFreeHeapChunk() >= 15000 && countFreeDLChunkBytes() >= 20000)) {
        tmpl.startScale = k;
        tmpl.frame = fp;
        tmpl.color = color;
        tmpl.flags = 0;
        tmpl.endScale = endScale;
        tmpl.duration = duration;
        spawnNpcOfType(shockwaveNpcHandler, &tmpl, 1, 15);
    }
}

void spawnOrientedEffectIfBudgetOkAlt(void *pos, void *up, void *color, f32 startScale, f32 endScale, f32 duration) {
    struct UnkOrientFrame frame;
    struct UnkOrientedNpcTemplate tmpl;
    struct UnkOrientFrame *fp;

    frame.pos = *(struct UnkVec3 *)pos;
    if (up != NULL) {
        frame.up = *(struct UnkVec3 *)up;
    } else {
        frame.up.x = 0.0f;
        frame.up.z = 0.0f;
        frame.up.y = 1.0f;
    }
    frame.side.x = 1.0f - frame.up.x;
    frame.side.y = 1.0f - frame.up.y;
    frame.side.z = 1.0f - frame.up.z;
    frame.scale.z = 1.0f;
    frame.scale.y = 1.0f;
    frame.scale.x = 1.0f;
    orthonormalizeFrame((f32 (*)[3])&frame);
    fp = &frame;
    if (gGameSettings.expansionPakPresent != 0 || (findLargestFreeHeapChunk() >= 15000 && countFreeDLChunkBytes() >= 20000)) {
        tmpl.endScale = endScale;
        tmpl.frame = fp;
        tmpl.color = color;
        tmpl.flags = 0;
        tmpl.startScale = startScale;
        tmpl.duration = duration;
        spawnNpcOfType(shockwaveNpcHandler, &tmpl, 1, 15);
    }
}

void spawnOrientedNpc(s32 flags, void *pos, void *up, void *color, f32 startScale, f32 endScale, f32 heightScale, f32 duration) {
    struct UnkOrientFrame frame;
    struct UnkOrientedNpcTemplate tmpl;
    struct UnkOrientFrame *fp;

    frame.pos = *(struct UnkVec3 *)pos;
    if (up != NULL) {
        frame.up = *(struct UnkVec3 *)up;
    } else {
        frame.up.x = 0.0f;
        frame.up.z = 0.0f;
        frame.up.y = 1.0f;
    }
    frame.side.x = 1.0f - frame.up.x;
    frame.scale.y = heightScale;
    frame.side.y = 1.0f - frame.up.y;
    frame.side.z = 1.0f - frame.up.z;
    frame.scale.x = 1.0f;
    frame.scale.z = 1.0f;
    orthonormalizeFrame((f32 (*)[3])&frame);
    fp = &frame;
    if (gGameSettings.expansionPakPresent != 0 || (findLargestFreeHeapChunk() >= 15000 && countFreeDLChunkBytes() >= 20000)) {
        tmpl.startScale = startScale;
        tmpl.endScale = endScale;
        tmpl.frame = fp;
        tmpl.color = color;
        tmpl.flags = flags;
        tmpl.duration = duration;
        spawnNpcOfType(shockwaveNpcHandler, &tmpl, 1, 15);
    }
}

void spawnShockwaveAtFrame(s32 flags, void *frame, void *color, f32 startScale, f32 endScale, f32 duration) {
    struct UnkOrientedNpcTemplate tmpl;

    if (gGameSettings.expansionPakPresent != 0 || (findLargestFreeHeapChunk() >= 15000 && countFreeDLChunkBytes() >= 20000)) {
        tmpl.endScale = endScale;
        tmpl.frame = frame;
        tmpl.color = color;
        tmpl.flags = flags;
        tmpl.startScale = startScale;
        tmpl.duration = duration;
        spawnNpcOfType(shockwaveNpcHandler, &tmpl, 1, 15);
    }
}


/* tmpl.attachIdx (the attach-point index) is left unset, as in the original. trailNpcHandler copies it
 * to data+0xB on message 1 (0x80070244), but its only read of data+0xB (0x80070590) is behind
 * `if (data+0xC >= 0)`, and data+0xC is tmpl.attachId, set to -1 here and never rewritten. So it is never used. */
u16 spawnTrailNpc(u16 npc, f32 halfWidth, s32 lifetime, void *offset, void *colors, u8 directTarget, u8 colorPerSegment) {
    struct UnkMultiEventTemplate tmpl;
    struct NpcContext *ctx;

    ctx = getNpcContextByIndex(npc);
    if (ctx != NULL) {
        if (gGameSettings.expansionPakPresent != 0 || npc == getPlayerNpcSlot(0) || gActiveTrailCount < 11) {
            tmpl.npc = npc;
            tmpl.directTarget = directTarget;
            tmpl.colorPerSegment = colorPerSegment;
            tmpl.offset = (struct MeVec3 *)offset;
            tmpl.lifetime = lifetime;
            if ((s16)lifetime <= 0) {
                tmpl.lifetime = 1;
            }
            tmpl.attachId = -1;
            tmpl.halfWidth = halfWidth;
            tmpl.color = (struct Color4b *)colors;
            return spawnNpcOfType(trailNpcHandler, &tmpl, 4, ctx->priority + 1);
        }
        return 0xFFFF;
    }
    return 0xFFFF;
}

u16 spawnAttachPointTrailNpc(u16 npc, f32 halfWidth, s32 lifetime, char *attachName, u8 attachIdx, void *color, u8 directTarget) {
    struct UnkMultiEventTemplate tmpl;
    u8 mtx[0x30];
    struct NpcContext *ctx;

    ctx = getNpcContextByIndex(npc);
    if (ctx != NULL) {
        if (gGameSettings.expansionPakPresent != 0 || npc == getPlayerNpcSlot(0) || gActiveTrailCount < 11) {
            if (ctx->mesh != 0 && computeNamedAttachPointTransform((struct MeshInstance *)ctx->mesh, (u8 *)attachName, attachIdx, &tmpl.attachId, (f32 *)mtx, 0, 0) != 0) {
                tmpl.attachIdx = attachIdx;
                tmpl.npc = npc;
                tmpl.directTarget = directTarget;
                tmpl.colorPerSegment = 0;
                tmpl.offset = NULL;
                tmpl.lifetime = lifetime;
                if ((s16)lifetime <= 0) {
                    tmpl.lifetime = 1;
                }
                tmpl.halfWidth = halfWidth;
                tmpl.color = (struct Color4b *)color;
                return spawnNpcOfType(trailNpcHandler, &tmpl, 4, ctx->priority + 1);
            }
            goto fail;
        }
        return 0xFFFF;
    }
fail:
    return 0xFFFF;
}

void sendSlotActionTwelve(u16 slot) {
    if (slot != 0xFFFF) {
        slotDispatcherIter(slot, 0xC, NULL);
    }
}

void releaseMeshGlows(struct GlowNode *node, void *mesh UNUSED) {
    s32 i;

    if (node->glowType == 0xFF) {
        return;
    }
    if (node->glowType & 0x80) {
        for (i = 0; i < node->childCountOrEntry; i++) {
            if (node->children[i].matrixSlot != 0) {
                gGlowMatrixFreeList[gGlowMatrixFreeCount++] = node->children[i].matrixSlot;
            }
        }
        rs_free(node->children);
        node->glowType = 0xFF;
    } else if (node->matrixSlot != 0) {
        gGlowMatrixFreeList[gGlowMatrixFreeCount++] = node->matrixSlot;
    }
}

void advanceMeshGlowBlink(struct GlowNode *node, void *mesh, f32 dt) {
    s32 i;

    if (node->glowType & 0x80) {
        for (i = 0; i < node->childCountOrEntry; i++) {
            advanceMeshGlowBlink(&node->children[i], mesh, dt);
        }
    } else {
        node->blinkProgress += glowBlinkPhaseRates[node->glowType & 0x1F][node->blinkPhase] * dt;
        if (node->blinkProgress > 0x100) {
            node->blinkProgress = 0;
            node->blinkPhase = (node->blinkPhase + 1) & 3;
        }
    }
}

INCLUDE_ASM("asm/nonmatchings/main/debris_npcs", fake_func_80072CE8);

/* Trailing .rodata words that followed D_main_8003CEE0 (1.0f, now a C literal in spawnOrientedNpc). */
#ifndef TARGET_NATIVE
__asm__(".section .rodata\n"
        "    .word 0x152A00C3\n"
        "    .word 0x00000000\n"
        "    .word 0x03688024\n"
        ".section .text");
#endif
