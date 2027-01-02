#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"
#include "main/display_list_builder.h"
#include "main/video_types.h"
#include "gfx/static_model.h"
#include "hash.h"
#include "lit_faces.h"
#include "mesh_cover.h"
#include "model_lights.h"
#include "new_buildings.h"
#include "new_people.h"

#define RECORDS 4096
#define HEADS 1024
#define CHANGING_MESH 0x3E0
#define PLAIN_COLOURS 0x100000
#define SEE_THROUGH 2
#define TEXTURED 4
#define PER_NORMAL 0x20
#define LIT 0x40
#define NO_CULL 0x80

extern Gfx *gDisplayListHead;
extern Gfx *gDLChunkEnd;
extern void *gMaterialParamsTable;
Gfx *allocateDisplayListBuffer(void);

typedef struct {
    const void *mesh;
    const void *face;
    unsigned long long content;
    u32 model;
    u16 next;
    u8 changing;
} Record;

static const struct Rs64LitMaterial plain = {1.0f, 1.0f, 0.0f, 0, {0, 0, 0}};
static Rs64CoverSource source;
static Rs64CoverCounts counts;
static Record records[RECORDS + 1];
static u16 heads[HEADS];
static u16 free_list;
static u16 fresh = 1;

void rs64_mesh_cover_source(Rs64CoverSource to) {
    source = to;
}

void rs64_mesh_cover_counts(Rs64CoverCounts *out) {
    *out = counts;
}

static u16 *head_of(const void *mesh) {
    return &heads[rs64_hash_u32((u32)((uintptr_t)mesh >> 3)) % HEADS];
}

static Record *record_of(const void *mesh, const void *face) {
    u16 *head = head_of(mesh);
    Record *r;
    u16 at;

    for (at = *head; at != 0; at = records[at].next) {
        if (records[at].mesh == mesh && records[at].face == face) {
            return &records[at];
        }
    }
    if (free_list != 0) {
        at = free_list;
        free_list = records[at].next;
    } else if (fresh <= RECORDS) {
        at = fresh++;
    } else {
        return NULL;
    }
    r = &records[at];
    memset(r, 0, sizeof(*r));
    r->mesh = mesh;
    r->face = face;
    r->next = *head;
    *head = at;
    counts.records++;
    return r;
}

static void drop_model(Record *r) {
    if (r->model != 0) {
        rs64_model_remove(r->model);
        r->model = 0;
        counts.removed++;
    }
}

void rs64_mesh_uncover(const void *mesh) {
    u16 at;

    if (counts.records == 0) {
        return;
    }
    for (at = *head_of(mesh); at != 0; at = records[at].next) {
        if (records[at].mesh == mesh) {
            drop_model(&records[at]);
            records[at].changing = 1;
        }
    }
}

static int inside(const void *at, const void *from, unsigned int size) {
    return (uintptr_t)at - (uintptr_t)from < size;
}

void rs64_mesh_forget(const void *from, unsigned int size) {
    int i;

    if (size > sizeof(struct meshdef1)) {
        rs64_buildings_forget(from, size);
        rs64_people_forget(from, size);
    }
    if (counts.records == 0) {
        return;
    }
    for (i = 0; i < HEADS; i++) {
        u16 *link = &heads[i];

        while (*link != 0) {
            Record *r = &records[*link];
            u16 at = *link;

            if (!inside(r->mesh, from, size) && !inside(r->face, from, size)) {
                link = &r->next;
                continue;
            }
            drop_model(r);
            *link = r->next;
            r->next = free_list;
            free_list = at;
            counts.records--;
        }
    }
}

static const struct Rs64LitMaterial *material_of(const Rs64CoverFace *face) {
    return gMaterialParamsTable != NULL ? (const struct Rs64LitMaterial *)gMaterialParamsTable + face->material : &plain;
}

static int same_material(const Rs64CoverFace *a, const Rs64CoverFace *b) {
    return a->material == b->material || memcmp(material_of(a), material_of(b), offsetof(struct Rs64LitMaterial, pad0D)) == 0;
}

static size_t vector_size(u32 in_floats) {
    return in_floats ? 3 * sizeof(f32) : 3 * sizeof(s16);
}

static const u8 *vector_at(const void *table, u32 index, u32 in_floats) {
    return (const u8 *)table + index * (in_floats ? 3 * sizeof(f32) : 4 * sizeof(s16));
}

static int read_bucket(const struct meshdef1 *mesh, const Rs64CoverNode *faces, unsigned long long *content) {
    const Rs64CoverFace *first = faces->face;
    unsigned long long h = mesh->flags & 3;
    const Rs64CoverNode *n;

    for (n = faces; n != NULL; n = n->next) {
        const Rs64CoverFace *face = n->face;
        const u16 *places = rs64_cover_places(face);
        const u16 *normals = rs64_cover_normals(face);
        u32 words = (face->offsets >> 24) & 0x3F;
        int corners = rs64_cover_corners(face);
        int k;

        if (words == 0 || ((face->flags ^ first->flags) & (NO_CULL | LIT | TEXTURED)) || (face->flags & SEE_THROUGH) ||
            ((face->flags & LIT) && !same_material(face, first))) {
            return 0;
        }
        h = rs64_hash_bytes(h, face, words * 4);
        for (k = 0; k < corners; k++) {
            h = rs64_hash_bytes(h, vector_at(mesh->vertex_pointers[0], places[k], mesh->flags & 1), vector_size(mesh->flags & 1));
        }
        for (k = 0; (face->flags & LIT) && k < ((face->flags & PER_NORMAL) ? corners : 1); k++) {
            h = rs64_hash_bytes(h, vector_at(mesh->vertex_pointers[1], normals[k], mesh->flags & 2), vector_size(mesh->flags & 2));
        }
    }
    *content = h;
    return 1;
}

static u32 model_of(const struct meshdef1 *mesh, const Rs64CoverNode *faces) {
    unsigned long long content;
    Record *r;

    if ((mesh->flags & CHANGING_MESH) || !read_bucket(mesh, faces, &content)) {
        return 0;
    }
    r = record_of(mesh, faces->face);
    if (r == NULL || r->changing) {
        return 0;
    }
    if (r->model == 0) {
        r->content = content;
        r->model = source(mesh, faces);
        r->changing = r->model == 0;
    } else if (r->content != content) {
        drop_model(r);
        r->changing = 1;
    }
    return r->model;
}

static void put(u32 w0, u32 w1) {
    if (gDisplayListHead >= gDLChunkEnd) {
        gSPLine3D(gDisplayListHead, 0, 0, 0);
        gDisplayListHead = allocateDisplayListBuffer();
    }
    gDisplayListHead->words.w0 = w0;
    gDisplayListHead->words.w1 = w1;
    gDisplayListHead++;
}

static void put_lights(const Rs64ModelLighting *l) {
    u32 count = rs64_model_light_words(l);
    u32 word;
    u32 i;

    for (i = 0; i < count; i++) {
        memcpy(&word, (const u8 *)l + i * sizeof(word), sizeof(word));
        put(RS64_MODEL_LIGHT_MARK + i, word);
    }
}

void rs64_mesh_cover(const void *mesh_at, const void *faces_at, const void *ctx_at) {
    const struct meshdef1 *mesh = mesh_at;
    const Rs64CoverNode *faces = faces_at;
    const struct Rs64LitRenderCtx *ctx = ctx_at;
    Rs64ModelLighting lighting;
    u32 mark = 0;

    if (source == NULL || !rs64_models_on()) {
        return;
    }
    lighting.lit = 0;
    if (!(faces->face->flags & LIT) || (mesh->flags & PLAIN_COLOURS) ||
        (ctx != NULL && rs64_model_lighting(ctx->lights, (const struct Rs64Light *)mesh->unk10, material_of(faces->face), &lighting))) {
        mark = rs64_model_mark(model_of(mesh, faces), 0);
    }
    if (mark != 0) {
        put_lights(&lighting);
        put((faces->face->flags & NO_CULL) ? 0xB6000000 : 0xB7000000, G_CULL_BACK);
    }
    counts.covered += mark != 0;
    counts.left += mark == 0;
    put(RS64_MODEL_MARK, mark);
}
