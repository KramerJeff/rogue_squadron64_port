#include "new_ships.h"

#include <math.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"
#include "model_book.h"

#define LOADED 512
#define DISTANCES 4
#define PICTURE_SCALE (1.0f / 16384.0f)
#define COLOUR_SHARE 0.5f
#define MOST_GREEN 0.25f
#define LEVEL_SHARE 0.3f
#define DEEPER_SUN 0.28f
#define SUN_ALL_ROUND 0.25f
#define USUAL_SUN_HEIGHT 0.6f
#define GENERATOR_WIDE 0.72f
#define GENERATOR_LONG 2.684f

typedef struct {
    const char *object;
    u8 nodes, mesh, hide;
    const char *model;
    u8 lacks;
    u8 fits;
} ShipPart;

typedef struct {
    const struct meshdef1 *mesh;
    const struct object_entry *object;
    const ShipPart *part;
    u32 tint;
    const char *model;
    float scale;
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
    {"falcon", 5, 1, 0, "falcon.glow"},
    {"falcon", 5, 2, 0, "falcon.low"},
    {"falcon", 5, 3, 0, "falcon.low_gun"},
    {"falcon", 5, 4, 0, "falcon.high"},
    {"falcon", 5, 5, 0, "falcon.high_gun"},
    {"wmfalc", 7, 0, 0, "falcon.body"},
    {"wmfalc", 7, 1, 0, "falcon.glow"},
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
    {"probe_droid", 1, 0, 0, "probe_droid"},
    {"imp_shuttle", 3, 0, 0, "shuttle.body"},
    {"imp_shuttle", 3, 1, 0, "shuttle.wing_l"},
    {"imp_shuttle", 3, 2, 0, "shuttle.wing_r"},
    {"i_gtu_hi", 4, 0, 0, "turret.base"},
    {"i_gtu_hi", 4, 1, 0, "turret.head"},
    {"i_gtu_hi", 4, 2, 0, "turret.mount"},
    {"i_gtu_hi", 4, 3, 0, "turret.barrels"},
    {"i_gtu_hi_dst", 2, 0, 0, "turret.wreck"},
    {"i_mtu_hi", 6, 0, 0, "missile.arms"},
    {"i_mtu_hi", 6, 1, 0, "missile.head"},
    {"i_mtu_hi", 6, 2, 0, "missile.base"},
    {"r_pgn_hi", 1, 0, 0, "generator", 0, 1},
};

static const ShipPart walkers[] = {
    {"atat", 35, 3, 0, "atat.body_far", 11},
    {"atat", 35, 3, 0, "atat.body", 0},
    {"atat", 35, 6, 1, "atat.head", 0},
    {"atat", 35, 7, 1, "atat.head", 0},
    {"atat", 35, 9, 0, "atat.head", 0},
    {"atat", 35, 10, 0, "atat.neck", 0},
    {"atat", 35, 11, 0, "atat.link_fr", 0},
    {"atat", 35, 12, 0, "atat.upper_fr", 0},
    {"atat", 35, 13, 0, "atat.lower_fr", 0},
    {"atat", 35, 16, 0, "atat.foot_fr", 0},
    {"atat", 35, 17, 0, "atat.link_rl", 0},
    {"atat", 35, 18, 0, "atat.upper_rl", 0},
    {"atat", 35, 19, 0, "atat.lower_rl", 0},
    {"atat", 35, 22, 0, "atat.foot_rl", 0},
    {"atat", 35, 23, 0, "atat.link_fl", 0},
    {"atat", 35, 24, 0, "atat.upper_fl", 0},
    {"atat", 35, 25, 0, "atat.lower_fl", 0},
    {"atat", 35, 28, 0, "atat.foot_fl", 0},
    {"atat", 35, 29, 0, "atat.link_rr", 0},
    {"atat", 35, 30, 0, "atat.upper_rr", 0},
    {"atat", 35, 31, 0, "atat.lower_rr", 0},
    {"atat", 35, 34, 0, "atat.foot_rr", 0},
    {"atst", 24, 3, 0, "atst.hip_far", 4},
    {"atst", 24, 3, 0, "atst.hip", 0},
    {"atst", 24, 4, 0, "atst.neck", 0},
    {"atst", 24, 5, 0, "atst.head_far", 8},
    {"atst", 24, 5, 0, "atst.head_mid", 6},
    {"atst", 24, 5, 0, "atst.head", 0},
    {"atst", 24, 6, 0, "atst.visor_l", 0},
    {"atst", 24, 7, 0, "atst.visor_r", 0},
    {"atst", 24, 8, 0, "atst.chin", 0},
    {"atst", 24, 9, 0, "atst.blaster", 0},
    {"atst", 24, 10, 0, "atst.launcher", 0},
    {"atst", 24, 11, 0, "atst.pod_r", 0},
    {"atst", 24, 12, 0, "atst.thigh_r", 0},
    {"atst", 24, 13, 0, "atst.shin_r", 0},
    {"atst", 24, 14, 0, "atst.hock_r", 15},
    {"atst", 24, 14, 0, "atst.ankle_r", 0},
    {"atst", 24, 15, 0, "atst.heel_r", 0},
    {"atst", 24, 16, 0, "atst.foot_r", 0},
    {"atst", 24, 17, 0, "atst.pod_l", 0},
    {"atst", 24, 18, 0, "atst.thigh_l", 0},
    {"atst", 24, 19, 0, "atst.shin_l", 0},
    {"atst", 24, 20, 0, "atst.hock_l", 21},
    {"atst", 24, 20, 0, "atst.ankle_l", 0},
    {"atst", 24, 21, 0, "atst.heel_l", 0},
    {"atst", 24, 22, 0, "atst.foot_l", 0},
    {"atst", 24, 23, 0, "atst.bar", 0},
    {"atpt_imp", 17, 2, 0, "atpt.body", 0},
    {"atpt_imp", 17, 3, 0, "atpt.mount", 0},
    {"atpt_imp", 17, 4, 0, "atpt.guns", 0},
    {"atpt_imp", 17, 5, 0, "atpt.arm_l", 0},
    {"atpt_imp", 17, 6, 0, "atpt.thigh_l", 0},
    {"atpt_imp", 17, 7, 0, "atpt.shin_l", 0},
    {"atpt_imp", 17, 9, 0, "atpt.toe_l", 0},
    {"atpt_imp", 17, 10, 0, "atpt.foot_l", 0},
    {"atpt_imp", 17, 11, 0, "atpt.arm_r", 0},
    {"atpt_imp", 17, 12, 0, "atpt.thigh_r", 0},
    {"atpt_imp", 17, 13, 0, "atpt.shin_r", 0},
    {"atpt_imp", 17, 15, 0, "atpt.toe_r", 0},
    {"atpt_imp", 17, 16, 0, "atpt.foot_r", 0},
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

static int has_mesh(const struct meshdef1_prelude *list, u32 node) {
    struct meshdef1 *const *mesh = list->meshdef1_offsets_mostly;

    for (; node > 0; mesh++) {
        node -= *mesh == NULL;
    }
    return *mesh != NULL;
}

static const ShipPart *walker_part(const char *object, const struct meshdef1_prelude *list, u32 node) {
    u32 i;

    for (i = 0; i < sizeof(walkers) / sizeof(walkers[0]); i++) {
        const ShipPart *w = &walkers[i];

        if (w->nodes == list->meshdef0_count && w->mesh == node && strncmp(w->object, object, RS64_BOOK_NAME) == 0 &&
            (w->lacks == 0 || !has_mesh(list, w->lacks))) {
            return w;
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
                part = part != NULL ? part : walker_part(objects[i].object_name, list, list->meshdef0_count - nodes);
                if (part != NULL && loaded_count < LOADED) {
                    loaded[loaded_count] = (Loaded){*mesh, &objects[i], part, 0, NULL, 1.0f};
                    loaded_count++;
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

static void fit(Loaded *l) {
    const struct vertex *v = l->mesh->vertex_pointers[0];
    float wide = 0.0f;
    float deep = 0.0f;
    float share;
    u32 i;

    l->model = l->part->model;
    if (!l->part->fits || v == NULL) {
        return;
    }
    for (i = 0; i < l->mesh->vertex_counts[0]; i++) {
        wide = fmaxf(wide, fabsf(v[i].x / 256.0f));
        deep = fmaxf(deep, fabsf(v[i].z / 256.0f));
    }
    if (wide > 0.0f) {
        l->scale = wide / GENERATOR_WIDE;
        share = deep / l->scale / GENERATOR_LONG;
        l->model = share < 0.7f ? "generator.half" : share < 0.95f ? "generator.mid" : l->model;
    }
}

static u32 model_of(const char *part, float scale) {
    static const char marks[] = "\0l";
    char name[RS64_BOOK_NAME] = {0};
    size_t end = strlen(part);

    memcpy(name, part, end);
    if (end < sizeof(name)) {
        name[end] = marks[rs64_ships_on() - 1];
    }
    return rs64_book_model(&book, rs64_book_find(&book, name), scale);
}

const char *rs64_ships_name(u32 model) {
    return rs64_book_name(&book, model);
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
        if (l->model == NULL) {
            fit(l);
        }
        out[0] = model_of(l->model, l->scale);
        out[1] = l->tint;
        if (out[0] == 0) {
            return 0;
        }
        out[0] |= hide || l->part->hide ? RS64_WHOLE_HIDE : 0;
        return 1;
    }
    return 0;
}

static float brightness(const float *rgb) {
    return 0.30f * rgb[0] + 0.59f * rgb[1] + 0.11f * rgb[2];
}

static void coloured(float *out, const float *rgb, float strength) {
    float all = brightness(rgb);
    float most;
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = all > 0.0f ? 1.0f + (rgb[i] / all - 1.0f) * COLOUR_SHARE : 1.0f;
    }
    most = out[0] + fmaxf(out[2] - out[0], 0.0f) * MOST_GREEN;
    out[1] = fminf(out[1], most);
    all = strength / brightness(out);
    for (i = 0; i < 3; i++) {
        out[i] *= all;
    }
}

int rs64_ship_light(int scene, const float *shadow, const float *beam, const float *tint, u32 *out) {
    float light[RS64_SHIP_LIGHT_WORDS] = {0};
    float ground[3];
    float mixed[3];
    float all;
    float deep;
    int i;

    if (!rs64_ships_on() || !rs64_ships_held()) {
        return 0;
    }
    if (scene && beam != NULL) {
        for (i = 0; i < 3; i++) {
            ground[i] = shadow[i] + beam[i] * USUAL_SUN_HEIGHT;
            mixed[i] = ground[i] + beam[i];
        }
        all = brightness(ground);
        deep = all > 0.0f ? 1.0f - brightness(shadow) / all : 0.0f;
        coloured(light, ground, RS64_SHIP_AMBIENT - DEEPER_SUN * SUN_ALL_ROUND * deep);
        coloured(&light[3], mixed, RS64_SHIP_SUN + DEEPER_SUN * deep);
        for (i = 0; i < 3; i++) {
            light[6 + i] = 1.0f - (1.0f - tint[i]) * LEVEL_SHARE;
        }
    }
    memcpy(out, light, sizeof(light));
    return RS64_SHIP_LIGHT_WORDS;
}
