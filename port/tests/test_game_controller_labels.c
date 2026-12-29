#include "menu_overlay/menu_screens.c"

#include <math.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>

#define GUARD 64
#define LABELS 14

#include "rs64_test.h"

static u8 arena[0x8000];
static u32 alloc_size;
u32 gFrameCounter;
static int text_alpha = -1;

void *rs_malloc(u32 size, u16 flags) {
    alloc_size = size;
    memset(arena, 0xA5, sizeof(arena));
    return size + GUARD <= sizeof(arena) ? arena : NULL;
}

void rs_memset(void *p, u8 v, u32 n) {
    memset(p, v, n);
}

void setMat34Identity(Mat4x3 m) {
    memset(m, 0, sizeof(Mat4x3));
    m[0][0] = 1.0f;
    m[1][1] = 1.0f;
    m[2][2] = 1.0f;
}

void buildScaleMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    memset(m, 0, sizeof(Mat4x3));
    m[0][0] = x;
    m[1][1] = y;
    m[2][2] = z;
}

void translateMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    m[3][0] += x;
    m[3][1] += y;
    m[3][2] += z;
}

f32 normalize_vector(Vec3f v) {
    f32 len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len != 0.0f) {
        v[0] /= len;
        v[1] /= len;
        v[2] /= len;
    }
    return len;
}

void vec3Cross(Vec3f out, Vec3f a, Vec3f b) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

void setFontTextAlpha(u16 fontId, u16 slot, u8 alpha) {
    if (fontId == 8 && slot == 0) {
        text_alpha = alpha;
    }
}

f32 quadraticEaseInOut(f32 t) {
    return t;
}

static int inside(const void *p, u32 size) {
    return (const u8 *)p >= arena && (const u8 *)p + size <= arena + alloc_size;
}

static u8 alpha_of(const struct face *faces, int face, int corner) {
    const u8 *f = (const u8 *)faces + face * 0x34;
    u32 layout;

    memcpy(&layout, f + 4, 4);
    return f[((layout >> 12) & 0x3F) * 4 + corner * 4 + 3];
}

TEST(labels_read_as_scene_nodes) {
    void *list[8] = {0};
    void *labels = allocControllerLabelLines();
    struct meshdef0_inner *n;
    struct meshdef0_inner *prev = NULL;
    int count = 0;
    int i;

    check(labels != NULL, "allocated");
    if (labels == NULL) {
        return;
    }
    drawControllerLabelLines(list, labels, 0.5f);
    check(text_alpha == 127, "the names fade with the lines");
    for (i = 0; i < GUARD && arena[alloc_size + i] == 0xA5; i++) {
    }
    check(i == GUARD, "nothing written past the end");
    for (n = list[0]; n != NULL && count < LABELS; n = (struct meshdef0_inner *)n->next_meshdef0_pointer) {
        struct meshdef1 *m;
        struct facegroup *g;
        const f32 *v;
        const u8 *f;
        u32 size;
        int ok;

        if (!inside(n, sizeof(*n))) {
            break;
        }
        check((void *)n->prev_meshdef0_pointer == (void *)prev, "the list links back");
        check(n->parent == NULL && n->firstChild == NULL, "a label has no family");
        check(fabsf(n->mtx[0][0] - 0.35664f) < 1e-5f && fabsf(n->mtx[3][2] - 2.41421f) < 1e-5f, "matrix");
        m = n->meshdef1_pointer;
        ok = inside(m, sizeof(*m));
        check(ok, "mesh inside");
        if (!ok) {
            return;
        }
        check((m->flags & ~0x20u) == 0x60009 && m->vertex_counts[0] == 8, "mesh");
        check(m->next_meshdef1_pointer == NULL && m->sourceMesh == NULL, "one mesh");
        g = m->facegroup_pointer;
        v = (const f32 *)m->vertex_pointers[0];
        ok = inside(g, sizeof(*g)) && inside(v, 8 * 12) && inside(g->face_offset, 2 * 0x34);
        check(ok, "faces and vertices inside");
        if (!ok) {
            return;
        }
        check(g->face_count == 2 && g->next_facegroup == NULL, "two faces");
        f = (const u8 *)g->face_offset;
        memcpy(&size, f + 0x34 + 4, 4);
        check(size == 0x0D0C9005 && *(const s16 *)(f + 0x34 + 0xC) == 4 && *(const s16 *)(f + 0x34 + 0x10) == 7,
              "the second face draws the line");
        check(fabsf(v[3] - v[0] - 0.08f) < 1e-4f && fabsf(v[7] - v[1] - 0.16f) < 1e-4f, "the box round the button");
        check(alpha_of(g->face_offset, 0, 0) == 82 && alpha_of(g->face_offset, 0, 3) == 82, "box alpha");
        check(alpha_of(g->face_offset, 1, 0) == 44 && alpha_of(g->face_offset, 1, 3) == 44, "line alpha");
        prev = n;
        count++;
    }
    check(count == LABELS && n == NULL, "fourteen labels in the list");
}
