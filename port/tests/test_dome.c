#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/gfx/dome.h"
#include "rs64_native.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static int one, two;

static const Rs64Dome *shown(const void *mesh, int hide) {
    u32 words[2] = {0, 0};

    return rs64_dome_words(mesh, hide, words) ? rs64_dome_view(words[0]) : NULL;
}

static void start(void) {
    int i;

    for (i = 0; i < 3; i++) {
        rs64_domes_set(1);
        rs64_domes_latch();
    }
}

TEST(a_dome_travels_from_the_game_to_the_picture) {
    static const short way[3] = {120, -160, 0};
    const Rs64Dome *d;

    start();
    rs64_dome_show(&one, 3.0f, 0.75f);
    rs64_dome_hit(way, 0.5f, 1);
    d = shown(&one, 0);
    check(d != NULL && d->clock == 3.0f && d->up == 0.75f, "clock and height");
    if (d != NULL) {
        check(d->hits == 1 && fabsf(d->hit[0].way[0] - 0.6f) < 1e-5f && fabsf(d->hit[0].way[1] - 0.8f) < 1e-5f && d->hit[0].way[2] == 0.0f, "way, with up as up");
        check(d->hit[0].age == 0.5f && d->hit[0].green, "age and colour");
    }
}

TEST(a_viewer_can_run_the_clock_on_and_hide_the_domes) {
    const Rs64Dome *d;

    start();
    rs64_domes_view(1, 2.5f);
    rs64_dome_show(&one, 3.0f, 1.0f);
    d = shown(&one, 0);
    check(d != NULL && d->clock == 5.5f, "the clock runs on");
    rs64_domes_view(0, 0.0f);
    check(shown(&one, 0) == NULL, "the game's own dome is drawn");
    rs64_domes_view(1, 0.0f);
    check(shown(&one, 0) != NULL, "and the new one comes back");
}

TEST(two_domes_stay_apart) {
    const Rs64Dome *a;
    const Rs64Dome *b;

    start();
    rs64_dome_show(&one, 1.0f, 1.0f);
    rs64_dome_show(&two, 2.0f, 1.0f);
    a = shown(&one, 0);
    b = shown(&two, 0);
    check(a != NULL && b != NULL && a->clock == 1.0f && b->clock == 2.0f, "each has its own clock");
}

TEST(the_newest_showing_wins) {
    const Rs64Dome *d;

    start();
    rs64_dome_show(&one, 1.0f, 1.0f);
    rs64_dome_show(&one, 4.0f, 1.0f);
    d = shown(&one, 0);
    check(d != NULL && d->clock == 4.0f, "the second showing");
}

TEST(no_new_dome_in_the_n64_look) {
    start();
    rs64_domes_set(0);
    check(shown(&one, 0) == NULL, "no mesh yet");
    rs64_domes_latch();
    rs64_dome_show(&one, 1.0f, 1.0f);
    check(shown(&one, 0) == NULL, "the N64 dome is drawn");
}

TEST(an_old_dome_is_forgotten) {
    start();
    rs64_dome_show(&one, 1.0f, 1.0f);
    rs64_domes_latch();
    check(shown(&one, 0) != NULL, "still there for the next picture");
    rs64_domes_latch();
    check(shown(&one, 0) == NULL, "gone after that");
    check(shown(NULL, 0) == NULL, "no mesh, no dome");
}

TEST(a_hidden_dome_says_so) {
    u32 words[2] = {0, 0};

    start();
    rs64_dome_show(&one, 1.0f, 1.0f);
    check(rs64_dome_words(&one, 1, words) && (words[0] & RS64_WHOLE_HIDE), "hidden");
    check(rs64_dome_words(&one, 0, words) && !(words[0] & RS64_WHOLE_HIDE), "seen");
}

TEST(only_four_hits_are_kept_and_heights_stay_in_range) {
    static const short way[3] = {0, -256, 0};
    const Rs64Dome *d;
    int i;

    start();
    rs64_dome_show(&one, 1.0f, 7.0f);
    for (i = 0; i < 9; i++) {
        rs64_dome_hit(way, 0.1f, 0);
    }
    d = shown(&one, 0);
    check(d != NULL && d->hits == RS64_DOME_HITS && d->up == 1.0f, "four hits, up at most 1");
}

TEST(a_word_that_is_not_a_dome_has_no_view) {
    check(rs64_dome_view(5) == NULL && rs64_dome_view(RS64_DOME_FLAG | 999) == NULL, "no view");
}

int main(void) {
    return rs64_test_run();
}
