#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"

#include "../src/gfx/bunker.h"
#include "../src/gfx/rubble.h"
#include "../src/gfx/static_model.h"
#include "../src/new_buildings.h"

#include "rs64_test.h"

#define NAMES 70
#define NIGHT 11
#define NIGHT_END 19
#define TURRET 34
#define GERRARD 35
#define KILE 43
#define BUNKER 54
#define CALAMARI 55
#define THYFERRA 60
#define TANK 63
#define PALACE 64
#define SEARCHLIGHT 65
#define RUBBLE 66
#define TURRET_PARTS 3
#define PLAIN_PICTURE 1
#define VAPORATOR 9
#define DIM 160
#define FACE_WORDS 24

static const char *const names[NAMES] = {"b_me1_hi", "b_me3_hi", "b_me4_hi", "b_me5_hi", "b_me6_hi", "b_me7_hi",
                                         "b_me8_hi", "b_mec_hi", "b_med_hi", "b_vap_hi", "b_vap_lo", "b_cr2_hi",
                                         "b_cr4_hi", "b_cr5_hi", "b_cr6_hi", "b_cr7_hi", "b_cr8_hi", "b_20sb_hi", "b_tec_hi",
                                         "b_tb1_hi", "b_tb2_hi", "b_tb3_hi", "b_tb4_hi", "b_tb5_hi", "b_tb6_hi",
                                         "b_tb7_hi", "b_tb8_hi", "b_trp_hi", "b_tsp_hi", "b_tc1_hi", "b_tc2_hi",
                                         "i_tc1_hi", "i_tc2_hi", "b_twp_hi", "b_ttu_hi",
                                         "b_km1_hi", "b_km2_hi", "b_km3_hi", "b_km4_hi", "b_km5new_hi", "b_km6_hi",
                                         "b_km7_hi", "b_km9_hi",
                                         "b_gs1_hi", "b_gs2_hi", "b_gs4_hi", "b_gs5_hi", "b_gs6_hi", "b_gs8_hi", "b_gs9_hi",
                                         "b_ful_hi", "i_bar_hi", "b_con_hi", "b_stor_hi", "i_bun_hi",
                                         "b_cal_01", "b_cal_02", "b_cal_03", "b_cal_04", "b_cal_05",
                                         "i_bacta_cvl1", "i_bacta_cvl2", "i_bacta_cvl3", "r_bacta_hi", "b_jab_hi", "i_ltsrc_hi",
                                         "bld_a_dst", "bld_b_dst", "bld_c_dst", "fueltnk_dst"};

static struct object_entry objects[NAMES + 1];
static struct meshdef1_prelude preludes[NAMES + 1];
static struct meshdef1 meshes[NAMES + 1];
static struct meshdef1 moving[TURRET_PARTS - 1];
static uintptr_t turret_list[8];
static u32 faces[2][FACE_WORDS];
static struct facegroup group;
static struct vertex tall[2];
static struct vertex bunker[2];

static void load_turret(void) {
    struct meshdef1_prelude *list = (struct meshdef1_prelude *)turret_list;
    struct meshdef1 **mesh = list->meshdef1_offsets_mostly;

    list->meshdef0_count = 4;
    list->meshdef1_count = TURRET_PARTS;
    mesh[0] = &meshes[TURRET];
    mesh[2] = &moving[0];
    mesh[5] = &moving[1];
    objects[TURRET].offs.hdr.meshdef1_prelude_offsets[0] = list;
}

static void bunker_size(float x, float y, float z) {
    bunker[0] = (struct vertex){.x = (s16)(-2074 * x), .y = 0, .z = (s16)(-1382 * z)};
    bunker[1] = (struct vertex){.x = (s16)(2074 * x), .y = (s16)(-1152 * y), .z = (s16)(1382 * z)};
}

static void load(void) {
    int i;

    tall[1].y = tall[1].y != 0 ? tall[1].y : -717;
    if (bunker[1].y == 0) {
        bunker_size(1.0f, 1.0f, 1.0f);
    }
    rs64_buildings_forget(meshes, sizeof(meshes));
    rs64_buildings_forget(moving, sizeof(moving));
    memset(objects, 0, sizeof(objects));
    for (i = 0; i <= NAMES; i++) {
        strcpy(objects[i].object_name, i < NAMES ? names[i] : "b_oth_hi");
        preludes[i].meshdef0_count = 1;
        preludes[i].meshdef1_offsets_mostly[0] = &meshes[i];
        objects[i].offs.hdr.meshdef1_prelude_offsets[0] = &preludes[i];
        meshes[i].facegroup_pointer = &group;
        meshes[i].vertex_pointers[0] = tall;
        meshes[i].vertex_counts[0] = i == 0 ? 2 : 0;
    }
    meshes[BUNKER].vertex_pointers[0] = bunker;
    meshes[BUNKER].vertex_counts[0] = 2;
    for (i = 0; i < 2; i++) {
        faces[i][0] = 8;
        faces[i][1] = (u32)FACE_WORDS << 24 | (3 * 4) << 16 | (5 * 4) << 10 | (9 * 4) << 4 | 11;
        faces[i][5] = i == 0 ? 0xFF102030 : 0xFF400810;
    }
    group.face_offset = (struct face *)faces;
    group.face_count = 2;
    load_turret();
    rs64_buildings_loaded(objects, NAMES + 1);
}

static void turn(int on) {
    rs64_buildings_set(on);
    rs64_buildings_latch();
}

TEST(every_building_has_a_model) {
    u32 words[RS64_BUILDING_WORDS];
    int i;

    load();
    turn(1);
    for (i = 0; i < NAMES; i++) {
        const Rs64ModelShape *s;
        u32 seen = 0;
        u32 g;

        checkf(rs64_building_words(&meshes[i], 0, words), "%s has no model", names[i]);
        s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
        checkf(s != NULL, "%s is not a model", names[i]);
        if (s == NULL) {
            continue;
        }
        for (g = 0; g < s->group_count; g++) {
            seen |= 1u << s->groups[g].level;
            checkf(i == BUNKER || i == TANK || i == SEARCHLIGHT || s->groups[g].glows == (i >= NIGHT && i < NIGHT_END), "%s group %u glows %d", names[i], (unsigned)g, s->groups[g].glows);
            checkf(((i == BUNKER || i == TANK || i == SEARCHLIGHT) && s->groups[g].glows) || s->groups[g].painted == (i >= NIGHT_END && i < RUBBLE), "%s group %u painted %d", names[i], (unsigned)g, s->groups[g].painted);
            checkf(s->groups[g].tinted == (i >= RUBBLE), "%s group %u tinted %d", names[i], (unsigned)g, s->groups[g].tinted);
            checkf(rs64_model_picture(s->groups[g].picture) != NULL, "%s group %u has no picture", names[i], (unsigned)g);
        }
        checkf(seen == (i >= NIGHT && i < NIGHT_END ? 7u : 1u), "%s has levels %x", names[i], (unsigned)seen);
        for (g = 0; g < s->vertex_count; g++) {
            const Rs64ModelVertex *v = &s->vertices[g];
            float length = v->nx * v->nx + v->ny * v->ny + v->nz * v->nz;
            if (length < 0.95f || length > 1.05f || (i < NIGHT_END && v->y > 200.0f) || (v->a != 255 && i != SEARCHLIGHT)) {
                checkf(0, "%s corner %u: normal %f, height %f", names[i], (unsigned)g, length, v->y);
                break;
            }
        }
        rs64_model_unlock();
    }
    CHECK(!rs64_building_words(&meshes[NAMES], 0, words));
}

TEST(night_strips_stay_dim) {
    u32 words[RS64_BUILDING_WORDS];
    int i;

    load();
    turn(1);
    for (i = NIGHT; i < NIGHT_END; i++) {
        const Rs64ModelShape *s;
        int most = 0;
        u32 g;
        u32 k;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
        for (g = 0; s != NULL && g < s->group_count; g++) {
            for (k = 0; s->groups[g].picture == PLAIN_PICTURE && k < s->groups[g].index_count; k++) {
                const Rs64ModelVertex *v = &s->vertices[s->indices[s->groups[g].first_index + k]];
                most = v->r > most ? v->r : most;
                most = v->g > most ? v->g : most;
                most = v->b > most ? v->b : most;
            }
        }
        rs64_model_unlock();
        checkf(most > 0 && most < DIM, "%s has a strip as bright as %d", names[i], most);
    }
}

static float height(u32 model) {
    const Rs64ModelShape *s = rs64_model_lock(model);
    float most = 0.0f;
    u32 i;

    for (i = 0; s != NULL && i < s->vertex_count; i++) {
        most = -s->vertices[i].y > most ? -s->vertices[i].y : most;
    }
    rs64_model_unlock();
    return most;
}

TEST(a_level_with_a_bigger_house_gets_a_bigger_model) {
    u32 usual[RS64_BUILDING_WORDS];
    u32 big[RS64_BUILDING_WORDS];
    u32 again[RS64_BUILDING_WORDS];

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[0], 0, usual));
    tall[1].y = -896;
    load();
    CHECK(rs64_building_words(&meshes[0], 0, big) && big[0] != usual[0]);
    checkf(fabsf(height(big[0]) / height(usual[0]) - 1.25f) < 0.01f, "%f and %f", height(big[0]), height(usual[0]));
    tall[1].y = -717;
    load();
    CHECK(rs64_building_words(&meshes[0], 0, again) && again[0] == usual[0]);
}

typedef struct {
    float low[3], high[3];
} Box;

static Box box_of(u32 model) {
    const Rs64ModelShape *s = rs64_model_lock(model);
    Box b = {{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    u32 i;
    int k;

    for (i = 0; s != NULL && i < s->vertex_count; i++) {
        const float *place = &s->vertices[i].x;
        for (k = 0; k < 3; k++) {
            b.low[k] = fminf(b.low[k], place[k] / 256.0f);
            b.high[k] = fmaxf(b.high[k], place[k] / 256.0f);
        }
    }
    rs64_model_unlock();
    return b;
}

TEST(the_turret_has_a_model_for_each_moving_part) {
    u32 base[RS64_BUILDING_WORDS];
    u32 dome[RS64_BUILDING_WORDS];
    u32 gun[RS64_BUILDING_WORDS];
    Box b;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[TURRET], 0, base) && rs64_building_words(&moving[0], 0, dome) &&
          rs64_building_words(&moving[1], 0, gun));
    CHECK(base[0] != dome[0] && dome[0] != gun[0] && gun[0] != base[0]);
    b = box_of(base[0]);
    checkf(b.high[1] > -0.1f && b.low[1] > -21.6f, "base from %f to %f", b.low[1], b.high[1]);
    b = box_of(dome[0]);
    checkf(b.high[1] < -20.9f && b.low[1] < -26.5f && b.low[2] > -8.0f, "dome from %f to %f", b.low[1], b.high[1]);
    b = box_of(gun[0]);
    checkf(b.high[2] < -4.7f && b.low[2] < -9.0f && b.high[1] < -20.9f && b.low[1] > -25.1f, "gun from %f to %f", b.low[2], b.high[2]);
    rs64_buildings_forget(moving, sizeof(moving));
    CHECK(!rs64_building_words(&moving[1], 0, gun) && rs64_building_words(&meshes[TURRET], 0, base));
}

TEST(mos_eisley_buildings_stand_on_the_footprints_of_the_originals) {
    static const float sizes[VAPORATOR + 1][3] = {{4.31f, 2.8f, 4.17f}, {5.6f, 4.4f, 3.38f}, {6.0f, 4.6f, 6.79f}, {3.78f, 13.49f, 3.78f},
                                                  {2.55f, 4.25f, 2.78f}, {9.0f, 3.8f, 8.3f}, {8.8f, 2.2f, 14.4f}, {10.12f, 3.43f, 15.05f},
                                                  {13.77f, 4.6f, 15.61f}, {1.09f, 3.91f, 0.71f}};
    u32 words[RS64_BUILDING_WORDS];
    int i;
    int k;

    load();
    turn(1);
    for (i = 0; i <= VAPORATOR; i++) {
        Box b;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        b = box_of(words[0] & ~RS64_RUBBLE_BITS);
        for (k = 0; k < 3; k++) {
            float size = b.high[k] - b.low[k];
            float wanted = sizes[i][k];
            checkf(size > wanted - 0.05f && size < wanted + 1.95f, "%s is %f across axis %d, the original %f", names[i], size, k, wanted);
        }
    }
}

TEST(rubble_says_which_wreck_it_is_and_hands_over_the_field) {
    const float flat[3] = {1.0f, 0.2f, 1.0f};
    u32 words[RS64_BUILDING_WORDS];
    float fit[3];
    u32 i;

    load();
    turn(1);
    for (i = RUBBLE; i < NAMES; i++) {
        CHECK(rs64_building_words(&meshes[i], 0, words));
        checkf((words[0] & RS64_RUBBLE_BITS) >> RS64_RUBBLE_SHIFT == i - RUBBLE + 1, "%s sends %x", names[i], (unsigned)words[0]);
    }
    CHECK(rs64_building_words(&meshes[0], 0, words));
    check((words[0] & RS64_RUBBLE_BITS) == 0, "a house is no wreck");
    i = rs64_rubble_fit(3, flat, fit);
    check(i != 0 && strcmp(rs64_buildings_name(i), "bld_c_dst") == 0, "a flat wreck is cropped from the field");
    {
        const Rs64ModelShape *s = rs64_model_lock(i);
        CHECK(s != NULL && s->groups[0].picture != s->groups[1].picture);
        check(rs64_model_picture(s->groups[0].picture)->width == 1024 && rs64_model_picture(s->groups[1].picture)->width == 1024, "both pictures exist");
        rs64_model_unlock();
    }
}

TEST(rubble_covers_the_ground_of_the_originals_with_few_triangles) {
    static const float sizes[NAMES - RUBBLE][3] = {{11.79f, 4.0f, 8.0f}, {4.0f, 2.81f, 4.0f}, {12.0f, 2.84f, 6.0f}, {6.91f, 2.0f, 6.91f}};
    u32 words[RS64_BUILDING_WORDS];
    int i;
    int k;

    load();
    turn(1);
    for (i = RUBBLE; i < NAMES; i++) {
        const Rs64ModelShape *s;
        Box b;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
        CHECK(s != NULL && s->group_count == 1 && s->index_count / 3 < 900);
        rs64_model_unlock();
        b = box_of(words[0] & ~RS64_RUBBLE_BITS);
        for (k = 0; k < 3; k++) {
            float share = (k == 1 ? -b.low[k] : b.high[k] - b.low[k]) / sizes[i - RUBBLE][k];
            checkf(share > 0.88f && share < 1.15f, "%s is %f of the original across axis %d", names[i], share, k);
        }
    }
}

TEST(each_mos_eisley_building_has_one_picture_of_its_own) {
    u32 words[RS64_BUILDING_WORDS];
    u32 seen[VAPORATOR + 1];
    u32 triangles = 0;
    int i;
    int k;

    load();
    turn(1);
    for (i = 0; i <= VAPORATOR; i++) {
        const Rs64ModelShape *s;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
        CHECK(s != NULL && s->group_count == 1);
        seen[i] = s != NULL ? s->groups[0].picture : 0;
        triangles += s != NULL ? s->groups[0].index_count / 3 : 0;
        rs64_model_unlock();
        for (k = 0; k < i; k++) {
            checkf(seen[i] != seen[k], "%s shares a picture with %s", names[i], names[k]);
        }
    }
    checkf(triangles < 10000, "%u triangles", (unsigned)triangles);
}

TEST(gerrard_buildings_fill_the_space_of_the_originals) {
    static const float sizes[KILE - GERRARD][3] = {{6.64f, 5.43f, 15.0f}, {12.26f, 5.09f, 5.76f}, {6.64f, 7.77f, 19.8f},
                                                    {12.94f, 18.01f, 21.2f}, {6.37f, 19.66f, 6.13f}, {5.96f, 22.84f, 6.74f},
                                                    {14.92f, 21.72f, 5.14f}, {16.0f, 13.98f, 26.0f}};
    u32 words[RS64_BUILDING_WORDS];
    int i;
    int k;

    load();
    turn(1);
    for (i = GERRARD; i < KILE; i++) {
        Box b;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        b = box_of(words[0] & ~RS64_RUBBLE_BITS);
        for (k = 0; k < 3; k++) {
            float size = b.high[k] - b.low[k];
            float wanted = sizes[i - GERRARD][k];
            checkf(size > wanted - 0.1f && size < wanted + 0.8f, "%s is %f across axis %d, the original %f", names[i], size, k, wanted);
        }
        checkf(b.high[1] < 0.1f, "%s goes down to %f", names[i], b.high[1]);
    }
}

TEST(kile_buildings_fill_the_space_of_the_originals) {
    static const float sizes[CALAMARI - KILE][3] = {{29.53f, 13.05f, 23.93f}, {30.57f, 4.52f, 31.62f}, {10.0f, 10.0f, 10.0f},
                                                 {13.3f, 15.42f, 13.3f}, {25.28f, 2.0f, 4.77f}, {6.0f, 2.4f, 6.0f},
                                                 {6.62f, 27.46f, 8.64f}, {12.2f, 5.4f, 14.5f}, {7.6f, 6.0f, 19.8f},
                                                 {6.0f, 2.0f, 4.3f}, {9.99f, 11.98f, 4.58f}, {16.2f, 4.5f, 10.8f}};
    u32 words[RS64_BUILDING_WORDS];
    int i;
    int k;

    load();
    turn(1);
    for (i = KILE; i < CALAMARI; i++) {
        Box b;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        b = box_of(words[0] & ~RS64_RUBBLE_BITS);
        for (k = 0; k < 3; k++) {
            float size = b.high[k] - b.low[k];
            float wanted = sizes[i - KILE][k];
            checkf(fabsf(size - wanted) < 0.5f, "%s is %f across axis %d, the original %f", names[i], size, k, wanted);
        }
    }
}

TEST(calamari_buildings_fill_the_space_of_the_originals) {
    static const float sizes[THYFERRA - CALAMARI][3] = {{21.01f, 3.75f, 8.66f}, {6.25f, 18.6f, 6.25f}, {14.01f, 3.75f, 12.99f},
                                                     {14.64f, 11.4f, 8.66f}, {7.23f, 16.6f, 7.61f}};
    u32 words[RS64_BUILDING_WORDS];
    int i;
    int k;

    load();
    turn(1);
    for (i = CALAMARI; i < THYFERRA; i++) {
        Box b;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        b = box_of(words[0] & ~RS64_RUBBLE_BITS);
        for (k = 0; k < 3; k++) {
            float size = b.high[k] - b.low[k];
            float wanted = sizes[i - CALAMARI][k];
            checkf(fabsf(size - wanted) < 0.75f, "%s is %f across axis %d, the original %f", names[i], size, k, wanted);
        }
    }
}

static float brightest(const Rs64ModelShape *s, float low, float high) {
    int most = 0;
    u32 i;

    for (i = 0; i < s->vertex_count; i++) {
        const Rs64ModelVertex *v = &s->vertices[i];
        float up = -v->y / 256.0f;
        most = up >= low && up <= high && v->g > most ? v->g : most;
    }
    return most;
}

TEST(the_foot_of_the_shell_dome_is_darker) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[CALAMARI + 2], 0, words));
    s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
    CHECK(s != NULL);
    if (s != NULL) {
        float foot = brightest(s, -0.1f, 0.1f);
        float top = brightest(s, 3.5f, 4.0f);
        checkf(foot > 0.0f && foot < top * 0.85f, "the foot is %f, the top %f", foot, top);
    }
    rs64_model_unlock();
}

TEST(the_space_under_the_spire_roof_is_dark) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[CALAMARI + 1], 0, words));
    s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
    CHECK(s != NULL);
    if (s != NULL) {
        float fins = brightest(s, 11.85f, 11.95f);
        checkf(fins > 20.0f && fins < 110.0f, "the fins are %f", fins);
    }
    rs64_model_unlock();
}

TEST(the_porthole_tower_has_a_dark_side) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;
    float sum[2] = {0.0f, 0.0f};
    int count[2] = {0, 0};
    u32 i;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[CALAMARI + 4], 0, words));
    s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
    for (i = 0; s != NULL && i < s->vertex_count; i++) {
        const Rs64ModelVertex *v = &s->vertices[i];
        if (v->nx < -0.95f || (v->nx > 0.75f && v->nx < 0.85f)) {
            sum[v->nx > 0.0f] += v->g;
            count[v->nx > 0.0f]++;
        }
    }
    rs64_model_unlock();
    CHECK(count[0] > 0 && count[1] > 0);
    checkf(sum[0] / count[0] < 0.55f * sum[1] / count[1], "dark %f, light %f", sum[0] / count[0], sum[1] / count[1]);
}

TEST(thyferra_buildings_fill_the_space_of_the_originals) {
    static const float sizes[PALACE - THYFERRA][3] = {{7.7f, 4.73f, 6.67f}, {12.84f, 10.4f, 12.84f}, {9.2f, 4.8f, 13.2f}, {6.09f, 4.13f, 6.24f}};
    u32 words[RS64_BUILDING_WORDS];
    int i;
    int k;

    load();
    turn(1);
    for (i = THYFERRA; i < PALACE; i++) {
        Box b;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        b = box_of(words[0] & ~RS64_RUBBLE_BITS);
        for (k = 0; k < 3; k++) {
            float size = b.high[k] - b.low[k];
            float wanted = sizes[i - THYFERRA][k];
            checkf(fabsf(size - wanted) < 1.5f, "%s is %f across axis %d, the original %f", names[i], size, k, wanted);
        }
    }
}

TEST(the_palace_fills_the_space_of_the_original) {
    static const float low[3] = {-12.5f, -11.3f, -6.1f};
    static const float high[3] = {6.1f, 0.0f, 7.0f};
    u32 words[RS64_BUILDING_WORDS];
    Box b;
    int k;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[PALACE], 0, words));
    b = box_of(words[0] & ~RS64_RUBBLE_BITS);
    for (k = 0; k < 3; k++) {
        checkf(fabsf(b.low[k] - low[k]) < 0.5f && fabsf(b.high[k] - high[k]) < 0.5f, "axis %d goes from %f to %f, the original from %f to %f",
               k, b.low[k], b.high[k], low[k], high[k]);
    }
}

TEST(the_palace_is_lighter_where_the_level_leaves_it_dark) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;
    float sum[2] = {0.0f, 0.0f};
    int count[2] = {0, 0};
    u32 i;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[PALACE], 0, words));
    s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
    for (i = 0; s != NULL && i < s->vertex_count; i++) {
        const Rs64ModelVertex *v = &s->vertices[i];
        checkf(v->b < v->r, "corner %u is not warm: %d %d %d", (unsigned)i, v->r, v->g, v->b);
        float way = 0.81f * v->nx - 0.58f * v->nz;
        if (fabsf(way) > 0.95f) {
            sum[way > 0.0f] += v->g;
            count[way > 0.0f]++;
        }
    }
    rs64_model_unlock();
    CHECK(count[0] > 0 && count[1] > 0);
    checkf(sum[1] / count[1] > 245.0f && sum[0] / count[0] < 0.75f * sum[1] / count[1], "one side %f, the other %f", sum[0] / count[0],
           sum[1] / count[1]);
}

TEST(only_the_bacta_windows_glow_on_thyferra) {
    u32 words[RS64_BUILDING_WORDS];
    int i;

    load();
    turn(1);
    for (i = THYFERRA; i < PALACE; i++) {
        const Rs64ModelShape *s;
        u32 glowing = 0;
        u32 g;

        CHECK(rs64_building_words(&meshes[i], 0, words));
        s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
        for (g = 0; s != NULL && g < s->group_count; g++) {
            glowing += s->groups[g].glows ? s->groups[g].index_count / 3 : 0;
        }
        rs64_model_unlock();
        checkf(glowing == (i == TANK ? 8u : 0u), "%s has %u glowing triangles", names[i], (unsigned)glowing);
    }
}

TEST(the_stone_hall_has_a_dark_side) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;
    float sum[2] = {0.0f, 0.0f};
    int count[2] = {0, 0};
    u32 i;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[THYFERRA + 1], 0, words));
    s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
    for (i = 0; s != NULL && i < s->vertex_count; i++) {
        const Rs64ModelVertex *v = &s->vertices[i];
        if (fabsf(v->nx) > 0.95f) {
            sum[v->nx > 0.0f] += v->g;
            count[v->nx > 0.0f]++;
        }
    }
    rs64_model_unlock();
    CHECK(count[0] > 0 && count[1] > 0);
    checkf(sum[1] / count[1] < 0.42f * sum[0] / count[0], "dark %f, light %f", sum[1] / count[1], sum[0] / count[0]);
}

TEST(the_bunker_light_strips_glow) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;
    u32 lamps = 0;
    u32 g;
    u32 k;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[BUNKER], 0, words));
    s = rs64_model_lock(words[0] & ~RS64_RUBBLE_BITS);
    for (g = 0; s != NULL && g < s->group_count; g++) {
        for (k = 0; s->groups[g].glows && k < s->groups[g].index_count; k++) {
            const Rs64ModelVertex *v = &s->vertices[s->indices[s->groups[g].first_index + k]];
            checkf(v->r > 240 && v->g > 200 && v->b > 170 && v->r > v->b, "a strip is %d %d %d", v->r, v->g, v->b);
        }
        lamps += s->groups[g].glows ? s->groups[g].index_count / 3 : 0;
    }
    rs64_model_unlock();
    checkf(lamps == 160, "%u glowing triangles", (unsigned)lamps);
}

static void bunker_is(float x, float y, float z, float wide, float deep) {
    const float even[3] = {0.05f, 0.05f, 0.05f};
    u32 words[RS64_BUILDING_WORDS];
    float fit[3];
    u32 model;
    Box b;
    int k;

    bunker_size(x, y, z);
    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[BUNKER], 0, words));
    model = rs64_bunker_fit((words[0] & RS64_RUBBLE_BITS) >> RS64_RUBBLE_SHIFT, even, fit);
    CHECK(model != 0);
    check(strcmp(rs64_buildings_name(model), "i_bun_hi") == 0, "it is still the bunker");
    b = box_of(model);
    checkf(fabsf((b.high[0] - b.low[0]) / 4.5f - wide) < 0.1f && fabsf((b.high[2] - b.low[2]) / 4.5f - deep) < 0.1f, "%f by %f, not %f by %f",
           (b.high[0] - b.low[0]) / 4.5f, (b.high[2] - b.low[2]) / 4.5f, wide, deep);
    for (k = 0; k < 3; k++) {
        float wanted = k == 0 ? 16.2f * x : k == 1 ? 4.5f * y : 10.8f * z;
        float got = (k == 1 ? -b.low[1] : b.high[k] - b.low[k]) * fit[k];
        checkf(fabsf(got / wanted - 1.0f) < 0.05f, "axis %d is %f, the original %f", k, got, wanted);
    }
}

TEST(each_stretched_bunker_has_a_model_of_its_shape) {
    bunker_is(1.25f, 1.0f, 3.75f, 4.5f, 9.0f);
    bunker_is(1.25f, 0.75f, 1.25f, 6.0f, 4.0f);
    bunker_is(0.5f, 1.0f, 0.7f, 1.8f, 1.68f);
    bunker_is(0.5f, 0.5f, 0.5f, 3.6f, 2.4f);
    bunker_is(1.0f, 1.0f, 1.0f, 3.6f, 2.4f);
}

TEST(the_searchlight_has_a_lit_lamp_and_a_beam_that_fades) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;
    u32 lamps = 0;
    u32 beams = 0;
    u8 least = 255;
    u8 most = 0;
    u32 g;
    u32 k;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[SEARCHLIGHT], 0, words));
    s = rs64_model_lock(words[0]);
    for (g = 0; s != NULL && g < s->group_count; g++) {
        lamps += s->groups[g].glows && !s->groups[g].soft;
        beams += s->groups[g].soft && s->groups[g].late;
        for (k = 0; k < s->groups[g].index_count; k++) {
            u8 a = s->vertices[s->indices[s->groups[g].first_index + k]].a;

            checkf(s->groups[g].soft || a == 255, "the mast is solid, not %d", a);
            least = s->groups[g].soft && a < least ? a : least;
            most = s->groups[g].soft && a > most ? a : most;
        }
    }
    rs64_model_unlock();
    check(lamps == 1 && beams == 1, "a lamp and a beam");
    checkf(least < 12 && most > 60 && most < 200, "the beam goes from %d to %d", most, least);
}

static float facing(const Rs64ModelShape *s, const u32 *corner, const float *from) {
    const float *a = &s->vertices[corner[0]].x;
    const float *b = &s->vertices[corner[1]].x;
    const float *c = &s->vertices[corner[2]].x;
    const float *normal = &s->vertices[corner[0]].nx;
    float out = 0.0f;
    int i;

    for (i = 0; i < 3; i++) {
        int m = (i + 1) % 3;
        int n = (i + 2) % 3;

        out += ((b[m] - a[m]) * (c[n] - a[n]) - (b[n] - a[n]) * (c[m] - a[m])) * (from != NULL ? a[i] - from[i] : normal[i]);
    }
    return out;
}

TEST(the_beam_shows_from_every_side) {
    u32 words[RS64_BUILDING_WORDS];
    const Rs64ModelShape *s;
    float middle[3] = {0};
    float mast = 0.0f;
    u32 right = 0;
    u32 faces = 0;
    u32 pass;
    u32 g;
    u32 k;
    int i;

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[SEARCHLIGHT], 0, words));
    s = rs64_model_lock(words[0]);
    for (pass = 0; pass < 2; pass++) {
        for (g = 0; s != NULL && g < s->group_count; g++) {
            const Rs64ModelGroup *group = &s->groups[g];

            for (k = 0; k < group->index_count; k += 3) {
                u32 corner[3];

                for (i = 0; i < 3; i++) {
                    corner[i] = s->indices[group->first_index + k + (u32)i];
                }
                if (pass == 0 && !group->glows) {
                    mast += facing(s, corner, NULL);
                } else if (pass == 0 && group->soft) {
                    for (i = 0; i < 9; i++) {
                        middle[i % 3] += (&s->vertices[corner[i / 3]].x)[i % 3] / group->index_count;
                    }
                } else if (pass == 1 && group->soft) {
                    right += facing(s, corner, middle) * mast > 0.0f;
                    faces++;
                }
            }
        }
    }
    rs64_model_unlock();
    checkf(faces == 8 && right == faces, "%u of %u faces point outwards", (unsigned)right, (unsigned)faces);
}

TEST(the_far_card_is_the_same_model) {
    u32 near_words[RS64_BUILDING_WORDS];
    u32 far_words[RS64_BUILDING_WORDS];

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[9], 0, near_words) && rs64_building_words(&meshes[10], 0, far_words));
    CHECK(near_words[0] == far_words[0]);
}

TEST(a_copy_finds_the_model_of_its_source) {
    struct meshdef1 copy;
    u32 words[RS64_BUILDING_WORDS];

    memset(&copy, 0, sizeof(copy));
    load();
    turn(1);
    CHECK(!rs64_building_words(&copy, 0, words) && !rs64_building_words(NULL, 0, words));
    copy.sourceMesh = &meshes[2];
    CHECK(rs64_building_words(&copy, 0, words));
    CHECK(rs64_building_words(&copy, 1, words) && (words[0] & RS64_WHOLE_HIDE));
}

TEST(the_tint_is_the_brightest_the_level_left) {
    u32 words[RS64_BUILDING_WORDS];

    load();
    turn(1);
    CHECK(rs64_building_words(&meshes[0], 0, words));
    checkf(words[1] == 0xFF402030, "tint %08x", (unsigned)words[1]);
}

TEST(off_gives_nothing_and_waits_for_the_next_frame) {
    u32 words[RS64_BUILDING_WORDS];

    load();
    turn(0);
    CHECK(!rs64_building_words(&meshes[0], 0, words) && !rs64_new_models_lit());
    rs64_buildings_set(1);
    CHECK(!rs64_building_words(&meshes[0], 0, words));
    rs64_buildings_latch();
    CHECK(rs64_building_words(&meshes[0], 0, words));
}

TEST(a_freed_level_takes_its_buildings) {
    u32 words[RS64_BUILDING_WORDS];

    load();
    turn(1);
    CHECK(rs64_new_models_lit());
    rs64_buildings_forget(&meshes[3], sizeof(meshes[3]));
    CHECK(!rs64_building_words(&meshes[3], 0, words) && rs64_building_words(&meshes[4], 0, words));
    rs64_buildings_forget(meshes, sizeof(meshes));
    rs64_buildings_forget(moving, sizeof(moving));
    CHECK(!rs64_building_words(&meshes[4], 0, words) && !rs64_new_models_lit());
}
