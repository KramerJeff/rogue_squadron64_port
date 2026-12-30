#include "new_ships.h"

#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"
#include "model_book.h"

#define LOADED 256
#define DISTANCES 4
#define PICTURE_SCALE (1.0f / 16384.0f)

typedef struct {
    const char *object;
    u8 nodes, mesh, hide;
    const char *model;
} ShipPart;

typedef struct {
    const struct meshdef1 *mesh;
    const struct object_entry *object;
    const ShipPart *part;
    u32 tint;
} Loaded;

static const ShipPart parts[] = {
    {"xwing", 3, 0, 0, "xwing.body"},
    {"xwing", 3, 1, 1, "xwing.body"},
    {"xwing", 3, 2, 0, "xwing.wing_a"},
    {"xwing", 3, 5, 0, "xwing.wing_b"},
    {"wmxwng", 7, 0, 0, "xwing.body"},
    {"wmxwng", 7, 1, 0, "xwing.wing_a"},
    {"wmxwng", 7, 4, 0, "xwing.wing_b"},
    {"awing", 9, 0, 0, "awing.body"},
    {"awing", 9, 1, 1, "awing.body"},
    {"awing", 9, 5, 0, "awing.fin_r"},
    {"awing", 9, 6, 0, "awing.fin_l"},
    {"awing", 9, 7, 0, "awing.gun_r"},
    {"awing", 9, 8, 0, "awing.gun_l"},
    {"wmawng", 12, 0, 0, "awing.whole"},
    {"wmawng", 12, 2, 1, "awing.whole"},
    {"wmawng", 12, 3, 1, "awing.whole"},
    {"wmawng", 12, 6, 0, "awing.gun_r"},
    {"wmawng", 12, 7, 0, "awing.gun_l"},
    {"ywing", 2, 0, 0, "ywing.body"},
    {"ywing", 2, 2, 1, "ywing.body"},
    {"ywing", 2, 4, 0, "ywing.turret"},
    {"wmywng", 3, 0, 0, "ywing.body"},
    {"wmywng", 3, 1, 0, "ywing.turret"},
    {"vwing", 3, 0, 0, "vwing.body"},
    {"vwing", 3, 1, 1, "vwing.body"},
    {"vwing", 3, 4, 0, "vwing.flap_r"},
    {"vwing", 3, 5, 0, "vwing.flap_l"},
    {"wmvwng", 5, 0, 0, "vwing.body"},
    {"wmvwng", 5, 2, 0, "vwing.flap_r"},
    {"wmvwng", 5, 3, 0, "vwing.flap_l"},
    {"snowspeeder", 5, 0, 0, "speeder.body"},
    {"snowspeeder", 5, 1, 1, "speeder.body"},
    {"snowspeeder", 5, 2, 0, "speeder.cover_r"},
    {"snowspeeder", 5, 3, 0, "speeder.cover_l"},
    {"snowspeeder", 5, 4, 0, "speeder.brake_r"},
    {"snowspeeder", 5, 5, 0, "speeder.brake_l"},
    {"wmspdr", 5, 0, 0, "speeder.whole"},
    {"falcon", 5, 0, 0, "falcon.body"},
    {"falcon", 5, 2, 0, "falcon.low"},
    {"falcon", 5, 3, 0, "falcon.low_gun"},
    {"falcon", 5, 4, 0, "falcon.high"},
    {"falcon", 5, 5, 0, "falcon.high_gun"},
    {"wmfalc", 7, 0, 0, "falcon.body"},
    {"wmfalc", 7, 2, 0, "falcon.low_all"},
    {"wmfalc", 7, 3, 0, "falcon.high_all"},
    {"wmfalc", 7, 4, 1, "falcon.body"},
    {"t16", 1, 0, 0, "t16.body"},
    {"koelsch", 3, 0, 0, "naboo.body"},
    {"koelsch", 3, 2, 1, "naboo.body"},
    {"koelsch", 3, 3, 1, "naboo.body"},
    {"koelsch", 3, 4, 1, "naboo.body"},
    {"koelsch", 3, 5, 0, "naboo.flap_r"},
    {"koelsch", 3, 6, 0, "naboo.flap_l"},
    {"tie_fighter", 1, 0, 0, "tie_fighter"},
    {"tie_bomber", 1, 0, 0, "tie_bomber"},
    {"tie_inter", 1, 0, 0, "tie_inter"},
};

extern const u8 rs64_ships_file[] __attribute__((visibility("hidden")));

static Rs64ModelBook book = {rs64_ships_file, PICTURE_SCALE, 0, {{0}}, 0};
static Loaded loaded[LOADED];
static u32 loaded_count;

static const ShipPart *part_of(const char *object, u32 nodes, u32 mesh) {
    u32 i;

    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        if (parts[i].nodes == nodes && parts[i].mesh == mesh && strncmp(parts[i].object, object, RS64_BOOK_NAME) == 0) {
            return &parts[i];
        }
    }
    return NULL;
}

void rs64_ships_loaded(const struct object_entry *objects, u32 count) {
    u32 i;
    u32 distance;

    for (i = 0; i < count; i++) {
        const struct meshdef1_prelude *whole = objects[i].offs.hdr.meshdef1_prelude_offsets[0];

        for (distance = 0; whole != NULL && distance < DISTANCES; distance++) {
            const struct meshdef1_prelude *list = objects[i].offs.hdr.meshdef1_prelude_offsets[distance];
            struct meshdef1 *const *mesh = list == NULL ? NULL : list->meshdef1_offsets_mostly;
            u32 nodes = list == NULL ? 0 : list->meshdef0_count;
            u32 at = 0;

            for (; nodes > 0; mesh++) {
                const ShipPart *part;

                if (*mesh == NULL) {
                    nodes--;
                    continue;
                }
                part = part_of(objects[i].object_name, whole->meshdef0_count, at++);
                if (part != NULL && loaded_count < LOADED) {
                    loaded[loaded_count++] = (Loaded){*mesh, &objects[i], part, 0};
                }
            }
        }
    }
}

void rs64_ships_forget(const void *from, unsigned int size) {
    u32 i = 0;

    while (i < loaded_count) {
        if ((uintptr_t)loaded[i].mesh - (uintptr_t)from < size) {
            loaded[i] = loaded[--loaded_count];
        } else {
            i++;
        }
    }
}

int rs64_ships_held(void) {
    return loaded_count != 0;
}

static u32 tint_of(const struct object_entry *object) {
    const struct meshdef1_prelude *list = object->offs.hdr.meshdef1_prelude_offsets[0];
    struct meshdef1 *const *mesh = list->meshdef1_offsets_mostly;
    u32 nodes = list->meshdef0_count;
    u8 most[4] = {0, 0, 0, 255};
    u32 tint;

    for (; nodes > 0; mesh++) {
        if (*mesh == NULL) {
            nodes--;
        } else {
            rs64_mesh_brightest(*mesh, most);
        }
    }
    memcpy(&tint, most, sizeof(tint));
    return tint;
}

static u32 model_of(const char *part) {
    static const char marks[] = "\0l";
    char name[RS64_BOOK_NAME] = {0};
    size_t end = strlen(part);

    memcpy(name, part, end);
    if (end < sizeof(name)) {
        name[end] = marks[rs64_ships_on() - 1];
    }
    return rs64_book_model(&book, rs64_book_find(&book, name), 1.0f);
}

int rs64_ship_words(const void *node, int hide, u32 *out) {
    const struct meshdef1 *mesh = node;
    u32 i;

    if (!rs64_ships_on() || node == NULL) {
        return 0;
    }
    for (i = 0; i < loaded_count; i++) {
        Loaded *l = &loaded[i];

        if (l->mesh != mesh && l->mesh != mesh->sourceMesh) {
            continue;
        }
        l->tint = l->tint != 0 ? l->tint : tint_of(l->object);
        out[0] = model_of(l->part->model);
        out[1] = l->tint;
        if (out[0] == 0) {
            return 0;
        }
        out[0] |= hide || l->part->hide ? RS64_WHOLE_HIDE : 0;
        return 1;
    }
    return 0;
}
