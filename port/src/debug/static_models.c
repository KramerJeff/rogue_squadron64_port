#include "static_models.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../gfx/static_model.h"
#include "../mesh_cover.h"
#include "hob.h"

#define FACE_CORNERS 4

static void read_vector(const void *table, u32 index, int in_floats, float scale, float *out) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = in_floats ? ((const f32 *)table)[index * 3 + i] * scale
                           : (float)((const s16 *)table)[index * 4 + i] * (scale / 256.0f);
    }
}

static void corner(const struct meshdef1 *mesh, const Rs64CoverFace *face, int k, Rs64ModelVertex *v) {
    const u16 *normals = rs64_cover_normals(face);
    int whole = !(face->flags & 0x20);
    int i;

    memset(v, 0, sizeof(*v));
    read_vector(mesh->vertex_pointers[0], rs64_cover_places(face)[k], mesh->flags & 1, 256.0f, &v->x);
    for (i = 0; i < 3; i++) {
        (&v->x)[i] = (float)(s16)(&v->x)[i];
    }
    if (face->flags & 0x40) {
        read_vector(mesh->vertex_pointers[1], normals[whole ? 0 : k], mesh->flags & 2, 1.0f, &v->nx);
    }
    if (face->flags & 4) {
        const void *picture = rs64_cover_picture(face);

        if (((const u32 *)face)[2] & 1) {
            v->s = (float)(s16)(((const f32 *)picture)[k * 2] * 4096.0f);
            v->t = (float)(s16)(((const f32 *)picture)[k * 2 + 1] * 4096.0f);
        } else {
            u32 both = ((const u32 *)picture)[k];
            v->s = (float)(s16)(both >> 16);
            v->t = (float)(s16)both;
        }
    }
    memcpy(&v->r, rs64_cover_colours(face) + ((face->flags & 0x10) ? k * 4 : 0), 4);
}

u32 rs64_static_model_build(const struct meshdef1 *mesh, const Rs64CoverNode *faces) {
    const Rs64CoverNode *n;
    Rs64ModelVertex *vertices;
    Rs64ModelGroup group = {0, 0};
    Rs64ModelShape shape;
    u32 vertex_count = 0;
    u32 count = 0;
    u32 model = 0;
    u16 *indices;

    for (n = faces; n != NULL; n = n->next) {
        count++;
    }
    vertices = malloc(count * FACE_CORNERS * sizeof(*vertices));
    indices = malloc(count * 6 * sizeof(*indices));
    if (vertices != NULL && indices != NULL && count * FACE_CORNERS <= RS64_MODEL_VERTICES) {
        for (n = faces; n != NULL; n = n->next) {
            int corners = rs64_cover_corners(n->face);
            int k;

            for (k = 2; k < corners; k++) {
                indices[group.index_count++] = (u16)vertex_count;
                indices[group.index_count++] = (u16)(vertex_count + k - 1);
                indices[group.index_count++] = (u16)(vertex_count + k);
            }
            for (k = 0; k < corners; k++) {
                corner(mesh, n->face, k, &vertices[vertex_count++]);
            }
        }
        shape = (Rs64ModelShape){vertices, vertex_count, indices, group.index_count, &group, 1};
        model = rs64_model_add(&shape);
    }
    free(vertices);
    free(indices);
    return model;
}

static void print_counts(void) {
    Rs64CoverCounts c;

    rs64_mesh_cover_counts(&c);
    fprintf(stderr, "static models: %u marks, %u draws, %u left to the faces, %u kept, %u removed\n", c.covered, rs64_models_found(), c.left,
            c.records, c.removed);
}

void rs64_static_models_install(void) {
    const char *text = getenv("RS64_STATIC_MODELS");

    if (text != NULL && strcmp(text, "1") == 0) {
        rs64_models_set(1);
        rs64_mesh_cover_source(rs64_static_model_build);
        atexit(print_counts);
    }
}
