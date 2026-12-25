#ifndef RS64_WINDOWS_H
#define RS64_WINDOWS_H

#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#define O_CLOEXEC _O_NOINHERIT
#define SS_DISABLE 2

typedef struct {
    void *ss_sp;
    int ss_flags;
    size_t ss_size;
} stack_t;

int rs64_windows_rename(const char *from, const char *to);
int fsync(int fd);
long long rs64_windows_pread(int fd, void *out, size_t size, long long at);
int setenv(const char *name, const char *value, int replace);
int unsetenv(const char *name);
int gettid(void);
int sched_getcpu(void);
int sigaltstack(const stack_t *stack, stack_t *old);
int rs64_windows_thread_blocked(int tid);
void rs64_windows_sleep_until_ns(long long monotonic_ns);
int rs64_windows_has_gl(void);

#define tell rs64_tell
#define localtime_r(when, out) (localtime_s(out, when) == 0 ? (out) : NULL)
#define rename rs64_windows_rename
#define pread rs64_windows_pread
#define mkdir(path, mode) _mkdir(path)

#endif
