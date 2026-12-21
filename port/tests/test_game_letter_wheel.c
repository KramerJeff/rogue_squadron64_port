#include "menu_overlay/menu_screens.c"

#include <math.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>

#include "../src/lit_faces.h"

#define GUARD 64

#include "rs64_test.h"

static u8 arena[0x4000];
static u32 alloc_size;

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

u16 getGlyphTextureIdA(u16 fontId, s32 charCode) {
    return (u16)charCode;
}

s16 getGlyphWidth(u16 font, u8 c) {
    return 40;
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

static int inside(const void *p) {
    return (const u8 *)p >= arena && (const u8 *)p < arena + alloc_size;
}

TEST(wheel_nodes_read_as_scene_nodes) {
    struct LetterWheel *w = allocLetterWheel();
    struct meshdef0_inner *n0 = (struct meshdef0_inner *)&w->link;
    struct meshdef0_inner *n1 = (struct meshdef0_inner *)&w->link2;
    struct meshdef1 *a;
    struct meshdef1 *b;
    u32 i;

    check(w != NULL, "wheel_nodes_read_as_scene_nodes: allocated");
    if (w == NULL) {
        return;
    }
    a = n0->meshdef1_pointer;
    b = n1->meshdef1_pointer;
    check(alloc_size == sizeof(*w), "wheel_nodes_read_as_scene_nodes: size");
    for (i = 0; i < GUARD; i++) {
        if (arena[alloc_size + i] != 0xA5) {
            break;
        }
    }
    check(i == GUARD, "wheel_nodes_read_as_scene_nodes: guard");
    check(inside(a) && inside(b), "wheel_nodes_read_as_scene_nodes: meshes inside");
    check((void *)n0->mtx == (void *)w->mat0 && (void *)n1->mtx == (void *)w->mat1, "wheel_nodes_read_as_scene_nodes: matrices");
    check(n0->mtx[0][0] == 1.0f && n1->mtx[2][2] == 1.0f, "wheel_nodes_read_as_scene_nodes: identity");
    if (!inside(a) || !inside(b)) {
        return;
    }
    check((a->flags & ~0x40u) == 0x06C6000B && b->flags == 0x06D6000B, "wheel_nodes_read_as_scene_nodes: flags");
    check(a->vertex_counts[0] == 116 && a->vertex_counts[1] == 29, "wheel_nodes_read_as_scene_nodes: counts");
    check((void *)a->vertex_pointers[0] == (void *)w->verts && (void *)a->vertex_pointers[1] == (void *)w->normals,
          "wheel_nodes_read_as_scene_nodes: vertices and normals");
    check((void *)b->vertex_pointers[0] == (void *)w->verts, "wheel_nodes_read_as_scene_nodes: back vertices");
    check(inside(a->facegroup_pointer) && inside(b->facegroup_pointer), "wheel_nodes_read_as_scene_nodes: groups inside");
    if (!inside(a->facegroup_pointer) || !inside(b->facegroup_pointer)) {
        return;
    }
    check((void *)a->facegroup_pointer->face_offset == (void *)w->front && a->facegroup_pointer->face_count == 29,
          "wheel_nodes_read_as_scene_nodes: front faces");
    check((void *)b->facegroup_pointer->face_offset == (void *)w->back && b->facegroup_pointer->face_count == 29,
          "wheel_nodes_read_as_scene_nodes: back faces");
    check(w->front[3].vert0 == 12 && w->front[3].vert1 == 14 && w->back[3].vert1 == 13, "wheel_nodes_read_as_scene_nodes: face vertices");
}

TEST(glyphs_place_vertices_and_normals_by_name) {
    struct LetterWheel *w = allocLetterWheel();
    f32 angle = (5.0f * 6.2831855f) / 29.0f - 0.108330786f;
    f32 len;

    if (w == NULL) {
        return;
    }
    check(w->meshA.flags & 0x40, "glyphs_place_vertices_and_normals_by_name: front mesh marked");
    check(w->verts[5 * 4][1] == -0.25f && w->verts[5 * 4 + 2][1] == 0.25f, "glyphs_place_vertices_and_normals_by_name: rows");
    check(fabsf((w->verts[5 * 4][0] + w->verts[5 * 4 + 1][0]) * 0.5f - 2.0f * cosf(angle)) < 1e-4f,
          "glyphs_place_vertices_and_normals_by_name: ring x");
    len = sqrtf(w->normals[5][0] * w->normals[5][0] + w->normals[5][2] * w->normals[5][2]);
    check(fabsf(len - 1.0f) < 1e-4f && w->normals[5][1] == 0.0f, "glyphs_place_vertices_and_normals_by_name: normal");
    check(fabsf(w->normals[5][0] + cosf(angle)) < 1e-4f, "glyphs_place_vertices_and_normals_by_name: normal points in");
}

static u32 face_uv_word(const void *face, int k) {
    u32 layout;
    u32 w;
    memcpy(&layout, (const u8 *)face + 4, 4);
    memcpy(&w, (const u8 *)face + (layout & 0x3F) * 4 + k * 4, 4);
    return w;
}

TEST(glyph_texture_coordinates_read_as_words) {
    struct LetterWheel *w = allocLetterWheel();
    static const u32 front[4] = {0x00000000, 0x00001000, 0x10001000, 0x10000000};
    static const u32 back[4] = {0x00000000, 0x10000000, 0x10001000, 0x00001000};
    int k;

    if (w == NULL) {
        return;
    }
    for (k = 0; k < 4; k++) {
        check(face_uv_word(&w->front[7], k) == front[k], "glyph_texture_coordinates_read_as_words: front s high, t low");
        check(face_uv_word(&w->back[7], k) == back[k], "glyph_texture_coordinates_read_as_words: back s high, t low");
    }
}

TEST(menu_lights_read_as_scene_lights) {
    struct Rs64Light *wheel = (struct Rs64Light *)&gLetterWheelLight;
    struct Rs64Light *logo = (struct Rs64Light *)&gRogueLogoLight.light[0];
    struct Rs64Light *medal = (struct Rs64Light *)&gMedalLight.light[1];

    check(wheel->type == 2, "menu lights: the letter wheel light is a point light");
    check(logo[0].type == 1 && logo[1].type == 1, "menu lights: the logo lights are directional");
    check(medal->type == 1, "menu lights: the medal light is directional");
    check(offsetof(struct LetterWheelLight, pos) == offsetof(struct Rs64Light, pos), "menu lights: wheel pos");
    check(offsetof(struct LetterWheelLight, colorR) == offsetof(struct Rs64Light, color), "menu lights: wheel colour");
    check(offsetof(struct LetterWheelLight, range) == offsetof(struct Rs64Light, range), "menu lights: wheel range");
    check(offsetof(struct MenuLight, dir) == offsetof(struct Rs64Light, dir), "menu lights: dir");
    check(offsetof(struct MenuLight, color) == offsetof(struct Rs64Light, color), "menu lights: colour");
    check(sizeof(struct MenuLight) >= sizeof(struct Rs64Light), "menu lights: size");
    check(sizeof(struct LetterWheelLight) >= sizeof(struct Rs64Light), "menu lights: wheel size");
}
