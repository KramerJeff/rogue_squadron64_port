#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"

#include <math.h>
#include <string.h>

#include "../src/gfx/static_model.h"
#include "../src/new_people.h"
#include "../src/new_ships.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

#define KINDS 4
#define CROWD 12
#define UNIT 0.075f

extern const u8 rs64_people_file[] __attribute__((visibility("hidden")));

static const char *const names[KINDS] = {"gt_strun", "gt_stsht", "gt_civrun", "gt_rprun"};
static struct object_entry objects[KINDS + 1];
static struct meshdef1_prelude lists[KINDS + 1];
static struct meshdef1 cards[KINDS + 1];
static struct meshdef1 copies[CROWD];
static struct meshdef0_inner nodes[CROWD];
static float shot;

u16 gGroundTroopAnimSlots[8] = {3, 5};

f32 getPoolEntryPhase(u16 idx) {
    CHECK(idx == 5);
    return shot;
}

static void load(void) {
    int i;

    rs64_people_forget(cards, sizeof(cards));
    memset(nodes, 0, sizeof(nodes));
    for (i = 0; i <= KINDS; i++) {
        strncpy(objects[i].object_name, i < KINDS ? names[i] : "xwing", 16);
        lists[i].meshdef0_count = 1;
        lists[i].meshdef1_count = 1;
        lists[i].meshdef1_offsets_mostly[0] = &cards[i];
        objects[i].offs.hdr.meshdef1_prelude_offsets[0] = &lists[i];
    }
    rs64_people_loaded(objects, KINDS + 1);
    rs64_people_set(1);
    rs64_buildings_latch();
}

static void stand(int who, int kind, float x) {
    int i;

    copies[who].sourceMesh = &cards[kind];
    nodes[who].meshdef1_pointer = &copies[who];
    for (i = 0; i < 3; i++) {
        nodes[who].mtx[i][i] = UNIT;
    }
    nodes[who].mtx[3][0] = x;
}

static int drawn(int who, u32 *words) {
    rs64_people_object(&nodes[who]);
    rs64_people_drawn(who, who + 1, 0, 0);
    return rs64_people_words(0, who, 0, words);
}

static float stride_of(u32 model) {
    return rs64_people_stride(model) * UNIT;
}

TEST(each_kind_gets_its_own_people) {
    static const char *const starts[KINDS] = {"trooper", "trooper", "civil.", "pilot."};
    u32 words[RS64_PERSON_WORDS];
    int i;

    load();
    for (i = 0; i < KINDS; i++) {
        stand(i, i, 0.0f);
        CHECK(drawn(i, words));
        checkf(strncmp(rs64_people_name(words[0]), starts[i], strlen(starts[i])) == 0, "%s is drawn as %s", names[i], rs64_people_name(words[0]));
    }
    stand(4, KINDS, 0.0f);
    CHECK(!drawn(4, words));
}

TEST(a_crowd_is_a_mix_and_nobody_changes) {
    u32 first[CROWD];
    u32 words[RS64_PERSON_WORDS];
    int i;
    int k;
    int same;

    load();
    for (i = 0; i < CROWD; i++) {
        stand(i, 2, (float)i);
        CHECK(drawn(i, words));
        first[i] = words[0];
    }
    for (i = 0; i < CROWD; i++) {
        for (k = same = 0; k < CROWD; k++) {
            same += first[k] == first[i];
        }
        checkf(same == 2, "%d of twelve civilians look like number %d", same, i);
        nodes[i].mtx[3][0] += 0.01f;
        CHECK(drawn(i, words) && words[0] == first[i]);
    }
}

TEST(the_legs_follow_the_ground) {
    u32 words[RS64_PERSON_WORDS];
    u32 start;
    int seen = 0;
    int steps = 40;
    int i;

    load();
    stand(0, 2, 5.0f);
    CHECK(drawn(0, words));
    start = words[2];
    for (i = 1; i <= steps; i++) {
        u32 before = words[2];

        nodes[0].mtx[3][0] = 5.0f + stride_of(words[0]) * (float)i / (float)steps;
        CHECK(drawn(0, words));
        CHECK(words[2] < 20);
        seen += words[2] != before;
    }
    checkf(seen >= 19 && seen <= 20, "%d poses in a stride", seen);
    checkf(words[2] == start || (words[2] + 1) % 20 == start, "pose %u after a stride from %u", words[2], start);
    i = (int)words[2];
    CHECK(drawn(0, words) && words[2] == (u32)i);
}

TEST(height_does_not_count_as_running) {
    u32 words[RS64_PERSON_WORDS];
    u32 before;

    load();
    stand(0, 3, 0.0f);
    CHECK(drawn(0, words));
    before = words[2];
    nodes[0].mtx[3][1] += 0.2f;
    CHECK(drawn(0, words) && words[2] == before);
}

TEST(the_shot_follows_the_games_own_clock) {
    u32 words[RS64_PERSON_WORDS];

    load();
    stand(0, 1, 0.0f);
    shot = 0.0f;
    CHECK(drawn(0, words) && words[2] == 20);
    shot = 0.45f;
    CHECK(drawn(0, words) && words[2] == 33);
    shot = 0.9999f;
    CHECK(drawn(0, words) && words[2] == 49);
    shot = 0.0f;
}

TEST(the_gun_flashes_while_the_game_fires) {
    u32 words[RS64_PERSON_WORDS];
    const Rs64ModelShape *shape;
    u32 i;
    int flashes = 0;

    load();
    stand(0, 1, 0.0f);
    CHECK(drawn(0, words));
    shape = rs64_model_lock(words[0]);
    for (i = 0; shape != NULL && i < shape->group_count; i++) {
        const Rs64ModelGroup *g = &shape->groups[i];

        if (g->glows) {
            checkf(g->soft && g->level - 20 >= 12 && g->level - 20 < 15, "a flash in pose %u", g->level - 20u);
            flashes++;
        }
    }
    rs64_model_unlock();
    CHECK(flashes == 3);
}

TEST(people_are_light_and_stand_on_the_ground) {
    u32 words[RS64_PERSON_WORDS];
    int kind;
    int who;

    load();
    for (kind = 1; kind < KINDS; kind++) {
        for (who = 0; who < 6; who++) {
            const Rs64ModelShape *shape;
            u32 i;
            u32 k;

            stand(who, kind, 0.0f);
            CHECK(drawn(who, words));
            shape = rs64_model_lock(words[0]);
            CHECK(shape != NULL);
            for (i = 0; shape != NULL && i < shape->group_count; i++) {
                const Rs64ModelGroup *g = &shape->groups[i];
                float low = -1e9f;
                float high = 1e9f;

                if (g->glows) {
                    continue;
                }
                CHECK(g->tinted && g->closed && g->index_count / 3 <= 620);
                for (k = 0; k < g->index_count; k++) {
                    const Rs64ModelVertex *v = &shape->vertices[shape->indices[g->first_index + k]];

                    low = fmaxf(low, v->y / 256.0f);
                    high = fminf(high, v->y / 256.0f);
                }
                checkf(low > -0.35f && low < 0.01f && high < -2.2f && high > -3.2f, "%s pose %u from %.2f to %.2f", rs64_people_name(words[0]), g->level, low, high);
            }
            rs64_model_unlock();
        }
    }
}

TEST(the_switch_brings_the_original_back) {
    u32 words[RS64_PERSON_WORDS];

    load();
    stand(0, 0, 0.0f);
    CHECK(rs64_people_lit());
    rs64_people_set(0);
    CHECK(drawn(0, words));
    rs64_buildings_latch();
    CHECK(!drawn(0, words) && !rs64_people_lit());
    rs64_people_set(1);
    rs64_buildings_latch();
    CHECK(drawn(0, words));
}

TEST(a_list_can_only_hide_the_cards) {
    u32 words[RS64_PERSON_WORDS];

    load();
    stand(0, 0, 0.0f);
    CHECK(drawn(0, words) && !(words[0] & RS64_WHOLE_HIDE));
    CHECK(rs64_people_words(0, 0, 1, words) && (words[0] & RS64_WHOLE_HIDE));
}

TEST(only_the_lists_of_a_person_are_replaced) {
    static struct meshdef0_inner other;
    u32 words[RS64_PERSON_WORDS];

    load();
    stand(0, 0, 0.0f);
    rs64_people_object(&nodes[0]);
    rs64_people_drawn(4, 4, 7, 9);
    CHECK(!rs64_people_words(0, 4, 0, words));
    CHECK(rs64_people_words(1, 7, 0, words) && rs64_people_words(1, 8, 0, words));
    rs64_people_object(&other);
    rs64_people_drawn(0, 1, 7, 8);
    CHECK(!rs64_people_words(0, 0, 0, words) && !rs64_people_words(1, 7, 0, words) && rs64_people_words(1, 8, 0, words));
    CHECK(!rs64_people_words(0, -1, 0, words) && !rs64_people_words(1, 100000, 0, words));
}

TEST(nothing_is_left_when_the_level_is_freed) {
    u32 words[RS64_PERSON_WORDS];

    load();
    stand(0, 0, 0.0f);
    CHECK(drawn(0, words));
    rs64_people_forget(cards, sizeof(cards));
    CHECK(!drawn(0, words) && !rs64_people_lit());
}

static float brightness_of(const Rs64ModelPicture *p) {
    u32 last = (u32)((p->width >> (p->levels - 1)) + 3) / 4 * (((p->height >> (p->levels - 1)) + 3) / 4) * 8;
    const u8 *block = p->data + p->size - last;
    float sum = 0.0f;
    u32 i;
    int k;

    for (i = 0; i < last; i += 8) {
        for (k = 0; k < 3; k++) {
            int c = block[i + (u32)k];

            if (block[i + 3] & 2) {
                sum += (float)(c >> 3) * 255.0f / 31.0f + (float)((c & 7) - (c & 4) * 2) * 255.0f / 62.0f;
            } else {
                sum += (float)((c >> 4) + (c & 15)) * 255.0f / 30.0f;
            }
        }
    }
    return sum / (float)(last / 8 * 3);
}

TEST(the_paint_has_the_brightness_measured_in_the_game) {
    static const struct {
        int kind;
        float level[6];
    } paint[] = {{1, {81.7f}}, {2, {40.8f, 40.3f, 32.0f, 51.4f, 38.9f, 59.2f}}, {3, {36.0f, 43.9f, 40.3f, 38.4f, 30.6f}}};
    Rs64PeopleView view = {0, 0, 0, 0.0f};
    u32 words[RS64_PERSON_WORDS];
    u32 i;

    load();
    for (i = 0; i < 3; i++) {
        stand(0, paint[i].kind, 0.0f);
        for (view.look = 0; view.look < 6 && (i != 0 || view.look < 1) && (i != 2 || view.look < 5); view.look++) {
            const Rs64ModelShape *s;
            float level;

            rs64_people_view(&view);
            CHECK(drawn(0, words));
            s = rs64_model_lock(words[0]);
            CHECK(s != NULL);
            level = s == NULL ? 0.0f : brightness_of(rs64_model_picture(s->groups[0].picture));
            rs64_model_unlock();
            checkf(fabsf(level - paint[i].level[view.look]) < 1.5f, "%s is painted at %.1f", rs64_people_name(words[0]), level);
        }
    }
}

TEST(the_viewer_picks_the_person_and_runs_the_clock) {
    Rs64PeopleView view = {0, 4, 0, 0.0f};
    u32 words[RS64_PERSON_WORDS];

    load();
    stand(0, 2, 0.0f);
    stand(1, 0, 0.0f);
    rs64_people_view(&view);
    CHECK(drawn(0, words) && strncmp(rs64_people_name(words[0]), "civil.trader", 16) == 0 && words[2] == 0);
    view.later = 0.5f;
    rs64_people_view(&view);
    CHECK(drawn(0, words) && words[2] > 5 && words[2] < 15);
    view.shoots = 1;
    rs64_people_view(&view);
    CHECK(drawn(1, words) && words[2] > 25 && words[2] < 30);
    view.hidden = 1;
    rs64_people_view(&view);
    CHECK(!drawn(0, words) && !rs64_people_lit());
}

int main(void) {
    return rs64_test_run();
}
