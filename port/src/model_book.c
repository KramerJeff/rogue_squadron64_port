#include "model_book.h"

#include <stdlib.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"
#include "gfx/static_model.h"
#include "mesh_cover.h"

#define WORLD_UNIT 256.0f
#define GLOWS 0x100
#define PAINTED 0x200
#define TINTED 0x400
#define SOFT 0x800
#define CLOSED 0x1000
#define LATE 0x2000

typedef struct {
    u32 magic, picture_count, entry_count;
} FileHead;

typedef struct {
    u16 width, height;
    u32 levels, at, size;
} FilePicture;

typedef struct {
    u32 first_index, index_count, level, picture;
} FileGroup;

typedef struct {
    char name[RS64_BOOK_NAME];
    u32 vertex_count, index_count, vertices, indices, height, steps, group_count;
    FileGroup groups[];
} FileEntry;

typedef struct {
    s16 place[3];
    s8 normal[4];
    s16 st[2];
    u8 colour[4];
} FileVertex;

_Static_assert(sizeof(FileVertex) == 18, "a corner in the file");

static const FileHead *head(const Rs64ModelBook *book) {
    return (const FileHead *)book->file;
}

static const FilePicture *pictures(const Rs64ModelBook *book) {
    return (const FilePicture *)(head(book) + 1);
}

static const FileEntry *entry_at(const Rs64ModelBook *book, u32 number) {
    const FileEntry *e = (const FileEntry *)(pictures(book) + head(book)->picture_count);

    while (number-- > 0) {
        e = (const FileEntry *)&e->groups[e->group_count];
    }
    return e;
}

u32 rs64_book_size(const Rs64ModelBook *book) {
    return head(book)->entry_count;
}

u32 rs64_book_find(const Rs64ModelBook *book, const char *name) {
    u32 i;

    for (i = 0; i < rs64_book_size(book) && strncmp(entry_at(book, i)->name, name, RS64_BOOK_NAME) != 0; i++) {
    }
    return i;
}

const char *rs64_book_name(const Rs64ModelBook *book, u32 model) {
    u32 i;

    for (i = 0; i < book->made_count; i++) {
        if (book->made[i].model == model && model != 0) {
            return entry_at(book, book->made[i].entry)->name;
        }
    }
    return NULL;
}

const char *rs64_book_entry(const Rs64ModelBook *book, u32 entry) {
    return entry_at(book, entry)->name;
}

u32 rs64_book_height(const Rs64ModelBook *book, u32 entry) {
    return entry_at(book, entry)->height;
}

const void *rs64_book_end(const Rs64ModelBook *book) {
    return entry_at(book, rs64_book_size(book));
}

static void add_pictures(Rs64ModelBook *book) {
    u32 i;

    for (i = 0; i < head(book)->picture_count; i++) {
        const FilePicture *p = &pictures(book)[i];
        const Rs64ModelPicture picture = {p->width, p->height, p->levels, book->file + p->at, p->size};
        u32 number = rs64_model_picture_add(&picture);

        book->first_picture = i == 0 ? number : book->first_picture;
    }
}

static u32 add_model(const Rs64ModelBook *book, const FileEntry *e, float scale) {
    const FileVertex *from = (const FileVertex *)(book->file + e->vertices);
    Rs64ModelVertex *vertices = calloc(e->vertex_count, sizeof(*vertices));
    Rs64ModelGroup *groups = calloc(e->group_count, sizeof(*groups));
    Rs64ModelShape shape = {vertices, e->vertex_count, (const u16 *)(book->file + e->indices), e->index_count,
                            groups, e->group_count};
    float size = WORLD_UNIT / e->steps * scale;
    float sheet = book->picture_scale;
    u32 model = 0;
    u32 i;

    if (vertices != NULL && groups != NULL) {
        for (i = 0; i < e->vertex_count; i++) {
            const FileVertex *v = &from[i];
            vertices[i] = (Rs64ModelVertex){v->place[0] * size, v->place[1] * size, v->place[2] * size,
                                            v->normal[0] / 127.0f, v->normal[1] / 127.0f, v->normal[2] / 127.0f,
                                            v->st[0] * sheet, v->st[1] * sheet,
                                            v->colour[0], v->colour[1], v->colour[2], v->colour[3]};
        }
        for (i = 0; i < e->group_count; i++) {
            const FileGroup *g = &e->groups[i];
            groups[i] = (Rs64ModelGroup){g->first_index, g->index_count, (u8)g->level, (u8)(book->first_picture + g->picture - 1),
                                         (g->level & GLOWS) != 0, (g->level & PAINTED) != 0, (g->level & TINTED) != 0, (g->level & SOFT) != 0, .closed = (g->level & CLOSED) != 0, .late = (g->level & LATE) != 0};
        }
        model = rs64_model_add(&shape);
    }
    free(vertices);
    free(groups);
    return model;
}

u32 rs64_book_model(Rs64ModelBook *book, u32 entry, float scale) {
    u32 i;

    if (book->first_picture == 0) {
        add_pictures(book);
    }
    for (i = 0; i < book->made_count; i++) {
        if (book->made[i].entry == entry && book->made[i].scale == scale) {
            return book->made[i].model;
        }
    }
    if (book->made_count == RS64_BOOK_MODELS) {
        return 0;
    }
    book->made[book->made_count] = (Rs64BookModel){entry, scale, add_model(book, entry_at(book, entry), scale)};
    return book->made[book->made_count++].model;
}

void rs64_mesh_brightest(const struct meshdef1 *mesh, u8 most[4]) {
    const struct facegroup *g;
    u32 i;
    int k;

    for (g = mesh->facegroup_pointer; g != NULL; g = g->next_facegroup) {
        const Rs64CoverFace *face = (const Rs64CoverFace *)g->face_offset;

        for (i = 0; face != NULL && i < g->face_count; i++) {
            const u8 *colours = rs64_cover_colours(face);
            for (k = 0; k < rs64_cover_corners(face) * 4; k++) {
                most[k % 4] = colours[k] > most[k % 4] ? colours[k] : most[k % 4];
            }
            face = (const Rs64CoverFace *)((const u32 *)face + ((face->offsets >> 24) & 0x3F));
        }
    }
}
