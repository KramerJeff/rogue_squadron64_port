#ifndef MODEL_LIGHT_H
#define MODEL_LIGHT_H

#include <string.h>

#include "hob.h"
#include "../src/gfx/static_model.h"
#include "../src/lit_faces.h"

#define LIT_FACES 6

u32 gLightCacheValidMask[0x20];
u8 D_main_bss_8011DC68[0xB000];

static struct Rs64Light lamps[RS64_MODEL_LIGHTS + 2];
static struct Rs64Light *lamps_near;
static struct Rs64Light *lamps_mesh;

static void lamp(int i, int type, const float *place, const float *colour, float range) {
    struct Rs64Light *l = &lamps[i];

    memset(l, 0, sizeof(*l));
    l->type = (u8)type;
    memcpy(l->viewPos, place, sizeof(l->viewPos));
    memcpy(l->viewDir, place, sizeof(l->viewDir));
    memcpy(l->color, colour, sizeof(l->color));
    l->range = l->viewRange = range;
}

static void link_lamps(int count) {
    int i;

    lamps_near = lamps_mesh = NULL;
    for (i = 0; i < count; i++) {
        struct Rs64Light **list = i < count / 2 ? &lamps_near : &lamps_mesh;
        lamps[i].next = *list;
        *list = &lamps[i];
    }
}

static void light_quads(Rs64ModelVertex *v, int count, const struct Rs64LitMaterial *material) {
    static s16 places[LIT_FACES * 4][4];
    static s16 normals[LIT_FACES * 4][4];
    struct Rs64LitRenderCtx ctx = {NULL, NULL};
    struct meshdef1 mesh;
    u32 base[4];
    u32 lit[4];
    int f;
    int i;

    memset(&mesh, 0, sizeof(mesh));
    memset(gLightCacheValidMask, 0, sizeof(gLightCacheValidMask));
    for (i = 0; i < LIT_FACES * 4; i++) {
        places[i][0] = (s16)v[i].x;
        places[i][1] = (s16)v[i].y;
        places[i][2] = (s16)v[i].z;
        normals[i][0] = (s16)(v[i].nx * 256.0f);
        normals[i][1] = (s16)(v[i].ny * 256.0f);
        normals[i][2] = (s16)(v[i].nz * 256.0f);
    }
    link_lamps(count);
    ctx.lights = lamps_near;
    mesh.unk10 = (uintptr_t)lamps_mesh;
    mesh.vertex_pointers[0] = (struct vertex *)places;
    mesh.vertex_pointers[1] = (struct vertex *)normals;
    for (f = 0; f < LIT_FACES; f++) {
        u16 index[4];
        for (i = 0; i < 4; i++) {
            index[i] = (u16)(f * 4 + i);
            memcpy(&base[i], &v[f * 4 + i].r, 4);
        }
        transformAndEmitFaceVertices(lit, index, base, index, 0x38, (void *)material, (intptr_t)&ctx, &mesh);
        for (i = 0; i < 4; i++) {
            memcpy(&v[f * 4 + i].r, &lit[i], 4);
        }
    }
}

#endif
