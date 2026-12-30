#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "PR/ultratypes.h"
#include "../app_start.h"
#include "../audio/sink.h"
#include "../bottom/layout.h"
#include "../frame_rate.h"
#include "../gles/gles.h"
#include "../look_toggle.h"
#include "../mission_hooks.h"
#include "../os/host_clock.h"
#include "../os/os_internal.h"
#include "../os/si.h"
#include "../present.h"
#include "film.h"
#include "film_scene.h"
#include "film_spec.h"
#include "pad_save.h"
#include "rs64_native.h"

#ifdef _WIN32
#define PIPE_MODE "wb"
#else
#define PIPE_MODE "w"
#endif

#define SECOND_NS 1000000000LL
#define FILM_RATE 60
#define FAILED 1
#define EARLY_FRAMES 15
#define EARLY_SECONDS 1.0

struct Picture {
    FILE *pipe;
    u8 *pixels;
    size_t size;
};

static struct Rs64FilmSpec spec;
static struct Rs64PadSave save;
static pthread_mutex_t save_lock = PTHREAD_MUTEX_INITIALIZER;
static struct Picture screen;
static struct Picture bottom;
static FILE *film_log;
static int (*next_option)(const char *name, const char *value);
static void (*next_step)(int frame);
static int (*next_fresh)(OSContPad *pad);
static int filming;
static int mission_frame;
static int steps;
static int saving;
static int milestone_seen;
static long long milestone_ns;
static long long began_ns;
static int width;
static int height;
static int shots;
static long out_frames;

int rs64_film_frame(void) {
    return __atomic_load_n(&mission_frame, __ATOMIC_ACQUIRE);
}

static void stop(const char *what, const char *which) {
    fprintf(stderr, "rs64: film: %s%s\n", what, which);
    rs64_exit(FAILED);
}

static void open_picture(struct Picture *p, const char *command, int w, int h) {
    char line[RS64_FILM_COMMAND];

    p->size = (size_t)w * h * 4;
    p->pixels = malloc(p->size);
    p->pipe = p->pixels != NULL && rs64_film_command(line, sizeof(line), command, w, h) ? popen(line, PIPE_MODE) : NULL;
    if (p->pipe == NULL) {
        stop("cannot run ", command);
    }
}

static void write_picture(struct Picture *p) {
    if (p->pipe != NULL && fwrite(p->pixels, 1, p->size, p->pipe) != p->size) {
        stop("the video program stopped", "");
    }
}

static void close_picture(struct Picture *p) {
    if (p->pipe != NULL && pclose(p->pipe) != 0) {
        stop("the video program failed", "");
    }
}

static int due(int frames_early, double seconds_early) {
    if (spec.start == RS64_FILM_MISSION) {
        return rs64_film_frame() >= spec.from - frames_early && steps > 0;
    }
    return __atomic_load_n(&milestone_seen, __ATOMIC_ACQUIRE) &&
           (double)(rs64_host_now_ns() - milestone_ns) / SECOND_NS >= spec.after - seconds_early;
}

static void get_ready(void) {
    rs64_host_clock_slow(spec.slow);
    rs64_gles_size(&width, &height);
    open_picture(&screen, spec.video, width, height);
    if (spec.bottom[0] != '\0') {
        open_picture(&bottom, spec.bottom, RS64_BOTTOM_W, RS64_BOTTOM_H);
    }
    film_log = fopen(spec.log, "w");
    if (film_log == NULL) {
        stop("cannot write ", spec.log);
    }
}

static void fill_until(long frame) {
    while (out_frames < frame && out_frames < spec.frames) {
        write_picture(&screen);
        write_picture(&bottom);
        out_frames++;
    }
}

static void finish(void) {
    fclose(film_log);
    close_picture(&screen);
    close_picture(&bottom);
    printf("film: %ld frames\n", out_frames);
    fflush(stdout);
    rs64_exit(0);
}

static void read_pictures(Rs64GlesTarget *bottom_target) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, rs64_gles_framebuffer());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, screen.pixels);
    if (bottom.pipe != NULL && bottom_target != NULL) {
        rs64_gles_target_read_rgba(bottom_target, bottom.pixels);
    }
}

static void film_picture(Rs64GlesTarget *bottom_target) {
    long at;
    int i;

    if (screen.pipe == NULL) {
        if (!due(EARLY_FRAMES, EARLY_SECONDS)) {
            return;
        }
        get_ready();
    }
    if (shots == 0) {
        if (!due(0, 0)) {
            return;
        }
        began_ns = rs64_host_now_ns();
    }
    at = spec.each ? shots : (long)((rs64_host_now_ns() - began_ns) * FILM_RATE / SECOND_NS);
    if (shots > 0) {
        fill_until(at);
    }
    if (out_frames >= spec.frames) {
        finish();
    }
    read_pictures(bottom_target);
    fprintf(film_log, "%ld %d %d %lu\n", at, rs64_film_frame(), __atomic_load_n(&steps, __ATOMIC_ACQUIRE),
            rs64_audio_sink_written());
    shots++;
    for (i = 0; i < spec.switch_count; i++) {
        if (spec.switches[i] == shots) {
            rs64_look_toggle_input(1, 0);
            rs64_look_toggle_input(0, 0);
        }
    }
}

static void shown(Rs64GlesTarget *bottom_target) {
    rs64_host_clock_hold(1);
    film_picture(bottom_target);
    rs64_host_clock_hold(0);
}

static void mission_step(int frame) {
    __atomic_add_fetch(&steps, 1, __ATOMIC_ACQ_REL);
    __atomic_store_n(&mission_frame, frame, __ATOMIC_RELEASE);
    if (next_step != NULL) {
        next_step(frame);
    }
}

static int save_pad(OSContPad *pad) {
    if (next_fresh != NULL) {
        next_fresh(pad);
    }
    pthread_mutex_lock(&save_lock);
    if (saving) {
        rs64_pad_save_add(&save, pad, rs64_frame_rate_fixed_retraces());
    }
    pthread_mutex_unlock(&save_lock);
    return 0;
}

static void end_saving(void) {
    pthread_mutex_lock(&save_lock);
    if (saving) {
        rs64_pad_save_end(&save);
        saving = 0;
        save.out = NULL;
    }
    pthread_mutex_unlock(&save_lock);
}

static void milestone(const char *name) {
    if (save.out != NULL && strcmp(name, "mission_start") == 0 && !saving) {
        rs64_pad_save_begin(&save);
        next_fresh = rs64_cont_fresh_hook;
        rs64_cont_fresh_hook = save_pad;
        saving = 1;
    }
    if (saving && strcmp(name, "mission_end") == 0) {
        end_saving();
        rs64_cont_fresh_hook = next_fresh;
    }
    if (filming && spec.start == RS64_FILM_MILESTONE && !milestone_seen && strcmp(name, spec.milestone) == 0) {
        rs64_host_clock_slow(1);
        milestone_ns = rs64_host_now_ns();
        __atomic_store_n(&milestone_seen, 1, __ATOMIC_RELEASE);
    }
}

static int read_spec(const char *path) {
    static char text[4 * RS64_FILM_COMMAND];
    char err[256];
    FILE *f = fopen(path, "rb");
    size_t n;

    if (f == NULL) {
        fprintf(stderr, "rs64: cannot read %s\n", path);
        return 0;
    }
    n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';
    if (!rs64_film_parse(&spec, text, err, sizeof(err))) {
        fprintf(stderr, "rs64: %s: %s\n", path, err);
        return 0;
    }
    return 1;
}

static int start_film(const char *path) {
    char fast[8];

    if (path == NULL || !read_spec(path)) {
        return -1;
    }
    snprintf(fast, sizeof(fast), "%d", spec.fast);
    rs64_host_clock_set_speed(fast);
    filming = 1;
    next_step = rs64_mission_step_hook;
    rs64_mission_step_hook = mission_step;
    rs64_milestone_hook = milestone;
    rs64_present_shown_hook = shown;
    rs64_hide(RS64_HIDE_DEMO_TEXT | (spec.quiet ? RS64_HIDE_MUSIC : 0));
    if (spec.moves || spec.names) {
        rs64_film_scene_install(&spec.camera, spec.from, spec.names);
    }
    return 2;
}

static int start_saving(const char *path) {
    save.out = path == NULL ? NULL : fopen(path, "w");
    if (save.out == NULL) {
        fprintf(stderr, "rs64: cannot write %s\n", path == NULL ? "nothing" : path);
        return -1;
    }
    rs64_fixed_step_set(1);
    rs64_milestone_hook = milestone;
    atexit(end_saving);
    return 2;
}

static int option(const char *name, const char *value) {
    if (strcmp(name, "--film") == 0) {
        return start_film(value);
    }
    if (strcmp(name, "--save-input") == 0) {
        return start_saving(value);
    }
    return next_option == NULL ? 0 : next_option(name, value);
}

void rs64_film_install(void) {
    next_option = rs64_option_hook;
    rs64_option_hook = option;
}
