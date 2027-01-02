#include <math.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"

#include "../src/gfx/dome.h"
#include "../src/gfx/static_model.h"
#include "../src/new_buildings.h"
#include "../src/new_ships.h"

#include "rs64_test.h"

#define MESHES 9
#define SHIPS 26
#define WALKERS 3
#define NODES 35
#define FACE_WORDS 24

extern const u8 rs64_ships_file[] __attribute__((visibility("hidden")));
extern const u8 rs64_buildings_file[] __attribute__((visibility("hidden")));
extern const u8 rs64_people_file[] __attribute__((visibility("hidden")));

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
    {"falcon", 5, "ngnnnn", {-27.0f, -9.6f, -30.4f}, {28.0f, 8.6f, 46.8f}},
    {"t16", 1, "n..", {-36.9f, -44.0f, -9.4f}, {36.9f, 18.1f, 25.0f}},
    {"koelsch", 3, "n.hhhnn", {-11.5f, -4.3f, -30.3f}, {11.5f, 1.8f, 13.3f}},
    {"tie_fighter", 1, "n", {-8.5f, -11.2f, -9.0f}, {8.5f, 11.2f, 9.0f}},
    {"tie_bomber", 1, "n", {-13.0f, -9.0f, -10.8f}, {13.0f, 9.0f, 10.8f}},
    {"tie_inter", 1, "n", {-8.3f, -8.1f, -5.2f}, {8.3f, 8.1f, 15.9f}},
    {"probe_droid", 1, "n", {-6.1f, -14.6f, -7.0f}, {6.4f, 12.3f, 5.4f}},
    {"imp_shuttle", 3, "nnn", {-4.3f, -10.4f, -4.55f}, {4.3f, 1.6f, 8.55f}},
    {"i_gtu_hi", 4, "nnnn", {-8.79f, -12.25f, -8.81f}, {8.79f, 0.01f, 8.81f}},
    {"i_gtu_hi_dst", 2, "n", {-8.79f, -12.25f, -8.81f}, {8.79f, 0.01f, 8.81f}},
    {"i_mtu_hi", 6, "nnn", {-12.08f, -20.80f, -13.96f}, {12.07f, -15.82f, 8.96f}},
    {"r_pgn_hi", 1, "n", {-0.72f, -0.90f, -2.68f}, {0.72f, 0.29f, 2.68f}},
    {"wmxwng", 7, "nn..n..", {-2.6f, -2.9f, -16.6f}, {2.6f, 2.9f, 18.9f}},
    {"wmawng", 12, "n.hh..nn", {-6.8f, -4.0f, -11.5f}, {6.8f, 4.2f, 11.5f}},
    {"wmywng", 3, "nn.", {-11.7f, -2.4f, -23.1f}, {11.7f, 2.9f, 22.9f}},
    {"wmvwng", 5, "n.nn.", {-16.2f, -2.3f, -8.1f}, {16.2f, 3.6f, 11.5f}},
    {"wmspdr", 5, "n", {-8.4f, -3.1f, -7.2f}, {8.4f, 1.8f, 11.2f}},
    {"wmfalc", 7, "ngnnh", {-27.0f, -9.6f, -30.4f}, {28.0f, 8.6f, 46.8f}},
    {"v_spd_hi", 1, "n", {-0.80f, -0.70f, -1.40f}, {0.80f, -0.08f, 1.0f}},
    {"v_dew_hi", 1, "n", {-0.33f, -1.00f, -1.17f}, {0.33f, 0.0f, 1.05f}},
    {"r_blk_hi", 1, "n", {-8.3f, -6.8f, -43.98f}, {8.3f, 5.5f, 4.80f}},
};

typedef struct {
    const char *name;
    int nodes;
    const char *parts[3];
} Walker;

static const Walker walkers[WALKERS] = {
    {"atat", 35, {"...n..hh.nnnnn..nnnn..nnnn..nnnn..n", "...n.....nn.nn..n.nn..n.nn..n.nn..n", NULL}},
    {"atst", 24, {"...nnnnnnnnnnnnnnnnnnnnn", "...nnn..nnnnnnnnnnnnnnnn", "...n.n.....nnnn.nnnnn.n."}},
    {"atpt_imp", 17, {"..nnnnnn.nnnnn.nn", "..nnnnnn.nnnnn.nn", "..nnnnnn.nnnnn.nn"}},
};

static struct object_entry object;
static uintptr_t walker_lists[3][NODES * 2 + 16];
static struct meshdef1 walker_meshes[3][NODES];
static uintptr_t lists[4][MESHES * 2 + 16];
static struct meshdef1 meshes[4][MESHES];
static u32 faces[2][FACE_WORDS];
static struct facegroup group;

static void load(const char *name, int nodes, int count, int levels) {
    int l;
    int i;

    rs64_ships_forget(meshes, sizeof(meshes));
    rs64_ships_forget(walker_meshes, sizeof(walker_meshes));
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

static void load_walker(const Walker *w) {
    int l;
    int i;

    rs64_ships_forget(meshes, sizeof(meshes));
    rs64_ships_forget(walker_meshes, sizeof(walker_meshes));
    memset(&object, 0, sizeof(object));
    memset(walker_lists, 0, sizeof(walker_lists));
    memset(walker_meshes, 0, sizeof(walker_meshes));
    strcpy(object.object_name, w->name);
    for (l = 0; l < 3 && w->parts[l] != NULL; l++) {
        struct meshdef1_prelude *list = (struct meshdef1_prelude *)walker_lists[l];
        int at = 0;

        list->meshdef0_count = w->nodes;
        for (i = 0; i < w->nodes; i++, at++) {
            if (w->parts[l][i] != '.') {
                list->meshdef1_offsets_mostly[at++] = &walker_meshes[l][i];
                list->meshdef1_count++;
            }
        }
        object.offs.hdr.meshdef1_prelude_offsets[l] = list;
    }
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
    for (i = 0; s != NULL && i < s->index_count; i++) {
        const float *place = &s->vertices[s->indices[i]].x;

        if (s->group_count == 3 && i >= s->groups[2].first_index) {
            break;
        }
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

static u32 glow_drawn(float drop, struct vertex *corners) {
    u32 words[RS64_BUILDING_WORDS] = {0};

    corners[2].z = (s16)(-6000 - drop * 256.0f);
    CHECK(rs64_ship_words(&meshes[0][1], 0, words));
    return words[0];
}

TEST(the_falcons_engine_glows_steadily_white_inside_and_blue_outside) {
    static struct vertex corners[15];
    u32 words[RS64_BUILDING_WORDS];
    u32 glow[3];
    int detail;
    int i;

    load("falcon", 5, 6, 1);
    for (i = 0; i < 15; i++) {
        corners[i].z = -6000;
    }
    meshes[0][1].vertex_counts[0] = 15;
    meshes[0][1].vertex_pointers[0] = corners;
    rs64_ships_forget(meshes, sizeof(meshes));
    rs64_ships_loaded(&object, 1);
    for (detail = 1; detail <= 2; detail++) {
        const Rs64ModelShape *s;
        const Rs64ModelVertex *outer;
        const Rs64ModelVertex *inner;

        turn(detail);
        glow[0] = glow_drawn(0.0f, corners);
        glow[1] = glow_drawn(1.5f, corners);
        glow[2] = glow_drawn(3.5f, corners);
        CHECK(glow[0] != 0 && glow[1] == glow[0] && glow[2] == glow[0]);
        s = rs64_model_lock(glow[0]);
        CHECK(s != NULL && s->group_count == 1 && s->groups[0].glows && s->groups[0].soft && !s->groups[0].tinted);
        outer = &s->vertices[s->indices[0]];
        inner = &s->vertices[s->indices[s->index_count - 1]];
        CHECK(outer->b > 240 && outer->r < 110 && outer->a < 40);
        CHECK(inner->b > 240 && inner->r > 230 && inner->g > 230);
        rs64_model_unlock();
    }
    turn(0);
    CHECK(!rs64_ship_words(&meshes[0][1], 0, words));
    CHECK(corners[2].z == (s16)(-6000 - 3.5f * 256.0f));
}

TEST(the_shuttles_engines_glow_white_inside_and_blue_outside) {
    int detail;

    load("imp_shuttle", 3, 3, 1);
    for (detail = 1; detail <= 2; detail++) {
        u32 words[RS64_BUILDING_WORDS] = {0};
        const Rs64ModelShape *s;
        const Rs64ModelVertex *outer;
        const Rs64ModelVertex *inner;

        turn(detail);
        CHECK(rs64_ship_words(&meshes[0][0], 0, words));
        s = rs64_model_lock(words[0]);
        CHECK(s != NULL && s->group_count == 3);
        CHECK(!s->groups[0].soft && s->groups[1].glows && !s->groups[1].soft && s->groups[2].glows && s->groups[2].soft);
        outer = &s->vertices[s->indices[s->groups[2].first_index]];
        inner = &s->vertices[s->indices[s->index_count - 1]];
        CHECK(outer->b > 240 && outer->r < 110 && outer->a < 40);
        CHECK(inner->b > 240 && inner->r > 230 && inner->g > 230);
        rs64_model_unlock();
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
            float room = fminf(2.6f, (s->high[k] - s->low[k]) * 0.35f);

            checkf(low[k] >= s->low[k] - 0.15f && low[k] < s->low[k] + room, "%s starts at %f on axis %d", s->name, low[k], k);
            checkf(high[k] <= s->high[k] + 0.15f && high[k] > s->high[k] - room, "%s ends at %f on axis %d", s->name, high[k], k);
        }
    }
}

TEST(the_probe_droid_reaches_as_far_as_the_original) {
    static const float low_want[3] = {-6.15f, -14.62f, -7.04f};
    static const float high_want[3] = {6.38f, 12.34f, 5.42f};
    u32 words[RS64_BUILDING_WORDS];
    float low[3];
    float high[3];
    int k;

    turn(1);
    load("probe_droid", 1, 1, 1);
    CHECK(rs64_ship_words(&meshes[0][0], 0, words));
    box_of(words[0], low, high);
    for (k = 0; k < 3; k++) {
        checkf(fabsf(low[k] - low_want[k]) < 0.15f, "the droid starts at %f on axis %d, not %f", low[k], k, low_want[k]);
        checkf(fabsf(high[k] - high_want[k]) < 0.15f, "the droid ends at %f on axis %d, not %f", high[k], k, high_want[k]);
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
            u32 shines;
            u32 halo;
            u32 glass;

            if (ships[i].parts[k] != 'n') {
                continue;
            }
            CHECK(rs64_ship_words(&meshes[0][k], 0, words));
            s = rs64_model_lock(words[0]);
            halo = strcmp(ships[i].name, "imp_shuttle") == 0 && k == 0;
            shines = halo || ((strcmp(ships[i].name, "falcon") == 0 || strcmp(ships[i].name, "wmfalc") == 0) && k == 0);
            glass = strcmp(ships[i].name, "v_spd_hi") == 0;
            checkf(s != NULL && s->group_count == 1u + shines + halo + glass && s->groups[0].level == 0 && s->groups[0].tinted && !s->groups[0].glows,
                   "%s part %d is not one tinted draw", ships[i].name, k);
            checkf(s != NULL && (!shines || (s->groups[1].level == 0 && s->groups[1].glows && !s->groups[1].tinted)),
                   "%s part %d has no light of its own", ships[i].name, k);
            checkf(s != NULL && rs64_model_picture(s->groups[0].picture) != NULL, "%s part %d has no picture", ships[i].name, k);
            rs64_model_unlock();
        }
    }
}

TEST(the_paint_has_the_brightness_measured_in_the_game) {
    static const struct {
        const char *name;
        float level;
    } paint[] = {{"xwing", 0.83f}, {"awing", 0.75f}, {"ywing", 0.95f}, {"vwing", 0.84f}, {"snowspeeder", 0.86f}, {"falcon", 0.73f},
                 {"t16", 0.88f}, {"koelsch", 0.90f}, {"tie_fighter", 0.92f}, {"tie_bomber", 0.77f}, {"tie_inter", 0.71f}, {"probe_droid", 0.72f}, {"imp_shuttle", 0.92f},
                 {"i_gtu_hi", 0.80f}, {"i_gtu_hi_dst", 0.80f}, {"i_mtu_hi", 0.70f}, {"r_pgn_hi", 0.63f}, {"v_spd_hi", 0.93f}, {"v_dew_hi", 0.85f}, {"r_blk_hi", 0.72f}};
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
            for (v = 0; s != NULL && v < s->groups[0].index_count; v++) {
                const Rs64ModelVertex *corner = &s->vertices[s->indices[s->groups[0].first_index + v]];

                most = corner->r > most ? corner->r : most;
            }
            rs64_model_unlock();
            checkf(fabsf(most / 255.0f - paint[i].level) < 0.02f, "%s is painted at %f", paint[i].name, most / 255.0f);
        }
    }
}

TEST(walkers_have_the_brightness_measured_in_the_game) {
    static const float paint[WALKERS] = {0.72f, 0.58f, 0.82f};
    static const int joint[WALKERS] = {3, 5, 2};
    int i;
    int detail;

    for (i = 0; i < WALKERS; i++) {
        load_walker(&walkers[i]);
        for (detail = 1; detail <= 2; detail++) {
            u32 words[RS64_BUILDING_WORDS] = {0};
            const Rs64ModelShape *s;
            u32 most = 0;
            u32 v;

            turn(detail);
            CHECK(rs64_ship_words(&walker_meshes[0][joint[i]], 0, words));
            s = rs64_model_lock(words[0]);
            for (v = 0; s != NULL && v < s->vertex_count; v++) {
                most = s->vertices[v].r > most ? s->vertices[v].r : most;
            }
            rs64_model_unlock();
            checkf(fabsf(most / 255.0f - paint[i]) < 0.02f, "%s is painted at %f", walkers[i].name, most / 255.0f);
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
        checkf(count[2] > count[1] * 0.12f && count[2] < count[1] * 0.45f, "%s low has %u of %u", ships[i].name, count[2], count[1]);
        checkf(picture[1] != 0 && picture[1] == picture[2], "%s has other pictures", ships[i].name);
    }
}

TEST(every_joint_of_a_walker_has_a_part_at_every_distance) {
    int i;
    int l;
    int k;

    turn(1);
    for (i = 0; i < WALKERS; i++) {
        load_walker(&walkers[i]);
        for (l = 0; l < 3 && walkers[i].parts[l] != NULL; l++) {
            for (k = 0; k < walkers[i].nodes; k++) {
                u32 words[RS64_BUILDING_WORDS] = {0};
                const char part = walkers[i].parts[l][k];
                int found = rs64_ship_words(&walker_meshes[l][k], 0, words);
                const Rs64ModelShape *s;

                checkf(found == (part != '.'), "%s distance %d joint %d: found %d", walkers[i].name, l, k, found);
                checkf(((words[0] & RS64_WHOLE_HIDE) != 0) == (part == 'h'), "%s distance %d joint %d is wrongly shown", walkers[i].name, l, k);
                if (part != 'n') {
                    continue;
                }
                s = rs64_model_lock(words[0]);
                checkf(s != NULL && s->group_count == 1 && s->groups[0].tinted, "%s joint %d is not one tinted draw", walkers[i].name, k);
                rs64_model_unlock();
            }
        }
    }
}

static u32 walker_triangles(int distance, int node) {
    u32 words[RS64_BUILDING_WORDS] = {0};

    CHECK(rs64_ship_words(&walker_meshes[distance][node], 0, words));
    return triangles_of(words[0]);
}

TEST(a_distant_walker_draws_the_pieces_its_missing_joints_held) {
    turn(1);
    load_walker(&walkers[0]);
    CHECK(walker_triangles(1, 3) == walker_triangles(0, 3) + walker_triangles(0, 11) + walker_triangles(0, 17) + walker_triangles(0, 23) + walker_triangles(0, 29));
    CHECK(walker_triangles(1, 9) == walker_triangles(0, 9));
    load_walker(&walkers[1]);
    CHECK(walker_triangles(1, 5) == walker_triangles(0, 5) + walker_triangles(0, 6) + walker_triangles(0, 7));
    CHECK(walker_triangles(2, 5) == walker_triangles(1, 5) + walker_triangles(0, 8) + walker_triangles(0, 9) + walker_triangles(0, 10));
    CHECK(walker_triangles(2, 3) == walker_triangles(0, 3) + walker_triangles(0, 4) + walker_triangles(0, 23));
    CHECK(walker_triangles(2, 14) == walker_triangles(0, 14) + walker_triangles(0, 15));
    CHECK(walker_triangles(2, 20) == walker_triangles(0, 20) + walker_triangles(0, 21));
    CHECK(walker_triangles(2, 13) == walker_triangles(0, 13));
}

TEST(walker_parts_sit_round_their_own_joints) {
    static const struct {
        int walker, node;
        float low[3], high[3];
    } boxes[] = {{0, 3, {-12.0f, -73.4f, -29.1f}, {12.0f, -42.0f, 26.3f}}, {0, 13, {-2.1f, -31.7f, 10.7f}, {1.7f, -11.4f, 23.2f}},
                 {0, 16, {-10.3f, -16.1f, -0.1f}, {10.4f, 2.3f, 18.3f}}, {1, 5, {-13.8f, -23.8f, -21.6f}, {13.6f, 9.8f, 15.6f}},
                 {1, 16, {-7.2f, -1.9f, -14.6f}, {7.3f, 2.4f, 4.2f}}};
    u32 i;
    int k;

    turn(1);
    for (i = 0; i < sizeof(boxes) / sizeof(boxes[0]); i++) {
        u32 words[RS64_BUILDING_WORDS] = {0};
        float low[3];
        float high[3];

        load_walker(&walkers[boxes[i].walker]);
        CHECK(rs64_ship_words(&walker_meshes[0][boxes[i].node], 0, words));
        box_of(words[0], low, high);
        for (k = 0; k < 3; k++) {
            checkf(fabsf(low[k] - boxes[i].low[k]) < 2.7f, "part %u starts at %f on axis %d", i, low[k], k);
            checkf(fabsf(high[k] - boxes[i].high[k]) < 1.5f, "part %u ends at %f on axis %d", i, high[k], k);
        }
    }
}

TEST(low_detail_walkers_have_fewer_triangles) {
    int i;
    int k;

    for (i = 0; i < WALKERS; i++) {
        u32 count[3] = {0};
        int level;

        load_walker(&walkers[i]);
        for (level = 1; level <= 2; level++) {
            turn(level);
            for (k = 0; k < walkers[i].nodes; k++) {
                count[level] += walkers[i].parts[0][k] == 'n' ? walker_triangles(0, k) : 0;
            }
        }
        checkf(count[2] > count[1] * 0.12f && count[2] < count[1] * 0.51f, "%s low has %u of %u", walkers[i].name, count[2], count[1]);
    }
}

TEST(the_shield_generator_takes_the_size_it_has_on_each_level) {
    static const struct {
        float wide, high, deep;
        const char *model;
    } levels[] = {{7.199f, 9.0f, 13.41f, "generator.half"}, {4.801f, 6.0f, 17.879f, "generator"}, {6.0f, 7.5f, 20.027f, "generator.mid"},
                  {0.719f, 0.898f, 2.684f, "generator"}};
    u32 i;
    int detail;

    for (i = 0; i < sizeof(levels) / sizeof(levels[0]); i++) {
        for (detail = 1; detail <= 2; detail++) {
            struct vertex spots[3] = {{(s16)(levels[i].wide * 256.0f), 0, 0}, {0, (s16)(levels[i].high * -256.0f), 0}, {0, 0, (s16)(levels[i].deep * -256.0f)}};
            u32 words[RS64_BUILDING_WORDS] = {0};
            float low[3];
            float high[3];

            turn(detail);
            load("r_pgn_hi", 1, 1, 1);
            meshes[0][0].vertex_counts[0] = 3;
            meshes[0][0].vertex_pointers[0] = spots;
            CHECK(rs64_ship_words(&meshes[0][0], 0, words));
            box_of(words[0], low, high);
            checkf(fabsf(high[0] / levels[i].wide - 1.0f) < 0.02f, "generator %u is %f wide", i, high[0]);
            checkf(fabsf(high[2] / levels[i].deep - 1.0f) < 0.02f && fabsf(low[2] / levels[i].deep + 1.0f) < 0.02f, "generator %u is %f long", i, high[2]);
            checkf(fabsf(-low[1] / levels[i].high - 1.0f) < 0.03f, "generator %u is %f high", i, low[1]);
            checkf(strncmp(rs64_ships_name(words[0]), levels[i].model, strlen(levels[i].model)) == 0, "generator %u is %s", i, rs64_ships_name(words[0]));
        }
    }
}

TEST(the_landspeeder_takes_the_size_it_has_on_each_level) {
    static const float wide[3] = {0.8008f, 0.9023f, 0.3594f};
    static const float from_back[3] = {-1.3984f, -1.5742f, -0.6289f};
    int detail;
    int i;

    for (i = 0; i < 3; i++) {
        for (detail = 1; detail <= 2; detail++) {
            struct vertex side = {(s16)(wide[i] * 256.0f), 0, 0};
            u32 words[RS64_BUILDING_WORDS] = {0};
            float low[3];
            float high[3];

            turn(detail);
            load("v_spd_hi", 1, 1, 1);
            meshes[0][0].vertex_counts[0] = 1;
            meshes[0][0].vertex_pointers[0] = &side;
            CHECK(rs64_ship_words(&meshes[0][0], 0, words));
            box_of(words[0], low, high);
            checkf(fabsf(low[2] / from_back[i] - 1.0f) < 0.02f, "landspeeder %d starts at %f", i, low[2]);
        }
    }
}

TEST(the_landspeeders_windscreen_is_see_through_from_both_sides) {
    int detail;

    for (detail = 1; detail <= 2; detail++) {
        u32 words[RS64_BUILDING_WORDS] = {0};
        const Rs64ModelShape *s;
        float out = 0.0f;
        u32 i;

        turn(detail);
        load("v_spd_hi", 1, 1, 1);
        CHECK(rs64_ship_words(&meshes[0][0], 0, words));
        s = rs64_model_lock(words[0]);
        CHECK(s != NULL && s->group_count == 2 && s->groups[1].soft && s->groups[1].index_count > 60);
        for (i = 0; i < s->groups[1].index_count; i += 3) {
            const Rs64ModelVertex *a = &s->vertices[s->indices[s->groups[1].first_index + i]];
            const Rs64ModelVertex *b = &s->vertices[s->indices[s->groups[1].first_index + i + 1]];
            const Rs64ModelVertex *c = &s->vertices[s->indices[s->groups[1].first_index + i + 2]];

            CHECK(a->a > 20 && a->a < 90);
            out += (b->x - a->x) * (c->z - a->z) - (b->z - a->z) * (c->x - a->x);
        }
        checkf(fabsf(out) < 1.0f, "the windscreen faces one way by %f", out);
        rs64_model_unlock();
    }
}

static float *glow_of(const char *name, int point, float *out) {
    static const float node[4][3] = {{0.0f, 0.0f, 2.0f}, {0.0f, 2.0f, 0.0f}, {-2.0f, 0.0f, 0.0f}, {10.0f, 20.0f, 30.0f}};
    static float made[12] = {1.0f, 2.0f, 3.0f, 0.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f};
    float *found = rs64_ship_glow(name, point, node, made, out);

    CHECK(found == NULL || memcmp(found + 3, made + 3, 9 * sizeof(float)) == 0);
    return found == made ? NULL : found == NULL ? out + 12 : found;
}

TEST(each_engine_of_the_blockade_runner_has_its_own_light) {
    u32 words[RS64_BUILDING_WORDS] = {0};
    const Rs64ModelShape *s;
    float out[12];
    int i;
    int j;

    CHECK(rs64_ship_glows("r_blk_hi", 10) == 11 && rs64_ship_glows("imp_shuttle", 10) == 10 && rs64_ship_glows("r_blk_hi", 0) == 0);
    turn(0);
    CHECK(glow_of("r_blk_hi", 9, out) == NULL);
    CHECK(glow_of("r_blk_hi", 10, out) == out + 12);
    turn(1);
    CHECK(glow_of("imp_shuttle", 3, out) == NULL);
    load("r_blk_hi", 1, 1, 1);
    CHECK(rs64_ship_words(&meshes[0][0], 0, words));
    s = rs64_model_lock(words[0]);
    for (i = 0; i < 11; i++) {
        float *at = glow_of("r_blk_hi", i, out);
        float place[3] = {(at[2] - 30.0f) / -2.0f * 1.0f, (at[1] - 20.0f) / 2.0f, (at[0] - 10.0f) / 2.0f};
        float low[2] = {1e9f, 1e9f};
        float high[2] = {-1e9f, -1e9f};
        u32 v;

        for (v = 0; v < s->vertex_count; v++) {
            const float *spot = &s->vertices[v].x;

            if (spot[2] / 256.0f < -43.5f && hypotf(spot[0] / 256.0f - place[0], spot[1] / 256.0f - place[1]) < 1.7f) {
                for (j = 0; j < 2; j++) {
                    low[j] = fminf(low[j], spot[j] / 256.0f);
                    high[j] = fmaxf(high[j], spot[j] / 256.0f);
                }
            }
        }
        for (j = 0; j < 2; j++) {
            checkf(fabsf((low[j] + high[j]) / 2.0f - place[j]) < 0.1f && high[j] - low[j] > 2.0f, "light %d is at %f, the engine from %f to %f",
                   i, place[j], low[j], high[j]);
        }
        checkf(place[2] < -43.99f && place[2] > -44.5f, "light %d is %f along the ship", i, place[2]);
    }
    rs64_model_unlock();
    turn(0);
}

TEST(turret_parts_turn_round_the_pivots_of_the_originals) {
    static const struct {
        const char *name;
        int nodes, count, part;
        float low[3], high[3];
    } boxes[] = {{"i_gtu_hi", 4, 4, 1, {-6.84f, -22.74f, -6.91f}, {6.84f, -12.25f, 6.91f}}, {"i_gtu_hi", 4, 4, 2, {-4.41f, -20.02f, -7.30f}, {4.71f, -15.98f, -4.6f}},
                 {"i_gtu_hi", 4, 4, 3, {-3.5f, -19.0f, -16.9f}, {3.5f, -17.0f, -7.13f}}, {"i_mtu_hi", 6, 3, 1, {-6.93f, -22.96f, -6.88f}, {6.94f, -12.41f, 6.87f}},
                 {"i_mtu_hi", 6, 3, 2, {-8.79f, -12.25f, -8.81f}, {8.79f, 0.01f, 8.81f}}};
    u32 i;
    int k;

    turn(1);
    for (i = 0; i < sizeof(boxes) / sizeof(boxes[0]); i++) {
        u32 words[RS64_BUILDING_WORDS] = {0};
        float low[3];
        float high[3];

        load(boxes[i].name, boxes[i].nodes, boxes[i].count, 1);
        CHECK(rs64_ship_words(&meshes[0][boxes[i].part], 0, words));
        box_of(words[0], low, high);
        for (k = 0; k < 3; k++) {
            checkf(fabsf(low[k] - boxes[i].low[k]) < 0.7f, "%s part %d starts at %f on axis %d", boxes[i].name, boxes[i].part, low[k], k);
            checkf(fabsf(high[k] - boxes[i].high[k]) < 0.7f, "%s part %d ends at %f on axis %d", boxes[i].name, boxes[i].part, high[k], k);
        }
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
    u32 words[RS64_BUILDING_WORDS];

    turn(0);
    load("t16", 1, 3, 1);
    CHECK(!rs64_ship_words(&meshes[0][0], 0, words) && !rs64_new_models_lit());
    rs64_ships_set(1);
    CHECK(!rs64_ship_words(&meshes[0][0], 0, words));
    rs64_buildings_latch();
    CHECK(rs64_building_words(&meshes[0][0], 0, words) && rs64_new_models_lit());
    rs64_buildings_forget(meshes, sizeof(meshes));
    CHECK(!rs64_building_words(&meshes[0][0], 0, words) && !rs64_new_models_lit());
}

TEST(the_dome_does_not_follow_new_ships) {
    static int dome;
    u32 words[RS64_BUILDING_WORDS];

    rs64_domes_set(1);
    turn(0);
    rs64_dome_show(&dome, 1.0f, 1.0f);
    CHECK(rs64_building_words(&dome, 0, words));
    rs64_domes_set(0);
    turn(1);
    rs64_dome_show(&dome, 1.0f, 1.0f);
    CHECK(!rs64_building_words(&dome, 0, words));
    turn(0);
}

TEST(a_model_knows_its_name) {
    u32 words[RS64_BUILDING_WORDS];

    load("tie_inter", 1, 1, 1);
    turn(1);
    CHECK(rs64_ship_words(&meshes[0][0], 0, words));
    CHECK(strcmp(rs64_ships_name(words[0]), "tie_inter") == 0);
    turn(2);
    CHECK(rs64_ship_words(&meshes[0][0], 0, words));
    CHECK(strcmp(rs64_ships_name(words[0]), "tie_interl") == 0);
    CHECK(rs64_ships_name(0) == NULL && rs64_ships_name(0xFFFFFF) == NULL);
}

TEST(ships_and_buildings_have_room_for_all_their_pictures) {
    u32 ship_pictures;
    u32 building_pictures;
    u32 people_pictures;

    memcpy(&ship_pictures, rs64_ships_file + 4, sizeof(ship_pictures));
    memcpy(&building_pictures, rs64_buildings_file + 4, sizeof(building_pictures));
    memcpy(&people_pictures, rs64_people_file + 4, sizeof(people_pictures));
    checkf(ship_pictures > 0 && building_pictures > 0 && people_pictures > 0, "%u, %u and %u pictures", ship_pictures, building_pictures, people_pictures);
    checkf(ship_pictures + building_pictures + people_pictures <= RS64_MODEL_PICTURES, "%u pictures and room for %u",
           ship_pictures + building_pictures + people_pictures, RS64_MODEL_PICTURES);
    CHECK(RS64_MODEL_PICTURES <= 255);
}
