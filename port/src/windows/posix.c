#include <windows.h>

#include <errno.h>
#include <pthread.h>
#include <time.h>

#include "include/dlfcn.h"
#include "include/execinfo.h"

#define SECOND_NS 1000000000LL
#define CRASH_STACK (64 * 1024)

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif

BOOL WINAPI QueryThreadCycleTime(HANDLE thread, PULONG64 cycles);

__attribute__((constructor)) static void binary_files(void) {
    _fmode = _O_BINARY;
    _setmode(1, _O_BINARY);
    _setmode(2, _O_BINARY);
    setvbuf(stderr, NULL, _IONBF, 0);
}

int rs64_windows_rename(const char *from, const char *to) {
    if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return 0;
    }
    switch (GetLastError()) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            errno = ENOENT;
            break;
        case ERROR_ACCESS_DENIED:
        case ERROR_SHARING_VIOLATION:
            errno = EACCES;
            break;
        default:
            errno = EIO;
            break;
    }
    return -1;
}

int fsync(int fd) {
    return _commit(fd);
}

long long rs64_windows_pread(int fd, void *out, size_t size, long long at) {
    OVERLAPPED where;
    DWORD got = 0;
    HANDLE file = (HANDLE)_get_osfhandle(fd);
    memset(&where, 0, sizeof(where));
    where.Offset = (DWORD)at;
    where.OffsetHigh = (DWORD)(at >> 32);
    if (size > 0x40000000) {
        size = 0x40000000;
    }
    if (!ReadFile(file, out, (DWORD)size, &got, &where) && GetLastError() != ERROR_HANDLE_EOF) {
        errno = EIO;
        return -1;
    }
    return got;
}

int setenv(const char *name, const char *value, int replace) {
    if (!replace && getenv(name) != NULL) {
        return 0;
    }
    return _putenv_s(name, value) == 0 ? 0 : -1;
}

int unsetenv(const char *name) {
    return _putenv_s(name, "") == 0 ? 0 : -1;
}

int gettid(void) {
    return (int)GetCurrentThreadId();
}

int sched_getcpu(void) {
    return (int)GetCurrentProcessorNumber();
}

int sigaltstack(const stack_t *stack, stack_t *old) {
    ULONG size = CRASH_STACK;
    if (stack != NULL && !(stack->ss_flags & SS_DISABLE)) {
        SetThreadStackGuarantee(&size);
    }
    return 0;
}

int rs64_windows_thread_blocked(int tid) {
    static int seen_tid;
    static ULONG64 seen_cycles;
    ULONG64 cycles = 0;
    HANDLE thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)tid);
    int blocked;
    if (thread == NULL) {
        return 0;
    }
    if (!QueryThreadCycleTime(thread, &cycles)) {
        cycles = 0;
    }
    CloseHandle(thread);
    blocked = cycles != 0 && tid == seen_tid && cycles == seen_cycles;
    seen_tid = tid;
    seen_cycles = cycles;
    return blocked;
}

static long long monotonic_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * SECOND_NS + t.tv_nsec;
}

static pthread_key_t timer_key;
static pthread_once_t timer_once = PTHREAD_ONCE_INIT;

static void close_timer(void *timer) {
    CloseHandle(timer);
}

static void make_timer_key(void) {
    pthread_key_create(&timer_key, close_timer);
}

static HANDLE thread_timer(void) {
    HANDLE timer;
    pthread_once(&timer_once, make_timer_key);
    timer = pthread_getspecific(timer_key);
    if (timer == NULL) {
        timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (timer == NULL) {
            timer = CreateWaitableTimerExW(NULL, NULL, 0, TIMER_ALL_ACCESS);
        }
        pthread_setspecific(timer_key, timer);
    }
    return timer;
}

void rs64_windows_sleep_until_ns(long long until) {
    long long left;
    while ((left = until - monotonic_ns()) > 0) {
        LARGE_INTEGER due;
        HANDLE timer = thread_timer();
        due.QuadPart = -((left + 99) / 100);
        if (timer == NULL || !SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) {
            Sleep((DWORD)(left / 1000000 + 1));
        } else {
            WaitForSingleObject(timer, INFINITE);
        }
    }
}

int dladdr(const void *addr, Dl_info *info) {
    static char name[MAX_PATH];
    HMODULE module = NULL;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, addr,
                            &module)) {
        return 0;
    }
    if (GetModuleFileNameA(module, name, sizeof(name)) == 0) {
        return 0;
    }
    for (char *c = name; *c != '\0'; c++) {
        if (*c == '\\') {
            *c = '/';
        }
    }
    info->dli_fname = name;
    info->dli_fbase = module;
    info->dli_sname = NULL;
    info->dli_saddr = NULL;
    return 1;
}

int backtrace(void **frames, int size) {
    return CaptureStackBackTrace(1, (DWORD)size, frames, NULL);
}

void backtrace_symbols_fd(void *const *frames, int size, int fd) {
    const char *base = (const char *)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    char line[128];
    int i;
    for (i = 0; i < size; i++) {
        const char *pc = frames[i];
        int n;
        if (pc >= base && pc < base + nt->OptionalHeader.SizeOfImage) {
            n = snprintf(line, sizeof(line), "rs64(+0x%llx) [0x%llx]\n", (unsigned long long)(pc - base),
                         (unsigned long long)(uintptr_t)pc);
        } else {
            n = snprintf(line, sizeof(line), "[0x%llx]\n", (unsigned long long)(uintptr_t)pc);
        }
        _write(fd, line, (unsigned)n);
    }
}

int rs64_windows_has_gl(void) {
    static int state;
    if (state == 0) {
        state = LoadLibraryA("libEGL.dll") != NULL && LoadLibraryA("libGLESv2.dll") != NULL ? 1 : -1;
    }
    return state > 0;
}
