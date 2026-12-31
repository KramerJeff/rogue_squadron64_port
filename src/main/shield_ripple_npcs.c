// Shields: rippling meshes whose vertex colours are lit by up to four moving ripples (HaSlot / NpcMeshLight).
// allocateNpcMeshVertexBuffer, npcDeformingMeshUpdate and transformMeshVerticesForNpc build, animate and apply them.
// npcShieldUpdate is the level shield (a "shield" hob placed from a dat item, dropped when an objective is met);
// attachedShieldNpcHandler is the same 0x180-byte ShieldState on a mesh that follows a parent NPC.
// Hits (message 5) start a ripple facing the shot. loadShieldPalette loads the ripple colours (gShieldPalette).
#include "common.h"
#include "main/streamed_voices_3d_audio.h"
#include "common_types.h"

#include "PR/gu.h"

#include "main/main_heap.h"
#include "main/random_numbers.h"
#include "main/192E0.h"
#include "main/math_vec_trig.h"
#include "main/npc_slots.h"
#include "main/mesh_objects.h"
#include "main/matrix_frame_math.h"
#include "main/lookup_tables_asset_load.h"
#include "PR/ultratypes.h"
#include "hob.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "main/random_effect_npcs.h"
#include "main/dat_file_loading.h"
#include "level_objectives.h"
#include "npc_common.h"


struct NpcMeshLight {
    u8 color[4];
    f32 colorDelta[4];
    f32 thresh;
    s16 dir[3];
    u16 pad;
    u16 flags;
    u8 pad2[0x1A];
};

struct NpcMeshDef {
    u8 pad0[offsetof(struct meshdef1, flags)];
    u32 flags;
    u8 pad1[offsetof(struct meshdef1, vertex_counts) - offsetof(struct meshdef1, flags) - sizeof(u32)];
    s32 vertexCount;
    u8 pad2[offsetof(struct meshdef1, vertex_pointers) - offsetof(struct meshdef1, vertex_counts) - sizeof(u32)];
    s16 *verts;
};

struct NpcMeshState {
    u32 **out;
    struct NpcMeshDef *mesh;
    struct NpcMeshLight light[4];
};

void allocateNpcMeshVertexBuffer(u8 *state, u8 *meshInst)
{
  u8 *meshDef;
  u8 *faceList;
  u8 *face;
  void **out;
  u32 vertex;
  s32 corner;
  u16 *cornerIds;
  s32 k;
  u8 *slot;
  meshDef = (u8 *)((struct MeshInstance *)meshInst)->meshdef0[0].meshdef1_pointer->sourceMesh;
  ((struct NpcMeshState *)state)->mesh = (struct NpcMeshDef *)meshDef;
  faceList = (u8 *)((struct meshdef1 *)meshDef)->facegroup_pointer;
  out = rs_malloc((((struct meshdef1 *)meshDef)->vertex_counts[0] + ((struct facegroup *)faceList)->face_count * 4) * sizeof(void *), 0);
  ((struct NpcMeshState *)state)->out = (u32 **)out;
  vertex = 0;
  if (((struct meshdef1 *)meshDef)->vertex_counts[0] != 0)
  {
    do
    {
      k = ((struct facegroup *)faceList)->face_count;
      face = (u8 *)((struct facegroup *)faceList)->face_offset;
      if (k > 0)
      {
        do
        {
          if (((*((u32 *) face)) & 0x18) == 0x18)
          {
            corner = 0;
            cornerIds = (u16 *) (face + (((*((u32 *) (face + 4))) & 0xFC0000) >> 16));
            do
            {
              if ((*cornerIds) == vertex)
              {
                *out = (face + (((*((u32 *) (face + 4))) & 0x3F000) >> 10)) + (corner * 4);
                out++;
              }
              corner++;
              cornerIds++;
            }
            while (corner < 4);
          }
          k--;
          face += ((*((u32 *) (face + 4))) & 0x3F000000) >> 22;
        }
        while (k > 0);
      }
      *out = 0;
      out++;
      vertex++;
    }
    while (vertex < ((struct meshdef1 *)meshDef)->vertex_counts[0]);
  }
  k = 3;
  slot = (u8 *)&((struct NpcMeshState *)state)->light[3].flags - 0x28;
  do
  {
    *((u16 *) (slot + 0x28)) = 0;
    k--;
    slot -= 0x3C;
  }
  while (k >= 0);
  ((struct meshdef1 *)meshDef)->flags |= 0x09010008;
}


/* Typed parameter, not a void * copy: global-alloc then gives n a higher priority than state, so state goes to t5. */
void transformMeshVerticesForNpc(struct NpcMeshState *state) {
    u32 **dst;
    s32 n;
    s16 *vert;
    s32 i;
    f32 r, g, b;
    f32 a;
    f32 dot;
    f32 clamped;
    u32 col;
    struct NpcMeshLight *light;
    // TODO(revisit): owner-approved dead-code trick (2026-12-03); replace it if the original source shape turns up.
    // Unused counters (flow deletes them), needed to match: without them the light loop's continue paths and
    // block layout change (score 29).
    u8 checked UNUSED;
    u8 lit UNUSED;

    dst = state->out;
    n = state->mesh->vertexCount;
    vert = state->mesh->verts;
    for (; n > 0; ) {
        checked = 0;
        lit = 0;
        a = 0.0f;
        b = a;
        g = a;
        r = a;
        for (i = 0, light = state->light; i < 4; light++, i++) {
            checked++;
            if (light->flags == 0) {
                continue;
            }
            if (light->flags & 2) {
                s32 x = vert[0];
                s32 z = vert[2];
                dot = sqrtfAsm((f32)(x * x + z * z));
                if (0.0f < dot) {
                    dot = (f32)(light->dir[0] * x + light->dir[2] * z) * 256.0f / dot;
                }
            } else if (light->flags & 4) {
                s32 y = vert[1];
                s32 k = light->dir[1];
                s32 t;
                if (y < k) {
                    t = k - y;
                } else {
                    t = y - k;
                }
                dot = (256.0f - (f32)t) * 256.0f;
            } else {
                dot = (f32)(light->dir[0] * vert[0] + light->dir[1] * vert[1] + light->dir[2] * vert[2]);
            }
            dot -= light->thresh;
            if (dot <= 0.0f) {
                continue;
            }
            dot = dot / (65536.0f - light->thresh);
            r += light->color[0] + light->colorDelta[0] * dot;
            g += light->color[1] + light->colorDelta[1] * dot;
            b += light->color[2] + light->colorDelta[2] * dot;
            a += light->color[3] + light->colorDelta[3] * dot;
            lit++;
        }
        clamped = (r < 0.0f) ? 0.0f : ((255.0f < r) ? 255.0f : r);
        r = clamped;
        clamped = (g < 0.0f) ? 0.0f : ((255.0f < g) ? 255.0f : g);
        g = clamped;
        clamped = (b < 0.0f) ? 0.0f : ((255.0f < b) ? 255.0f : b);
        b = clamped;
        clamped = (a < 0.0f) ? 0.0f : ((255.0f < a) ? 255.0f : a);
        a = clamped; // a lives to the end, so cse makes it the source of the zero inits (a in $f12, b in $f18)
        col = ((u32)a << 24) | ((s32)b << 16) | ((s32)g << 8) | (s32)r;
        while (*dst != NULL) {
            **dst = col;
            dst++;
        }
        n--;
        vert += 4;
        dst++;
    }
    state->mesh->flags |= 0x20;
    state->mesh->flags &= ~0x180;
}


#define F32(p, o) (*(f32 *)((p) + (o)))
#define S16(p, o) (*(s16 *)((p) + (o)))

void npcDeformingMeshUpdate(u8 *state, f32 dt) {
    Mat4x3 m;
    f32 dir[3];
    f32 rotated[3];
    f32 len;
    f32 zero = 0.0f;
    u8 *slot;
    u8 *slots;
    s32 i;

    slots = (u8 *)&((struct NpcMeshState *)state)->light[0].flags;
    for (i = 0; i < 4; i++) {
        slot = slots + i * 0x3C;
        if (*(u16 *)slot != 0) {
            F32(slot, 0x10) += F32(slot, 0x14) * dt;
            if (F32(slot, 0x10) < 1.0f) {
                buildRotationMatrixX(m, F32(slot, 4) * dt);
                if (F32(slot, 8) != zero) {
                    rotateMat34Y(m, F32(slot, 8) * dt);
                }
                if (F32(slot, 0xC) != zero) {
                    rotateMat34Z(m, F32(slot, 0xC) * dt);
                }
                dir[0] = S16(slot, -8);
                dir[1] = S16(slot, -6);
                dir[2] = S16(slot, -4);
                rotateVec3ByMat3x3(m, dir, rotated);
                {
                    f32 a = rotated[0];
                    len = sqrtfAsm(a * a + rotated[1] * rotated[1] + rotated[2] * rotated[2]);
                    len = len * 0.00390625f;
                    if (zero < len) {
                        S16(slot, -8) = a / len;
                        S16(slot, -6) = rotated[1] / len;
                        S16(slot, -4) = rotated[2] / len;
                    }
                }
                F32(slot, -0x10) = F32(slot, 0x18) * sinf(F32(slot, 0x10) * 3.1415927f);
            } else {
                *(u16 *)slot = 0;
            }
        }
    }
}

/* One ripple of a deforming shield mesh (0x3C bytes); npcDeformingMeshUpdate animates the four of them. */
typedef struct {
    u8 r, g, b, a;
    f32 dr;
    f32 dg;
    f32 db;
    f32 da;
    f32 thresh;
    s16 dir[3];
    u16 pad1E;
    u16 active;
    u16 pad22;
    f32 rx;
    f32 ry;
    f32 rz;
    f32 t;
    f32 speed;
    f32 amp;
} HaSlot;

/* The block allocateNpcMeshVertexBuffer / npcDeformingMeshUpdate / transformMeshVerticesForNpc work on. */
typedef struct {
    void **out;                            /* 0x00 */
    struct MeshInstance *mesh; /* 0x04 */
    HaSlot slot[4];                        /* 0x08 */
} HaMeshState; // size 0xF8

/* The level.dat item a shield is spawned from. */
typedef struct {
    u8 pad00[6];
    u16 unk06;
    u8 pad08[8];
    f32 pos[3];      /* 0x10 */
    u8 pad1C[0xC];
    f32 scale;       /* 0x28 */
    u8 pad2C[0x6C - 0x2C];
    s32 rangeCheck;  /* 0x6C */
    u8 pad70[4];
    s32 countIdx;    /* 0x74 */
    s32 countMin;    /* 0x78 */
    s32 boolIdx;     /* 0x7C */
    s32 boolValue;   /* 0x80 */
} ShieldItem;

/* The 0x180-byte state of npcShieldUpdate and attachedShieldNpcHandler. */
typedef struct {
    struct MeshInstance *mesh; /* 0x000 */
    ShieldItem *item;                      /* 0x004 */
    Mat4x3 frame;                          /* 0x008: position, two axes, velocity */
    HaMeshState ms;                        /* 0x038 */
    f32 timer;                             /* 0x130 */
    f32 clock;                             /* 0x134: not used by the N64, runs the port's dome */
    f32 radius;                            /* 0x138 */
    f32 scale[3];                          /* 0x13C */
    Mat4x3 local;                          /* 0x148 */
    u16 parentSlot;                        /* 0x178: NPC the attached mesh follows */
    s16 outOfRange;                        /* 0x17A */
    u8 phase;                              /* 0x17C */
} ShieldState; // size 0x180

/* The hit message (5). */
typedef struct {
    u16 victim;
    u8 pad02[2];
    u16 kind;
    u8 pad06[2];
    struct { u8 pad00[0xC]; f32 dir[3]; } *src;
} ShieldHit;

/* Block copies of a whole frame and of one of its rows. */
typedef struct { Mat4x3 m; } HaFrame;
typedef struct { f32 x, y, z; } HaV3;

f32 shieldHitRippleThreshold = 60000.0f;
u8 shieldHitColorRed[4] = { 0xEF, 0x51, 0x52, 0xFF };
u8 shieldHitColorGreen[4] = { 0x84, 0xE7, 0x18, 0xFF };
u32 D_main_800A0D8C = 0x00001021;
void *gShieldPalette;

struct MeshInstance *instantiateHobObjectByName(char *);

static inline HaSlot *findFreeRipple(HaMeshState *ms) {
    s32 i;

    for (i = 0; i < 4; i++) {
        if (ms->slot[i].active == 0) {
            return &ms->slot[i];
        }
    }
    return NULL;
}

/* Colour (start colour c[0], end colour c[1]) and the default animation of a new ripple. */
static inline void initRipple(HaSlot *s, struct Color4b *c) {
    s->r = c[0].r;
    s->g = c[0].g;
    s->b = c[0].b;
    s->a = 0;
    s->dr = c[1].r - c[0].r;
    s->dg = c[1].g - c[0].g;
    s->db = c[1].b - c[0].b;
    s->da = 255.0f;
    s->thresh = 0.0f;
    s->active = 1;
    s->rx = 0.0f;
    s->ry = 0.0f;
    s->rz = 0.0f;
    s->t = 0.0f;
    s->speed = 1.0f;
    s->amp = 128.0f;
}

static void showDome(ShieldState *d) {
    f32 up = d->phase < 2 ? 1.0f : d->phase == 2 ? (d->timer + 1.0f) * 0.5f : 0.0f;
    HaSlot *s;

    rs64_dome_show(d->mesh->meshdef0[0].meshdef1_pointer, d->clock, up);
    for (s = d->ms.slot; s < d->ms.slot + 4; s++) {
        if (s->active == 1) {
            rs64_dome_hit(s->dir, s->t, s->g > s->r);
        }
    }
}

s32 npcShieldUpdate(struct NpcContext *npc, u16 msg, void *arg) {
    Mat4x3 rot;
    f32 hitDir[3];
    Mat4x3 randomRot;
    ShieldState *d;
    HaSlot *s;
    struct Color4b *pal;
    struct Color4b *c;
    /* i is also the palette index of message 5 and item is reread in message 3: the target keeps each in s2 */
    s32 i;
    ShieldItem *item;

    d = npc->ctx;
    switch (msg) {
    case 1: {
        item = arg;

        d = rs_malloc(sizeof(*d), 0);
        npc->ctx = d;
        npc->frame = d->frame;
        d->item = item;
        d->frame[0][0] = item->pos[0];
        d->frame[0][1] = item->pos[1];
        d->frame[0][2] = item->pos[2];
        d->frame[2][0] = 0.0f;
        d->frame[2][1] = 1.0f;
        d->frame[2][2] = 0.0f;
        d->frame[1][0] = 0.0f;
        d->frame[1][1] = 0.0f;
        d->frame[1][2] = 1.0f;
        d->frame[3][0] = d->frame[3][1] = d->frame[3][2] = 0.0f;
        d->outOfRange = 0;
        d->phase = 0;
        d->mesh = instantiateHobObjectByName("shield");
        npc->mesh = (u32)d->mesh;
        allocateNpcMeshVertexBuffer((u8 *)&d->ms, (u8 *)d->mesh);
        d->mesh->object_entry->header_end_offset = 0;
        d->mesh->object_entry->afloat_list[3] = 1.0f;
        d->mesh->object_entry->afloat_list[4] = d->mesh->object_entry->afloat_list[5] =
            d->mesh->object_entry->afloat_list[6] = 0.0f;
        s = findFreeRipple(&d->ms);
        pal = gShieldPalette;
        buildRotationMatrixY(rot, (s16)rand());
        rand();
        s->dir[0] = rot[0][0] * 256.0f;
        s->dir[0] = rot[1][0] * 256.0f;
        s->dir[0] = rot[2][0] * 256.0f;
        c = &pal[6];
        initRipple(s, c);
        /* the order of these overrides decides the schedule of the whole block */
        s->thresh = 40000.0f;
        s->dir[0] = 0x100;
        s->dir[1] = s->dir[2] = 0;
        s->rz = 180.0f;
        s->speed = s->rx = s->ry = 0.0f;
        s->t = 0.5f;
        s->active |= 4;
        d->timer = 0.0f;
        d->clock = 0.0f;
        d->scale[0] = 1.0f / d->mesh->object_entry->afloat * item->scale;
        d->radius = d->mesh->object_entry->afloat_list[2] * d->item->scale;
        buildMat34FromFrame(d->mesh->meshdef0[0].mtx, d->frame, d->scale[0]);
        linkNpcIntoChain(gNpcCategoryHeads[6], npc);
        linkNpcIntoChain(gNpcCategoryHeads[14], npc);
        return 1;
    }
    case 2:
        rs_free(d->ms.out);
        d->item->unk06 = 0xFFFF;
        if (d->phase == 0) {
            insertDatItemIntoGrid(d->item, d->item->pos);
        }
        releaseMeshInstance(d->mesh);
        return 1;
    case 3: {
        f32 dt = *(f32 *)arg;

        d->clock += dt;
        if (d->phase == 0) {
            if (d->item->rangeCheck != 0) {
                if (isNpcWithinActiveReferenceRange(d->frame[0])) {
                    d->outOfRange = 0;
                } else if (++d->outOfRange > 20) {
                    destroyNpcSlotByIndex(npc->slot);
                    break;
                }
            }
            item = d->item;
            if (item->boolIdx != 0 && gObjectiveBooleans[item->boolIdx - 1] == item->boolValue) {
                d->phase = 1;
            }
            if (item->countIdx != 0 && gObjectiveCounts[item->countIdx - 1] >= item->countMin) {
                d->phase = 1;
            }
            d->timer -= dt;
            if (d->timer < 0.0f) {
                s = findFreeRipple(&d->ms);
                if (s != NULL) {
                    s32 k;
                    s32 n = 3; /* a variable: the target divides with div, not by a constant */
                    f32 ry;

                    pal = gShieldPalette;
                    buildRotationMatrixY(rot, (s16)rand());
                    k = (s16)rand() % n;
                    s->dir[0] = rot[0][0] * 256.0f;
                    s->dir[0] = rot[1][0] * 256.0f;
                    s->dir[0] = rot[2][0] * 256.0f;
                    pal += k * 2;
                    initRipple(s, pal);
                    s->thresh = 40000.0f;
                    ry = 180 - (s16)((s16)rand() % 360);
                    s->ry = ry;
                    if (fabsfAsm(ry) < 90.0f) {
                        if (ry < 0.0f) {
                            s->ry = ry + -90.0f;
                        } else {
                            s->ry = ry + 90.0f;
                        }
                    }
                    s->active |= 2;
                    d->timer = (f32)(rand() & 0xFF) / 255.0f + 1.0f;
                }
            }
        } else if (d->phase == 1) {
            for (i = 0; i < 4; i++) {
                if (d->ms.slot[i].active != 0 && d->ms.slot[i].speed == 0.0f) {
                    d->ms.slot[i].speed = 1.0f;
                }
            }
            s = findFreeRipple(&d->ms);
            if (s != NULL) {
                pal = gShieldPalette;
                buildRotationMatrixY(rot, (s16)rand());
                rand();
                s->dir[0] = rot[0][0] * 256.0f;
                s->dir[0] = rot[1][0] * 256.0f;
                s->dir[0] = rot[2][0] * 256.0f;
                c = &pal[6];
                initRipple(s, c);
                /* the order of these overrides decides the schedule of the whole block */
                s->dir[0] = s->dir[2] = 0;
                s->dir[1] = -0x100;
                s->amp = 255.0f;
                s->active |= 4;
                s->thresh = 50000.0f;
                s->t = 0.5f;
                s->speed = 0.0f;
                d->timer = 1.0f;
                d->phase = 2;
            }
        } else if (d->phase == 2) {
            for (i = 0; i < 4; i++) {
                if (d->ms.slot[i].active != 0 && d->ms.slot[i].dir[1] == -0x100) {
                    d->ms.slot[i].thresh = d->timer * 50000.0f;
                    break;
                }
            }
            d->timer -= dt;
            if (d->timer < -1.0f) {
                /*
                 * As in the original, nothing checks that a slot was found. Phase 1 left that ripple with speed 0,
                 * so it never runs out and i stays below 4.
                 */
                d->ms.slot[i].speed = 0.5f;
                d->phase = 3;
            }
        } else {
            /* this form gives the target's rotated loop (first slot tested on its own) */
            for (i = 0; i < 4 && d->ms.slot[i].active == 0; i++) {
            }
            if (i >= 4) {
                destroyNpcSlotByIndex(npc->slot);
                break;
            }
        }
        npcDeformingMeshUpdate((u8 *)&d->ms, dt);
        return 1;
    }
    case 4: {
        void ***drawList = arg;
        struct MeshInstance *mesh;

        if (isMeshSphereVisible(*drawList, (s32)d->mesh, d->frame, d->radius)) {
            transformMeshVerticesForNpc((struct NpcMeshState *)&d->ms);
            showDome(d);
            mesh = d->mesh;
            /* list insert; the do/while(0) is needed for the target's load order */
            do {
                if ((mesh->meshdef0[0].next_meshdef0_pointer = (struct meshdef0 *)**drawList) != NULL) {
                    d->mesh->meshdef0[0].next_meshdef0_pointer->inner.prev_meshdef0_pointer = (struct meshdef0 *)d->mesh->meshdef0;
                }
                d->mesh->meshdef0[0].prev_meshdef0_pointer = NULL;
                **drawList = d->mesh->meshdef0;
            } while (0);
        }
        break;
    }
    case 5: {
        ShieldHit *hit = arg;

        if (hit->kind != 7 && hit->src != NULL) {
            u8 *sparkColor;

            i = 0xC;
            switch (hit->kind) {
            case 0:
            case 1:
            case 3:
            case 5:
            case 6:
                sparkColor = shieldHitColorRed;
                break;
            case 2:
            case 4:
                sparkColor = shieldHitColorGreen;
                i = 0xE;
                break;
            default:
                sparkColor = NULL;
                break;
            }
            spawnRandomScaleColoredEffectFromCaller(hit->src, 0.2f, 1.4f, sparkColor);
            sndAddEmitter(0, (struct SndFVector *)d->frame[0], (struct SndFVector *)d->frame[3], 16.0f, 0.8f, 0, 0xC, 0x7F, 0x50);
            if (d->phase == 0) {
                s = findFreeRipple(&d->ms);
                if (s != NULL) {
                    struct Color4b *rippleColors;

                    mat3x3InverseInto(rot, d->mesh->meshdef0[0].mtx);
                    rotateVec3ByMat3x3(rot, hit->src->dir, hitDir);
                    normalize_vector(hitDir);
                    /* integer address arithmetic: the pointer forms put the base first in the addu */
                    rippleColors = (struct Color4b *)(i * 4 + (s32)gShieldPalette);
                    buildRotationMatrixY(randomRot, (s16)rand());
                    rand();
                    s->dir[0] = randomRot[0][0] * 256.0f;
                    s->dir[0] = randomRot[1][0] * 256.0f;
                    s->dir[0] = randomRot[2][0] * 256.0f;
                    initRipple(s, rippleColors);
                    s->thresh = shieldHitRippleThreshold;
                    s->dir[0] = hitDir[0] * -256.0f;
                    s->dir[1] = hitDir[1] * -256.0f;
                    s->dir[2] = hitDir[2] * -256.0f;
                }
            }
        }
        if (hit->victim != 0xFFFF) {
            destroyNpcSlotByIndex(hit->victim);
        }
        break;
    }
    }
    return 1;
}

/* The spawn block of attachedShieldNpcHandler (WdShieldPartSpawn in main/world_devastator). */
typedef struct {
    HaFrame frame;    /* 0x00 */
    f32 scale[3];     /* 0x30 */
    u16 parentSlot;           /* 0x3C */
    char *name;       /* 0x40 */
} HeavySpawn;

s32 attachedShieldNpcHandler(struct NpcContext *npc, u16 msg, void *arg) {
    Mat4x3 parentFrameMtx;
    Mat4x3 parentInverse;
    f32 rel[3];
    Mat4x3 localAxes; /* only rows 0-2 are set: buildMat34FromFrame does not read row 3 */
    Mat4x3 parentMtx;
    Mat4x3 worldMtx;
    Mat4x3 meshInverse;
    f32 hitDir[3];
    Mat4x3 randomRot;
    ShieldState *d;

    d = npc->ctx;
    switch (msg) {
    case 1: {
        HeavySpawn *spawn = arg;
        f32 one;
        f32 inv;
        f32 (*parentFrame)[3];

        d = rs_malloc(sizeof(*d), 0);
        npc->ctx = d;
        npc->frame = d->frame;
        *(HaFrame *)d->frame = spawn->frame;
        d->phase = 0;
        d->mesh = instantiateHobObjectByName(spawn->name);
        npc->mesh = (u32)d->mesh;
        allocateNpcMeshVertexBuffer((u8 *)&d->ms, (u8 *)d->mesh);
        d->mesh->object_entry->header_end_offset = 0;
        one = 1.0f;
        inv = one / d->mesh->object_entry->afloat;
        d->scale[0] = inv * spawn->scale[0];
        d->scale[1] = inv * spawn->scale[1];
        d->scale[2] = inv * spawn->scale[2];
        inv = d->scale[0];
        if (inv < d->scale[1]) {
            inv = d->scale[1];
        }
        if (inv < d->scale[2]) {
            inv = d->scale[2];
        }
        d->radius = d->mesh->object_entry->afloat_list[2] * inv;
        linkNpcIntoChain(gNpcCategoryHeads[6], npc);
        linkNpcIntoChain(gNpcCategoryHeads[14], npc);
        d->parentSlot = spawn->parentSlot;
        parentFrame = getNpcFrame(spawn->parentSlot);
        buildMat34FromFrame(parentFrameMtx, parentFrame, one);
        parentFrameMtx[3][0] = parentFrameMtx[3][1] = parentFrameMtx[3][2] = 0.0f;
        mat3x3InverseInto(parentInverse, parentFrameMtx);
        rel[0] = d->frame[0][0] - parentFrame[0][0];
        rel[1] = d->frame[0][1] - parentFrame[0][1];
        rel[2] = d->frame[0][2] - parentFrame[0][2];
        transformVec3ByMat34(parentInverse, rel, localAxes[0]);
        transformVec3ByMat34(parentInverse, d->frame[1], localAxes[1]);
        transformVec3ByMat34(parentInverse, d->frame[2], localAxes[2]);
        buildMat34FromFrame(d->local, localAxes, one);
        break;
    }
    case 2:
        rs_free(d->ms.out);
        releaseMeshInstance(d->mesh);
        break;
    case 3: {
        f32 dt = *(f32 *)arg;
        f32 (*parentFrame)[3] = getNpcFrame(d->parentSlot);

        buildMat34FromFrame(parentMtx, parentFrame, 1.0f);
        mat3x4Multiply(parentMtx, d->local, worldMtx);
        extractFrameFromMat34(d->frame, worldMtx);
        *(HaV3 *)d->frame[3] = *(HaV3 *)parentFrame[3];
        npcDeformingMeshUpdate((u8 *)&d->ms, dt);
        break;
    }
    case 4: {
        void ***drawList = arg;
        s32 i;
        struct MeshInstance *mesh;

        for (i = 0; i < 4; i++) {
            if (d->ms.slot[i].active != 0) {
                break;
            }
        }
        if (i < 4 && isMeshSphereVisible(*drawList, (s32)d->mesh, d->frame, d->radius)) {
            buildMat34FromFrameScaled3(d->mesh->meshdef0[0].mtx, d->frame, d->scale);
            transformMeshVerticesForNpc((struct NpcMeshState *)&d->ms);
            mesh = d->mesh;
            /* list insert; the do/while(0) is needed for the target's load order */
            do {
                if ((mesh->meshdef0[0].next_meshdef0_pointer = (struct meshdef0 *)**drawList) != NULL) {
                    d->mesh->meshdef0[0].next_meshdef0_pointer->inner.prev_meshdef0_pointer = (struct meshdef0 *)d->mesh->meshdef0;
                }
                d->mesh->meshdef0[0].prev_meshdef0_pointer = NULL;
                **drawList = d->mesh->meshdef0;
            } while (0);
        }
        break;
    }
    case 5: {
        ShieldHit *hit = arg;
        s32 paletteIdx;

        if (hit->kind != 7) {
            paletteIdx = 0xC;
            if (hit->src != NULL) {
                u8 *sparkColor;
                HaSlot *s;

                switch (hit->kind) {
                case 0:
                case 1:
                case 3:
                case 5:
                case 6:
                    sparkColor = shieldHitColorRed;
                    break;
                case 2:
                case 4:
                    sparkColor = shieldHitColorGreen;
                    paletteIdx = 0xE;
                    break;
                default:
                    sparkColor = NULL;
                    break;
                }
                spawnRandomScaleColoredEffectFromCaller(hit->src, 0.2f, 1.4f, sparkColor);
                sndAddEmitter(0, (struct SndFVector *)d->frame[0], (struct SndFVector *)d->frame[3], 16.0f, 0.8f, 0, 0xC, 0x7F, 0x50);
                s = findFreeRipple(&d->ms);
                if (s != NULL) {
                    struct Color4b *rippleColors;

                    mat3x3InverseInto(meshInverse, d->mesh->meshdef0[0].mtx);
                    rotateVec3ByMat3x3(meshInverse, hit->src->dir, hitDir);
                    normalize_vector(hitDir);
                    /* integer address arithmetic: the pointer forms put the base first in the addu */
                    rippleColors = (struct Color4b *)(paletteIdx * 4 + (s32)gShieldPalette);
                    buildRotationMatrixY(randomRot, (s16)rand());
                    rand();
                    /* the original writes v[0] three times here and overwrites it all below */
                    s->dir[0] = randomRot[0][0] * 256.0f;
                    s->dir[0] = randomRot[1][0] * 256.0f;
                    s->dir[0] = randomRot[2][0] * 256.0f;
                    initRipple(s, rippleColors);
                    s->thresh = shieldHitRippleThreshold;
                    s->dir[0] = hitDir[0] * -256.0f;
                    s->dir[1] = hitDir[1] * -256.0f;
                    s->dir[2] = hitDir[2] * -256.0f;
                }
            }
        }
        if (hit->victim != 0xFFFF) {
            destroyNpcSlotByIndex(hit->victim);
        }
        break;
    }
    }
    return 1;
}

/* "shield_PAL" plus the garbage byte the target has in the string's alignment padding */
const char strShieldPal[12] = "shield_PAL\0" "0";

/* the target only matches when the destination address is an inline argument (it lives in s0 across the call) */
static inline void loadAssetInto(void **dst, const char *name) { *dst = load_asset((char *)name); }

void loadShieldPalette(void) {
    loadAssetInto(&gShieldPalette, strShieldPal);
}

INCLUDE_ASM("asm/nonmatchings/main/shield_ripple_npcs", fake_func_8007C298);
