#include "PR/ultratypes.h"
#include <PR/os_cont.h>
#include <stdio.h>
#include <string.h>

#include "../src/debug/pad_save.h"
#include "../src/input/script.h"

#undef errno

#include "rs64_test.h"

#define CHECK_STR(got, want) checkf(strcmp(got, want) == 0, "line %d: got \"%s\"", __LINE__, got)

static OSContPad pad(u16 button, int x, int y) {
    OSContPad p;

    memset(&p, 0, sizeof(p));
    p.button = button;
    p.stick_x = (s8)x;
    p.stick_y = (s8)y;
    return p;
}

static const char *saved(FILE *f) {
    static char text[512];
    size_t n;

    rewind(f);
    n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = '\0';
    return text;
}

static void add(struct Rs64PadSave *s, u16 button, int x, int y, int ticks) {
    OSContPad p = pad(button, x, y);

    rs64_pad_save_add(s, &p, ticks);
}

TEST(equal_pads_become_one_line) {
    struct Rs64PadSave s = {tmpfile()};

    rs64_pad_save_begin(&s);
    add(&s, 0, 0, 0, 1);
    add(&s, 0, 0, 0, 1);
    add(&s, A_BUTTON | Z_TRIG, 45, -128, 2);
    add(&s, A_BUTTON | Z_TRIG, 45, -128, 2);
    add(&s, A_BUTTON, 45, -128, 1);
    rs64_pad_save_end(&s);
    CHECK_STR(saved(s.out), "wait mission_start\npad - 0 0 2\npad A+Z 45 -128 4\npad A 45 -128 1\n");
}

TEST(a_saved_flight_plays_back_the_same) {
    static const struct {
        u16 button;
        int x;
        int y;
    } flown[] = {{0, 0, 0}, {A_BUTTON, 12, -7}, {A_BUTTON, 12, -7}, {A_BUTTON | R_CBUTTONS, 80, 0}, {START_BUTTON, 0, 0}};
    struct Rs64PadSave s = {tmpfile()};
    char err[128];
    unsigned i;

    rs64_pad_save_begin(&s);
    for (i = 0; i < 5; i++) {
        add(&s, flown[i].button, flown[i].x, flown[i].y, 1);
    }
    rs64_pad_save_end(&s);
    checkf(rs64_script_load(saved(s.out), err, sizeof(err)) == 0, "refused: %s", err);
    rs64_script_milestone("mission_start");
    for (i = 0; i < 5; i++) {
        OSContPad p;

        CHECK(rs64_script_poll(&p));
        checkf(p.button == flown[i].button && p.stick_x == flown[i].x && p.stick_y == flown[i].y,
               "read %u is %04x %d %d", i, p.button, p.stick_x, p.stick_y);
    }
    CHECK(rs64_script_done());
}
