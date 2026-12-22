#include "main/font_and_player_anim.c"

#include "rs64_test.h"

TEST(scroll_starts_from_the_revealed_text) {
    static struct TypewriterText tw;

    tw.revealTimer = 1.5f;
    tw.active = 1;
    startTypewriterScroll(&tw);
    check(tw.scrolling == 1, "the text scrolls");
    check(tw.active == 0, "the reveal has stopped");
    check(tw.revealTimer == 0.0f, "the scroll timer starts at zero");
    tw.revealTimer = 0.25f;
    startTypewriterScroll(&tw);
    check(tw.revealTimer == 0.25f, "a running scroll is not restarted");
}

TEST(idle_means_neither_scrolling_nor_revealing) {
    static struct TypewriterText tw;

    check(isTypewriterIdle(&tw) == 1, "a new text is idle");
    tw.doneReported = 1;
    check(isTypewriterIdle(&tw) == 1, "a fully revealed text is idle");
    tw.scrolling = 1;
    check(isTypewriterIdle(&tw) == 0, "a scrolling text is busy");
    tw.scrolling = 0;
    tw.active = 1;
    check(isTypewriterIdle(&tw) == 0, "a text being revealed is busy");
}
