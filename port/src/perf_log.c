#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "device_stats.h"
#include "perf.h"
#include "perf_log.h"
#include "settings.h"

#define SECOND_NS 1000000000LL
#define DEFAULT_LIMIT (32L * 1024 * 1024)
#define END_FULL "end full\n"
#define LINE 2048

void (*rs64_perf_log_scene)(Rs64PerfScene *out);

static const char *const activity_names[RS64_ACTIVITIES] = {"other", "flying", "paused", "cutscene", "menu"};
static const enum Rs64PerfStage stages[] = {
    RS64_PERF_GAME,   RS64_PERF_INTERPRET,    RS64_PERF_GL_SUBMIT, RS64_PERF_AUDIO,
    RS64_PERF_BOTTOM, RS64_PERF_PRESENT_WAIT, RS64_PERF_SWAP,
};
static const enum Rs64PerfStage threads[] = {RS64_PERF_GAME, RS64_PERF_INTERPRET, RS64_PERF_GL_SUBMIT, RS64_PERF_AUDIO};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static char folder[1024];
static long limit = DEFAULT_LIMIT;
static int following;
static FILE *file;
static long written;
static long long begun_ns;
static long long tick_ns;
static unsigned settings_seen;
static Rs64PerfScene scene_seen;
static int first;

static unsigned device_seen;

static void finish(const char *end) {
    fputs(end, file);
    fclose(file);
    file = NULL;
    rs64_perf_log_stages(0);
}

static void put(const char *line, size_t n) {
    if (file == NULL) {
        return;
    }
    if (written + (long)n + (long)strlen(END_FULL) > limit) {
        finish(END_FULL);
        return;
    }
    fwrite(line, 1, n, file);
    written += (long)n;
}

__attribute__((format(printf, 3, 4))) static void add(char *line, size_t *at, const char *format, ...) {
    __builtin_va_list args;
    int n;

    __builtin_va_start(args, format);
    n = vsnprintf(line + *at, LINE - *at, format, args);
    __builtin_va_end(args);
    if (n > 0) {
        *at = *at + (size_t)n < LINE ? *at + (size_t)n : LINE - 1;
    }
}

static int path_of(char *out, size_t size, int number) {
    int n = number == 1 ? snprintf(out, size, "%s/performance.log", folder)
                        : snprintf(out, size, "%s/performance_%d.log", folder, number);
    return n < (int)size;
}

static FILE *open_new(void) {
    char newest[1100];
    char second[1100];
    char third[1100];

    if (folder[0] == '\0') {
        errno = ENOENT;
        return NULL;
    }
    if (!path_of(newest, sizeof(newest), 1) || !path_of(second, sizeof(second), 2) ||
        !path_of(third, sizeof(third), 3)) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    if (mkdir(folder, 0700) != 0 && errno != EEXIST) {
        return NULL;
    }
    rename(second, third);
    rename(newest, second);
    return fopen(newest, "wb");
}

static void write_head(void) {
    char line[LINE];
    char when[32] = "-";
    size_t at = 0;
    time_t t = time(NULL);
    struct tm parts;
    size_t i;

    if (localtime_r(&t, &parts) != NULL) {
        strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &parts);
    }
    add(line, &at, "rs64-performance-log 1\nstart %s\ncolumns time_ms frame_us", when);
    for (i = 0; i < COUNT(stages); i++) {
        add(line, &at, " %s_us", rs64_perf_stage_name(stages[i]));
    }
    for (i = 0; i < COUNT(threads); i++) {
        add(line, &at, " core_%s", rs64_perf_stage_name(threads[i]));
    }
    add(line, &at, " gpu_us");
    for (i = 0; i < RS64_PERF_COUNTERS; i++) {
        add(line, &at, " %s", rs64_perf_counter_name((enum Rs64PerfCounter)i));
    }
    add(line, &at, "\ndevice_columns gpu_load gpu_mhz gpu_max_mhz cpu_mhz cpu_max_mhz temp_tenths app_mb used_mb total_mb"
                   " battery_percent gpu_mb\n");
    put(line, at);
}

static void begin(long long now_ns) {
    Rs64DeviceStats before;

    file = open_new();
    if (file == NULL) {
        fprintf(stderr, "rs64: no performance log in %s: %s\n", folder[0] != '\0' ? folder : "(no folder)",
                strerror(errno));
        return;
    }
    written = 0;
    begun_ns = now_ns;
    tick_ns = now_ns;
    first = 1;
    rs64_perf_log_stages(1);
    device_seen = rs64_device_stats_latest(&before);
    write_head();
}

static void write_settings(void) {
    char line[LINE];
    size_t at = 0;
    int i;

    add(line, &at, "s");
    for (i = 0; i < RS64_SET_COUNT; i++) {
        Rs64Setting s = (Rs64Setting)i;
        int effect = s > RS64_SET_LOOK && s < RS64_SET_BOTTOM_LOGO;
        int value = effect ? rs64_look_value(s) : rs64_settings_get(s);
        add(line, &at, " %s=%s", rs64_settings_key(s), rs64_settings_value_name(s, value));
    }
    add(line, &at, "\n");
    put(line, at);
}

static void write_changes(void) {
    unsigned generation = rs64_settings_generation();
    Rs64PerfScene scene;

    if (first || generation != settings_seen) {
        settings_seen = generation;
        write_settings();
    }
    if (rs64_perf_log_scene != NULL) {
        rs64_perf_log_scene(&scene);
        if (first || scene.level != scene_seen.level || scene.activity != scene_seen.activity) {
            char line[LINE];
            size_t at = 0;

            scene_seen = scene;
            add(line, &at, "v level=%d activity=%s\n", scene.level, activity_names[scene.activity]);
            put(line, at);
        }
    }
    first = 0;
}

static void write_device(long long now_ns) {
    Rs64DeviceStats s;
    unsigned sequence = rs64_device_stats_latest(&s);
    char line[LINE];
    size_t at = 0;
    size_t i;

    rs64_device_stats_ask(now_ns);
    if (sequence == device_seen) {
        return;
    }
    device_seen = sequence;
    if (s.has_battery) {
        add(line, &at, "b %d %d %d\n", s.battery.milliamps, s.battery.millivolts, s.battery.plugged);
    }
    {
        const int values[] = {s.gpu_load,    s.gpu_mhz, s.gpu_max_mhz, s.cpu_mhz,  s.cpu_max_mhz,
                              s.temp_tenths, s.app_mb,  s.used_mb,     s.total_mb, s.has_battery ? s.battery.percent : -1,
                              s.gpu_mb};

        add(line, &at, "d");
        for (i = 0; i < COUNT(values); i++) {
            add(line, &at, values[i] >= 0 ? " %d" : " -", values[i]);
        }
    }
    add(line, &at, "\n");
    put(line, at);
}

static void write_frame(long long now_ns, long long frame_ns, const struct Rs64PerfFrame *f) {
    char line[LINE];
    size_t at = 0;
    size_t i;

    add(line, &at, "f %lld %lld", (now_ns - begun_ns) / 1000000, frame_ns / 1000);
    for (i = 0; i < COUNT(stages); i++) {
        add(line, &at, " %lld", f->stage_ns[stages[i]] / 1000);
    }
    for (i = 0; i < COUNT(threads); i++) {
        if (f->core[threads[i]] >= 0) {
            add(line, &at, " %d", f->core[threads[i]]);
        } else {
            add(line, &at, " -");
        }
    }
    if (f->gpu_samples > 0) {
        add(line, &at, " %lld", f->gpu_ns / (long long)f->gpu_samples / 1000);
    } else {
        add(line, &at, " -");
    }
    for (i = 0; i < RS64_PERF_COUNTERS; i++) {
        add(line, &at, " %llu", f->counter[i]);
    }
    add(line, &at, "\n");
    put(line, at);
}

void rs64_perf_log_set_dir(const char *dir) {
    folder[0] = '\0';
    if (dir != NULL && strlen(dir) < sizeof(folder)) {
        strcpy(folder, dir);
    }
}

void rs64_perf_log_default_dir(const char *save_dir) {
    char dir[sizeof(folder)];

    if (folder[0] == '\0' && snprintf(dir, sizeof(dir), "%s/logs", save_dir) < (int)sizeof(dir)) {
        rs64_perf_log_set_dir(dir);
    }
}

void rs64_perf_log_set_limit(long bytes) {
    limit = bytes > 0 ? bytes : DEFAULT_LIMIT;
}

void rs64_perf_log_frame(long long now_ns, long long frame_ns) {
    int on = rs64_settings_get(RS64_SET_PERFORMANCE_LOG);

    if (on != following) {
        following = on;
        if (on) {
            begin(now_ns);
        } else if (file != NULL) {
            finish("end off\n");
        }
        return;
    }
    if (file == NULL) {
        return;
    }
    write_changes();
    write_frame(now_ns, frame_ns, rs64_perf_last());
    if (file != NULL && now_ns >= tick_ns) {
        tick_ns = now_ns + SECOND_NS;
        write_device(now_ns);
        if (file != NULL) {
            fflush(file);
        }
    }
}
