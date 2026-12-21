#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static char order[64];
static int verdicts;
static int wrong;

static void verdict(int ok, const char *what) {
    verdicts++;
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", what);
        wrong++;
    }
}

TEST(second_in_file) {
    strcat(order, "b");
    check(1, "a passing check");
    check(check(0, "deliberate failure") == 0, "check returns what it was given");
    CHECK(1 + 1 == 3);
}

TEST(first_runs_by_line) {
    strcat(order, "a");
    check(1, "one");
    checkf(1, "two %d", 2);
}

TEST(no_checks) {
    strcat(order, "c");
}

static void early(void) {
    strcat(order, "0");
}

static void late(void) {
    strcat(order, "z");
}

static Rs64Test early_test = { "early", early, 1, NULL };
static Rs64Test late_test = { "late", late, 100000, NULL };

static long slurp(FILE *f, char *buf, size_t size) {
    size_t n;
    fflush(f);
    rewind(f);
    n = fread(buf, 1, size - 1, f);
    buf[n] = '\0';
    return (long)n;
}

int main(void) {
    char out[2048];
    char err[2048];
    FILE *out_file = tmpfile();
    FILE *err_file = tmpfile();
    int saved_out = dup(1);
    int saved_err = dup(2);
    int result;

    rs64_test_add(&late_test);
    rs64_test_add(&early_test);
    check(1, "a check made before the tests run");
    fflush(stdout);
    fflush(stderr);
    dup2(fileno(out_file), 1);
    dup2(fileno(err_file), 2);
    result = rs64_test_run();
    dup2(saved_out, 1);
    dup2(saved_err, 2);
    slurp(out_file, out, sizeof(out));
    slurp(err_file, err, sizeof(err));

    verdict(strcmp(order, "0bacz") == 0, "tests run in file order, whatever order they were added in");
    verdict(result == 1, "a failed check makes the run return 1");
    verdict(failures == 2, "both failed checks are counted");
    verdict(rs64_checks == 7, "every check is counted");
    verdict(strcmp(out,
                   "main: ok (1 checks)\n"
                   "early: ok (0 checks)\n"
                   "second_in_file: FAILED (4 checks, 2 failed)\n"
                   "first_runs_by_line: ok (2 checks)\n"
                   "no_checks: ok (0 checks)\n"
                   "late: ok (0 checks)\n") == 0,
            "one line per test in file order with its check count");
    verdict(strstr(err, "FAIL deliberate failure\n") != NULL, "a failed check names itself on stderr");
    verdict(strstr(err, "FAIL line 24: 1 + 1 == 3\n") != NULL, "CHECK names its line and condition");
    verdict(strstr(err, "FAIL a passing check") == NULL, "a passing check prints nothing");
    if (wrong != 0) {
        fprintf(stderr, "stdout was:\n%s\nstderr was:\n%s\n", out, err);
        return 1;
    }
    printf("rs64_test_header: ok (%d checks)\n", verdicts);
    return 0;
}
