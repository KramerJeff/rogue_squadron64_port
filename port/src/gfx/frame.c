#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"

void rs64_gfx_frame_reset(Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->texture_count; i++) {
        free(f->textures[i].ktx2);
        f->textures[i].ktx2 = NULL;
        f->textures[i].ktx2_size = 0;
        f->textures[i].hd_key[0] = '\0';
    }
    rs64_gfx_texture_epoch_bump();
    f->vertex_count = 0;
    f->draw_count = 0;
    f->texture_count = 0;
    f->cimg = 0;
    f->width = 0;
    f->height = 0;
    f->commands = 0;
    f->unknown = 0;
    f->errors = 0;
    f->lit_reported = 0;
    f->hd_new = 0;
    f->hd_all = 0;
    f->hd_begun = 0;
    f->original_art = 0;
    f->wide_art = 0;
    f->boot_logos = 0;
    f->area = 0;
    f->scene_look = 0;
    f->scene_end = 0;
    f->water_view_count = 0;
    f->dome_count = 0;
    f->sun.on = 0;
    f->lamp_count = 0;
    f->sky = 0;
    f->cast_count = 0;
    f->cast_vertex_count = 0;
    f->model_count = 0;
    f->vi.valid = 0;
    f->open_state = NULL;
}

static void *grow(void *p, u32 *cap, u32 need, size_t size) {
    u32 n = *cap ? *cap : 256;
    while (n < need) {
        n *= 2;
    }
    if (n != *cap) {
        p = realloc(p, n * size);
        if (p == NULL) {
            fprintf(stderr, "rs64: out of memory for the graphics frame\n");
            abort();
        }
        *cap = n;
    }
    return p;
}

Rs64GfxVertex *rs64_gfx_frame_add_vertices(Rs64GfxFrame *f, u32 count) {
    Rs64GfxVertex *v;
    f->vertices = grow(f->vertices, &f->vertex_cap, f->vertex_count + count, sizeof(*f->vertices));
    v = &f->vertices[f->vertex_count];
    f->vertex_count += count;
    return v;
}

Rs64GfxDraw *rs64_gfx_frame_add_draw(Rs64GfxFrame *f) {
    f->open_state = NULL;
    f->draws = grow(f->draws, &f->draw_cap, f->draw_count + 1, sizeof(*f->draws));
    return &f->draws[f->draw_count++];
}

Rs64GfxModelView *rs64_gfx_frame_add_model(Rs64GfxFrame *f) {
    f->models = grow(f->models, &f->model_cap, f->model_count + 1, sizeof(*f->models));
    return &f->models[f->model_count++];
}

static Rs64GfxDraw *add_cast_draw(Rs64GfxFrame *f, const Rs64GfxDraw *proto) {
    Rs64GfxDraw *d;

    f->casts = grow(f->casts, &f->cast_cap, f->cast_count + 1, sizeof(*f->casts));
    d = &f->casts[f->cast_count++];
    *d = *proto;
    d->first_vertex = f->cast_vertex_count;
    d->vertex_count = 0;
    return d;
}

Rs64GfxDraw *rs64_gfx_frame_add_model_cast(Rs64GfxFrame *f, const Rs64GfxDraw *proto) {
    Rs64GfxDraw *d = add_cast_draw(f, proto);

    d->model = f->model_count;
    return d;
}

Rs64GfxVertex *rs64_gfx_frame_add_cast(Rs64GfxFrame *f, const Rs64GfxDraw *proto) {
    Rs64GfxDraw *d = f->cast_count != 0 ? &f->casts[f->cast_count - 1] : NULL;
    Rs64GfxDraw same = *proto;
    Rs64GfxVertex *v;

    if (d != NULL) {
        same.first_vertex = d->first_vertex;
        same.vertex_count = d->vertex_count;
    }
    if (d == NULL || memcmp(&same, d, sizeof(same)) != 0) {
        d = add_cast_draw(f, proto);
    }
    f->cast_vertices = grow(f->cast_vertices, &f->cast_vertex_cap, f->cast_vertex_count + 3, sizeof(*f->cast_vertices));
    v = &f->cast_vertices[f->cast_vertex_count];
    f->cast_vertex_count += 3;
    d->vertex_count += 3;
    return v;
}
