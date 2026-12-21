#ifndef RS64_TEST_H
#define RS64_TEST_H

#include <stdarg.h>
#include <stdio.h>

typedef struct Rs64Test {
    const char *name;
    void (*fn)(void);
    int line;
    struct Rs64Test *next;
} Rs64Test;

static int failures;
static long rs64_checks;
static Rs64Test *rs64_tests;

extern long rs64_stub_unexpected __attribute__((weak));

__attribute__((unused)) static int check(int ok, const char *what) {
    rs64_checks++;
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", what);
        failures++;
    }
    return ok;
}

__attribute__((unused, format(printf, 2, 3))) static int checkf(int ok, const char *fmt, ...) {
    va_list args;

    rs64_checks++;
    if (!ok) {
        fputs("FAIL ", stderr);
        va_start(args, fmt);
        vfprintf(stderr, fmt, args);
        va_end(args);
        fputc('\n', stderr);
        failures++;
    }
    return ok;
}

#define RS64_ZERO_STUB(name) __attribute__((used)) const char rs64_zero_stub_##name = 0

#define CHECK(cond) checkf((cond) != 0, "line %d: %s", __LINE__, #cond)

__attribute__((unused)) static void rs64_test_add(Rs64Test *test) {
    Rs64Test **at = &rs64_tests;

    while (*at != NULL && (*at)->line <= test->line) {
        at = &(*at)->next;
    }
    test->next = *at;
    *at = test;
}

#define TEST(name)                                                                \
    static void name(void);                                                       \
    static Rs64Test rs64_test_##name = { #name, name, __LINE__, NULL };           \
    __attribute__((constructor)) static void rs64_register_##name(void) {         \
        rs64_test_add(&rs64_test_##name);                                         \
    }                                                                             \
    static void name(void)

__attribute__((unused)) static void rs64_test_report(const char *name, long checks, int failed) {
    if (failed == 0) {
        printf("%s: ok (%ld checks)\n", name, checks);
    } else {
        printf("%s: FAILED (%ld checks, %d failed)\n", name, checks, failed);
    }
}

__attribute__((unused)) static int rs64_test_run(void) {
    Rs64Test *test;

    if (rs64_checks != 0 || failures != 0) {
        rs64_test_report("main", rs64_checks, failures);
    }
    for (test = rs64_tests; test != NULL; test = test->next) {
        long checks = rs64_checks;
        int failed = failures;
        long stubs = &rs64_stub_unexpected != NULL ? rs64_stub_unexpected : 0;

        test->fn();
        if (&rs64_stub_unexpected != NULL) {
            checkf(rs64_stub_unexpected == stubs, "%s called a generated stub", test->name);
        }
        rs64_test_report(test->name, rs64_checks - checks, failures - failed);
    }
    fflush(stdout);
    fflush(stderr);
    return failures != 0;
}

#ifndef RS64_TEST_OWN_MAIN
int main(void) {
    return rs64_test_run();
}
#endif

#endif
