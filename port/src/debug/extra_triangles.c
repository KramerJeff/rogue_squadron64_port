#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/mbi.h>

#include "../gfx/gfx.h"
#include "../gfx/static_model.h"
#include "../mission_hooks.h"
#include "extra_triangles.h"

#define ACROSS 16
#define PER_STRIP ((ACROSS - 1) * 2)
#define STRIPS ((RS64_EXTRA_TRIANGLES_MAX + PER_STRIP - 1) / PER_STRIP)
#define COLOURS 64
#define HALF 8192
#define ONE 0x10000u
#define SCALE 4u
#define OP(x) ((u32)(u8)(x) << 24)
#define SETUP 24

typedef struct {
    s16 x, y, z, pad;
} Corner;

static Gfx commands[SETUP + STRIPS + RS64_EXTRA_TRIANGLES_MAX * 4];
static Corner corners[STRIPS][ACROSS * 2];
static u8 colours[COLOURS][4];
static u32 matrices[2][16];
static int triangles;
static u32 model;
static int owed;
static void (*next_hook)(int frame);

static u32 address(const void *p) {
    return (u32)(uintptr_t)p;
}

static void put(Gfx **p, u32 w0, u32 w1) {
    (*p)->words.w0 = w0;
    (*p)->words.w1 = w1;
    (*p)++;
}

static void diagonal(u32 m[16], u32 across, u32 deep) {
    u32 i;

    for (i = 0; i < 16; i++) {
        m[i] = 0;
    }
    m[0] = across & 0xFFFF0000u;
    m[8] = across << 16;
    m[2] = across >> 16;
    m[10] = across & 0xFFFF;
    m[5] = deep & 0xFFFF0000u;
    m[13] = deep << 16;
    m[7] = 1;
}

int rs64_extra_triangles_parse(const char *text) {
    int n = 0;

    if (text[0] == '\0') {
        return 0;
    }
    for (; *text != '\0'; text++) {
        if (*text < '0' || *text > '9') {
            return 0;
        }
        n = n * 10 + (*text - '0');
        if (n > RS64_EXTRA_TRIANGLES_MAX) {
            return 0;
        }
    }
    return n;
}

static int columns(int strips) {
    int wide = 1;

    while (wide * wide * (ACROSS - 1) < strips) {
        wide++;
    }
    return wide;
}

static void place_corners(int strips) {
    int wide = columns(strips);
    int tall = (strips + wide - 1) / wide;
    int strip;
    int i;

    for (strip = 0; strip < strips; strip++) {
        int column = strip % wide;
        int row = strip / wide;

        for (i = 0; i < ACROSS * 2; i++) {
            corners[strip][i].x =
                (s16)(-HALF + 2 * HALF * (column * (ACROSS - 1) + i % ACROSS) / (wide * (ACROSS - 1)));
            corners[strip][i].y = (s16)(-HALF + 2 * HALF * (row + i / ACROSS) / tall);
            corners[strip][i].z = 0;
        }
    }
}

static void state(Gfx **p) {
    diagonal(matrices[0], ONE, ONE);
    diagonal(matrices[1], SCALE, ONE);
    put(p, 0x01000040 | ((G_MTX_PROJECTION | G_MTX_LOAD) << 16), address(matrices[0]));
    put(p, 0x01000040 | (G_MTX_LOAD << 16), address(matrices[1]));
    put(p, OP(G_TEXTURE), 0);
    put(p, OP(G_CLEARGEOMETRYMODE), 0xFFFFFFFF);
    put(p, OP(G_SETGEOMETRYMODE), G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK | G_FOG);
    gDPSetCycleType((*p)++, G_CYC_2CYCLE);
    gDPSetCombineMode((*p)++, G_CC_SHADE, G_CC_PASS2);
    gDPSetRenderMode((*p)++, G_RM_FOG_SHADE_A, G_RM_AA_ZB_OPA_SURF2);
    gDPSetAlphaCompare((*p)++, G_AC_NONE);
    gDPSetDepthSource((*p)++, G_ZS_PIXEL);
    put(p, 0x02000000 | (sizeof(colours) - 1), address(colours));
}

static void corners_of(int n, int at[3]) {
    int i = n % PER_STRIP / 2;

    at[0] = i;
    at[1] = n % 2 ? i + ACROSS + 1 : i + ACROSS;
    at[2] = n % 2 ? i + 1 : i + ACROSS + 1;
}

static void triangle(Gfx **p, int n) {
    int at[3];

    corners_of(n, at);

    put(p, 0xBF000002, (u32)(at[0] * 5 << 16 | at[1] * 5 << 8 | at[2] * 5));
    put(p, (u32)((n * 4 & 0xFC) << 16 | (n * 8 & 0xFC) << 8 | (n * 12 & 0xFC)), 0);
    put(p, (u32)n << 16 | (u32)(n & 0xFF), (u32)(n + 32) << 16);
    put(p, 0, 0);
}

static u32 stored(int count) {
    Rs64ModelVertex *vertices = calloc((size_t)count * 3, sizeof(*vertices));
    u16 *indices = malloc((size_t)count * 3 * sizeof(*indices));
    Rs64ModelGroup group = {0, (u32)count * 3};
    Rs64ModelShape shape = {vertices, (u32)count * 3, indices, (u32)count * 3, &group, 1};
    u32 made = 0;
    int n;
    int k;

    if (vertices != NULL && indices != NULL) {
        for (n = 0; n < count; n++) {
            int at[3];

            corners_of(n, at);
            for (k = 0; k < 3; k++) {
                Rs64ModelVertex *v = &vertices[n * 3 + k];
                const Corner *c = &corners[n / PER_STRIP][at[k]];

                v->x = c->x;
                v->y = c->y;
                v->z = c->z;
                memcpy(&v->r, colours[n * (k + 1) % COLOURS], 4);
                indices[n * 3 + k] = (u16)(n * 3 + k);
            }
        }
        made = rs64_model_add(&shape);
    }
    free(vertices);
    free(indices);
    return made;
}

void rs64_extra_triangles_set(int count) {
    int strips = (count + PER_STRIP - 1) / PER_STRIP;
    Gfx *p = commands + 2;
    int i;

    triangles = count;
    if (model != 0) {
        rs64_model_remove(model);
        model = 0;
    }
    __atomic_store_n(&owed, 0, __ATOMIC_RELAXED);
    if (count == 0) {
        return;
    }
    for (i = 0; i < COLOURS; i++) {
        colours[i][0] = (u8)(64 + i * 3);
        colours[i][1] = (u8)(255 - i * 3);
        colours[i][2] = (u8)(i % 8 * 32);
        colours[i][3] = 255;
    }
    place_corners(strips);
    state(&p);
    if (rs64_models_on()) {
        model = stored(count);
        put(&p, RS64_MODEL_MARK, rs64_model_mark(model, 0));
        put(&p, OP(G_ENDDL), 0);
        return;
    }
    for (i = 0; i < count; i++) {
        if (i % PER_STRIP == 0) {
            put(&p, 0x04000000 | (ACROSS * 2) << 10 | (sizeof(corners[0]) - 1), address(corners[i / PER_STRIP]));
        }
        triangle(&p, i);
    }
    put(&p, OP(G_ENDDL), 0);
}

void rs64_extra_triangles_step(int frame) {
    __atomic_fetch_add(&owed, 1, __ATOMIC_RELAXED);
    if (next_hook != NULL) {
        next_hook(frame);
    }
}

u32 rs64_extra_triangles_list(u32 list) {
    if (triangles == 0 || __atomic_load_n(&owed, __ATOMIC_RELAXED) <= 0) {
        return list;
    }
    __atomic_fetch_sub(&owed, 1, __ATOMIC_RELAXED);
    commands[1].words.w0 = OP(G_DL) | G_DL_PUSH << 16;
    commands[1].words.w1 = list;
    return address(commands);
}

void rs64_extra_triangles_install(void) {
    const char *text = getenv("RS64_EXTRA_TRIANGLES");
    int count;

    if (text == NULL) {
        return;
    }
    count = rs64_extra_triangles_parse(text);
    if (count == 0) {
        fprintf(stderr, "rs64: RS64_EXTRA_TRIANGLES is a whole number from 1 to %d, not '%s'\n", RS64_EXTRA_TRIANGLES_MAX,
                text);
        exit(1);
    }
    rs64_extra_triangles_set(count);
    next_hook = rs64_mission_step_hook;
    rs64_mission_step_hook = rs64_extra_triangles_step;
    rs64_gfx_list_hook = rs64_extra_triangles_list;
}
