#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_pause.h"
#include "bottom/layout.h"
#include "bottom/page.h"
#include "bottom/placement.h"
#include "fast_cores.h"
#include "frame_stats.h"
#include "perf_log.h"
#include "perf.h"
#include "performance.h"
#include "gfx/dome.h"
#include "gles/gles.h"
#include "land.h"
#include "lifecycle.h"
#include "overlay.h"
#include "panel.h"
#include "png.h"
#include "present.h"
#include "rs64_native.h"
#include "settings.h"
#include "text_entry.h"
#include "sun.h"
#include "trench.h"
#include "lamps.h"
#include "new_buildings.h"
#include "new_ships.h"
#include "water.h"
#include "widescreen.h"
#include "window_text.h"

#ifdef RS64_HAVE_SDL2
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <SDL.h>
#ifdef _WIN32
#include <SDL_syswm.h>

#include "windows/drag.h"
#endif
#endif

#define SLOTS 2
#define QUEUE 32
#define WINDOW_WIDTH 960
#define WINDOW_HEIGHT 720
#define LOST_WAIT_MS 250
#define REBUILD_RETRY_MS 100
#define DISPLAY_PERIOD_NS (1000000000LL / 60)
#define BLOCKING_SWAP_NS (DISPLAY_PERIOD_NS / 4)
#define TRUSTED_SWAPS 30
#define BLOCKING_RUN 3
#define PROBE_NS 500000000LL
#define SLEEP_BOUND_NS 100000000LL
#define PERFORMANCE_PAGE_NS 500000000LL

enum { ITEM_DRAW, ITEM_SHOW, ITEM_RUN };

typedef struct {
    int (*fn)(void *arg);
    void *arg;
    int result;
    int done;
} Run;

typedef struct {
    int kind;
    int slot;
    Run *run;
    int ends_run;
} Item;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int running_mode = RS64_PRESENT_HEADLESS;
static int started;
static int start_result;
static int requested_mode;
static int fixed_width;
static int fixed_height;
static Rs64GfxFrame slots[SLOTS];
static int slot_busy[SLOTS];
static Item queue[QUEUE];
static int queue_head;
static int queue_count;
static u32 presented;
static const char *exit_screenshot;
static u32 frames_sent;
static u32 frames_submitted;
static u32 exit_frame;
static int surface_lost;
static int surface_released;
static long long last_show_ns;
static long long render_ns;
static int paused_since_show;
static Rs64FrameStats stats;
static int have_stats;
static int context_up;
static int bottom_on;
static int bottom_surface;
static int bottom_lost;
static unsigned int bottom_request;
static unsigned int bottom_handled;
static const char *bottom_shot;
static Rs64BottomLatest bottom_latest;
static Rs64BottomBuild bottom_build;
static Rs64GlesTarget *bottom_target;
static Rs64GfxFrame bottom_frame;
static Rs64BottomState bottom_state;
static u32 bottom_sequence;
static unsigned int bottom_generation;
static unsigned int bottom_settings;
static int bottom_drawn;
static long long bottom_drawn_ns;
static int bottom_blit;
static const Rs64BottomSurfaceOps *bottom_ops;
static void *bottom_pending;
static void *bottom_opened;
static void *bottom_failed;
static long long bottom_ns;
static long long bottom_worst_ns;
static int bottom_shows;
static int paced;
static void (*pace_frame)(long long ns);
static long long next_idle_ns;
static int swap_trust;
static int blocking_run;

void (*rs64_present_show_hook)(int event);

static void tell(int event) {
    if (rs64_present_show_hook != NULL) {
        rs64_present_show_hook(event);
    }
}

static int bottom_available_locked(void) {
    return context_up && !bottom_lost && bottom_latest != NULL && bottom_build != NULL &&
           (bottom_shot != NULL || (bottom_on && (bottom_surface || bottom_opened != NULL)));
}

static void *bottom_wanted_locked(void) {
    return bottom_lost || bottom_ops == NULL ? NULL : bottom_pending;
}

static int bottom_work_locked(void) {
    void *want = bottom_wanted_locked();

    if (bottom_handled != bottom_request) {
        return 1;
    }
    if (bottom_opened != NULL && bottom_opened != want) {
        return 1;
    }
    return want != NULL && want != bottom_opened && want != bottom_failed && !surface_released;
}

static void bottom_placement_locked(void) {
    rs64_placement_bottom_available(bottom_available_locked());
}

static void bottom_request_locked(void) {
    bottom_request++;
    bottom_placement_locked();
    pthread_cond_broadcast(&changed);
}

static int work_waiting(unsigned int unused) {
    return queue_count != 0 || surface_lost != surface_released || bottom_work_locked();
}

static int surface_let_go_done(unsigned int unused) {
    return !surface_lost || surface_released;
}

static int bottom_handled_since(unsigned int request) {
    return (int)(bottom_handled - request) >= 0;
}

static long long now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

#ifdef RS64_HAVE_SDL2
static SDL_Window *window;
static SDL_GLContext window_context;

#ifdef __ANDROID__
#define WINDOW_FLAGS (SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN)
#else
#define WINDOW_FLAGS (SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE)
#endif

#ifndef __ANDROID__
static void bottom_window_open(void);
#endif

static int interval_set = -1;

static void follow_interval(void) {
    int want;

    pthread_mutex_lock(&lock);
    want = paced;
    pthread_mutex_unlock(&lock);
    if (window != NULL && want != interval_set && SDL_GL_MakeCurrent(window, window_context) == 0) {
        SDL_GL_SetSwapInterval(want);
        interval_set = want;
    }
}

static int window_shown(int event) {
    if (event == SDL_WINDOWEVENT_MINIMIZED || event == SDL_WINDOWEVENT_HIDDEN) {
        return 0;
    }
    return event == SDL_WINDOWEVENT_RESTORED || event == SDL_WINDOWEVENT_SHOWN || event == SDL_WINDOWEVENT_MAXIMIZED ? 1 : -1;
}

static int window_open(void) {
    SDL_SetHint(SDL_HINT_VIDEO_X11_FORCE_EGL, "1");
    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "rs64: no window: %s\n", SDL_GetError());
        return 0;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    window = SDL_CreateWindow("Rogue Squadron", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, WINDOW_WIDTH,
                              WINDOW_HEIGHT, WINDOW_FLAGS);
    window_context = window != NULL ? SDL_GL_CreateContext(window) : NULL;
    if (window_context == NULL || SDL_GL_MakeCurrent(window, window_context) != 0) {
        fprintf(stderr, "rs64: no window: %s\n", SDL_GetError());
        if (window != NULL) {
            SDL_DestroyWindow(window);
            window = NULL;
        }
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return 0;
    }
    SDL_GL_SetSwapInterval(0);
#ifndef __ANDROID__
    bottom_window_open();
#endif
    return 1;
}

void rs64_present_bottom_blit(unsigned int framebuffer, int width, int height, int w, int h) {
    int x;
    int y;
    int vw;
    int vh;

    rs64_viewport_fit(w, h, width, height, &x, &y, &vw, &vh);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBlitFramebuffer(0, 0, width, height, x, y, x + vw, y + vh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
}

#ifndef __ANDROID__
static SDL_Window *bottom_window;
static unsigned int bottom_interval_generation;

static void bottom_window_open(void) {
    int on;

    pthread_mutex_lock(&lock);
    on = bottom_on;
    pthread_mutex_unlock(&lock);
    if (!on) {
        return;
    }
    bottom_window = SDL_CreateWindow("Rogue Squadron 64 (bottom)", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                     RS64_BOTTOM_W / 2, RS64_BOTTOM_H / 2,
                                     SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (bottom_window != NULL && SDL_GL_MakeCurrent(bottom_window, window_context) != 0) {
        SDL_DestroyWindow(bottom_window);
        bottom_window = NULL;
    }
    if (bottom_window == NULL) {
        fprintf(stderr, "rs64: no bottom window, using one screen: %s\n", SDL_GetError());
        SDL_GL_MakeCurrent(window, window_context);
        return;
    }
    SDL_GL_SetSwapInterval(0);
    bottom_interval_generation = rs64_gles_generation();
    SDL_GL_MakeCurrent(window, window_context);
    pthread_mutex_lock(&lock);
    bottom_surface = 1;
    pthread_mutex_unlock(&lock);
}

static void bottom_window_blit(void) {
    int w;
    int h;

    if (bottom_window == NULL || bottom_target == NULL || !bottom_blit) {
        return;
    }
    if (SDL_GL_MakeCurrent(bottom_window, window_context) != 0) {
        return;
    }
    if (bottom_interval_generation != rs64_gles_generation()) {
        SDL_GL_SetSwapInterval(0);
        bottom_interval_generation = rs64_gles_generation();
    }
    SDL_GL_GetDrawableSize(bottom_window, &w, &h);
    rs64_present_bottom_blit(rs64_gles_target_framebuffer(bottom_target), RS64_BOTTOM_W, RS64_BOTTOM_H, w, h);
    SDL_GL_SwapWindow(bottom_window);
    SDL_GL_MakeCurrent(window, window_context);
    bottom_blit = 0;
}

static void bottom_window_close(void) {
    SDL_Window *closed = bottom_window;

    bottom_window = NULL;
    pthread_mutex_lock(&lock);
    bottom_surface = 0;
    bottom_request_locked();
    pthread_mutex_unlock(&lock);
    SDL_DestroyWindow(closed);
}

static void bottom_window_event(int event) {
    if (window_shown(event) == 0) {
        rs64_present_bottom_surface_lost();
    } else if (window_shown(event) == 1) {
        rs64_present_bottom_surface_restored();
    } else if (event == SDL_WINDOWEVENT_EXPOSED || event == SDL_WINDOWEVENT_SIZE_CHANGED) {
        bottom_blit = 1;
    }
}
#endif

static void window_text_draw(int w, int h, int tw, int th) {
    static Rs64GfxFrame text;

    rs64_window_text_build(&text, rs64_overlay_on() && have_stats ? &stats : NULL, w, h, tw, th);
    if (text.draw_count != 0) {
        rs64_gles_draw_frame_over(&text, w, h);
    }
}

static int window_present(int timed) {
    void (*frame)(long long ns);
    long long start;
    long long now;
    int w;
    int h;
    int tw;
    int th;
    int x;
    int y;
    int vw;
    int vh;

    if (window == NULL || !rs64_present_surface_ok()) {
        return 0;
    }
    SDL_GL_GetDrawableSize(window, &w, &h);
    rs64_gles_size(&tw, &th);
    rs64_viewport_target(w, h, rs64_settings_get(RS64_SET_WIDESCREEN), tw, th, &x, &y, &vw, &vh);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, rs64_gles_framebuffer());
    rs64_gles_window_bind();
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBlitFramebuffer(0, 0, tw, th, x, y, x + vw, y + vh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    window_text_draw(w, h, tw, th);
    if (timed) {
        tell(RS64_SHOW_SWAP);
        rs64_perf_begin(RS64_PERF_SWAP);
    }
    start = now_ns();
    SDL_GL_SwapWindow(window);
    if (timed) {
        rs64_perf_end(RS64_PERF_SWAP);
    }
    now = now_ns();
    if (timed) {
        tell(RS64_SHOW_SWAPPED);
    }
    if (!timed && now - start >= BLOCKING_SWAP_NS) {
        blocking_run++;
        if (blocking_run >= BLOCKING_RUN) {
            swap_trust = TRUSTED_SWAPS;
        }
    } else if (!timed) {
        blocking_run = 0;
        if (swap_trust > 0) {
            swap_trust--;
        }
    }
    pthread_mutex_lock(&lock);
    frame = paced && swap_trust > 0 ? pace_frame : NULL;
    pthread_mutex_unlock(&lock);
    next_idle_ns = now + (swap_trust > 0 ? DISPLAY_PERIOD_NS * 3 / 5 : PROBE_NS);
    if (frame != NULL) {
        frame(now);
    }
    return 1;
}

static void ask_for_pause_menu(void) {
    if (!rs64_panel_open()) {
        rs64_app_pause_request();
    }
}

void rs64_present_window_event(int event) {
    if (window_shown(event) == 0) {
        rs64_present_surface_lost();
        ask_for_pause_menu();
        rs64_game_request_pause(1);
    } else if (window_shown(event) == 1) {
        rs64_present_surface_restored();
        rs64_game_request_pause(rs64_panel_open());
    }
}

static int surface_take(void) {
    if (window == NULL) {
        return 1;
    }
    if (SDL_GL_MakeCurrent(window, window_context) == 0 && eglGetCurrentContext() != EGL_NO_CONTEXT &&
        eglGetCurrentContext() == (EGLContext)window_context) {
        return 1;
    }
    fprintf(stderr, "rs64: the GL context was lost (%s), rebuilding it\n", SDL_GetError());
    SDL_GL_MakeCurrent(window, NULL);
    if (window_context != NULL) {
        SDL_GL_DeleteContext(window_context);
    }
    window_context = SDL_GL_CreateContext(window);
    if (window_context == NULL || SDL_GL_MakeCurrent(window, window_context) != 0) {
        fprintf(stderr, "rs64: could not rebuild the GL context: %s\n", SDL_GetError());
        return 0;
    }
    interval_set = -1;
    rs64_gles_context_lost();
    return 1;
}

static void surface_let_go(void) {
    if (window != NULL) {
        SDL_GL_MakeCurrent(window, NULL);
    }
}

void rs64_present_app_event(unsigned int type) {
    if (type == SDL_APP_WILLENTERBACKGROUND) {
        rs64_present_surface_lost();
        rs64_game_hush();
        ask_for_pause_menu();
        rs64_game_request_pause(1);
    } else if (type == SDL_APP_DIDENTERFOREGROUND) {
        rs64_present_surface_restored();
        rs64_game_request_pause(rs64_panel_open());
    }
}

int rs64_present_event_goes_to(unsigned int type, int event, unsigned int id, unsigned int main_id,
                               unsigned int bottom_id) {
    if (type == SDL_QUIT) {
        return RS64_EVENT_QUIT;
    }
    if (type != SDL_WINDOWEVENT) {
        return RS64_EVENT_NONE;
    }
    if (id == main_id) {
        return event == SDL_WINDOWEVENT_CLOSE ? RS64_EVENT_QUIT : RS64_EVENT_MAIN;
    }
    if (bottom_id != 0 && id == bottom_id) {
        return event == SDL_WINDOWEVENT_CLOSE ? RS64_EVENT_CLOSE_BOTTOM : RS64_EVENT_BOTTOM;
    }
    return RS64_EVENT_NONE;
}

static void window_events(void) {
#ifndef __ANDROID__
    SDL_Event e;

    if (window == NULL) {
        return;
    }
    while (SDL_PollEvent(&e)) {
        rs64_text_entry_event(&e);
        switch (rs64_present_event_goes_to(e.type, e.window.event, e.window.windowID, SDL_GetWindowID(window),
                                           bottom_window != NULL ? SDL_GetWindowID(bottom_window) : 0)) {
            case RS64_EVENT_QUIT:
                rs64_exit(0);
                break;
            case RS64_EVENT_MAIN:
                rs64_present_window_event(e.window.event);
                break;
            case RS64_EVENT_BOTTOM:
                bottom_window_event(e.window.event);
                break;
            case RS64_EVENT_CLOSE_BOTTOM:
                bottom_window_close();
                break;
        }
    }
    rs64_text_entry_follow();
#endif
}

static void panel_tick(void) {
    if (!rs64_panel_open()) {
        return;
    }
    rs64_input_panel();
    window_present(0);
}

static void idle_frame(void) {
    if (!rs64_panel_open() && now_ns() < next_idle_ns) {
        return;
    }
    if (rs64_panel_open()) {
        rs64_input_panel();
    }
    if (!window_present(0)) {
        next_idle_ns = now_ns() + DISPLAY_PERIOD_NS;
    }
}

static int idle_kind(int pausing) {
    void (*frame)(long long ns) = paced ? pace_frame : NULL;

    return rs64_present_idle_kind(window != NULL && paced, frame != NULL, rs64_panel_open(), pausing);
}
#endif

long long rs64_present_idle_wait_ns(int kind, long long to_next_idle_ns) {
    if (kind == RS64_IDLE_POLL) {
        return 16 * 1000 * 1000;
    }
    if (kind == RS64_IDLE_SLEEP) {
        return SLEEP_BOUND_NS;
    }
    if (kind == RS64_IDLE_TICK || to_next_idle_ns > DISPLAY_PERIOD_NS) {
        return DISPLAY_PERIOD_NS;
    }
    return to_next_idle_ns > 0 ? to_next_idle_ns : 0;
}

static void deadline_after(struct timespec *until, long long wait) {
    clock_gettime(CLOCK_REALTIME, until);
    until->tv_sec += wait / 1000000000LL;
    until->tv_nsec += wait % 1000000000LL;
    if (until->tv_nsec >= 1000000000L) {
        until->tv_sec++;
        until->tv_nsec -= 1000000000L;
    }
}

static int wait_locked(int (*done)(unsigned int arg), unsigned int arg, long long wait) {
    struct timespec until;

    deadline_after(&until, wait);
    while (!done(arg)) {
        if (pthread_cond_timedwait(&changed, &lock, &until) == ETIMEDOUT) {
            return done(arg);
        }
    }
    return 1;
}

static void wait_let_go_locked(int (*done)(unsigned int arg), unsigned int arg, const char *what) {
    pthread_cond_broadcast(&changed);
    if (running_mode != RS64_PRESENT_HEADLESS && !pthread_equal(pthread_self(), thread) &&
        !wait_locked(done, arg, LOST_WAIT_MS * 1000000LL)) {
        fprintf(stderr, "rs64: the present thread did not let go of the %s within %d ms\n", what, LOST_WAIT_MS);
    }
}

int rs64_present_idle_kind(int paced_window, int feeds, int panel_open, int pausing) {
    if (!paced_window) {
        return RS64_IDLE_POLL;
    }
    if (feeds) {
        return RS64_IDLE_SWAP;
    }
    return panel_open || pausing ? RS64_IDLE_TICK : RS64_IDLE_SLEEP;
}

static int has_display(void) {
#ifndef RS64_HAVE_SDL2
    return 0;
#elif defined(__ANDROID__) || defined(_WIN32)
    return 1;
#else
    const char *x = getenv("DISPLAY");
    const char *wayland = getenv("WAYLAND_DISPLAY");
    return (x != NULL && x[0] != '\0') || (wayland != NULL && wayland[0] != '\0');
#endif
}

static void wanted_size(int *w, int *h) {
    int fw;
    int fh;
    int dw = 0;
    int dh = 0;
    int windowed = 0;

    pthread_mutex_lock(&lock);
    fw = fixed_width;
    fh = fixed_height;
    pthread_mutex_unlock(&lock);
#ifdef RS64_HAVE_SDL2
    if (window != NULL) {
        SDL_GL_GetDrawableSize(window, &dw, &dh);
        windowed = 1;
    }
#endif
    rs64_render_size_for(rs64_settings_get(RS64_SET_RESOLUTION), rs64_settings_get(RS64_SET_WIDESCREEN), fw, fh, windowed, dw, dh, w, h);
}

static void follow_supersampling(void) {
    rs64_gles_supersample_set(rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_ON);
}

static void follow_anti_aliasing(void) {
    static int applied;
    static unsigned seen;
    unsigned generation = rs64_settings_generation();

    if (applied && generation == seen) {
        return;
    }
    applied = 1;
    seen = generation;
    rs64_gles_msaa_set(rs64_settings_get(RS64_SET_ANTI_ALIASING));
}

static void follow_aspect(void) {
    int w;
    int h;
    int wide = rs64_settings_get(RS64_SET_WIDESCREEN) != RS64_WIDE_OFF;

    rs64_gles_size(&w, &h);
    if (wide && h > 0 && (long long)w * 3 > (long long)h * 4) {
        rs64_widescreen_set_current((float)w / (float)h);
    } else {
        wide = 0;
        rs64_widescreen_set_current(4.0f / 3.0f);
    }
    rs64_gles_set_widescreen(wide);
    rs64_widescreen_set_original_art(rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_ORIGINAL);
}

static void follow_texture_filter(void) {
    rs64_gles_set_sharp_textures(rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_SHARP);
}

static void follow_look(void) {
    int grading = rs64_look_value(RS64_SET_LOOK_GRADING);
    int glow = rs64_look_value(RS64_SET_LOOK_GLOW);
    int sky = rs64_look_value(RS64_SET_LOOK_SKY);
    int land = rs64_look_value(RS64_SET_LOOK_LAND);
    int lamps = rs64_look_value(RS64_SET_LOOK_LAMPS);
    int hills = rs64_look_value(RS64_SET_LOOK_HILLS);
    int trench = rs64_look_value(RS64_SET_LOOK_TRENCH);

    rs64_scene_marks_set(grading || glow != RS64_GLOW_OFF || sky);
    rs64_gles_set_grading(grading);
    rs64_gles_set_glow(glow);
    rs64_sky_set(sky);
    rs64_gles_set_land(land);
    rs64_gfx_ground = land ? rs64_land_tile : NULL;
    rs64_lamps_set(lamps);
    rs64_sun_camera_set(land || lamps || hills || trench);
    rs64_trench_set(trench);
    rs64_light_film = trench ? rs64_trench_sun : NULL;
    rs64_gles_set_hills(hills);
    rs64_water_mark_always(land);
    rs64_sun_set(rs64_gles_sun_works() ? rs64_look_value(RS64_SET_LOOK_SUN) : RS64_SUN_OFF);
    rs64_domes_set(rs64_look_remastered());
    rs64_buildings_set(rs64_look_value(RS64_SET_LOOK_BUILDINGS));
    rs64_ships_set(rs64_look_value(RS64_SET_LOOK_SHIPS) ? 1 + rs64_settings_get(RS64_SET_SHIP_DETAIL) : 0);
    rs64_water_set(rs64_look_value(RS64_SET_LOOK_WATER), rs64_look_value(RS64_SET_LOOK_SHINE));
}

static void warm_shaders(void) {
    static int warmed;
    static int warmed_sun;
    static int warmed_sky;
    static int warmed_land;
    static int warmed_lamps;
    static int warmed_buildings[2];
    static int warmed_dome;
    int sun = rs64_gles_sun_works() && (rs64_look_value(RS64_SET_LOOK_SUN) != RS64_SUN_OFF || rs64_look_value(RS64_SET_LOOK_HILLS));

    if ((rs64_look_value(RS64_SET_LOOK_BUILDINGS) || rs64_look_value(RS64_SET_LOOK_SHIPS)) && !warmed_buildings[sun]) {
        warmed_buildings[sun] = 1;
        rs64_gles_warm_buildings(sun);
    }
    if (rs64_look_remastered() && !warmed_dome) {
        warmed_dome = 1;
        rs64_gles_warm_dome();
    }
    if (!warmed || (sun && !warmed_sun)) {
        warmed = 1;
        warmed_sun = sun;
        rs64_gles_warm_shaders(sun);
    }
    if (rs64_look_value(RS64_SET_LOOK_SKY) && !warmed_sky) {
        warmed_sky = 1;
        rs64_gles_warm_sky();
    }
    if (rs64_look_value(RS64_SET_LOOK_LAND) && warmed_land != 1 + sun) {
        warmed_land = 1 + sun;
        rs64_gles_warm_land(sun);
    }
    if (rs64_look_value(RS64_SET_LOOK_LAMPS) && warmed_lamps != 1 + sun) {
        warmed_lamps = 1 + sun;
        rs64_gles_warm_lamps(sun);
    }
}

static void follow_size(void) {
    int w;
    int h;
    int cw;
    int ch;

    if (!rs64_present_surface_ok()) {
        return;
    }
    wanted_size(&w, &h);
    rs64_gles_size(&cw, &ch);
    if (w != cw || h != ch || rs64_gles_framebuffer() == 0) {
        rs64_gles_target_init(w, h);
    }
    follow_supersampling();
    follow_anti_aliasing();
    follow_aspect();
    follow_texture_filter();
    follow_look();
}

static int open_context(int mode) {
    int w;
    int h;

#ifdef RS64_HAVE_SDL2
    if (mode == RS64_PRESENT_WINDOW && window_open()) {
        wanted_size(&w, &h);
        return rs64_gles_target_init(w, h) == 0 ? RS64_PRESENT_WINDOW : RS64_PRESENT_HEADLESS;
    }
#endif
    wanted_size(&w, &h);
    return rs64_gles_offscreen_init(w, h) == 0 ? RS64_PRESENT_OFFSCREEN : RS64_PRESENT_HEADLESS;
}

static int write_png(const char *path, Rs64GlesTarget *target, int w, int h) {
    u8 *rgba = malloc((size_t)w * h * 4);
    int r;

    if (rgba == NULL) {
        return -1;
    }
    if (target != NULL) {
        rs64_gles_target_read_rgba(target, rgba);
    } else {
        rs64_gles_read_rgba(rgba);
    }
    r = rs64_png_write(path, rgba, w, h);
    free(rgba);
    return r;
}

static int write_screenshot(void *path) {
    int w;
    int h;

    rs64_gles_size(&w, &h);
    return write_png(path, NULL, w, h);
}

static int performance_page_due(void) {
    return bottom_state.in_mission && bottom_state.page == RS64_PAGE_PERFORMANCE &&
           now_ns() - bottom_drawn_ns >= PERFORMANCE_PAGE_NS;
}

static int bottom_refresh(void) {
    unsigned int settings = rs64_settings_generation();
    Rs64BottomLatest latest;
    Rs64BottomBuild build;

    pthread_mutex_lock(&lock);
    latest = bottom_latest;
    build = bottom_build;
    pthread_mutex_unlock(&lock);
    if (latest == NULL || build == NULL) {
        return -1;
    }
    if (bottom_target == NULL) {
        bottom_target = rs64_gles_target_create(RS64_BOTTOM_W, RS64_BOTTOM_H);
        if (bottom_target == NULL) {
            return -1;
        }
        bottom_drawn = 0;
    }
    latest(&bottom_state);
    if (bottom_drawn && bottom_state.sequence == bottom_sequence && bottom_settings == settings &&
        bottom_generation == rs64_gles_generation() && !performance_page_due()) {
        return 0;
    }
    rs64_perf_count(RS64_PERF_BOTTOM_REBUILDS, 1);
    build(&bottom_state, &bottom_frame);
    rs64_gles_draw_frame_to(bottom_target, &bottom_frame);
    bottom_sequence = bottom_state.sequence;
    bottom_settings = settings;
    bottom_generation = rs64_gles_generation();
    bottom_drawn = 1;
    bottom_drawn_ns = now_ns();
    bottom_blit = 1;
    return 0;
}

static void bottom_present(void) {
    int want;
    long long start;
    long long took;

    pthread_mutex_lock(&lock);
    want = bottom_available_locked();
    pthread_mutex_unlock(&lock);
    if (!want) {
        return;
    }
    start = now_ns();
    rs64_perf_begin(RS64_PERF_BOTTOM);
    if (bottom_refresh() != 0) {
        rs64_perf_end(RS64_PERF_BOTTOM);
        return;
    }
#if defined(RS64_HAVE_SDL2) && !defined(__ANDROID__)
    bottom_window_blit();
#endif
    if (bottom_opened != NULL && bottom_blit && bottom_ops != NULL && bottom_ops->show != NULL) {
        bottom_ops->show(rs64_gles_target_framebuffer(bottom_target), RS64_BOTTOM_W, RS64_BOTTOM_H);
        bottom_blit = 0;
    }
    rs64_perf_end(RS64_PERF_BOTTOM);
    took = now_ns() - start;
    bottom_ns += took;
    if (took > bottom_worst_ns) {
        bottom_worst_ns = took;
    }
    bottom_shows++;
}

static void bottom_follow_settings(void) {
    if (bottom_drawn && bottom_settings != rs64_settings_generation() && !surface_released &&
        rs64_present_surface_ok()) {
        bottom_present();
    }
}

static int write_bottom_screenshot(void *path) {
    return bottom_refresh() != 0 ? -1 : write_png(path, bottom_target, RS64_BOTTOM_W, RS64_BOTTOM_H);
}

static int flying(void) {
    Rs64PerfScene scene;

    if (rs64_perf_log_scene == NULL) {
        return 1;
    }
    rs64_perf_log_scene(&scene);
    return scene.activity == RS64_ACTIVITY_FLYING;
}

static void count_frame(void) {
    long long now = now_ns();

    rs64_fast_cores_frame(now);
    if (last_show_ns != 0) {
        rs64_frame_stats_add(now - last_show_ns, render_ns);
        rs64_perf_log_frame(now, now - last_show_ns);
        if (!paused_since_show && flying()) {
            rs64_frame_stats_flight(now - last_show_ns, rs64_performance_target_ns());
        }
    }
    paused_since_show = 0;
    last_show_ns = now;
    render_ns = 0;
    if (!rs64_frame_stats_take(now, &stats)) {
        return;
    }
    have_stats = 1;
    if (rs64_overlay_on()) {
        fprintf(stderr, "frames: %d fps avg %.1f ms worst %.1f ms render %.1f ms\n", stats.fps, stats.avg_ms,
                stats.worst_ms, stats.render_ms);
        if (bottom_shows > 0) {
            fprintf(stderr, "bottom: %d frames avg %.1f ms worst %.1f ms\n", bottom_shows,
                    (double)bottom_ns / bottom_shows / 1e6, (double)bottom_worst_ns / 1e6);
        }
    }
    bottom_ns = 0;
    bottom_worst_ns = 0;
    bottom_shows = 0;
}

static void exit_shot(int (*write)(void *path), const char *path, const char *what) {
    if (path == NULL) {
        return;
    }
    if (write((void *)path) != 0) {
        fprintf(stderr, "rs64: could not write %s\n", path);
        rs64_exit(1);
    }
    printf("%s: %s\n", what, path);
    fflush(stdout);
}

void (*rs64_present_shown_hook)(Rs64GlesTarget *bottom);

static void shown(void) {
    int swapped = 0;

    count_frame();

#ifdef RS64_HAVE_SDL2
    swapped = window_present(1);
#endif
    if (!swapped) {
        tell(rs64_present_surface_ok() ? RS64_SHOW_NO_WINDOW : RS64_SHOW_LOST);
    }
    bottom_present();
    pthread_mutex_lock(&lock);
    presented++;
    pthread_mutex_unlock(&lock);
    if (rs64_present_shown_hook != NULL) {
        rs64_present_shown_hook(bottom_drawn ? bottom_target : NULL);
    }
}

static void end_run(void) {
    const char *path;
    const char *bottom_path;

    pthread_mutex_lock(&lock);
    path = exit_screenshot;
    bottom_path = bottom_shot;
    pthread_mutex_unlock(&lock);
    exit_shot(write_screenshot, path, "screenshot");
    exit_shot(write_bottom_screenshot, bottom_path, "bottom screenshot");
    rs64_exit(0);
}

static void follow_bottom_surface(void) {
    const Rs64BottomSurfaceOps *ops;
    void *want;
    void *opened;
    void *failed;
    unsigned int request;
    int lose;
    int top_down;

    pthread_mutex_lock(&lock);
    if (!bottom_work_locked()) {
        pthread_mutex_unlock(&lock);
        return;
    }
    request = bottom_request;
    lose = bottom_lost;
    want = bottom_wanted_locked();
    top_down = surface_released;
    ops = bottom_ops;
    opened = bottom_opened;
    failed = bottom_failed;
    pthread_mutex_unlock(&lock);
    if (opened != NULL && opened != want) {
        if (ops != NULL && ops->close != NULL) {
            ops->close();
        }
        opened = NULL;
    }
    if (want != NULL && want != opened && want != failed && !top_down && ops != NULL && ops->open != NULL) {
        if (ops->open(want) == 0) {
            opened = want;
        } else {
            failed = want;
        }
    }
    pthread_mutex_lock(&lock);
    bottom_opened = opened;
    bottom_failed = failed;
    bottom_handled = request;
    if (!lose) {
        bottom_blit = 1;
    }
    bottom_placement_locked();
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

static int follow_surface(void) {
    int lose;
    int ok = 1;

    pthread_mutex_lock(&lock);
    lose = surface_lost;
    if (lose == surface_released) {
        pthread_mutex_unlock(&lock);
        return 0;
    }
    pthread_mutex_unlock(&lock);
#ifdef RS64_HAVE_SDL2
    if (lose) {
        surface_let_go();
    } else {
        ok = surface_take();
    }
#endif
    pthread_mutex_lock(&lock);
    if (ok) {
        surface_released = lose;
        pthread_cond_broadcast(&changed);
    }
    pthread_mutex_unlock(&lock);
    if (!ok) {
        struct timespec t = {0, REBUILD_RETRY_MS * 1000000L};
        nanosleep(&t, NULL);
#ifdef RS64_HAVE_SDL2
        window_events();
#endif
    }
    return 1;
}

static void finish(const Item *item, int result) {
    pthread_mutex_lock(&lock);
    if (item->kind == ITEM_DRAW) {
        slot_busy[item->slot] = 0;
    } else if (item->kind == ITEM_RUN) {
        item->run->result = result;
        item->run->done = 1;
    }
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

static int work_one(void) {
    Item item;
    int released;

    pthread_mutex_lock(&lock);
    if (queue_count == 0) {
        pthread_mutex_unlock(&lock);
        return 0;
    }
    item = queue[queue_head];
    queue_head = (queue_head + 1) % QUEUE;
    queue_count--;
    released = surface_released;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);

    if (released) {
        if (item.kind == ITEM_SHOW) {
            tell(RS64_SHOW_LOST);
        }
        finish(&item, -1);
    } else if (item.kind == ITEM_DRAW) {
        long long draw_start;
        follow_size();
        warm_shaders();
        draw_start = now_ns();
        rs64_gles_draw_frame(&slots[item.slot]);
        render_ns += now_ns() - draw_start;
        if (item.ends_run) {
            shown();
            end_run();
        }
        finish(&item, 0);
    } else if (item.kind == ITEM_SHOW) {
        shown();
    } else {
        finish(&item, item.run->fn(item.run->arg));
    }
    return 1;
}

#if defined(RS64_HAVE_SDL2) && defined(_WIN32)
static void draw_while_held(void) {
    static int drawing;
    int worked = 0;

    if (drawing) {
        return;
    }
    drawing = 1;
    while (worked < QUEUE && work_one()) {
        worked++;
    }
    if (worked == 0) {
        pthread_mutex_lock(&lock);
        worked = idle_kind(rs64_game_pause_requested() || rs64_game_paused()) != RS64_IDLE_SWAP;
        pthread_mutex_unlock(&lock);
        if (worked) {
            panel_tick();
        } else {
            idle_frame();
        }
        bottom_follow_settings();
    }
    drawing = 0;
}

static void keep_drawing(SDL_Window *w) {
    SDL_SysWMinfo info;

    SDL_VERSION(&info.version);
    if (w != NULL && (!SDL_GetWindowWMInfo(w, &info) || rs64_windows_draw_while_held(info.info.win.window, draw_while_held) != 0)) {
        fprintf(stderr, "rs64: the picture will stop while the window is dragged\n");
    }
}
#endif

static void *present_main(void *unused) {
    int mode = open_context(requested_mode);
    const Rs64BottomSurfaceOps *ops;

    rs64_fast_cores_join();
    pthread_mutex_lock(&lock);
    start_result = mode;
    started = 1;
    context_up = mode != RS64_PRESENT_HEADLESS;
    bottom_placement_locked();
    ops = bottom_ops;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    if (mode == RS64_PRESENT_HEADLESS) {
        return NULL;
    }
#ifdef RS64_HAVE_SDL2
    rs64_performance_gpu_name((const char *)glGetString(GL_RENDERER));
#endif
#if defined(RS64_HAVE_SDL2) && defined(_WIN32)
    keep_drawing(window);
    keep_drawing(bottom_window);
#endif
    if (ops != NULL && ops->ready != NULL) {
        ops->ready();
    }
    for (;;) {
        int idle = RS64_IDLE_POLL;
#ifdef RS64_HAVE_SDL2
        int pausing = rs64_game_pause_requested() || rs64_game_paused();

        paused_since_show |= pausing;
#endif

        follow_bottom_surface();
        if (follow_surface()) {
            continue;
        }
#ifdef RS64_HAVE_SDL2
        follow_interval();
#endif
        pthread_mutex_lock(&lock);
#ifdef RS64_HAVE_SDL2
        idle = idle_kind(pausing);
#endif
        wait_locked(work_waiting, 0, rs64_present_idle_wait_ns(idle, next_idle_ns - now_ns()));
        if (queue_count == 0) {
            pthread_mutex_unlock(&lock);
#ifdef RS64_HAVE_SDL2
            window_events();
            if (idle == RS64_IDLE_SWAP) {
                idle_frame();
            } else {
                panel_tick();
            }
#endif
            bottom_follow_settings();
            continue;
        }
        pthread_mutex_unlock(&lock);
        work_one();
#ifdef RS64_HAVE_SDL2
        window_events();
#endif
    }
    return NULL;
}

int rs64_present_start(int mode, int width, int height) {
    if (running_mode != RS64_PRESENT_HEADLESS) {
        return running_mode;
    }
    if (mode == RS64_PRESENT_WINDOW && !has_display()) {
        fprintf(stderr, "rs64: no display, running headless\n");
        return RS64_PRESENT_HEADLESS;
    }
    if (mode == RS64_PRESENT_HEADLESS) {
        return RS64_PRESENT_HEADLESS;
    }
    fixed_width = width;
    fixed_height = height;
    requested_mode = mode;
    started = 0;
    if (pthread_create(&thread, NULL, present_main, NULL) != 0) {
        return RS64_PRESENT_HEADLESS;
    }
    pthread_mutex_lock(&lock);
    while (!started) {
        pthread_cond_wait(&changed, &lock);
    }
    running_mode = start_result;
    pthread_mutex_unlock(&lock);
    if (running_mode == RS64_PRESENT_HEADLESS) {
        pthread_join(thread, NULL);
    } else {
        pthread_detach(thread);
    }
    return running_mode;
}

void rs64_present_pace(void (*display_frame)(long long ns)) {
    pthread_mutex_lock(&lock);
    paced = 1;
    pace_frame = display_frame;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

void rs64_present_set_render_size(int width, int height) {
    pthread_mutex_lock(&lock);
    fixed_width = width;
    fixed_height = height;
    pthread_mutex_unlock(&lock);
}

static int enqueue_locked(Item item) {
    while (queue_count == QUEUE && !surface_lost) {
        pthread_cond_wait(&changed, &lock);
    }
    if (surface_lost) {
        return 0;
    }
    queue[(queue_head + queue_count) % QUEUE] = item;
    queue_count++;
    pthread_cond_broadcast(&changed);
    return 1;
}

void rs64_present_submit(Rs64GfxFrame *f) {
    Rs64GfxFrame swap;
    Item item = {ITEM_DRAW, 0, NULL};

    if (running_mode == RS64_PRESENT_HEADLESS) {
        return;
    }
    rs64_perf_begin(RS64_PERF_PRESENT_WAIT);
    pthread_mutex_lock(&lock);
    frames_submitted++;
    item.ends_run = exit_frame != 0 && frames_submitted >= exit_frame;
    while ((slot_busy[0] && slot_busy[1]) || queue_count == QUEUE) {
        if (surface_lost) {
            break;
        }
        pthread_cond_wait(&changed, &lock);
    }
    rs64_perf_end(RS64_PERF_PRESENT_WAIT);
    if (surface_lost) {
        pthread_mutex_unlock(&lock);
        return;
    }
    item.slot = slot_busy[0] ? 1 : 0;
    slot_busy[item.slot] = 1;
    swap = slots[item.slot];
    slots[item.slot] = *f;
    *f = swap;
    enqueue_locked(item);
    pthread_mutex_unlock(&lock);
}

void rs64_present_show(u32 colour_image) {
    Item item = {ITEM_SHOW, 0, NULL};
    int queued;

    if (running_mode == RS64_PRESENT_HEADLESS) {
        return;
    }
    tell(RS64_SHOW_ASKED);
    pthread_mutex_lock(&lock);
    queued = enqueue_locked(item);
    pthread_mutex_unlock(&lock);
    if (!queued) {
        tell(RS64_SHOW_LOST);
    }
}

void rs64_present_screenshot_at_exit(const char *path) {
    pthread_mutex_lock(&lock);
    exit_screenshot = path;
    pthread_mutex_unlock(&lock);
}

int rs64_present_exit_after_frames(int frames) {
    int armed;

    pthread_mutex_lock(&lock);
    armed = running_mode != RS64_PRESENT_HEADLESS && (exit_screenshot != NULL || bottom_shot != NULL);
    if (armed && exit_frame == 0) {
        exit_frame = frames_sent + (u32)frames;
    }
    pthread_mutex_unlock(&lock);
    return armed;
}

int rs64_present_frame_sent(void) {
    int last;

    pthread_mutex_lock(&lock);
    frames_sent++;
    last = exit_frame != 0 && frames_sent >= exit_frame;
    pthread_mutex_unlock(&lock);
    return last;
}

int rs64_present_run(int (*fn)(void *arg), void *arg) {
    Run run = {fn, arg, -1, 0};
    Item item = {ITEM_RUN, 0, &run};

    if (running_mode == RS64_PRESENT_HEADLESS) {
        return -1;
    }
    pthread_mutex_lock(&lock);
    if (enqueue_locked(item)) {
        while (!run.done) {
            pthread_cond_wait(&changed, &lock);
        }
    }
    pthread_mutex_unlock(&lock);
    return run.result;
}

int rs64_present_write_screenshot(const char *path) {
    return rs64_present_run(write_screenshot, (void *)path);
}

int rs64_present_write_bottom_screenshot(const char *path) {
    return rs64_present_run(write_bottom_screenshot, (void *)path);
}

void rs64_present_bottom_source(Rs64BottomLatest latest, Rs64BottomBuild build) {
    pthread_mutex_lock(&lock);
    bottom_latest = latest;
    bottom_build = build;
    bottom_placement_locked();
    pthread_mutex_unlock(&lock);
}

void rs64_present_bottom_enable(int on) {
    pthread_mutex_lock(&lock);
    bottom_on = on != 0;
    bottom_placement_locked();
    pthread_mutex_unlock(&lock);
}

int rs64_present_bottom_screenshot_at_exit(const char *path) {
    if (running_mode == RS64_PRESENT_HEADLESS || path == NULL) {
        return -1;
    }
    pthread_mutex_lock(&lock);
    bottom_shot = path;
    bottom_placement_locked();
    pthread_mutex_unlock(&lock);
    return 0;
}

void rs64_present_bottom_surface_lost(void) {
    pthread_mutex_lock(&lock);
    bottom_lost = 1;
    bottom_request_locked();
    wait_let_go_locked(bottom_handled_since, bottom_request, "bottom surface");
    pthread_mutex_unlock(&lock);
}

void rs64_present_bottom_surface_ops(const Rs64BottomSurfaceOps *ops) {
    pthread_mutex_lock(&lock);
    bottom_ops = ops;
    bottom_request_locked();
    pthread_mutex_unlock(&lock);
}

void rs64_present_bottom_surface_window(void *window) {
    if (window == NULL) {
        rs64_present_bottom_surface_lost();
    }
    pthread_mutex_lock(&lock);
    bottom_pending = window;
    bottom_failed = NULL;
    if (window != NULL) {
        bottom_lost = 0;
        bottom_request_locked();
    }
    pthread_mutex_unlock(&lock);
}

void rs64_present_bottom_surface_restored(void) {
    pthread_mutex_lock(&lock);
    bottom_lost = 0;
    bottom_request_locked();
    pthread_mutex_unlock(&lock);
}

void rs64_present_surface_lost(void) {
    pthread_mutex_lock(&lock);
    __atomic_store_n(&surface_lost, 1, __ATOMIC_SEQ_CST);
    wait_let_go_locked(surface_let_go_done, 0, "window surface");
    pthread_mutex_unlock(&lock);
}

void rs64_present_surface_restored(void) {
    pthread_mutex_lock(&lock);
    __atomic_store_n(&surface_lost, 0, __ATOMIC_SEQ_CST);
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

int rs64_present_surface_ok(void) {
    return !__atomic_load_n(&surface_lost, __ATOMIC_SEQ_CST);
}

u32 rs64_present_presented(void) {
    u32 n;
    pthread_mutex_lock(&lock);
    n = presented;
    pthread_mutex_unlock(&lock);
    return n;
}
