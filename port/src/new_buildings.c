#include "new_buildings.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"
#include "model_book.h"
#include "new_ships.h"
#include "gfx/bunker.h"
#include "gfx/dome.h"
#include "gfx/rubble.h"
#include "trench.h"

#define NAME 16
#define BUILDINGS 128
#define PARTS 4
#define BUNKER "i_bun_"
#define SAME_SIZE 0.08f
#define PICTURE_SCALE (1.0f / 4096.0f)

typedef struct {
    const struct meshdef1 *mesh;
    u32 building;
    float scale;
    u32 tint;
    u32 block;
    u32 rubble;
} Loaded;

typedef struct {
    u32 wide, deep;
} Footprint;

extern const u8 rs64_buildings_file[] __attribute__((visibility("hidden")));

static Loaded loaded[BUILDINGS];
static u32 loaded_count;
static Rs64ModelBook book = {rs64_buildings_file, PICTURE_SCALE, 0, {{0}}, 0};

static u32 number_of(const char *name) {
    if (strncmp(name, "b_vap_lo", NAME) == 0) {
        name = "b_vap_hi";
    }
    return rs64_book_find(&book, name);
}

static int stretched(float size, u32 usual, float scale) {
    return usual != 0 && fabsf(size / (usual * scale) - 1.0f) > SAME_SIZE;
}

static int is_bunker(const char *name) {
    return strncmp(name, BUNKER, strlen(BUNKER)) == 0;
}

static u32 bunker_kind(const struct meshdef1 *mesh) {
    float low[3] = {INFINITY, INFINITY, INFINITY};
    float high[3] = {-INFINITY, 0.0f, -INFINITY};
    float size[3];
    u32 i;
    int k;

    for (i = 0; i < mesh->vertex_counts[0]; i++) {
        const struct vertex *v = &mesh->vertex_pointers[0][i];
        const float at[3] = {v->x, -v->y, v->z};

        for (k = 0; k < 3; k++) {
            low[k] = fminf(low[k], at[k]);
            high[k] = fmaxf(high[k], at[k]);
        }
    }
    for (k = 0; k < 3; k++) {
        size[k] = high[k] - (k == 1 ? 0.0f : low[k]);
    }
    return rs64_bunker_kind(size);
}

static float scale_of(const struct meshdef1 *mesh, u32 number) {
    const Footprint *usual = (const Footprint *)rs64_book_end(&book) + number;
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
    scale = height / rs64_book_height(&book, number);
    if (height > 0.0f && (stretched(high[0] - low[0], usual->wide, scale) || stretched(high[1] - low[1], usual->deep, scale))) {
        return 0.0f;
    }
    return height > 0.0f && fabsf(scale - 1.0f) > SAME_SIZE ? scale : 1.0f;
}

static void part_loaded(const char *object, u32 part, const struct meshdef1 *mesh) {
    char name[NAME + 4];
    u32 number;

    snprintf(name, sizeof(name), part == 0 ? "%.16s" : "%.16s/%u", object, part);
    if (rs64_trench_block(name) != 0 && loaded_count < BUILDINGS) {
        loaded[loaded_count++] = (Loaded){mesh, 0, 1.0f, 0, rs64_trench_block(name), 0};
        return;
    }
    number = number_of(name);
    if (number < rs64_book_size(&book) && loaded_count < BUILDINGS) {
        u32 bunker = is_bunker(name) ? bunker_kind(mesh) : 0;
        float scale = bunker != 0 ? 1.0f : scale_of(mesh, number);
        if (scale > 0.0f) {
            loaded[loaded_count++] = (Loaded){mesh, number, scale, 0, 0, bunker != 0 ? bunker : rs64_rubble_kind(name)};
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

    rs64_ships_forget(from, size);
    while (i < loaded_count) {
        if ((uintptr_t)loaded[i].mesh - (uintptr_t)from < size) {
            loaded[i] = loaded[--loaded_count];
        } else {
            i++;
        }
    }
}

const char *rs64_buildings_name(u32 model) {
    const char *cropped = rs64_rubble_name(model);
    const char *name = cropped != NULL ? cropped : rs64_book_name(&book, model);

    return name != NULL && is_bunker(name) ? BUNKER "hi" : name;
}

static u32 tint_of(const struct meshdef1 *mesh) {
    u8 most[4] = {0, 0, 0, 255};
    u32 tint;

    rs64_mesh_brightest(mesh, most);
    memcpy(&tint, most, sizeof(tint));
    return tint;
}

static void send_rubble_pictures(void) {
    static int sent;
    u32 number = number_of("rubble_kit");
    const Rs64ModelShape *kit;

    if (sent || number == rs64_book_size(&book)) {
        return;
    }
    kit = rs64_model_lock(rs64_book_model(&book, number, 1.0f));
    if (kit != NULL && kit->group_count == 2) {
        rs64_rubble_pictures(kit->groups[0].picture, kit->groups[1].picture);
        sent = 1;
    }
    rs64_model_unlock();
}

static void send_bunkers(void) {
    static int sent;
    const Footprint *usual = rs64_book_end(&book);
    Rs64BunkerShape shapes[RS64_BUNKER_SHAPES];
    u32 count = 0;
    u32 i;

    if (sent) {
        return;
    }
    for (i = 0; i < rs64_book_size(&book) && count < RS64_BUNKER_SHAPES; i++) {
        if (is_bunker(rs64_book_entry(&book, i))) {
            shapes[count++] = (Rs64BunkerShape){{usual[i].wide, rs64_book_height(&book, i), usual[i].deep}, rs64_book_model(&book, i, 1.0f)};
        }
    }
    rs64_bunker_shapes(shapes, count);
    sent = 1;
}

static int building_words(const void *node, int hide, u32 *out) {
    const struct meshdef1 *mesh = node;
    u32 i;

    if (node == NULL || (!rs64_buildings_on() && !rs64_trench_here())) {
        return 0;
    }
    for (i = 0; i < loaded_count; i++) {
        Loaded *l = &loaded[i];

        if (l->mesh != mesh && l->mesh != mesh->sourceMesh) {
            continue;
        }
        if (l->block != 0 ? !rs64_trench_here() : !rs64_buildings_on()) {
            return 0;
        }
        l->tint = l->tint != 0 ? l->tint : tint_of(l->mesh);
        out[0] = l->block != 0 ? l->block : rs64_book_model(&book, l->building, l->scale);
        out[1] = l->rubble > RS64_RUBBLE_KINDS ? rs64_bunker_tint(l->tint) : l->tint;
        if (out[0] == 0) {
            return 0;
        }
        if (l->rubble != 0) {
            if (l->rubble > RS64_RUBBLE_KINDS) {
                send_bunkers();
            } else {
                send_rubble_pictures();
            }
            out[0] |= l->rubble << RS64_RUBBLE_SHIFT;
        }
        out[0] |= hide ? RS64_WHOLE_HIDE : 0;
        return 1;
    }
    return 0;
}

int rs64_building_words(const void *node, int hide, u32 *out) {
    return building_words(node, hide, out) || rs64_dome_words(node, hide, out) || rs64_ship_words(node, hide, out);
}

int rs64_new_models_lit(void) {
    return (rs64_buildings_on() && loaded_count != 0) || (rs64_ships_on() && rs64_ships_held());
}
