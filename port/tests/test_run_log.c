#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/rdram.h"
#include "../src/run_log.h"

#include "rs64_test.h"

static void read_file(const char *dir, const char *name, char *out, size_t size) {
    char path[512];
    FILE *f;
    size_t n = 0;

    snprintf(path, sizeof(path), "%s/%s", dir, name);
    out[0] = '\0';
    f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    n = fread(out, 1, size - 1, f);
    out[n] = '\0';
    fclose(f);
}

static int count_files(const char *dir) {
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;

    if (d == NULL) {
        return -1;
    }
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) {
            n++;
        }
    }
    closedir(d);
    return n;
}

static void make_temp(char *dir, size_t size) {
    snprintf(dir, size, "/tmp/rs64_run_log_XXXXXX");
    if (mkdtemp(dir) == NULL) {
        perror("mkdtemp");
        exit(1);
    }
}

static void say(const char *s) {
    if (write(2, s, strlen(s)) < 0) {
    }
}

TEST(test_second_open_keeps_previous) {
    char dir[64];
    char text[64];
    int saved = dup(2);

    make_temp(dir, sizeof(dir));
    check(rs64_run_log_open(dir) == 0, "first open succeeds");
    say("one");
    check(rs64_run_log_open(dir) == 0, "second open succeeds");
    say("two");
    dup2(saved, 2);
    close(saved);
    read_file(dir, "previous_run.log", text, sizeof(text));
    check(strcmp(text, "one") == 0, "previous_run.log holds the first run");
    read_file(dir, "last_run.log", text, sizeof(text));
    check(strcmp(text, "two") == 0, "last_run.log holds the second run");
    check(count_files(dir) == 2, "no third file");
}

TEST(test_third_open_drops_the_oldest) {
    char dir[64];
    char text[64];
    int saved = dup(2);

    make_temp(dir, sizeof(dir));
    rs64_run_log_open(dir);
    say("one");
    rs64_run_log_open(dir);
    say("two");
    rs64_run_log_open(dir);
    say("three");
    dup2(saved, 2);
    close(saved);
    read_file(dir, "previous_run.log", text, sizeof(text));
    check(strcmp(text, "two") == 0, "previous_run.log holds the second run");
    read_file(dir, "last_run.log", text, sizeof(text));
    check(strcmp(text, "three") == 0, "last_run.log holds the third run");
    check(count_files(dir) == 2, "still two files");
}

TEST(test_missing_dir_is_made) {
    char dir[64];
    char logs[96];
    char text[64];
    int saved = dup(2);

    make_temp(dir, sizeof(dir));
    snprintf(logs, sizeof(logs), "%s/logs", dir);
    check(rs64_run_log_open(logs) == 0, "open makes the missing directory");
    say("made");
    dup2(saved, 2);
    close(saved);
    read_file(logs, "last_run.log", text, sizeof(text));
    check(strcmp(text, "made") == 0, "the log is in the new directory");
}

TEST(test_unwritable_dir_fails_and_keeps_stderr) {
    int saved = dup(2);
    struct stat before;
    struct stat after;

    fstat(2, &before);
    check(rs64_run_log_open("/proc/rs64_no_such_dir") != 0, "open in an unwritable place fails");
    fstat(2, &after);
    check(before.st_ino == after.st_ino && before.st_dev == after.st_dev, "stderr unchanged after a failure");
    dup2(saved, 2);
    close(saved);
}

TEST(test_crash_report_lands_in_log) {
    char dir[64];
    char text[4096];
    char *base;
    char *rest;
    pid_t pid;
    int status = 0;

    make_temp(dir, sizeof(dir));
    pid = fork();
    if (pid == 0) {
        if (rs64_run_log_open(dir) != 0) {
            _exit(2);
        }
        rs64_crash_set_image_base((uintptr_t)0x5a5a000);
        rs64_install_crash_handler();
        raise(SIGSEGV);
        raise(SIGSEGV);
        _exit(3);
    }
    waitpid(pid, &status, 0);
    check(WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV, "the child dies of the signal");
    read_file(dir, "last_run.log", text, sizeof(text));
    check(strstr(text, "crash: signal 11") != NULL, "the crash line is in the log");
    base = strstr(text, "base 0x5a5a000\n");
    check(base != NULL, "the image base line is in the log");
    rest = base != NULL ? strchr(base, '\n') + 1 : NULL;
    check(rest != NULL && strchr(rest, '\n') != NULL, "a backtrace line follows");
}
