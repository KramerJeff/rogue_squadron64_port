#include <stdio.h>

#include "../src/frame_rate.h"
#include "../src/mission_hooks.h"
#include "../src/settings.h"

#include "rs64_test.h"

static void expect_int(const char *name, int got, int want) {
    checkf(got == want, "%s gives %d, want %d", name, got, want);
}

static void expect_float(const char *name, float got, float want) {
    checkf(got == want, "%s gives %g, want %g", name, got, want);
}

TEST(test_setting_30_keeps_game_value) {
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_30);
    expect_int("30 in flight, game 2", rs64_frame_rate_min_retraces(2, 1), 2);
    expect_int("30 out of flight, game 2", rs64_frame_rate_min_retraces(2, 0), 2);
    expect_int("30 in flight, game 3", rs64_frame_rate_min_retraces(3, 1), 3);
}

TEST(test_60_in_flight_is_1) {
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    expect_int("60 in flight, game 2", rs64_frame_rate_min_retraces(2, 1), 1);
    expect_int("60 in flight, game 3", rs64_frame_rate_min_retraces(3, 1), 1);
}

TEST(test_60_out_of_flight_keeps_game_value) {
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    expect_int("60 out of flight, game 2", rs64_frame_rate_min_retraces(2, 0), 2);
}

TEST(test_in_flight_flag_follows_the_hooks) {
    rs64_frame_rate_set_in_flight(1);
    expect_int("in flight after set 1", rs64_frame_rate_in_flight(), 1);
    rs64_frame_rate_set_in_flight(0);
    expect_int("in flight after set 0", rs64_frame_rate_in_flight(), 0);
}

TEST(test_fixed_step_halves_only_when_flying_at_60) {
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_30);
    rs64_frame_rate_set_in_flight(1);
    expect_float("fixed step at 30 in flight", rs64_frame_rate_fixed_step(), 1.0f / 30.0f);
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    expect_float("fixed step at 60 in flight", rs64_frame_rate_fixed_step(), 1.0f / 60.0f);
    rs64_frame_rate_set_in_flight(0);
    expect_float("fixed step at 60 out of flight", rs64_frame_rate_fixed_step(), 1.0f / 30.0f);
}

TEST(test_mission_frames_count_30ths_of_a_second) {
    int whole = -1;
    int frames;

    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_30);
    rs64_frame_rate_set_in_flight(1);
    rs64_frame_rate_mission_start();
    frames = rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    expect_int("first frame at 30", frames, 1);
    expect_int("first frame at 30 is whole", whole, 1);
    frames = rs64_frame_rate_mission_step(3.0f / 30.0f, &whole);
    expect_int("a long frame at 30 still counts one", frames, 2);
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    frames = rs64_frame_rate_mission_step(1.0f / 60.0f, &whole);
    expect_int("half frame at 60", frames, 2);
    expect_int("half frame at 60 is not whole", whole, 0);
    frames = rs64_frame_rate_mission_step(1.0f / 60.0f, &whole);
    expect_int("second half frame at 60", frames, 3);
    expect_int("second half frame at 60 is whole", whole, 1);
    rs64_frame_rate_set_in_flight(0);
    frames = rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    expect_int("frame at 60 out of flight", frames, 4);
    expect_int("frame at 60 out of flight is whole", whole, 1);
    rs64_frame_rate_mission_start();
    frames = rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    expect_int("first frame after restart", frames, 1);
}

TEST(test_dropped_frames_at_60_count_their_time) {
    int whole = -1;
    int frames;

    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    rs64_frame_rate_set_in_flight(1);
    rs64_frame_rate_mission_start();
    frames = rs64_frame_rate_mission_step(2.0f / 60.0f, &whole);
    expect_int("a missed retrace at 60 counts a whole thirtieth", frames, 1);
    expect_int("a missed retrace at 60 is whole", whole, 1);
    frames = rs64_frame_rate_mission_step(3.0f / 60.0f, &whole);
    expect_int("two missed retraces at 60", frames, 2);
    expect_int("two missed retraces at 60 are not whole", whole, 0);
    frames = rs64_frame_rate_mission_step(0.0f, &whole);
    expect_int("a zero frame at 60 still counts a half", frames, 3);
    expect_int("a zero frame at 60 makes it whole", whole, 1);
    frames = rs64_frame_rate_mission_step(0.1f, &whole);
    expect_int("the longest frame at 60 counts three thirtieths", frames, 6);
}

TEST(test_leaving_flight_on_a_half_frame_keeps_notes_whole) {
    int whole = -1;
    int frames;

    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    rs64_frame_rate_set_in_flight(1);
    rs64_frame_rate_mission_start();
    rs64_frame_rate_mission_step(1.0f / 60.0f, &whole);
    rs64_frame_rate_set_in_flight(0);
    frames = rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    expect_int("first frame out of flight after a half", frames, 2);
    expect_int("first frame out of flight after a half is whole", whole, 1);
    frames = rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    expect_int("second frame out of flight", frames, 3);
    expect_int("second frame out of flight is whole", whole, 1);
}

static int hook_frame;
static int hook_calls;

static void note_step(int frame) {
    hook_frame = frame;
    hook_calls++;
}

TEST(test_the_mission_step_hook_sees_every_frame) {
    int whole;

    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_30);
    rs64_frame_rate_mission_start();
    rs64_mission_step_hook = note_step;
    rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    rs64_mission_step_hook = NULL;
    rs64_frame_rate_mission_step(1.0f / 30.0f, &whole);
    expect_int("the hook is called on each step", hook_calls, 2);
    expect_int("the hook gets the frame number", hook_frame, 2);
}

TEST(test_a_fixed_step_stands_for_whole_retraces) {
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_30);
    rs64_frame_rate_set_in_flight(1);
    expect_int("retraces at 30 in flight", rs64_frame_rate_fixed_retraces(), 2);
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    expect_int("retraces at 60 in flight", rs64_frame_rate_fixed_retraces(), 1);
    rs64_frame_rate_set_in_flight(0);
    expect_int("retraces at 60 in the menus", rs64_frame_rate_fixed_retraces(), 2);
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_30);
}
