#include <math.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"

#include "../src/gfx/static_model.h"
#include "../src/new_buildings.h"
#include "../src/new_ships.h"

#include "rs64_test.h"

#define MESHES 9
#define SHIPS 17
#define FACE_WORDS 24

extern const u8 rs64_ships_file[] __attribute__((visibility("hidden")));
extern const u8 rs64_buildings_file[] __attribute__((visibility("hidden")));

typedef struct {
    const char *name;
    int nodes;
    const char *parts;
    float low[3], high[3];
} Ship;

static const Ship ships[SHIPS] = {
    {"xwing", 3, "nhn..n..", {-2.6f, -2.9f, -16.6f}, {2.6f, 2.9f, 18.9f}},
    {"awing", 9, "nh...nnnn", {-6.8f, -3.95f, -9.7f}, {6.8f, 4.1f, 11.4f}},
    {"ywing", 2, "n.h.n", {-11.7f, -2.4f, -23.1f}, {11.7f, 2.9f, 22.9f}},
    {"vwing", 3, "nh..nn", {-16.2f, -2.3f, -8.1f}, {16.2f, 3.6f, 11.5f}},
    {"snowspeeder", 5, "nhnnnn", {-8.4f, -3.1f, -7.2f}, {8.4f, 1.8f, 11.2f}},
    {"falcon", 5, "n.nnnn", {-27.0f, -9.6f, -30.4f}, {28.0f, 8.6f, 46.8f}},
    {"t16", 1, "n..", {-36.9f, -44.0f, -9.4f}, {36.9f, 18.1f, 25.0f}},
    {"koelsch", 3, "n.hhhnn", {-11.5f, -4.3f, -30.3f}, {11.5f, 1.8f, 13.3f}},
    {"tie_fighter", 1, "n", {-8.5f, -11.2f, -9.0f}, {8.5f, 11.2f, 9.0f}},
    {"tie_bomber", 1, "n", {-13.0f, -9.0f, -10.8f}, {13.0f, 9.0f, 10.8f}},
    {"tie_inter", 1, "n", {-8.3f, -8.1f, -5.2f}, {8.3f, 8.1f, 15.9f}},
    {"wmxwng", 7, "nn..n..", {-2.6f, -2.9f, -16.6f}, {2.6f, 2.9f, 18.9f}},
    {"wmawng", 12, "n.hh..nn", {-6.8f, -4.0f, -11.5f}, {6.8f, 4.2f, 11.5f}},
    {"wmywng", 3, "nn.", {-11.7f, -2.4f, -23.1f}, {11.7f, 2.9f, 22.9f}},
    {"wmvwng", 5, "n.nn.", {-16.2f, -2.3f, -8.1f}, {16.2f, 3.6f, 11.5f}},
    {"wmspdr", 5, "n", {-8.4f, -3.1f, -7.2f}, {8.4f, 1.8f, 11.2f}},
    {"wmfalc", 7, "n.nnh", {-27.0f, -9.6f, -30.4f}, {28.0f, 8.6f, 46.8f}},
};

static struct object_entry object;
static uintptr_t lists[4][MESHES * 2 + 16];
static struct meshdef1 meshes[4][MESHES];
static u32 faces[2][FACE_WORDS];
static struct facegroup group;

static void load(const char *name, int nodes, int count, int levels) {
    int l;
    int i;

    rs64_ships_forget(meshes, sizeof(meshes));
    memset(&object, 0, sizeof(object));
    memset(lists, 0, sizeof(lists));
    memset(meshes, 0, sizeof(meshes));
    strcpy(object.object_name, name);
    for (l = 0; l < levels; l++) {
        struct meshdef1_prelude *list = (struct meshdef1_prelude *)lists[l];

        list->meshdef0_count = nodes;
        list->meshdef1_count = count;
        for (i = 0; i < count; i++) {
            list->meshdef1_offsets_mostly[i < nodes - 1 ? i * 2 : nodes - 1 + i] = &meshes[l][i];
        }
        object.offs.hdr.meshdef1_prelude_offsets[l] = list;
    }
    for (i = 0; i < 2; i++) {
        faces[i][0] = 8;
        faces[i][1] = (u32)FACE_WORDS << 24 | (3 * 4) << 16 | (5 * 4) << 10 | (9 * 4) << 4 | 11;
        faces[i][5] = i == 0 ? 0xFF102030 : 0xFF400810;
    }
    group.face_offset = (struct face *)faces;
    group.face_count = 2;
    meshes[0][count - 1].facegroup_pointer = &group;
    rs64_ships_loaded(&object, 1);
}

static void turn(int on) {
    rs64_ships_set(on);
    rs64_buildings_latch();
}

static void box_of(u32 model, float *low, float *high) {
    const Rs64ModelShape *s = rs64_model_lock(model);
    u32 i;
    int k;

    for (k = 0; k < 3; k++) {
        low[k] = 1e9f;
        high[k] = -1e9f;
    }
    for (i = 0; s != NULL && i < s->vertex_count; i++) {
        const float *place = &s->vertices[i].x;
        for (k = 0; k < 3; k++) {
            low[k] = fminf(low[k], place[k] / 256.0f);
            high[k] = fmaxf(high[k], place[k] / 256.0f);
        }
    }
    rs64_model_unlock();
}

TEST(every_part_is_new_hidden_or_left_alone) {
    int i;
    int k;

    turn(1);
    for (i = 0; i < SHIPS; i++) {
        const Ship *s = &ships[i];

        load(s->name, s->nodes, (int)strlen(s->parts), 1);
        for (k = 0; s->parts[k] != 0; k++) {
            u32 words[RS64_BUILDING_WORDS] = {0, 0};
            int found = rs64_ship_words(&meshes[0][k], 0, words);

            checkf(found == (s->parts[k] != '.'), "%s part %d: found %d", s->name, k, found);
            checkf(!found || ((words[0] & RS64_WHOLE_HIDE) != 0) == (s->parts[k] == 'h'), "%s part %d: hidden %d", s->name, k,
                   (words[0] & RS64_WHOLE_HIDE) != 0);
        }
    }
}

TEST(the_hulls_fill_the_space_of_the_originals) {
    int i;
    int k;

    turn(1);
    for (i = 0; i < SHIPS; i++) {
        const Ship *s = &ships[i];
        u32 words[RS64_BUILDING_WORDS];
        float low[3];
        float high[3];

        load(s->name, s->nodes, (int)strlen(s->parts), 1);
        CHECK(rs64_ship_words(&meshes[0][0], 0, words));
        box_of(words[0], low, high);
        for (k = 0; k < 3; k++) {
            checkf(low[k] >= s->low[k] - 0.15f && low[k] < s->low[k] + 2.6f, "%s starts at %f on axis %d", s->name, low[k], k);
            checkf(high[k] <= s->high[k] + 0.15f && high[k] > s->high[k] - 2.6f, "%s ends at %f on axis %d", s->name, high[k], k);
        }
    }
}

TEST(each_part_is_one_draw_with_a_picture) {
    int i;
    int k;

    turn(1);
    for (i = 0; i < SHIPS; i++) {
        load(ships[i].name, ships[i].nodes, (int)strlen(ships[i].parts), 1);
        for (k = 0; ships[i].parts[k] != 0; k++) {
            u32 words[RS64_BUILDING_WORDS];
            const Rs64ModelShape *s;

            if (ships[i].parts[k] != 'n') {
                continue;
            }
            CHECK(rs64_ship_words(&meshes[0][k], 0, words));
            s = rs64_model_lock(words[0]);
            checkf(s != NULL && s->group_count == 1 && s->groups[0].level == 0 && s->groups[0].tinted && !s->groups[0].glows,
                   "%s part %d is not one tinted draw", ships[i].name, k);
            checkf(s != NULL && rs64_model_picture(s->groups[0].picture) != NULL, "%s part %d has no picture", ships[i].name, k);
            rs64_model_unlock();
        }
    }
}

TEST(the_paint_has_the_brightness_measured_in_the_game) {
    static const struct {
        const char *name;
        float level;
    } paint[] = {{"xwing", 0.83f}, {"awing", 0.75f}, {"ywing", 0.88f}, {"vwing", 0.84f}, {"snowspeeder", 0.86f}, {"falcon", 0.79f},
                 {"t16", 0.88f}, {"koelsch", 0.90f}, {"tie_fighter", 0.92f}, {"tie_bomber", 0.77f}, {"tie_inter", 0.64f}};
    int detail;
    u32 i;
    int k;

    for (i = 0; i < sizeof(paint) / sizeof(paint[0]); i++) {
        for (k = 0; strcmp(ships[k].name, paint[i].name) != 0; k++) {
        }
        load(ships[k].name, ships[k].nodes, (int)strlen(ships[k].parts), 1);
        for (detail = 1; detail <= 2; detail++) {
            u32 words[RS64_BUILDING_WORDS] = {0};
            const Rs64ModelShape *s;
            u32 most = 0;
            u32 v;

            turn(detail);
            CHECK(rs64_ship_words(&meshes[0][0], 0, words));
            s = rs64_model_lock(words[0]);
            for (v = 0; s != NULL && v < s->vertex_count; v++) {
                most = s->vertices[v].r > most ? s->vertices[v].r : most;
            }
            rs64_model_unlock();
            checkf(fabsf(most / 255.0f - paint[i].level) < 0.02f, "%s is painted at %f", paint[i].name, most / 255.0f);
        }
    }
}

static u32 triangles_of(u32 model) {
    const Rs64ModelShape *s = rs64_model_lock(model);
    u32 count = s == NULL ? 0 : s->index_count / 3;

    rs64_model_unlock();
    return count;
}

TEST(low_detail_has_fewer_triangles_and_the_same_picture) {
    int i;

    for (i = 0; i < SHIPS; i++) {
        u32 count[3] = {0};
        u32 picture[3] = {0};
        int level;

        load(ships[i].name, ships[i].nodes, (int)strlen(ships[i].parts), 1);
        for (level = 1; level <= 2; level++) {
            u32 words[RS64_BUILDING_WORDS] = {0};
            const Rs64ModelShape *s;

            turn(level);
            CHECK(rs64_ship_words(&meshes[0][0], 0, words));
            count[level] = triangles_of(words[0]);
            s = rs64_model_lock(words[0]);
            picture[level] = s == NULL ? 0 : s->groups[0].picture;
            rs64_model_unlock();
        }
        checkf(count[2] > count[1] * 0.12f && count[2] < count[1] * 0.36f, "%s low has %u of %u", ships[i].name, count[2], count[1]);
        checkf(picture[1] != 0 && picture[1] == picture[2], "%s has other pictures", ships[i].name);
    }
}

TEST(wingmen_share_the_models_of_the_full_ships) {
    u32 full[RS64_BUILDING_WORDS];
    u32 wingman[RS64_BUILDING_WORDS];

    turn(1);
    load("xwing", 3, 8, 1);
    CHECK(rs64_ship_words(&meshes[0][2], 0, full));
    load("wmxwng", 7, 7, 1);
    CHECK(rs64_ship_words(&meshes[0][1], 0, wingman));
    CHECK(full[0] == wingman[0]);
}

TEST(a_distant_ship_keeps_its_model) {
    u32 near_words[RS64_BUILDING_WORDS];
    u32 far_words[RS64_BUILDING_WORDS];
    int l;

    turn(1);
    load("tie_fighter", 1, 1, 3);
    CHECK(rs64_ship_words(&meshes[0][0], 0, near_words));
    for (l = 1; l < 3; l++) {
        CHECK(rs64_ship_words(&meshes[l][0], 0, far_words) && far_words[0] == near_words[0]);
    }
}

TEST(the_buick_that_calls_itself_a_vwing_stays) {
    u32 words[RS64_BUILDING_WORDS];

    turn(1);
    load("vwing", 7, 8, 1);
    CHECK(!rs64_ship_words(&meshes[0][0], 0, words));
    load("tie_d", 1, 1, 1);
    CHECK(!rs64_ship_words(&meshes[0][0], 0, words));
}

TEST(every_part_takes_the_brightest_colour_of_the_whole_ship) {
    u32 words[RS64_BUILDING_WORDS];

    turn(1);
    load("ywing", 2, 5, 1);
    CHECK(rs64_ship_words(&meshes[0][0], 0, words));
    checkf(words[1] == 0xFF402030, "tint %08x", (unsigned)words[1]);
}

TEST(a_copy_finds_its_source_and_can_hide) {
    struct meshdef1 copy;
    u32 words[RS64_BUILDING_WORDS];

    memset(&copy, 0, sizeof(copy));
    turn(1);
    load("tie_inter", 1, 1, 1);
    CHECK(!rs64_ship_words(&copy, 0, words) && !rs64_ship_words(NULL, 0, words));
    copy.sourceMesh = &meshes[0][0];
    CHECK(rs64_ship_words(&copy, 0, words) && !(words[0] & RS64_WHOLE_HIDE));
    CHECK(rs64_ship_words(&copy, 1, words) && (words[0] & RS64_WHOLE_HIDE));
}

TEST(off_gives_nothing_and_a_freed_file_is_forgotten) {
    static float camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    u32 words[RS64_BUILDING_LIGHT_WORDS];

    turn(0);
    load("t16", 1, 3, 1);
    CHECK(!rs64_ship_words(&meshes[0][0], 0, words) && !rs64_building_light(camera, NULL, words));
    rs64_ships_set(1);
    CHECK(!rs64_ship_words(&meshes[0][0], 0, words));
    rs64_buildings_latch();
    CHECK(rs64_building_words(&meshes[0][0], 0, words) && rs64_building_light(camera, NULL, words));
    rs64_buildings_forget(meshes, sizeof(meshes));
    CHECK(!rs64_building_words(&meshes[0][0], 0, words) && !rs64_building_light(camera, NULL, words));
}

TEST(ships_and_buildings_have_room_for_all_their_pictures) {
    u32 ship_pictures;
    u32 building_pictures;

    memcpy(&ship_pictures, rs64_ships_file + 4, sizeof(ship_pictures));
    memcpy(&building_pictures, rs64_buildings_file + 4, sizeof(building_pictures));
    checkf(ship_pictures > 0 && building_pictures > 0, "%u and %u pictures", ship_pictures, building_pictures);
    checkf(ship_pictures + building_pictures <= RS64_MODEL_PICTURES, "%u pictures and room for %u",
           ship_pictures + building_pictures, RS64_MODEL_PICTURES);
    CHECK(RS64_MODEL_PICTURES <= 255);
}
