#include "../src/bottom/page.h"
#include "../src/settings.h"

#include "rs64_test.h"

static void start(void) {
    rs64_settings_reset();
    rs64_bottom_page_allow(1, 1);
    rs64_bottom_page_input(0, 0, 0);
    while (rs64_bottom_page() != RS64_PAGE_FLIGHT) {
        rs64_bottom_page_press();
    }
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
}

static void tap(void) {
    rs64_bottom_page_input(1, 0, 0);
    rs64_bottom_page_input(0, 0, 0);
}

TEST(a_new_run_opens_on_the_flight_page) {
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "the first page is the flight HUD");
    rs64_bottom_page_press();
    rs64_bottom_page_allow(1, 1);
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "a press before anything allows page 2 is not kept for later");
}

TEST(a_press_switches_there_and_back) {
    start();
    tap();
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "one press shows the medal page");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "the next goes back");
}

TEST(only_the_press_edge_counts) {
    int i;
    start();
    for (i = 0; i < 100; i++) {
        rs64_bottom_page_input(1, 0, 0);
        check(rs64_bottom_page() == RS64_PAGE_MEDALS, "holding switches once");
    }
    rs64_bottom_page_input(0, 0, 0);
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "letting go switches nothing");
}

TEST(a_swallowed_press_does_nothing) {
    start();
    rs64_bottom_page_input(1, 0, 1);
    rs64_bottom_page_input(1, 0, 0);
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "a press swallowed by the panel does not act later");
    rs64_bottom_page_input(0, 0, 0);
    tap();
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "a fresh press does");
}

TEST(not_allowed_does_nothing_and_remembers) {
    start();
    tap();
    rs64_bottom_page_allow(0, 0);
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "the page stays where it was, for whoever draws it");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "the button does nothing while the page cannot be seen");
    rs64_bottom_page_allow(1, 1);
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "the next mission opens on the page the last one had");
}

TEST(setting_off_goes_back_to_the_flight_page) {
    start();
    tap();
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "OFF has no medal page");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "the button does nothing at OFF");
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_ON);
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "ON again starts from the flight page");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "and the button works again");
}

TEST(off_and_on_without_a_poll_between_starts_from_the_flight_page) {
    start();
    tap();
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    rs64_bottom_page_follow_setting();
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_ON);
    rs64_bottom_page_follow_setting();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "OFF was enough to go back");
}

TEST(only_an_off_that_leaves_the_medal_page_counts) {
    int before;

    start();
    before = rs64_bottom_page_drops();
    rs64_bottom_page_follow_setting();
    tap();
    tap();
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    rs64_bottom_page_follow_setting();
    check(rs64_bottom_page_drops() == before, "the button, ON, and OFF on the flight page do not count");
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_ON);
    tap();
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    rs64_bottom_page_follow_setting();
    rs64_bottom_page_input(0, 0, 0);
    check(rs64_bottom_page_drops() == before + 1, "OFF on the medal page counts once");
}

TEST(the_button_goes_flight_performance_medals) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    tap();
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "performance is second");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "medals are third");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "then flight again");
}

TEST(each_page_can_be_off_by_itself) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    tap();
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "performance without medals");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "and back");
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    tap();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "nothing to switch to");
}

TEST(performance_off_goes_back_to_the_flight_page) {
    int before;
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    tap();
    before = rs64_bottom_page_drops();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    rs64_bottom_page_follow_setting();
    rs64_bottom_page_follow_setting();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT && rs64_bottom_page_drops() == before + 1, "counted once");
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    tap();
    rs64_settings_set(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF);
    rs64_bottom_page_follow_setting();
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "turning medals off leaves performance alone");
}

TEST(without_medals_the_first_press_shows_performance) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    tap();
    tap();
    rs64_bottom_page_allow(1, 0);
    tap();
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "the medal page of the last mission counts as flight");
    tap();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "and medals are skipped");
}

static void tap_back(void) {
    rs64_bottom_page_input(0, 1, 0);
    rs64_bottom_page_input(0, 0, 0);
}

static int around(int page, int medals, int prev, int next) {
    int p = 9, n = 9;

    rs64_bottom_page_around(page, medals, &p, &n);
    return p == prev && n == next;
}

TEST(the_back_button_goes_the_other_way_round) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    tap_back();
    check(rs64_bottom_page() == RS64_PAGE_MEDALS, "back from flight is medals");
    tap_back();
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "then performance");
    tap_back();
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "then flight");
}

TEST(back_skips_pages_that_are_not_there) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    rs64_bottom_page_allow(1, 0);
    tap_back();
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "a level without medals");
    rs64_bottom_page_allow(0, 0);
    tap_back();
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "and back does nothing while the page cannot be seen");
    rs64_bottom_page_allow(1, 1);
}

TEST(back_counts_its_own_press_edge) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    rs64_bottom_page_input(0, 1, 1);
    rs64_bottom_page_input(0, 1, 0);
    check(rs64_bottom_page() == RS64_PAGE_FLIGHT, "a press the panel swallowed does not act later");
    rs64_bottom_page_input(1, 1, 0);
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "forward works while back is held");
    rs64_bottom_page_input(1, 1, 0);
    check(rs64_bottom_page() == RS64_PAGE_PERFORMANCE, "holding both does nothing more");
    rs64_bottom_page_input(0, 0, 0);
}

TEST(the_neighbours_are_what_the_buttons_open) {
    start();
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_ON);
    check(around(RS64_PAGE_FLIGHT, 1, RS64_PAGE_MEDALS, RS64_PAGE_PERFORMANCE), "around flight");
    check(around(RS64_PAGE_PERFORMANCE, 1, RS64_PAGE_FLIGHT, RS64_PAGE_MEDALS), "around performance");
    check(around(RS64_PAGE_MEDALS, 1, RS64_PAGE_PERFORMANCE, RS64_PAGE_FLIGHT), "around medals");
    check(around(RS64_PAGE_FLIGHT, 0, RS64_PAGE_NONE, RS64_PAGE_PERFORMANCE), "two pages name the next one only");
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    check(around(RS64_PAGE_FLIGHT, 1, RS64_PAGE_NONE, RS64_PAGE_MEDALS), "medals alone");
    check(around(RS64_PAGE_FLIGHT, 0, RS64_PAGE_NONE, RS64_PAGE_NONE), "one page names none");
}
