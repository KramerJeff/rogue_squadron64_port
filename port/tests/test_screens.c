#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/debug/debug.h"
#include "../src/mission_hooks.h"

#include "rs64_test.h"

static int shown;

void rs64_milestone(const char *name) {
    shown += strcmp(name, "screen_shown") == 0;
}

TEST(no_screen_leaves_the_game_alone) {
    check(rs64_screen_boot() == NULL, "no screen by default");
    check(rs64_screen_step(0.25f) == 0.25f, "the game's own step is kept by default");
}

TEST(unknown_screens_are_refused) {
    check(!rs64_screen_parse("nowhere"), "an unknown name is refused");
    check(!rs64_screen_parse(""), "an empty name is refused");
    check(!rs64_screen_parse(NULL), "a missing name is refused");
    check(rs64_screen_boot() == NULL, "a refused name sets nothing");
}

TEST(every_screen_is_known) {
    static const char *const names[] = {"logo", "logo_end", "legal", "title", "bridge", "hangar", "crawl", "cutscene",
                                        "results", "credits", "concert", "ending"};
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        checkf(rs64_screen_parse(names[i]) && rs64_screen_boot() != NULL, "%s is a screen", names[i]);
    }
}

TEST(a_screen_is_shown_at_a_fixed_frame) {
    int first = 0;
    int i;

    check(rs64_screen_parse("crawl"), "the crawl is a screen");
    check(rs64_screen_boot() != NULL && rs64_screen_boot()->cutscene == 0 && rs64_screen_boot()->screen == 6,
          "the crawl is menu screen 6");
    shown = 0;
    for (i = 1; i <= 2000; i++) {
        float step = rs64_screen_step(i % 2 ? 0.5f : 0.01f);
        if (shown && first == 0) {
            first = i;
        }
        if (first == 0 ? fabsf(step - 1.0f / 30.0f) > 1e-6f : !(step > 0 && step < 1e-4f)) {
            checkf(0, "frame %d has a step of %g", i, step);
            return;
        }
    }
    check(first > 1, "the milestone fires");
    check(shown == 1, "the milestone fires once");
}

TEST(the_menu_is_left_to_the_input_script) {
    int i;

    check(rs64_screen_parse("menu") && rs64_screen_boot()->screen == 2, "the menu starts at menu screen 2");
    shown = 0;
    for (i = 0; i < 2000; i++) {
        if (fabsf(rs64_screen_step(0.5f) - 1.0f / 30.0f) > 1e-6f) {
            checkf(0, "the menu is held at frame %d", i);
            return;
        }
    }
    check(shown == 0, "the menu has no fixed frame");
}

TEST(a_screen_that_returns_early_is_never_shown) {
    int i;

    check(rs64_screen_parse("crawl"), "the crawl is a screen");
    shown = 0;
    rs64_screen_step(0.5f);
    rs64_screen_end();
    for (i = 0; i < 2000; i++) {
        if (rs64_screen_step(0.25f) != 0.25f) {
            checkf(0, "the game's own step is not back at frame %d", i);
            return;
        }
    }
    check(shown == 0, "the milestone does not fire on another screen");
}
