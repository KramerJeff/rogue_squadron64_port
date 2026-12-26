#include "new_buildings.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"
#include "gfx/static_model.h"
#include "mesh_cover.h"

#define NAME 16
#define BUILDINGS 128
#define PARTS 4
#define SAME_SIZE 0.08f
#define WORLD_UNIT 256.0f
#define PICTURE_SCALE (1.0f / 4096.0f)
#define GLOWS 0x100
#define PAINTED 0x200

typedef struct {
    u32 magic, picture_count, building_count;
} FileHead;

typedef struct {
    u16 width, height;
    u32 levels, at, size;
} FilePicture;

typedef struct {
    u32 first_index, index_count, level, picture;
} FileGroup;

typedef struct {
    char name[NAME];
    u32 vertex_count, index_count, vertices, indices, height, wide, deep, steps, group_count;
    FileGroup groups[];
} FileBuilding;

typedef struct {
    s16 place[3];
    s8 normal[4];
    s16 st[2];
    u8 colour[4];
} FileVertex;

_Static_assert(sizeof(FileVertex) == 18, "a corner in the file");

typedef struct {
    const struct meshdef1 *mesh;
    u32 building;
    float scale;
    u32 tint;
} Loaded;

typedef struct {
    u32 building;
    float scale;
    u32 model;
} Made;

extern const u8 rs64_buildings_file[] __attribute__((visibility("hidden")));

static const float usual_light[3] = {0.4f, 0.8f, 0.45f};

static Loaded loaded[BUILDINGS];
static u32 loaded_count;
static Made made[BUILDINGS];
static u32 made_count;
static u32 first_picture;

static const FileHead *head(void) {
    return (const FileHead *)rs64_buildings_file;
}

static const FilePicture *pictures(void) {
    return (const FilePicture *)(head() + 1);
}

static const FileBuilding *building(u32 number) {
    const FileBuilding *b = (const FileBuilding *)(pictures() + head()->picture_count);

    while (number-- > 0) {
        b = (const FileBuilding *)&b->groups[b->group_count];
    }
    return b;
}

static u32 number_of(const char *name) {
    u32 i;

    if (strncmp(name, "b_vap_lo", NAME) == 0) {
        name = "b_vap_hi";
    }
    for (i = 0; i < head()->building_count && strncmp(building(i)->name, name, NAME) != 0; i++) {
    }
    return i;
}

static int stretched(float size, u32 usual, float scale) {
    return usual != 0 && fabsf(size / (usual * scale) - 1.0f) > SAME_SIZE;
}

static float scale_of(const struct meshdef1 *mesh, u32 number) {
    const FileBuilding *b = building(number);
    float low[2] = {INFINITY, INFINITY};
    float high[2] = {-INFINITY, -INFINITY};
    float height = 0.0f;
    float scale;
    u32 i;

    for (i = 0; i < mesh->vertex_counts[0]; i++) {
        const struct vertex *v = &mesh->vertex_pointers[0][i];
        height = fmaxf(height, -v->y);
        low[0] = fminf(low[0], v->x);
        high[0] = fmaxf(high[0], v->x);
        low[1] = fminf(low[1], v->z);
        high[1] = fmaxf(high[1], v->z);
    }
    scale = height / b->height;
    if (height > 0.0f && (stretched(high[0] - low[0], b->wide, scale) || stretched(high[1] - low[1], b->deep, scale))) {
        return 0.0f;
    }
    return height > 0.0f && fabsf(scale - 1.0f) > SAME_SIZE ? scale : 1.0f;
}

static void part_loaded(const char *object, u32 part, const struct meshdef1 *mesh) {
    char name[NAME + 4];
    u32 number;

    snprintf(name, sizeof(name), part == 0 ? "%.16s" : "%.16s/%u", object, part);
    number = number_of(name);
    if (number < head()->building_count && loaded_count < BUILDINGS) {
        float scale = scale_of(mesh, number);
        if (scale > 0.0f) {
            loaded[loaded_count++] = (Loaded){mesh, number, scale, 0};
        }
    }
}

void rs64_buildings_loaded(const struct object_entry *objects, u32 count) {
    int i;

    for (i = 0; i < (int)count; i++) {
        const struct meshdef1_prelude *near_model = objects[i].offs.hdr.meshdef1_prelude_offsets[0];
        struct meshdef1 *const *mesh = near_model == NULL ? NULL : near_model->meshdef1_offsets_mostly;
        u32 nodes = near_model == NULL ? 0 : near_model->meshdef0_count;
        u32 part = 0;

        while (nodes > 0 && part < PARTS) {
            if (*mesh == NULL) {
                nodes--;
            } else {
                part_loaded(objects[i].object_name, part++, *mesh);
            }
            mesh++;
        }
    }
}

void rs64_buildings_forget(const void *from, unsigned int size) {
    u32 i = 0;

    while (i < loaded_count) {
        if ((uintptr_t)loaded[i].mesh - (uintptr_t)from < size) {
            loaded[i] = loaded[--loaded_count];
        } else {
            i++;
        }
    }
}

static void add_pictures(void) {
    u32 i;

    for (i = 0; i < head()->picture_count; i++) {
        const FilePicture *p = &pictures()[i];
        const Rs64ModelPicture picture = {p->width, p->height, p->levels, rs64_buildings_file + p->at, p->size};
        u32 number = rs64_model_picture_add(&picture);

        first_picture = i == 0 ? number : first_picture;
    }
}

static u32 add_model(const FileBuilding *b, float scale) {
    const FileVertex *from = (const FileVertex *)(rs64_buildings_file + b->vertices);
    Rs64ModelVertex *vertices = calloc(b->vertex_count, sizeof(*vertices));
    Rs64ModelGroup *groups = calloc(b->group_count, sizeof(*groups));
    Rs64ModelShape shape = {vertices, b->vertex_count, (const u16 *)(rs64_buildings_file + b->indices), b->index_count,
                            groups, b->group_count};
    float size = WORLD_UNIT / b->steps * scale;
    u32 model = 0;
    u32 i;

    if (vertices != NULL && groups != NULL) {
        for (i = 0; i < b->vertex_count; i++) {
            const FileVertex *v = &from[i];
            vertices[i] = (Rs64ModelVertex){v->place[0] * size, v->place[1] * size, v->place[2] * size,
                                            v->normal[0] / 127.0f, v->normal[1] / 127.0f, v->normal[2] / 127.0f,
                                            v->st[0] * PICTURE_SCALE, v->st[1] * PICTURE_SCALE,
                                            v->colour[0], v->colour[1], v->colour[2], v->colour[3]};
        }
        for (i = 0; i < b->group_count; i++) {
            const FileGroup *g = &b->groups[i];
            groups[i] = (Rs64ModelGroup){g->first_index, g->index_count, (u8)g->level, (u8)(first_picture + g->picture - 1),
                                         (g->level & GLOWS) != 0, (g->level & PAINTED) != 0};
        }
        model = rs64_model_add(&shape);
    }
    free(vertices);
    free(groups);
    return model;
}

static u32 model_of(u32 number, float scale) {
    u32 i;

    if (first_picture == 0) {
        add_pictures();
    }
    for (i = 0; i < made_count; i++) {
        if (made[i].building == number && made[i].scale == scale) {
            return made[i].model;
        }
    }
    if (made_count == BUILDINGS) {
        return 0;
    }
    made[made_count] = (Made){number, scale, add_model(building(number), scale)};
    return made[made_count++].model;
}

static u32 tint_of(const struct meshdef1 *mesh) {
    const struct facegroup *g;
    u8 most[4] = {0, 0, 0, 255};
    u32 tint;
    u32 i;
    int k;

    for (g = mesh->facegroup_pointer; g != NULL; g = g->next_facegroup) {
        const Rs64CoverFace *face = (const Rs64CoverFace *)g->face_offset;

        for (i = 0; i < g->face_count; i++) {
            const u8 *colours = rs64_cover_colours(face);
            for (k = 0; k < rs64_cover_corners(face) * 4; k++) {
                most[k % 4] = colours[k] > most[k % 4] ? colours[k] : most[k % 4];
            }
            face = (const Rs64CoverFace *)((const u32 *)face + ((face->offsets >> 24) & 0x3F));
        }
    }
    memcpy(&tint, most, sizeof(tint));
    return tint;
}

int rs64_building_words(const void *node, int hide, u32 *out) {
    const struct meshdef1 *mesh = node;
    u32 i;

    if (!rs64_buildings_on() || node == NULL) {
        return 0;
    }
    for (i = 0; i < loaded_count; i++) {
        Loaded *l = &loaded[i];

        if (l->mesh != mesh && l->mesh != mesh->sourceMesh) {
            continue;
        }
        l->tint = l->tint != 0 ? l->tint : tint_of(l->mesh);
        out[0] = model_of(l->building, l->scale);
        out[1] = l->tint;
        if (out[0] == 0) {
            return 0;
        }
        out[0] |= hide ? RS64_WHOLE_HIDE : 0;
        return 1;
    }
    return 0;
}

int rs64_building_light(float (*camera)[3], const float *light, u32 *out) {
    float seen[RS64_BUILDING_LIGHT_WORDS];
    float length;
    int i;

    if (!rs64_buildings_on() || loaded_count == 0) {
        return 0;
    }
    length = light == NULL ? 0.0f : sqrtf(light[0] * light[0] + light[1] * light[1] + light[2] * light[2]);
    if (!(length > 0.0f)) {
        light = usual_light;
        length = 1.0f;
    }
    for (i = 0; i < RS64_BUILDING_LIGHT_WORDS; i++) {
        seen[i] = -(camera[i][0] * light[0] + camera[i][1] * light[1] + camera[i][2] * light[2]) / length;
    }
    memcpy(out, seen, sizeof(seen));
    return 1;
}
