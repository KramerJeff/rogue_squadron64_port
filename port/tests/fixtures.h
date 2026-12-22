#ifndef RS64_FIXTURES_H
#define RS64_FIXTURES_H

#include <stddef.h>
#include <stdint.h>

#define FX_HELPER __attribute__((unused)) static

FX_HELPER void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

FX_HELPER void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

FX_HELPER void putf(uint8_t *p, float f) {
    union {
        float f;
        uint32_t u;
    } v;
    v.f = f;
    put32(p, v.u);
}

FX_HELPER uint16_t be16(const uint8_t *p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}

FX_HELPER uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

FX_HELPER uint32_t addr32(const void *p) {
    return (uint32_t)(uintptr_t)p;
}

FX_HELPER int near(double a, double b, double tolerance) {
    return __builtin_fabs(a - b) <= tolerance;
}

#ifndef RS64_FIXTURES_NO_LIBC

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

FX_HELPER void sleep_ms(long ms) {
    struct timespec t;
    t.tv_sec = ms / 1000;
    t.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&t, NULL);
}

FX_HELPER double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

FX_HELPER void fail(const char *what) {
    fprintf(stderr, "%s\n", what);
    exit(1);
}

FX_HELPER void make_temp_dir(char *dir, size_t size, const char *prefix) {
    const char *base = getenv("TMPDIR");
    if (base == NULL) {
        base = "/tmp";
    }
    snprintf(dir, size, "%s/%s_XXXXXX", base, prefix);
    if (mkdtemp(dir) == NULL) {
        fprintf(stderr, "cannot make a temp dir\n");
        exit(1);
    }
}

FX_HELPER uint8_t *slurp(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    uint8_t *data;
    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = malloc(*size > 0 ? (size_t)*size : 1);
    if (data != NULL && fread(data, 1, (size_t)*size, f) != (size_t)*size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    return data;
}

FX_HELPER uint8_t *fx_arena(uint8_t *rdram, uint32_t base, uint32_t slot_size, int slot) {
    uint8_t *p = rdram + base + (size_t)slot * slot_size;
    memset(p, 0, slot_size);
    return p;
}

#define FX_ARENA(base, slot_size)                                    \
    FX_HELPER uint8_t *arena(int slot) {                             \
        return fx_arena(rs64_rdram_base(), (base), (slot_size), slot); \
    }

typedef struct FxCase {
    const char *name;
    void (*entry)(void);
} FxCase;

FX_HELPER int fx_fork_case(const char *name, unsigned alarm_s, void (*body)(const void *), const void *arg) {
    pid_t pid;
    int status;

    pid = fork();
    if (pid == 0) {
        alarm(alarm_s);
        body(arg);
        _exit(5);
    }
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "FAIL %s (status 0x%x)\n", name, status);
        return 1;
    }
    return 0;
}

__attribute__((unused)) static void (*fx_case_runner)(void (*entry)(void));

FX_HELPER void fx_run_entry(const void *arg) {
    fx_case_runner(((const FxCase *)arg)->entry);
}

FX_HELPER int fx_run_cases(const FxCase *cases, size_t count, int argc, char **argv, void (*runner)(void (*)(void))) {
    size_t i;
    int failed = 0;

    fx_case_runner = runner;
    for (i = 0; i < count; i++) {
        if (argc > 1 && strcmp(argv[1], cases[i].name) != 0) {
            continue;
        }
        failed += fx_fork_case(cases[i].name, 5, fx_run_entry, &cases[i]);
    }
    return failed;
}

#endif

#endif
