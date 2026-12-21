#include <stdio.h>
#include <string.h>

#include "../src/exit_at.h"

#include "rs64_test.h"

TEST(test_plain) {
    struct Rs64ExitAt e;
    check(rs64_exit_at_parse(&e, "title_screen"), "plain parses");
    check(e.seconds == 0.0, "plain has no delay");
    check(!rs64_exit_at_hit(&e, "main_loop"), "other milestone ignored");
    check(!rs64_exit_at_hit(&e, "title"), "prefix ignored");
    check(!rs64_exit_at_hit(&e, "title_screen_x"), "longer name ignored");
    check(rs64_exit_at_hit(&e, "title_screen"), "plain hits first time");
}

TEST(test_seconds) {
    struct Rs64ExitAt e;
    check(rs64_exit_at_parse(&e, "title_screen+10"), "seconds parse");
    check(e.seconds == 10.0, "seconds value");
    check(rs64_exit_at_hit(&e, "title_screen"), "seconds hit");
    check(!rs64_exit_at_parse(&e, "title_screen+"), "empty seconds rejected");
    check(!rs64_exit_at_parse(&e, "title_screen+x"), "bad seconds rejected");
}

TEST(test_count) {
    struct Rs64ExitAt e;
    check(rs64_exit_at_parse(&e, "mission_frame#3"), "count parses");
    check(e.seconds == 0.0, "count has no delay");
    check(!rs64_exit_at_hit(&e, "mission_frame"), "first of three");
    check(!rs64_exit_at_hit(&e, "mission_start"), "other milestone not counted");
    check(!rs64_exit_at_hit(&e, "mission_frame"), "second of three");
    check(rs64_exit_at_hit(&e, "mission_frame"), "third hits");
    check(!rs64_exit_at_parse(&e, "mission_frame#0"), "zero count rejected");
    check(!rs64_exit_at_parse(&e, "mission_frame#"), "empty count rejected");
    check(!rs64_exit_at_parse(&e, "mission_frame#2x"), "bad count rejected");
}

TEST(test_count_and_seconds) {
    struct Rs64ExitAt e;
    check(rs64_exit_at_parse(&e, "mission_frame#2+1.5"), "count and seconds parse");
    check(e.seconds == 1.5, "count and seconds delay");
    check(!rs64_exit_at_hit(&e, "mission_frame"), "count and seconds first");
    check(rs64_exit_at_hit(&e, "mission_frame"), "count and seconds second");
}
