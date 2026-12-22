#include <pthread.h>
#include <stdio.h>

#include "app_start.h"
#include "gfx/gfx.h"
#include "rdram.h"

#define GAME_STACK (8u * 1024 * 1024)

typedef struct {
    int (*body)(int argc, char **argv);
    int argc;
    char **argv;
    int result;
    int done;
} BesideRun;

int (*rs64_option_hook)(const char *name, const char *value);
static const Rs64AppHooks *app_hooks;

void rs64_app_hooks_set(const Rs64AppHooks *hooks) {
    app_hooks = hooks;
}

const Rs64AppHooks *rs64_app_hooks(void) {
    return app_hooks;
}

int rs64_app_place(const Rs64AppHooks *app, uintptr_t first, uintptr_t last) {
    if (rs64_rdram_try_map() != 0) {
        app->fatal(RS64_APP_MEMORY_MESSAGE);
        return 2;
    }
    if (rs64_gfx_window_aliases_arena(first, last)) {
        app->relaunch();
        return RS64_EXIT_RELAUNCH;
    }
    return 0;
}

int rs64_app_rom_failed(const Rs64AppHooks *app, const char *message) {
    if (app != NULL) {
        app->rom_rejected(message);
    }
    fprintf(stderr, "rs64: %s\n", message);
    return 2;
}

int rs64_app_window_failed(const Rs64AppHooks *app, int have_window) {
    if (app == NULL || have_window) {
        return 0;
    }
    app->fatal(RS64_APP_WINDOW_MESSAGE);
    return 2;
}

static void *beside_main(void *data) {
    BesideRun *run = data;
    int result = run->body(run->argc, run->argv);

    run->result = result;
    __atomic_store_n(&run->done, 1, __ATOMIC_RELEASE);
    return NULL;
}

int rs64_app_run_beside(int (*body)(int argc, char **argv), int argc, char **argv, void (*pump)(void)) {
    BesideRun run;
    pthread_attr_t attr;
    pthread_t thread;
    int failed;

    run.body = body;
    run.argc = argc;
    run.argv = argv;
    run.result = 2;
    run.done = 0;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, GAME_STACK);
    failed = pthread_create(&thread, &attr, beside_main, &run);
    pthread_attr_destroy(&attr);
    if (failed != 0) {
        fprintf(stderr, "rs64: cannot start the game's thread\n");
        return 2;
    }
    while (!__atomic_load_n(&run.done, __ATOMIC_ACQUIRE)) {
        pump();
    }
    pthread_join(thread, NULL);
    return run.result;
}
