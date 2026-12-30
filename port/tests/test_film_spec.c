#include <math.h>
#include <string.h>

#include "../src/debug/film_spec.h"

#include "rs64_test.h"

#define CHECK_STR(got, want) checkf(strcmp(got, want) == 0, "line %d: got \"%s\"", __LINE__, got)

static struct Rs64FilmSpec spec;
static char err[256];

static int parse(const char *text) {
    err[0] = '\0';
    return rs64_film_parse(&spec, text, err, sizeof(err));
}

TEST(a_whole_film_file_parses) {
    checkf(parse("video ffmpeg -s {size} -i - out.mkv\n"
                 "bottom ffmpeg -i - bottom.mkv\r\n"
                 "log take.log\n"
                 "start mission 31\n"
                 "frames 240\n"
                 "fast 16\n"
                 "slow 6\n"
                 "each\n"
                 "quiet\n"
                 "camera !player 0.9 172 180 -10 -8 240 0.25\n"),
           "refused: %s", err);
    CHECK_STR(spec.video, "ffmpeg -s {size} -i - out.mkv");
    CHECK_STR(spec.bottom, "ffmpeg -i - bottom.mkv");
    CHECK_STR(spec.log, "take.log");
    CHECK(spec.start == RS64_FILM_MISSION && spec.from == 31);
    CHECK(spec.frames == 240 && spec.fast == 16 && spec.slow == 6);
    CHECK(spec.each && spec.quiet && spec.moves);
    CHECK_STR(spec.camera.target, "player");
    CHECK(spec.camera.kind == RS64_FILM_FIXED && spec.camera.frames == 240 && spec.camera.distance[1] == spec.camera.distance[0]);
    CHECK(fabsf(spec.camera.distance[0] - 0.9f) < 1e-6f && spec.camera.turn[1] == 180.0f && spec.camera.tilt[0] == -10.0f);
    CHECK(fabsf(spec.camera.lift - 0.25f) < 1e-6f);
}

TEST(what_is_left_out_has_a_default) {
    CHECK(parse("video v\nlog l\nframes 1\nstart milestone level_cutscene 8.5\n"));
    CHECK(spec.start == RS64_FILM_MILESTONE);
    CHECK_STR(spec.milestone, "level_cutscene");
    CHECK(spec.after == 8.5);
    CHECK(spec.fast == 1 && spec.slow == 1 && !spec.each && !spec.quiet && !spec.moves && spec.bottom[0] == '\0');
}

TEST(framing_and_switches_parse) {
    checkf(parse("video v\nlog l\nframes 9\nstart mission 1\ncamera ^atat:2 1 2 3 4 5 9 0\n"
                 "framing 2 -20 15 0.3 -0.2 0.1 0 0.5 12 40 tie_fighter\nswitch 60\nswitch 120\nnames\n"),
           "refused: %s", err);
    CHECK(spec.camera.kind == RS64_FILM_RIDE && spec.camera.distance[1] == 2.0f && spec.camera.roll[0] == -20.0f);
    CHECK(spec.camera.lag == 12.0f && spec.camera.ahead == 40.0f && spec.names);
    CHECK_STR(spec.camera.target, "atat:2");
    CHECK_STR(spec.camera.first, "tie_fighter");
    CHECK(spec.switch_count == 2 && spec.switches[0] == 60 && spec.switches[1] == 120);
    CHECK(parse("video v\nlog l\nframes 9\nstart mission 1\ncamera =player 1 2 3 4 5 9 0\nframing 1 0 0 0 0 0 0 0 0 5 -\n"));
    CHECK(spec.camera.kind == RS64_FILM_STILL && spec.camera.first[0] == '\0');
}

TEST(bad_film_files_are_refused_with_the_line) {
    static const char *const bad[][2] = {
        {"", "video"},
        {"video v\nlog l\nstart mission 1\n", "frames"},
        {"video v\nframes 9\nstart mission 1\n", "log"},
        {"video v\nlog l\nframes 9\n", "start"},
        {"video v\nwobble 3\n", "line 2"},
        {"video v\nlog l\nframes 0\n", "line 3"},
        {"fast 17\n", "line 1"},
        {"slow 0\n", "line 1"},
        {"slow 3x\n", "line 1"},
        {"camera player 1 2 3\n", "line 1"},
        {"camera player 0 1 2 3 4 5 0\n", "line 1"},
        {"start lunch 3\n", "line 1"},
        {"framing 1 0 0 0 0 0 0 0 0 5 -\n", "line 1"},
        {"switch 0\n", "line 1"},
    };
    unsigned i;

    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        checkf(!parse(bad[i][0]) && strstr(err, bad[i][1]) != NULL, "\"%s\" gave \"%s\"", bad[i][0], err);
    }
}

TEST(the_size_goes_into_the_command) {
    char out[64];

    CHECK(rs64_film_command(out, sizeof(out), "a {size} b {size}", 1920, 1080));
    CHECK_STR(out, "a 1920x1080 b 1920x1080");
    CHECK(rs64_film_command(out, sizeof(out), "plain %d", 1, 1));
    CHECK_STR(out, "plain %d");
    CHECK(!rs64_film_command(out, 8, "a {size} b", 1920, 1080));
}
