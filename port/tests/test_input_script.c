#include "PR/ultratypes.h"
#include <PR/os_cont.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/input/input.h"
#include "../src/input/script.h"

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

TEST(bad_scripts) {
    load_fails("idle 3\npress Q\n", "line 2: unknown button 'Q'");
    load_fails("idle 3\n\nidle x\n", "line 3: bad number 'x'");
    load_fails("jump 3\n", "line 1: unknown command 'jump'");
    load_fails("stick 80 -200 3\n", "line 1: bad number '-200'");
    load_fails("press A 0\n", "line 1: bad number '0'");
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
