#include "../src/debug/debug.h"
#include "../src/mission_hooks.h"

#include "rs64_test.h"

TEST(a_mission_is_taken_with_its_level) {
    CHECK(rs64_mission_level() == -1);
    CHECK(rs64_timing_option("--mission", "3") == 2);
    CHECK(rs64_mission_level() == 3);
}

TEST(a_bad_level_is_refused) {
    CHECK(rs64_timing_option("--mission", "19") < 0);
    CHECK(rs64_timing_option("--mission", "x") < 0);
    CHECK(rs64_timing_option("--mission", NULL) < 0);
    CHECK(rs64_mission_level() == 3);
}

TEST(the_fixed_step_takes_no_value) {
    CHECK(!rs64_fixed_step());
    CHECK(rs64_timing_option("--fixed-step", "--mission") == 1);
    CHECK(rs64_fixed_step());
}

TEST(every_other_flag_stays_unknown) {
    static const char *const names[] = {"--input", "--complete-mission", "--craft", "--cutscene", "--cheat", "--screen",
                                        "--paint-bars", "--pause-at", "--draw-distance", "mission", "--missions", ""};
    unsigned i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        checkf(rs64_timing_option(names[i], "1") == 0, "%s is not taken", names[i]);
    }
}
