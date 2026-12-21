#define _GNU_SOURCE
#include "PR/ultratypes.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/app_start.h"

#include "rs64_test.h"

static int relaunches;
static int fatals;
static int rejections;
static char last_message[256];

static void on_relaunch(void) {
    relaunches++;
}

static void on_fatal(const char *message) {
    fatals++;
    snprintf(last_message, sizeof(last_message), "%s", message);
}

static void on_rom_rejected(const char *message) {
    rejections++;
    snprintf(last_message, sizeof(last_message), "%s", message);
}

static const Rs64AppHooks hooks = {on_relaunch, on_fatal, on_rom_rejected};

static void reset(void) {
    relaunches = fatals = rejections = 0;
    last_message[0] = '\0';
}

static int place_with_block_taken(unsigned long long address) {
    pid_t pid = fork();
    int status;

    if (pid == 0) {
        void *p = mmap((void *)(uintptr_t)address, 4096, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                       -1, 0);
        int r;
        if (p == MAP_FAILED) {
            _exit(90);
        }
        reset();
        r = rs64_app_place(&hooks, 0x7f0012000000ull, 0x7f0012100000ull);
        if (r != 2 || fatals != 1 || relaunches != 0 || strcmp(last_message, RS64_APP_MEMORY_MESSAGE) != 0) {
            _exit(1);
        }
        _exit(0);
    }
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 100 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
}

static pthread_t body_thread;
static size_t body_stack;
static int pumps;
static int pumped_elsewhere;

static int body(int argc, char **argv) {
    pthread_attr_t attr;
    struct timespec t = {0, 150 * 1000 * 1000};

    body_thread = pthread_self();
    if (pthread_getattr_np(pthread_self(), &attr) == 0) {
        pthread_attr_getstacksize(&attr, &body_stack);
        pthread_attr_destroy(&attr);
    }
    nanosleep(&t, NULL);
    return argc == 2 && strcmp(argv[1], "x") == 0 ? 7 : 1;
}

static void pump(void) {
    struct timespec t = {0, 5 * 1000 * 1000};
    pumps++;
    if (!pthread_equal(pthread_self(), body_thread)) {
        pumped_elsewhere = 1;
    }
    nanosleep(&t, NULL);
}

TEST(test_arena_failure_is_fatal) {
    check(place_with_block_taken(0x10000000ull) == 0, "a taken arena shows the memory message and exits 2");
    check(place_with_block_taken(0x0F000000ull) == 0, "a taken low block shows the memory message and exits 2");
}

TEST(test_alias_requests_relaunch) {
    reset();
    check(rs64_app_place(&hooks, 0x7f0010000000ull, 0x7f0010000fffull) == RS64_EXIT_RELAUNCH,
          "an image aliasing the arena exits with the relaunch code");
    check(relaunches == 1 && fatals == 0, "an aliasing image asks for one relaunch and no fatal");
    reset();
    check(rs64_app_place(&hooks, 0x7f00fff00000ull, 0x7f0100100000ull) == RS64_EXIT_RELAUNCH,
          "an image across 4 GiB exits with the relaunch code");
    check(relaunches == 1 && fatals == 0, "an image across 4 GiB asks for one relaunch");
}

TEST(test_clear_image_starts) {
    reset();
    check(rs64_app_place(&hooks, 0x7f0012000000ull, 0x7f0012100000ull) == 0, "a clear image starts the game");
    check(relaunches == 0 && fatals == 0 && rejections == 0, "a clear image calls no hook");
}

TEST(test_rom_failure_goes_to_the_app) {
    reset();
    check(rs64_app_rom_failed(&hooks, "the ROM's sha1 is wrong") == 2, "a rejected ROM exits 2");
    check(rejections == 1 && strcmp(last_message, "the ROM's sha1 is wrong") == 0, "the app gets the ROM's message");
    check(rs64_app_rom_failed(NULL, "the ROM's sha1 is wrong") == 2, "without the app a rejected ROM still exits 2");
}

TEST(test_app_without_window_is_fatal) {
    reset();
    check(rs64_app_window_failed(&hooks, 0) == 2, "the app with no window exits 2");
    check(fatals == 1 && strcmp(last_message, RS64_APP_WINDOW_MESSAGE) == 0, "the app shows the window message");
    reset();
    check(rs64_app_window_failed(&hooks, 1) == 0, "the app with a window goes on");
    check(fatals == 0, "a window calls no hook");
    check(rs64_app_window_failed(NULL, 0) == 0, "the command line goes on headless");
}

TEST(test_main_runs_beside_the_event_pump) {
    static char *args[] = {"app_process", "x", NULL};

    check(rs64_app_run_beside(body, 2, args, pump) == 7, "the game's exit code comes back");
    check(pumps >= 5, "events are pumped while the game runs");
    check(pumped_elsewhere, "events are pumped off the game's thread");
    check(body_stack >= 8u * 1024 * 1024, "the game's thread has an 8 MiB stack");
}
