#include "PR/ultratypes.h"
#include <PR/os_cont.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bottom/page.h"
#include "../src/input/input.h"
#include "../src/input/script.h"
#include "../src/settings.h"

#undef errno

#include "rs64_test.h"

static void load_ok(const char *text) {
    char err[128];
    err[0] = '\0';
    checkf(rs64_script_load(text, err, sizeof(err)) == 0, "script did not load: %s", err);
}

static void expect_polls(int n, u16 button, s8 x, s8 y, const char *what) {
    int i;
    for (i = 0; i < n; i++) {
        OSContPad pad;
        int active;
        memset(&pad, 0x55, sizeof(pad));
        active = rs64_script_poll(&pad);
        if (!active || pad.button != button || pad.stick_x != x || pad.stick_y != y || pad.errno != 0) {
            fprintf(stderr, "FAIL: %s, poll %d: active %d button 0x%04x stick %d,%d errno %d\n", what, i, active,
                    pad.button, pad.stick_x, pad.stick_y, pad.errno);
            failures++;
            return;
        }
    }
}

static void expect_frames(int n, u16 button, const char *what) {
    int i;
    for (i = 0; i < n; i++) {
        expect_polls(1, button, 0, 0, what);
        rs64_script_consumed();
    }
}

static void load_fails(const char *text, const char *want) {
    char err[128];
    err[0] = '\0';
    if (rs64_script_load(text, err, sizeof(err)) != -1) {
        fprintf(stderr, "FAIL: \"%s\" loaded\n", text);
        failures++;
        return;
    }
    checkf(strncmp(err, want, strlen(want)) == 0, "\"%s\" gave \"%s\", want it to start \"%s\"", text, err, want);
}

TEST(echo_names_each_line_as_it_starts) {
    FILE *f = tmpfile();
    char buf[256];
    size_t n;
    OSContPad pad;
    int i;
    rs64_script_echo(f);
    load_ok("wait title_screen\n# skip\nidle 1\npress A   1\n");
    rs64_script_poll(&pad);
    rs64_script_milestone("title_screen");
    for (i = 0; i < 6; i++) {
        rs64_script_poll(&pad);
        rs64_script_consumed();
    }
    rs64_script_echo(NULL);
    rewind(f);
    n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = '\0';
    fclose(f);
    check(strcmp(buf, "input: line 1: wait title_screen\ninput: line 3: idle 1\ninput: line 4: press A 1\ninput: done\n") == 0,
          "echo names each line as it starts");
    if (failures != 0) {
        fprintf(stderr, "echo gave:\n%s", buf);
    }
}

TEST(press_after_milestone) {
    load_ok("wait title_screen\npress A\npress START 5\n");
    expect_polls(10, 0, 0, 0, "neutral before the milestone");
    check(!rs64_script_done(), "not done while waiting");
    rs64_script_milestone("save_loaded");
    expect_polls(2, 0, 0, 0, "another milestone does not end the wait");
    rs64_script_milestone("title_screen");
    expect_frames(3, A_BUTTON, "A held 3 game reads");
    expect_frames(3, 0, "A released 3 game reads");
    expect_frames(5, START_BUTTON, "START held 5 game reads");
    expect_frames(2, 0, "START released");
    check(!rs64_script_done(), "not done before the last release");
    expect_frames(1, 0, "START released, last game read");
    check(rs64_script_done(), "done after the last line");
    {
        OSContPad pad;
        check(rs64_script_poll(&pad) == 0, "inactive once done");
    }
}

TEST(stick_and_idle) {
    load_ok("# comment\n\nstick 80 -80 4\n   \nidle 2\npress A+B 1\n");
    expect_polls(4, 0, 80, -80, "stick held");
    expect_polls(2, 0, 0, 0, "idle");
    expect_frames(1, A_BUTTON | B_BUTTON, "A and B together");
    expect_frames(3, 0, "released");
    check(rs64_script_done(), "done after stick, idle and press");
}

TEST(stick_until_a_milestone) {
    int line = 0;
    const char *m;

    load_ok("wait bridge\nstick 0 100 until player_down\npress A 1\n");
    rs64_script_milestone("player_down");
    rs64_script_milestone("bridge");
    expect_polls(500, 0, 0, 100, "held for as long as the milestone is away");
    check(!rs64_script_done(), "not done while held");
    m = rs64_script_waiting(&line);
    check(m != NULL && strcmp(m, "player_down") == 0 && line == 2, "waiting names the milestone and line 2");
    rs64_script_milestone("player_down");
    expect_polls(1, A_BUTTON, 0, 0, "let go when it comes");
}

TEST(every_button_name) {
    load_ok("press A+B+Z+R+L+START+CU+CD+CL+CR+DU+DD+DL+DR 1\n");
    expect_polls(1, A_BUTTON | B_BUTTON | Z_TRIG | R_TRIG | L_TRIG | START_BUTTON | U_CBUTTONS | D_CBUTTONS |
                        L_CBUTTONS | R_CBUTTONS | U_JPAD | D_JPAD | L_JPAD | R_JPAD,
                 0, 0, "every button");
}

TEST(milestone_before_wait_counts) {
    load_ok("idle 2\nwait bridge\npress A 1\n");
    rs64_script_milestone("bridge");
    expect_polls(2, 0, 0, 0, "idle before the wait");
    expect_polls(1, A_BUTTON, 0, 0, "a milestone that came during the idle ends the wait");
}

TEST(stale_milestone_is_dropped) {
    load_ok("wait hangar\nwait bridge\npress A 1\n");
    rs64_script_milestone("bridge");
    rs64_script_milestone("hangar");
    expect_polls(3, 0, 0, 0, "a bridge before the hangar does not end the wait for a later bridge");
    rs64_script_milestone("bridge");
    expect_polls(1, A_BUTTON, 0, 0, "the next bridge ends it");
}

TEST(press_lasts_until_the_game_reads_it) {
    load_ok("press A\n");
    expect_polls(20, A_BUTTON, 0, 0, "A held while the game reads nothing");
    expect_frames(2, A_BUTTON, "A held over two game reads");
    expect_polls(5, A_BUTTON, 0, 0, "A still held before the third read");
    rs64_script_consumed();
    expect_polls(20, 0, 0, 0, "released while the game reads nothing");
    check(!rs64_script_done(), "not done before the release is read");
    expect_frames(3, 0, "released over three game reads");
    check(rs64_script_done(), "done once the release was read 3 times");
}

TEST(a_read_before_the_press_does_not_count) {
    load_ok("idle 1\npress A 1\n");
    expect_polls(1, 0, 0, 0, "idle");
    rs64_script_consumed();
    rs64_script_consumed();
    expect_polls(3, A_BUTTON, 0, 0, "reads of the idle poll do not shorten the press");
    rs64_script_consumed();
    expect_polls(1, 0, 0, 0, "one read of the press releases it");
}

TEST(a_read_while_waiting_does_not_count) {
    load_ok("wait title_screen\npress A 1\n");
    expect_polls(1, 0, 0, 0, "waiting");
    rs64_script_milestone("title_screen");
    rs64_script_consumed();
    expect_polls(2, A_BUTTON, 0, 0, "a read of the waiting poll does not count");
}

TEST(page_switches_the_bottom_page_and_takes_no_time) {
    rs64_settings_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    int before;
    rs64_bottom_page_allow(1, 1);
    before = rs64_bottom_page();
    load_ok("idle 2\npage\nidle 2\npage\n");
    expect_polls(2, 0, 0, 0, "idle before the page");
    check(rs64_bottom_page() == before, "not switched before its line");
    expect_polls(1, 0, 0, 0, "first poll of the next line");
    check(rs64_bottom_page() != before, "switched once");
    expect_polls(1, 0, 0, 0, "second poll");
    check(rs64_bottom_page() != before && !rs64_script_done(), "not switched again yet");
    expect_polls(1, 0, 0, 0, "last page");
    check(rs64_bottom_page() == before && rs64_script_done(), "switched back at the end");
    load_fails("page 2\n", "line 1: too many arguments");
}

TEST(bad_scripts) {
    load_fails("idle 3\npress Q\n", "line 2: unknown button 'Q'");
    load_fails("idle 3\n\nidle x\n", "line 3: bad number 'x'");
    load_fails("jump 3\n", "line 1: unknown command 'jump'");
    load_fails("stick 80 -200 3\n", "line 1: bad number '-200'");
    load_fails("press A 0\n", "line 1: bad number '0'");
    load_fails("stick 0 9 until\n", "line 1: stick until needs a milestone");
    load_fails("stick 0 9 until player_dwn\n", "line 1: unknown milestone 'player_dwn'");
    load_fails("stick 0 9 until player_down 3\n", "line 1: too many arguments");
    load_fails("wait\n", "line 1: wait needs a milestone");
    load_fails("idle 3 4\n", "line 1: too many arguments");
    load_fails("press A+\n", "line 1: unknown button ''");
    load_fails("idle 1\nwait titel_screen\n", "line 2: unknown milestone 'titel_screen'");
}

TEST(bad_load_leaves_no_script) {
    OSContPad pad;
    char err[64];
    rs64_script_load("press Q\n", err, sizeof(err));
    check(rs64_script_poll(&pad) == 0, "a failed load leaves no script active");
}

TEST(wait_that_never_comes) {
    int line = 0;
    const char *m;
    load_ok("idle 1\nwait hangar_launch\npress A\n");
    expect_polls(200, 0, 0, 0, "neutral while the milestone never comes");
    check(!rs64_script_done(), "not done while waiting");
    m = rs64_script_waiting(&line);
    check(m != NULL && strcmp(m, "hangar_launch") == 0 && line == 2, "waiting names the milestone and line 2");
}

TEST(not_waiting_when_pressing) {
    int line = 0;
    load_ok("press A\n");
    check(rs64_script_waiting(&line) == NULL, "a press is not a wait");
}

TEST(read_prefers_the_script) {
    OSContPad pad;
    int i;
    load_ok("press A 2\n");
    memset(&pad, 0x55, sizeof(pad));
    rs64_input_read(&pad);
    check(pad.button == A_BUTTON && pad.errno == 0, "the read hook uses the script while it runs");
    rs64_script_consumed();
    for (i = 0; i < 4; i++) {
        rs64_input_read(&pad);
        rs64_script_consumed();
    }
    memset(&pad, 0x55, sizeof(pad));
    rs64_input_read(&pad);
    check(rs64_script_done() && pad.button == 0 && pad.errno == 0, "after the script the live pad (neutral here)");
}

static int polls_in_a_read = 1;

static int read_polls(void) {
    return polls_in_a_read;
}

static void expect_reads(int n, u16 button, s8 x, s8 y, const char *what) {
    int i;
    int j;

    for (i = 0; i < n; i++) {
        OSContPad pad;
        int active;

        for (j = 0; j < i % 4; j++) {
            memset(&pad, 0x55, sizeof(pad));
            checkf(rs64_script_poll(&pad) == 1 && pad.button == 0 && pad.stick_x == 0 && pad.stick_y == 0,
                   "%s, read %d: a poll between reads is neutral", what, i);
        }
        memset(&pad, 0x55, sizeof(pad));
        active = rs64_script_read(&pad);
        rs64_script_consumed();
        checkf(active && pad.button == button && pad.stick_x == x && pad.stick_y == y && pad.errno == 0,
               "%s, read %d: active %d button 0x%04x stick %d,%d", what, i, active, pad.button, pad.stick_x, pad.stick_y);
    }
}

TEST(per_read_the_script_moves_only_when_the_game_reads) {
    OSContPad pad;

    load_ok("wait mission_start\nidle 5\nstick 60 -20 7\npress A 4\nstick -60 0 6\n");
    rs64_script_per_read(read_polls);
    expect_reads(9, 0, 0, 0, "waiting");
    rs64_script_milestone("mission_start");
    expect_reads(5, 0, 0, 0, "idle");
    expect_reads(7, 0, 60, -20, "stick");
    expect_reads(4, A_BUTTON, 0, 0, "press");
    expect_reads(3, 0, 0, 0, "release");
    expect_reads(6, 0, -60, 0, "last stick");
    check(rs64_script_done(), "done after the last read");
    memset(&pad, 0x55, sizeof(pad));
    check(rs64_script_read(&pad) == 1 && pad.button == 0 && pad.stick_x == 0 && pad.stick_y == 0,
          "the first read after the end does not hold the last stick");
    check(rs64_script_read(&pad) == 0 && rs64_script_poll(&pad) == 0, "the live pad is back");
    rs64_script_per_read(NULL);
}

TEST(per_read_the_stick_is_held_until_a_milestone) {
    load_ok("stick 0 100 until player_down\nstick 5 5 2\n");
    rs64_script_per_read(read_polls);
    expect_reads(300, 0, 0, 100, "held read after read");
    rs64_script_milestone("player_down");
    expect_reads(2, 0, 5, 5, "the next line");
    rs64_script_per_read(NULL);
}

TEST(without_per_read_polls_move_the_script) {
    OSContPad pad;

    load_ok("stick 60 0 2\n");
    check(rs64_script_read(&pad) == 0, "a game read leaves the pad to the polls");
    expect_polls(2, 0, 60, 0, "stick counts polls");
    check(rs64_script_done(), "done after two polls");
}

static int frames_of(const char *line, int polls_a_frame, int by_read) {
    char text[64];
    OSContPad pad;
    int frames = 0;
    int i;

    snprintf(text, sizeof(text), "%s\nstick 1 1 1000\n", line);
    load_ok(text);
    polls_in_a_read = polls_a_frame;
    rs64_script_per_read(by_read ? read_polls : NULL);
    for (;;) {
        for (i = 0; i < polls_a_frame; i++) {
            rs64_script_poll(&pad);
        }
        if (by_read) {
            rs64_script_read(&pad);
        }
        rs64_script_consumed();
        if (pad.stick_x == 1) {
            break;
        }
        frames++;
    }
    rs64_script_per_read(NULL);
    polls_in_a_read = 1;
    return frames;
}

TEST(a_pad_line_holds_buttons_and_stick_together) {
    load_ok("pad A+R 45 -10 3\npad - -128 127 2\n");
    expect_polls(3, A_BUTTON | R_TRIG, 45, -10, "both held");
    expect_polls(2, 0, -128, 127, "stick alone");
    CHECK(rs64_script_done());
    load_fails("pad A 1 2\n", "line 1: pad needs");
    load_fails("pad Q 1 2 3\n", "line 1: unknown button 'Q'");
    load_fails("pad A 1 2 0\n", "line 1: bad number '0'");
    load_fails("pad A 200 2 1\n", "line 1: bad number '200'");
}

TEST(per_read_a_line_covers_as_many_frames_as_with_polls) {
    static const char *const lines[] = { "idle 10", "idle 20", "idle 30", "idle 60", "stick -100 0 40", "stick 60 0 60", "press A 30" };
    int polls_a_frame;
    unsigned i;

    for (polls_a_frame = 1; polls_a_frame <= 2; polls_a_frame++) {
        for (i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
            int polled = frames_of(lines[i], polls_a_frame, 0);
            int read = frames_of(lines[i], polls_a_frame, 1);

            checkf(polled == read, "%s at %d polls a frame: %d frames by polls, %d by reads", lines[i], polls_a_frame, polled, read);
        }
    }
    check(frames_of("idle 60", 2, 1) == 30 && frames_of("idle 60", 1, 1) == 60, "idle 60 is one second at 30 and at 60");
    check(frames_of("idle 15", 2, 1) == 8, "an odd count rounds up");
}
