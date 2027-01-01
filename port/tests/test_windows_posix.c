#include <windows.h>

#include <errno.h>
#include <pthread.h>
#include <time.h>

#include "../src/windows/include/dlfcn.h"
#include "rs64_test.h"

#define MS 1000000LL

static __thread int per_thread = 3;

static long long now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static void get(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    size_t n = f != NULL ? fread(out, 1, size - 1, f) : 0;
    out[n] = '\0';
    if (f != NULL) {
        fclose(f);
    }
}

TEST(rename_replaces_a_file_that_exists) {
    char text[16];
    put("win_a.tmp", "new");
    put("win_b.tmp", "old");
    CHECK(rename("win_a.tmp", "win_b.tmp") == 0);
    get("win_b.tmp", text, sizeof(text));
    CHECK(strcmp(text, "new") == 0);
    remove("win_b.tmp");
}

TEST(rename_of_a_missing_file_says_so) {
    errno = 0;
    CHECK(rename("win_missing.tmp", "win_b.tmp") == -1);
    CHECK(errno == ENOENT);
}

TEST(files_keep_their_bytes) {
    char text[16];
    put("win_c.tmp", "a\nb\x1a" "c");
    get("win_c.tmp", text, sizeof(text));
    CHECK(strlen(text) == 5);
    remove("win_c.tmp");
}

TEST(messages_are_written_at_once) {
    char text[16];
    int saved = dup(2);
    int fd = open("win_log.tmp", O_WRONLY | O_CREAT | O_TRUNC, 0600);
    dup2(fd, 2);
    close(fd);
    fprintf(stderr, "said %d", 7);
    get("win_log.tmp", text, sizeof(text));
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    CHECK(strcmp(text, "said 7") == 0);
    remove("win_log.tmp");
}

TEST(pread_reads_at_an_offset_and_stops_at_the_end) {
    char text[8] = "";
    int fd;
    put("win_d.tmp", "0123456789");
    fd = open("win_d.tmp", O_RDONLY | O_CLOEXEC);
    CHECK(fd >= 0);
    CHECK(pread(fd, text, 4, 3) == 4);
    CHECK(memcmp(text, "3456", 4) == 0);
    CHECK(pread(fd, text, 4, 8) == 2);
    CHECK(pread(fd, text, 4, 20) == 0);
    close(fd);
    remove("win_d.tmp");
}

TEST(environment_can_be_set_and_cleared) {
    CHECK(setenv("RS64_WIN_TEST", "7", 1) == 0);
    CHECK(strcmp(getenv("RS64_WIN_TEST"), "7") == 0);
    CHECK(unsetenv("RS64_WIN_TEST") == 0);
    CHECK(getenv("RS64_WIN_TEST") == NULL);
}

TEST(sleep_never_wakes_early_and_is_close) {
    long long best = 1000 * MS;
    int i;
    for (i = 0; i < 40; i++) {
        long long until = now_ns() + 3 * MS;
        long long late;
        rs64_windows_sleep_until_ns(until);
        late = now_ns() - until;
        CHECK(late >= 0);
        if (late < best) {
            best = late;
        }
    }
    checkf(best < 2 * MS, "the best sleep was %lld us late", best / 1000);
}

static void *count_up(void *unused) {
    per_thread++;
    return (void *)(intptr_t)per_thread;
}

TEST(each_thread_has_its_own_variables) {
    pthread_t t;
    void *seen = NULL;
    CHECK(pthread_create(&t, NULL, count_up, NULL) == 0);
    pthread_join(t, &seen);
    CHECK((intptr_t)seen == 4);
    CHECK(per_thread == 3);
}

static volatile int stop;
static volatile int worker_tid;

static void *spin(void *unused) {
    worker_tid = gettid();
    while (!stop) {
    }
    return NULL;
}

static void *wait_long(void *unused) {
    worker_tid = gettid();
    while (!stop) {
        Sleep(400);
    }
    return NULL;
}

static int blocked_after(void *(*body)(void *)) {
    pthread_t t;
    int blocked;
    stop = 0;
    worker_tid = 0;
    pthread_create(&t, NULL, body, NULL);
    while (worker_tid == 0) {
        Sleep(1);
    }
    Sleep(50);
    rs64_windows_thread_blocked(worker_tid);
    Sleep(100);
    blocked = rs64_windows_thread_blocked(worker_tid);
    stop = 1;
    pthread_join(t, NULL);
    return blocked;
}

TEST(a_busy_thread_is_not_blocked_and_a_waiting_one_is) {
    CHECK(!blocked_after(spin));
    CHECK(blocked_after(wait_long));
}

TEST(an_address_finds_its_program) {
    Dl_info info;
    CHECK(dladdr((void *)(uintptr_t)&blocked_after, &info) == 1);
    CHECK(strrchr(info.dli_fname, '/') != NULL);
    CHECK((uintptr_t)info.dli_fbase < (uintptr_t)&blocked_after);
}

TEST(the_core_has_a_number) {
    int core = sched_getcpu();

    check(core >= 0 && core < 64, "the core this thread runs on");
}
