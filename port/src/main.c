#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <stdint.h>

#include "gfx/gfx.h"
#include "gfx/hd_pack.h"
#include "os/host_clock.h"
#include "os/os_internal.h"
#include "os/si.h"
#include "frame_rate.h"
#include "input/input.h"
#ifndef __ANDROID__
#include "input/script.h"
#endif
#include "present.h"
#include "audio/sink.h"
#include "rdram.h"
#include "rom_symbols.h"
#include "overlay_state.h"
#include "exit_at.h"
#include "first_demo.h"
#include "mission_hooks.h"
#include "lifecycle.h"
#include "app_pause.h"
#include "app_start.h"
#include "overlay.h"
#include "run_log.h"
#include "perf_log.h"
#include "bottom/build.h"
#include "bottom/logo.h"
#include "bottom/medal_live.h"
#include "bottom/medal_page.h"
#include "bottom/snapshot.h"
#include "settings.h"
#include "panel.h"
#include "controls.h"
#include "controls_actions.h"

void rs_main(void);

#define EXIT_FRAMES 2

static struct Rs64ExitAt exit_at;
static u32 frames_at_milestone;
static long long clock_at_milestone;
static unsigned long ticks_at_milestone;
#ifndef __ANDROID__
static struct Rs64ExitAt pause_at;
static double resume_after = -1;
#endif
static int draw_distance = -1;

static void sleep_seconds(double seconds) {
    rs64_host_sleep_until_ns(rs64_host_now_ns() + (long long)(seconds * 1e9));
}

static void usage(FILE *out) {
    fprintf(out,
            "usage: rs64 --rom <rogue_squadron.z64> [--save-dir <dir>] [--exit-at <milestone>[#<count>][+<seconds>]] [--timeout <seconds>]\n"
            "            [--headless | --window] [--screenshot <file.png>] [--audio] [--audio-dump <file.wav>] [--demo <0-5>]\n"
            "            [--render-size <width>x<height>] [--no-settings] [--hd-pack <pack.zip|dir>]\n");
#ifndef __ANDROID__
    fprintf(out, "            [--input <script>] [--complete-mission <mission frame>] [--fixed-step]\n"
                 "            [--mission <level> [--craft <0-8>] [--cutscene]] [--cheat <code>]...\n"
                 "            [--pause-at <milestone>[#<count>][+<seconds>] --resume-after <seconds>] [--log-dir <dir>]\n"
                 "            [--one-screen] [--screenshot-bottom <file.png>] [--screen <name>] [--paint-bars]\n"
                 "            [--draw-distance <n64|far|max>]\n");
#endif
}

#ifndef __ANDROID__
static int parse_draw_distance(const char *name) {
    int i;

    for (i = 0; i < rs64_settings_values(RS64_SET_DRAW_DISTANCE); i++) {
        if (strcasecmp(name, rs64_settings_value_label(RS64_SET_DRAW_DISTANCE, i)) == 0) {
            draw_distance = i;
            return 1;
        }
    }
    return 0;
}

static void input_timed_out(void) {
    int line;
    const char *milestone = rs64_script_waiting(&line);
    if (milestone != NULL) {
        fprintf(stderr, "input: still waiting for %s (line %d)\n", milestone, line);
    } else if (rs64_script_done() && exit_at.name != NULL) {
        fprintf(stderr, "input: script done, still waiting for %.*s\n", (int)exit_at.len, exit_at.name);
    }
}

static int load_input(const char *path) {
    FILE *f = fopen(path, "rb");
    char *text;
    long len;
    char err[256];
    int r;
    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fprintf(stderr, "rs64: cannot read %s\n", path);
        if (f != NULL) {
            fclose(f);
        }
        return -1;
    }
    text = malloc((size_t)len + 1);
    if (text == NULL || fread(text, 1, (size_t)len, f) != (size_t)len) {
        fprintf(stderr, "rs64: cannot read %s\n", path);
        free(text);
        fclose(f);
        return -1;
    }
    fclose(f);
    text[len] = '\0';
    r = rs64_script_load(text, err, sizeof(err));
    free(text);
    if (r != 0) {
        fprintf(stderr, "rs64: %s: %s\n", path, err);
        return -1;
    }
    rs64_script_echo(stdout);
    rs64_cont_consume_hook = rs64_script_consumed;
    rs64_cont_fresh_hook = rs64_script_read;
    rs64_os_timeout_hook = input_timed_out;
    return 0;
}
#endif

#ifndef __ANDROID__
static void *pause_later(void *unused) {
    unsigned int frames;

    sleep_seconds(pause_at.seconds);
    rs64_app_pause_request();
    rs64_game_pause();
    printf("paused at frame %u\n", rs64_vi_swap_count() - frames_at_milestone);
    fflush(stdout);
    sleep_seconds(resume_after);
    frames = rs64_vi_swap_count() - frames_at_milestone;
    rs64_game_resume();
    printf("resumed at frame %u\n", frames);
    fflush(stdout);
    return NULL;
}
#endif

static void *exit_later(void *unused) {
    sleep_seconds(exit_at.seconds);
    printf("frames: %u time: %.3f retraces: %lu\n", rs64_vi_swap_count() - frames_at_milestone,
           (double)(rs64_clock_now_ns() - clock_at_milestone) / 1e9,
           rs64_vi_ticks() - ticks_at_milestone);
    if (!rs64_present_exit_after_frames(EXIT_FRAMES)) {
        rs64_exit(0);
    }
    return NULL;
}

void (*rs64_milestone_hook)(const char *name);

void rs64_milestone(const char *name) {
    pthread_t t;
    if (rs64_milestone_hook != NULL) {
        rs64_milestone_hook(name);
    }
    printf("milestone: %s\n", name);
    fflush(stdout);
#ifndef __ANDROID__
    rs64_script_milestone(name);
    if (rs64_exit_at_hit(&pause_at, name) && pthread_create(&t, NULL, pause_later, NULL) == 0) {
        pthread_detach(t);
    }
#endif
    if (!rs64_exit_at_hit(&exit_at, name)) {
        return;
    }
    if (exit_at.seconds > 0) {
        frames_at_milestone = rs64_vi_swap_count();
        clock_at_milestone = rs64_clock_now_ns();
        ticks_at_milestone = rs64_vi_ticks();
        exit_at.name = NULL;
        if (pthread_create(&t, NULL, exit_later, NULL) == 0) {
            pthread_detach(t);
        }
    } else if (!rs64_present_exit_after_frames(EXIT_FRAMES)) {
        rs64_exit(0);
    }
}

void rs64_frame_sent(void) {
    static OSMesgQueue never;
    static OSMesg slot;

    if (rs64_present_frame_sent()) {
        osCreateMesgQueue(&never, &slot, 1);
        osRecvMesg(&never, NULL, OS_MESG_BLOCK);
    }
}

void (*rs64_mission_frame_hook)(int frame);

void rs64_frame_note(int frame, const float *pos) {
    printf("frame %d pos %.6g %.6g %.6g\n", frame, pos[0], pos[1], pos[2]);
    fflush(stdout);
    if (rs64_mission_frame_hook != NULL) {
        rs64_mission_frame_hook(frame);
    }
}

void rs64_mission_note(int level, int craft) {
    printf("rs64: mission level %d craft %d\n", level, craft);
    fflush(stdout);
}

void rs64_naboo_key_note(unsigned int key) {
    if (key != 0) {
        printf("rs64: Naboo Starfighter key set\n");
        fflush(stdout);
    }
}

void rs64_mission_result_note(int result) {
    printf("mission result %d\n", result);
    fflush(stdout);
}

static void open_hd_pack(const char *cli, const char *save_dir) {
    char path[1024];
    struct stat st;
    int ok;

    if (!rs64_hd_find(cli, getenv("RS64_HD_PACK"), save_dir, path, sizeof(path))) {
        if (!rs64_hd_pack_wide_art_only()) {
            fprintf(stderr, "hd_pack: none found\n");
        }
        return;
    }
    if (stat(path, &st) != 0) {
        ok = 0;
    } else if (S_ISDIR(st.st_mode)) {
        ok = rs64_hd_pack_mount_dir(path);
    } else {
        ok = rs64_hd_pack_mount(path);
    }
    if (!ok || rs64_hd_pack_entry_count() == 0) {
        fprintf(stderr, "hd_pack: failed to open %s\n", path);
        return;
    }
    fprintf(stderr, "hd_pack: mounted %u entries from %s\n", rs64_hd_pack_entry_count(), path);
}

void rs64_mission_stats_note(float elapsed, unsigned int time, unsigned int shots, unsigned int landed, int kills,
                             int saved, int bonus) {
    printf("mission stats elapsed %.3f time %u shots %u landed %u kills %d saved %d bonus %d\n", elapsed, time, shots,
           landed, kills, saved, bonus);
    fflush(stdout);
}

static void swapped(void *frame_buffer) {
    rs64_present_show((u32)(uintptr_t)frame_buffer);
}

int rs64_main(int argc, char **argv) {
    const Rs64AppHooks *app = rs64_app_hooks();
    const char *rom = NULL;
    const char *save_dir = NULL;
    int no_settings = 0;
    int timeout = 0;
    int headless = 0;
    int window = 0;
    int render_w = 0;
    int render_h = 0;
    int audio = 0;
    const char *audio_dump = NULL;
    const char *screenshot = NULL;
    const char *screenshot_bottom = NULL;
    int one_screen = 0;
    const char *hd_pack = NULL;
    int mode;
    int demo = 0;
    int craft = 0;
    int placement;
    char err[256];
    int i;
    int used;
    const char *frame_stats = getenv("RS64_FRAME_STATS");
#ifndef __ANDROID__
    const char *clock_speed = getenv("RS64_CLOCK_SPEED");
    const char *draw_every = getenv("RS64_DRAW_EVERY");
#endif
    uintptr_t image_first;
    uintptr_t image_last;
    rs64_controls_action_fn = rs64_controls_game_action;
    if (app != NULL) {
        uintptr_t first;
        uintptr_t last;
        if (rs64_image_bounds(&first, &last) != 0) {
            app->fatal(RS64_APP_MEMORY_MESSAGE);
            return 2;
        }
        placement = rs64_app_place(app, first, last);
        if (placement != 0) {
            return placement;
        }
        rs64_guard_arena_aliases();
    } else {
        placement = rs64_gfx_reexec_if_aliased(argv);
        if (placement != RS64_IMAGE_OK) {
            fprintf(stderr, "rs64: %s\n", rs64_gfx_image_placement_error(placement, errno));
            return 2;
        }
        rs64_guard_low_memory();
    }
    if (rs64_image_bounds(&image_first, &image_last) == 0) {
        rs64_crash_set_image_base(image_first);
    }
    rs64_install_crash_handler();
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            usage(stdout);
            return 0;
        } else if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            rom = argv[++i];
        } else if (strcmp(argv[i], "--save-dir") == 0 && i + 1 < argc) {
            save_dir = argv[++i];
        } else if (strcmp(argv[i], "--no-settings") == 0) {
            no_settings = 1;
        } else if (strcmp(argv[i], "--exit-at") == 0 && i + 1 < argc) {
            if (!rs64_exit_at_parse(&exit_at, argv[++i])) {
                usage(stderr);
                return 1;
            }
        } else if (strcmp(argv[i], "--timeout") == 0 && i + 1 < argc) {
            timeout = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = 1;
        } else if (strcmp(argv[i], "--window") == 0) {
            window = 1;
        } else if (strcmp(argv[i], "--render-size") == 0 && i + 1 < argc) {
            if (!rs64_render_size_parse(argv[++i], &render_w, &render_h)) {
                usage(stderr);
                return 1;
            }
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshot = argv[++i];
        } else if (strcmp(argv[i], "--hd-pack") == 0 && i + 1 < argc) {
            hd_pack = argv[++i];
        } else if (strcmp(argv[i], "--demo") == 0 && i + 1 < argc) {
            if (!rs64_first_demo_parse(argv[++i])) {
                usage(stderr);
                return 1;
            }
            demo = 1;
        } else if (strcmp(argv[i], "--audio") == 0) {
            audio = 1;
        } else if (strcmp(argv[i], "--audio-dump") == 0 && i + 1 < argc) {
            audio_dump = argv[++i];
#ifndef __ANDROID__
        } else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) {
            if (load_input(argv[++i]) != 0) {
                return 1;
            }
        } else if (strcmp(argv[i], "--complete-mission") == 0 && i + 1 < argc) {
            if (!rs64_complete_mission_parse(argv[++i])) {
                usage(stderr);
                return 1;
            }
        } else if (strcmp(argv[i], "--one-screen") == 0) {
            one_screen = 1;
        } else if (strcmp(argv[i], "--screenshot-bottom") == 0 && i + 1 < argc) {
            screenshot_bottom = argv[++i];
        } else if (strcmp(argv[i], "--fixed-step") == 0) {
            rs64_fixed_step_set(1);
        } else if (strcmp(argv[i], "--mission") == 0 && i + 1 < argc) {
            if (!rs64_mission_parse(argv[++i])) {
                usage(stderr);
                return 1;
            }
        } else if (strcmp(argv[i], "--craft") == 0 && i + 1 < argc) {
            if (!rs64_craft_parse(argv[++i])) {
                usage(stderr);
                return 1;
            }
            craft = 1;
        } else if (strcmp(argv[i], "--draw-distance") == 0 && i + 1 < argc) {
            if (!parse_draw_distance(argv[++i])) {
                usage(stderr);
                return 1;
            }
        } else if (strcmp(argv[i], "--cutscene") == 0) {
            rs64_cutscene_set(1);
        } else if (strcmp(argv[i], "--pause-at") == 0 && i + 1 < argc) {
            if (!rs64_exit_at_parse(&pause_at, argv[++i])) {
                usage(stderr);
                return 1;
            }
        } else if (strcmp(argv[i], "--resume-after") == 0 && i + 1 < argc) {
            char *end;
            resume_after = strtod(argv[++i], &end);
            if (*end != '\0' || !(resume_after >= 0)) {
                usage(stderr);
                return 1;
            }
        } else if (strcmp(argv[i], "--log-dir") == 0 && i + 1 < argc) {
            if (rs64_run_log_open(argv[++i]) != 0) {
                fprintf(stderr, "rs64: cannot open a run log in %s: %s\n", argv[i], strerror(errno));
                return 1;
            }
            rs64_perf_log_set_dir(argv[i]);
        } else if (strcmp(argv[i], "--cheat") == 0 && i + 1 < argc) {
            if (!rs64_cheat_add(argv[++i])) {
                usage(stderr);
                return 1;
            }
#endif
        } else if (rs64_option_hook != NULL &&
                   (used = rs64_option_hook(argv[i], i + 1 < argc ? argv[i + 1] : NULL)) != 0) {
            if (used < 0) {
                usage(stderr);
                return 1;
            }
            i += used - 1;
        } else {
            usage(stderr);
            return 1;
        }
    }
    if (rom == NULL || (headless && (window || screenshot != NULL)) || (one_screen && screenshot_bottom != NULL) ||
        (rs64_mission_level() >= 0 && demo) ||
        (rs64_screen_boot() != NULL && (rs64_mission_level() >= 0 || demo)) ||
        (rs64_mission_level() < 0 && (craft || rs64_cutscene()))) {
        usage(stderr);
        return 1;
    }
#ifndef __ANDROID__
    if ((pause_at.name != NULL) != (resume_after >= 0)) {
        usage(stderr);
        return 1;
    }
    if (clock_speed != NULL && !rs64_host_clock_set_speed(clock_speed)) {
        fprintf(stderr, "rs64: RS64_CLOCK_SPEED must be a whole number from 1 to 16, not '%s'\n", clock_speed);
        return 1;
    }
    if (draw_every != NULL && !rs64_present_draw_every(draw_every)) {
        fprintf(stderr, "rs64: RS64_DRAW_EVERY must be a whole number from 1 to 1000, not '%s'\n", draw_every);
        return 1;
    }
#endif
    if (rs64_rom_load(rom, err, sizeof(err)) != 0) {
        return rs64_app_rom_failed(app, err);
    }
    if (rs64_rom_symbols_load() != 0) {
        return 2;
    }
    if (save_dir != NULL) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/eeprom.bin", save_dir);
        rs64_eeprom_set_path(path);
        rs64_perf_log_default_dir(save_dir);
        if (!no_settings) {
            snprintf(path, sizeof(path), "%s/settings.ini", save_dir);
            rs64_settings_set_path(path);
        }
    }
    if (rs64_settings_path() != NULL && rs64_settings_load(rs64_settings_path())) {
        fprintf(stderr, "settings: loaded %s\n", rs64_settings_path());
    } else {
        fprintf(stderr, "settings: defaults\n");
    }
    if (draw_distance >= 0) {
        rs64_settings_override(RS64_SET_DRAW_DISTANCE, draw_distance);
    }
    if (frame_stats != NULL && strcmp(frame_stats, "1") == 0) {
        rs64_settings_override(RS64_SET_FRAME_TIMES, 1);
    }
    if (hd_pack != NULL) {
        rs64_settings_override(RS64_SET_HD_TEXTURES, 1);
    }
    rs64_hd_pack_set_wide_art_only(!rs64_settings_get(RS64_SET_HD_TEXTURES));
    open_hd_pack(hd_pack, save_dir);
    rs64_perf_log_scene = rs64_perf_scene_read;
    rs64_panel_frames = rs64_vi_swap_count;
    rs64_panel_set_hidden(RS64_SET_LOOK_HDR, 1);
    rs64_panel_set_hidden(RS64_SET_LOOK_FOG, 1);
    fprintf(stderr, "settings: look %s\n", rs64_settings_value_label(RS64_SET_LOOK, rs64_settings_get(RS64_SET_LOOK)));
    if (timeout > 0) {
        rs64_os_set_timeout_ms((long long)timeout * 1000);
    }
    if (headless && screenshot_bottom == NULL) {
        mode = RS64_PRESENT_HEADLESS;
    } else if ((screenshot != NULL || screenshot_bottom != NULL) && !window) {
        mode = RS64_PRESENT_OFFSCREEN;
    } else {
        mode = RS64_PRESENT_WINDOW;
    }
    if (!one_screen) {
        rs64_bottom_logo_load();
        rs64_medal_live_load();
        rs64_medal_icons_load();
    }
    rs64_present_bottom_source(rs64_bottom_latest, rs64_bottom_build);
#ifndef __ANDROID__
    rs64_present_bottom_enable(!one_screen);
#endif
    mode = rs64_present_start(mode, render_w, render_h);
    if (rs64_app_window_failed(app, mode == RS64_PRESENT_WINDOW) != 0) {
        return 2;
    }
    if (screenshot != NULL) {
        if (mode == RS64_PRESENT_HEADLESS) {
            fprintf(stderr, "rs64: no EGL display, so no screenshot can be taken\n");
            return 77;
        }
        rs64_present_screenshot_at_exit(screenshot);
    }
    if (screenshot_bottom != NULL && rs64_present_bottom_screenshot_at_exit(screenshot_bottom) != 0) {
        fprintf(stderr, "rs64: no EGL display, so no bottom screenshot can be taken\n");
        return 77;
    }
    rs64_audio_sink_open(audio || mode == RS64_PRESENT_WINDOW ? RS64_SINK_SDL : RS64_SINK_NULL, audio_dump);
    rs64_vi_swap_hook = swapped;
    rs64_gfx_texture_tags_enable(1);
    rs64_gfx_task_hook = rs64_gfx_run_task;
    if (mode == RS64_PRESENT_WINDOW && !rs64_fixed_step() && rs64_host_clock_speed() == 1) {
        rs64_vi_display_pacing(1);
        rs64_present_pace(rs64_choreographer_start() ? NULL : rs64_vi_display_frame);
    }
    if (mode == RS64_PRESENT_WINDOW) {
        rs64_input_start();
    }
#ifndef __ANDROID__
    rs64_script_per_read(rs64_fixed_step() ? rs64_frame_rate_fixed_retraces : NULL);
#endif
    rs64_cont_read_hook = rs64_input_read;
    rs64_overlay_snapshot();
    rs64_os_run(rs_main);
    return 0;
}
