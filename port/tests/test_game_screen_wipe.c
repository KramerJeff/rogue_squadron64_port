#include "menu_overlay/menu_screens.c"

#include <stdio.h>
#include <string.h>

#define ARENA_SIZE 0x10000
#define GUARD 64

#include "rs64_test.h"

static u8 arena[ARENA_SIZE];
static u32 arena_used;
static u8 *allocs[8];
static u32 alloc_sizes[8];
static int alloc_count;

void *rs_malloc(u32 size, u16 flags) {
    u8 *p;
    arena_used = (arena_used + 15) & ~15u;
    p = arena + arena_used;
    memset(p, 0xA5, size + GUARD);
    arena_used += size + GUARD;
    if (alloc_count < 8) {
        allocs[alloc_count] = p;
        alloc_sizes[alloc_count] = size;
        alloc_count++;
    }
    return p;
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

static u16 next_rand;

u16 rand(void) {
    return next_rand;
}

int rs64_wipe_direction(int picked) {
    return picked;
}

static int sides;

int rs64_wipe_side_columns(int columns) {
    (void)columns;
    return sides;
}

void rs64_milestone(const char *name) {
    (void)name;
}

static int guard_intact(const u8 *p, u32 size) {
    u32 i;
    for (i = 0; i < GUARD; i++) {
        if (p[size + i] != 0xA5) {
            return 0;
        }
    }
    return 1;
}

static int inside(const void *p, const void *base, u32 size) {
    return (const u8 *)p >= (const u8 *)base && (const u8 *)p < (const u8 *)base + size;
}

#define COLS 4
#define ROWS 2

struct WipeImage {
    struct TextureContext ctx;
    struct ui_element elem;
    u16 elemIds[COLS * ROWS];
    u16 ctxIds[COLS * ROWS];
};

static void make_image(struct WipeImage *img, u16 base) {
    int i;
    memset(img, 0, sizeof(*img));
    img->ctx.uiElement = &img->elem;
    img->ctx.tileTextureIds = img->ctxIds;
    img->elem.texture_count = COLS;
    img->elem.tileRows = ROWS;
    img->elem.texture_id_pointer = img->elemIds;
    for (i = 0; i < COLS * ROWS; i++) {
        img->elemIds[i] = base + i;
        img->ctxIds[i] = base + 0x100 + i;
    }
}

static u32 face_word(const struct ScreenWipeQuad *q, u32 offset) {
    u32 w;
    memcpy(&w, (const u8 *)q + offset, sizeof(w));
    return w;
}

TEST(wipe_views_agree) {
    check(offsetof(struct ScreenWipe, oldImage) == offsetof(struct ScreenWipeState, oldImage), "wipe_views_agree: oldImage");
    check(offsetof(struct ScreenWipe, newImage) == offsetof(struct ScreenWipeState, newImage), "wipe_views_agree: newImage");
    check(offsetof(struct ScreenWipe, direction) == offsetof(struct ScreenWipeState, direction), "wipe_views_agree: direction");
    check(offsetof(struct ScreenWipe, lastColumn) == offsetof(struct ScreenWipeState, lastColumn), "wipe_views_agree: lastColumn");
    check(offsetof(struct ScreenWipeGrid, tileCols) == offsetof(struct ui_element, texture_count), "wipe_views_agree: grid tileCols");
    check(offsetof(struct ScreenWipeGrid, tileRows) == offsetof(struct ui_element, tileRows), "wipe_views_agree: grid tileRows");
    check(offsetof(struct ScreenWipeGrid, tileTextureIds) == offsetof(struct ui_element, texture_id_pointer), "wipe_views_agree: grid ids");
    check(offsetof(struct ScreenWipeImage, uiElement) == offsetof(struct TextureContext, uiElement), "wipe_views_agree: image uiElement");
    check(offsetof(struct ScreenWipeImage, tileTextureIds) == offsetof(struct TextureContext, tileTextureIds), "wipe_views_agree: image ids");
}

TEST(wipe_texture_pairs_read_s_high) {
    static struct WipeImage oldImg;
    static struct WipeImage newImg;
    struct ScreenWipeHandle *h;
    struct ScreenWipeQuad *q;

    make_image(&oldImg, 0x10);
    make_image(&newImg, 0x40);
    alloc_count = 0;
    h = allocScreenWipe();
    next_rand = 1;
    startScreenWipe((struct ScreenWipeState *)h, 0, (intptr_t)&oldImg.ctx, (intptr_t)&newImg.ctx);
    next_rand = 0;
    h->progress = 0.25f;
    updateScreenWipeMesh((struct ScreenWipeState *)h);
    q = &h->mesh->quads[1];
    check(face_word(q, 0x14) == 0x0C000000u, "wipe_texture_pairs_read_s_high: pair 0");
    check(face_word(q, 0x18) == 0x10000000u, "wipe_texture_pairs_read_s_high: pair 1");
    check(face_word(q, 0x1C) == 0x10001000u, "wipe_texture_pairs_read_s_high: pair 2");
    check(face_word(q, 0x20) == 0x0C001000u, "wipe_texture_pairs_read_s_high: pair 3");
}

TEST(wipe_direction_1_uses_its_own_coordinates) {
    static struct WipeImage oldImg;
    static struct WipeImage newImg;
    struct ScreenWipeHandle *h;
    struct ScreenWipeQuad *q;

    make_image(&oldImg, 0x10);
    make_image(&newImg, 0x40);
    alloc_count = 0;
    h = allocScreenWipe();
    next_rand = 1;
    startScreenWipe((struct ScreenWipeState *)h, 0, (intptr_t)&oldImg.ctx, (intptr_t)&newImg.ctx);
    next_rand = 0;
    check(h->direction == 1, "wipe_direction_1_uses_its_own_coordinates: direction 1");
    h->progress = 0.25f;
    updateScreenWipeMesh((struct ScreenWipeState *)h);
    q = &h->mesh->quads[0];
    check(q->texS0 == 0 && q->texS1 == 0x1000 - 0x400 && q->texS2 == 0x1000 - 0x400 && q->texS3 == 0,
          "wipe_direction_1_uses_its_own_coordinates: quad 0 s from case 1");
    check(q->color0.a == 63 && q->color1.a == 0xFF && q->color2.a == 0xFF && q->color3.a == 63,
          "wipe_direction_1_uses_its_own_coordinates: quad 0 alpha from case 1");
    q = &h->mesh->quads[1];
    check(q->texS0 == 0x1000 - 0x400 && q->texS1 == 0x1000 && q->texS2 == 0x1000 && q->texS3 == 0x1000 - 0x400,
          "wipe_direction_1_uses_its_own_coordinates: quad 1 s from case 1");
    check(q->color0.a == 0 && q->color1.a == 63 && q->color2.a == 63 && q->color3.a == 0,
          "wipe_direction_1_uses_its_own_coordinates: quad 1 alpha from case 1");
}

TEST(wipe_mesh_points_inside_itself) {
    struct ScreenWipeHandle *h;
    struct ScreenWipeMeshBlob *b;
    u32 size;

    alloc_count = 0;
    h = allocScreenWipe();
    b = h->mesh;
    size = alloc_sizes[1];
    check((u8 *)b == allocs[1], "wipe_mesh_points_inside_itself: mesh is the second allocation");
    check(size == sizeof(*b), "wipe_mesh_points_inside_itself: allocation size");
    check(b->node.meshdef1_pointer == &b->mesh, "wipe_mesh_points_inside_itself: node mesh");
    check(b->node.next_meshdef0_pointer == NULL && b->node.prev_meshdef0_pointer == NULL, "wipe_mesh_points_inside_itself: node links");
    check(b->node.mtx[0][0] == 1.0f && b->node.mtx[1][1] == 1.0f && b->node.mtx[2][2] == 1.0f, "wipe_mesh_points_inside_itself: identity");
    check(b->mesh.flags == 0x08260001, "wipe_mesh_points_inside_itself: mesh flags");
    check(b->mesh.vertex_counts[0] == 0xC0, "wipe_mesh_points_inside_itself: vertex count");
    check(b->mesh.facegroup_pointer == &b->group, "wipe_mesh_points_inside_itself: face group");
    check((void *)b->mesh.vertex_pointers[0] == (void *)b->verts, "wipe_mesh_points_inside_itself: vertices");
    check(b->group.face_offset == (struct face *)b->quads, "wipe_mesh_points_inside_itself: faces");
    check(b->group.face_count == 0x30, "wipe_mesh_points_inside_itself: face count");
    check(inside(b->mesh.facegroup_pointer, b, size) && inside(b->mesh.vertex_pointers[0], b, size)
          && inside(b->group.face_offset, b, size) && inside(b->node.meshdef1_pointer, b, size),
          "wipe_mesh_points_inside_itself: every pointer inside");
    check((u8 *)&b->verts[0xC0] == (u8 *)b + size, "wipe_mesh_points_inside_itself: vertices end the block");
    check(b->quads[5].vert0 == 20 && b->quads[5].vert1 == 21 && b->quads[5].vert2 == 23 && b->quads[5].vert3 == 22,
          "wipe_mesh_points_inside_itself: quad vertices");
    check(b->quads[5].flags == 0x9E && b->quads[5].layout == 0x0D0C9005 && b->quads[5].texT2 == 0x1000,
          "wipe_mesh_points_inside_itself: quad fields");
    check(sizeof(struct ScreenWipeQuad) == 0x34, "wipe_mesh_points_inside_itself: quad size as in the HOB faces");
}

TEST(wipe_swaps_the_first_column) {
    static struct WipeImage oldImg;
    static struct WipeImage newImg;
    struct ScreenWipeHandle *h;
    u8 *handle_mem;
    u32 handle_size;
    u8 *mesh_mem;
    u32 mesh_size;
    int r;

    make_image(&oldImg, 0x10);
    make_image(&newImg, 0x40);
    alloc_count = 0;
    h = allocScreenWipe();
    check(alloc_count == 2, "wipe_swaps_the_first_column: two allocations");
    handle_mem = allocs[0];
    handle_size = alloc_sizes[0];
    mesh_mem = allocs[1];
    mesh_size = alloc_sizes[1];
    check(handle_mem == (u8 *)h, "wipe_swaps_the_first_column: handle is the first allocation");
    startScreenWipe((struct ScreenWipeState *)h, 0, (intptr_t)&oldImg.ctx, (intptr_t)&newImg.ctx);
    for (r = 0; r < ROWS; r++) {
        check(oldImg.elemIds[r * COLS] == 0x10 + r * COLS, "wipe_swaps_the_first_column: start swaps nothing");
    }
    stepScreenWipe((struct ScreenWipe *)h, 0.2f);
    for (r = 0; r < ROWS; r++) {
        check(oldImg.elemIds[r * COLS] == 0x40 + r * COLS, "wipe_swaps_the_first_column: element ids of column 0");
        check(newImg.elemIds[r * COLS] == 0x10 + r * COLS, "wipe_swaps_the_first_column: new element ids of column 0");
        check(oldImg.ctxIds[r * COLS] == 0x140 + r * COLS, "wipe_swaps_the_first_column: context ids of column 0");
        check(oldImg.elemIds[r * COLS + 1] == 0x11 + r * COLS, "wipe_swaps_the_first_column: column 1 untouched");
    }
    check(h->mesh != NULL && h->mesh->quads[1].material == (u32)0x40 << 16, "wipe_swaps_the_first_column: quad 1 shows the new image's column 0");
    check(h->mesh->group.face_count == ROWS * 3, "wipe_swaps_the_first_column: three quads per row");
    check(h->mesh->mesh.vertex_counts[0] == ROWS * 3 * 4, "wipe_swaps_the_first_column: four vertices per quad");
    check(guard_intact(handle_mem, handle_size), "wipe_swaps_the_first_column: handle guard");
    check(guard_intact(mesh_mem, mesh_size), "wipe_swaps_the_first_column: mesh guard");
}

static const struct ScreenWipeQuad *quad_over(const struct ScreenWipeMeshBlob *b, float x, float *alpha, float *s) {
    const struct ScreenWipeQuad *found = NULL;
    int i;

    for (i = 0; i < 3; i++) {
        const struct ScreenWipeQuad *q = &b->quads[i];
        float x0 = b->verts[i * 4].x;
        float x1 = b->verts[i * 4 + 1].x;
        float at = (x - x0) / (x1 - x0);

        if (x0 < x1 && at > 0.0f && at < 1.0f) {
            found = q;
            *alpha = q->color0.a + (q->color1.a - q->color0.a) * at;
            *s = q->texS0 + (q->texS1 - q->texS0) * at;
        }
    }
    return found;
}

static void sweep(int direction, int side_columns) {
    static struct WipeImage oldImg;
    static struct WipeImage newImg;
    struct ScreenWipeHandle *h;
    int wrong_order = 0;
    int old_again = 0;
    int wrong_part = 0;
    int steps = 0;
    int done = 0;
    int c;

    make_image(&oldImg, 0x10);
    make_image(&newImg, 0x40);
    alloc_count = 0;
    arena_used = 0;
    sides = side_columns;
    h = allocScreenWipe();
    next_rand = direction;
    startScreenWipe((struct ScreenWipeState *)h, 0, (intptr_t)&oldImg.ctx, (intptr_t)&newImg.ctx);
    while (!done && steps < 1000) {
        u16 shown[COLS];
        float before = 255.0f;
        int i;

        for (c = 0; c < COLS; c++) {
            shown[c] = oldImg.elemIds[c];
        }
        done = stepScreenWipe((struct ScreenWipe *)h, 1.0f / 60.0f) & 0xFF;
        steps++;
        for (i = 0; i < (COLS + 2 * side_columns) * 8; i++) {
            float along = (i + 0.37f) / 8.0f - side_columns;
            float column = direction == 0 ? along : COLS - along;
            int tile = column < 0.0f ? 0 : column >= COLS ? COLS - 1 : (int)column;
            float alpha = 0.0f;
            float s = 0.0f;
            const struct ScreenWipeQuad *q = quad_over(h->mesh, column - COLS / 2.0f, &alpha, &s);
            float under = shown[tile] >= 0x40 ? 255.0f : 0.0f;
            float over = q != NULL && q->material >> 16 >= 0x40 ? 255.0f : 0.0f;
            float now = under + (over - under) * alpha / 255.0f;

            wrong_order += now > before + 2.0f;
            old_again += shown[tile] >= 0x40 && now < 253.0f;
            before = now;
            if (q != NULL && shown[tile] < 0x40) {
                float off = s - (column - tile) * 4096.0f;

                wrong_part += q->material >> 16 != (u32)0x40 + tile || off < -8.0f || off > 8.0f;
            }
        }
    }
    checkf(done && wrong_order == 0, "direction %d, %d side columns: %d spots show the new picture ahead of the band",
           direction, side_columns, wrong_order);
    checkf(old_again == 0, "direction %d, %d side columns: %d spots show the old picture again", direction, side_columns, old_again);
    checkf(wrong_part == 0, "direction %d, %d side columns: %d spots show another part", direction, side_columns, wrong_part);
    for (c = 0; c < COLS * ROWS; c++) {
        checkf(oldImg.elemIds[c] == 0x40 + c, "direction %d, %d side columns: tile %d is the new one", direction, side_columns, c);
    }
    checkf(steps > 30 && steps < 40, "direction %d, %d side columns: %d steps, want about 35", direction, side_columns, steps);
    sides = 0;
}

TEST(the_band_passes_over_the_side_art) {
    int direction;
    int side_columns;

    for (direction = 0; direction < 2; direction++) {
        for (side_columns = 0; side_columns <= 4; side_columns++) {
            sweep(direction, side_columns);
        }
    }
}
