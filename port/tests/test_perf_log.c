#define _GNU_SOURCE
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/device_stats.h"
#include "../src/perf.h"
#include "../src/perf_log.h"
#include "../src/settings.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

#define MS 1000000LL
#define SECOND 1000000000LL
#define FRAME (16 * MS)

static char dir[64];
static char text[1 << 20];
static long long now;
static Rs64PerfScene scene;
static int battery_asked;

static void read_scene(Rs64PerfScene *out) {
    *out = scene;
}

static int battery(Rs64Battery *out) {
    __atomic_fetch_add(&battery_asked, 1, __ATOMIC_SEQ_CST);
    *out = (Rs64Battery){-900, 4100, 0, 64, 3000};
    return 1;
}

static int no_battery(Rs64Battery *out) {
    (void)out;
    __atomic_fetch_add(&battery_asked, 1, __ATOMIC_SEQ_CST);
    return 0;
}

static void frame(void) {
    now += FRAME;
    rs64_perf_frame_end();
    rs64_perf_log_frame(now, FRAME);
}

static void turn(int on) {
    rs64_settings_set(RS64_SET_PERFORMANCE_LOG, on);
    frame();
}

static const char *log_text(const char *name) {
    char path[128];
    FILE *f;
    size_t n;

    snprintf(path, sizeof(path), "%s/%s", dir, name);
    text[0] = '\0';
    f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = '\0';
    fclose(f);
    return text;
}

static int count_lines(const char *s, char kind) {
    int n = 0;

    while (s != NULL && *s != '\0') {
        n += s[0] == kind && s[1] == ' ';
        s = strchr(s, '\n');
        s = s == NULL ? NULL : s + 1;
    }
    return n;
}

static int count_files(void) {
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;

    while ((e = readdir(d)) != NULL) {
        n += e->d_name[0] != '.';
    }
    closedir(d);
    return n;
}

static void start(void) {
    rs64_settings_reset();
    frame();
    snprintf(dir, sizeof(dir), "/tmp/rs64_perf_log_XXXXXX");
    if (mkdtemp(dir) == NULL) {
        perror("mkdtemp");
        exit(1);
    }
    rs64_perf_log_set_dir(dir);
    rs64_perf_log_set_limit(0);
    rs64_perf_log_scene = read_scene;
    rs64_device_battery = NULL;
    scene.level = 3;
    scene.activity = RS64_ACTIVITY_FLYING;
    battery_asked = 0;
}

TEST(off_writes_nothing_and_times_nothing) {
    int i;

    start();
    for (i = 0; i < 200; i++) {
        frame();
    }
    check(count_files() == 0, "no file while the setting is OFF");
    check(!rs64_perf_on, "the stage timers stay off");
}

TEST(on_writes_a_line_for_each_frame) {
    const char *s;

    start();
    turn(1);
    check(rs64_perf_on, "the stage timers run");
    frame();
    frame();
    frame();
    turn(0);
    check(!rs64_perf_on, "the stage timers stop again");
    frame();
    s = log_text("performance.log");
    check(s != NULL && strncmp(s, "rs64-performance-log 1\n", 23) == 0, "the file says what it is");
    check(count_lines(s, 'f') == 3, "three whole frames, without the one it was turned on in");
    check(strstr(s, "\nend off\n") != NULL, "it ends when the setting goes OFF");
}

TEST(a_frame_line_follows_the_named_columns) {
    char columns[1024];
    char values[1024];
    const char *s;
    char *c;
    char *v;
    char *cs;
    char *vs;
    int n = 0;
    int draws = -1;
    int time = -1;
    int frame_us = -1;
    int cpu = -1;
    int gpu = -1;

    start();
    turn(1);
    rs64_perf_begin(RS64_PERF_GAME);
    rs64_perf_end(RS64_PERF_GAME);
    rs64_perf_count(RS64_PERF_DRAWS, 412);
    rs64_perf_gpu(4 * MS);
    rs64_perf_gpu(6 * MS);
    frame();
    turn(0);
    s = log_text("performance.log");
    check(sscanf(strstr(s, "\ncolumns "), "\ncolumns %1023[^\n]", columns) == 1, "the columns are named");
    check(sscanf(strstr(s, "\nf "), "\nf %1023[^\n]", values) == 1, "a frame line is there");
    c = strtok_r(columns, " ", &cs);
    v = strtok_r(values, " ", &vs);
    while (c != NULL && v != NULL) {
        n++;
        draws = strcmp(c, "draws") == 0 ? atoi(v) : draws;
        time = strcmp(c, "time_ms") == 0 ? atoi(v) : time;
        frame_us = strcmp(c, "frame_us") == 0 ? atoi(v) : frame_us;
        cpu = strcmp(c, "core_game") == 0 ? atoi(v) : cpu;
        gpu = strcmp(c, "gpu_us") == 0 ? atoi(v) : gpu;
        c = strtok_r(NULL, " ", &cs);
        v = strtok_r(NULL, " ", &vs);
    }
    check(c == NULL && v == NULL && n > 10, "each column has one value");
    check(draws == 412, "the draw count");
    check(time == 16, "the time since the log began");
    check(frame_us == 16000, "the frame time in microseconds");
    check(cpu >= 0, "the core the game ran on");
    check(gpu == 5000, "two graphics times in one frame give their average");
}

TEST(missing_values_are_dashes) {
    const char *s;

    start();
    turn(1);
    frame();
    turn(0);
    s = strstr(log_text("performance.log"), "\nf ");
    check(s != NULL && strstr(s, " - ") != NULL, "no graphics time and no core give dashes");
}

TEST(settings_and_scene_are_written_when_they_change) {
    const char *s;

    start();
    rs64_settings_set(RS64_SET_ANTI_ALIASING, RS64_AA_4X);
    turn(1);
    frame();
    frame();
    s = "";
    rs64_settings_set(RS64_SET_SUPERSAMPLING, RS64_SS_ON);
    frame();
    scene.activity = RS64_ACTIVITY_PAUSED;
    frame();
    frame();
    turn(0);
    s = log_text("performance.log");
    check(count_lines(s, 's') == 2, "the settings at the start and after the change");
    check(strstr(s, "anti_aliasing=4x supersampling=off ") != NULL, "the settings by their names in the file");
    check(strstr(s, "anti_aliasing=4x supersampling=on ") != NULL, "and the changed value");
    check(count_lines(s, 'v') == 2, "the scene at the start and after the change");
    check(strstr(s, "\nv level=3 activity=flying\n") != NULL, "flying on level 3");
    check(strstr(s, "\nv level=3 activity=paused\n") != NULL, "then paused");
}

TEST(look_effects_are_the_ones_on_screen) {
    const char *s;

    start();
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    turn(1);
    frame();
    turn(0);
    s = log_text("performance.log");
    check(strstr(s, " look=remaster ") != NULL, "the preset");
    check(strstr(s, " look_sun=all ") != NULL, "what the preset turns on, not the CUSTOM value");
}

TEST(battery_is_asked_once_a_second_off_the_frame_thread) {
    const char *s;
    int i;

    start();
    rs64_device_battery = battery;
    turn(1);
    for (i = 0; i < 1000 && __atomic_load_n(&battery_asked, __ATOMIC_SEQ_CST) == 0; i++) {
        frame();
        usleep(1000);
    }
    usleep(20000);
    for (i = 0; i < 70; i++) {
        frame();
    }
    turn(0);
    s = log_text("performance.log");
    check(strstr(s, "\nb -900 4100 0\n") != NULL, "current, voltage and whether it is plugged in");
    check(count_lines(s, 'f') / 50 >= count_lines(s, 'b'), "no more than one a second");
    check(count_lines(s, 'd') == count_lines(s, 'b'), "with the other device numbers beside it");
}

TEST(a_device_line_follows_the_named_columns) {
    char columns[256];
    char values[256];
    const char *s;
    char *c;
    char *v;
    char *cs;
    char *vs;
    int percent = -1;
    int gpu_missing = 0;
    int n = 0;
    int i;

    start();
    rs64_device_stats_set_root("/proc/rs64_no_such_dir");
    rs64_device_battery = battery;
    turn(1);
    for (i = 0; i < 200; i++) {
        frame();
        usleep(500);
    }
    turn(0);
    rs64_device_stats_set_root("");
    s = log_text("performance.log");
    check(sscanf(strstr(s, "\ndevice_columns "), "\ndevice_columns %255[^\n]", columns) == 1, "the columns are named");
    check(strstr(s, "\nd ") != NULL && sscanf(strstr(s, "\nd "), "\nd %255[^\n]", values) == 1, "a device line is there");
    c = strtok_r(columns, " ", &cs);
    v = strtok_r(values, " ", &vs);
    while (c != NULL && v != NULL) {
        n++;
        percent = strcmp(c, "battery_percent") == 0 ? atoi(v) : percent;
        gpu_missing |= strcmp(c, "gpu_load") == 0 && strcmp(v, "-") == 0;
        c = strtok_r(NULL, " ", &cs);
        v = strtok_r(NULL, " ", &vs);
    }
    check(c == NULL && v == NULL && n == 11, "each column has one value");
    check(percent == 64 && gpu_missing, "the charge, and a dash for what cannot be read");
}

TEST(no_battery_numbers_leave_the_line_out) {
    int i;

    start();
    rs64_device_battery = no_battery;
    turn(1);
    for (i = 0; i < 300; i++) {
        frame();
        usleep(100);
    }
    turn(0);
    check(battery_asked > 0, "the battery was asked");
    check(count_lines(log_text("performance.log"), 'b') == 0, "no battery line");
}

TEST(each_start_is_a_new_file_and_three_are_kept) {
    int i;

    start();
    for (i = 1; i <= 4; i++) {
        scene.level = i;
        turn(1);
        frame();
        turn(0);
    }
    check(count_files() == 3, "three files");
    check(strstr(log_text("performance.log"), "level=4 ") != NULL, "the newest");
    check(strstr(log_text("performance_2.log"), "level=3 ") != NULL, "the one before");
    check(strstr(log_text("performance_3.log"), "level=2 ") != NULL, "and the one before that");
}

TEST(the_size_limit_ends_the_file) {
    char path[128];
    struct stat st;
    int i;

    start();
    rs64_perf_log_set_limit(4000);
    turn(1);
    for (i = 0; i < 500; i++) {
        frame();
    }
    check(!rs64_perf_on, "the timers stop with the file");
    snprintf(path, sizeof(path), "%s/performance.log", dir);
    check(stat(path, &st) == 0 && st.st_size <= 4000 && st.st_size > 3000, "it stops at the limit");
    check(strstr(log_text("performance.log"), "\nend full\n") != NULL, "and says why");
    check(count_files() == 1, "without starting another");
    turn(0);
    turn(1);
    frame();
    check(count_files() == 2, "turning it on again starts a new one");
    turn(0);
}

TEST(a_kill_loses_a_second_at_most) {
    int i;

    start();
    turn(1);
    for (i = 0; i < 130; i++) {
        frame();
    }
    check(count_lines(log_text("performance.log"), 'f') >= 60, "the file fills while the log runs");
    turn(0);
}

TEST(a_folder_that_cannot_be_made_is_tried_once) {
    unsigned generation;

    start();
    rs64_perf_log_set_dir("/proc/rs64_no_such_dir");
    turn(1);
    frame();
    generation = rs64_settings_generation();
    frame();
    check(!rs64_perf_on, "no file, no timers");
    check(rs64_settings_generation() == generation, "the setting is left alone");
    turn(0);
}

TEST(the_default_folder_only_fills_a_gap) {
    char logs[96];
    struct stat st;

    start();
    rs64_perf_log_default_dir("/proc/rs64_no_such_dir");
    turn(1);
    turn(0);
    check(count_files() == 1, "a folder already set stays");
    rs64_perf_log_set_dir(NULL);
    rs64_perf_log_default_dir(dir);
    turn(1);
    turn(0);
    snprintf(logs, sizeof(logs), "%s/logs/performance.log", dir);
    check(stat(logs, &st) == 0, "with none set it is logs in the save folder");
}

int main(void) {
    return rs64_test_run();
}
