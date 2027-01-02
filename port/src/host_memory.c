#define _GNU_SOURCE
#include <execinfo.h>
#include <link.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <ucontext.h>
#include <unistd.h>

#include "rdram.h"
#include "host_memory.h"

#define MAX_BLOCKS 64
#define BLOCKS_BELOW 8
#define BLOCKS_ABOVE 1
#define RS64_ALT_STACK_SIZE (64 * 1024)

static uintptr_t image_base;

void *rs64_host_map(uintptr_t at, size_t size) {
    void *p = mmap((void *)at, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED) {
        return NULL;
    }
    if ((uintptr_t)p != at) {
        munmap(p, size);
        return NULL;
    }
    return p;
}

void rs64_host_unmap(void *p, size_t size) {
    munmap(p, size);
}

struct ImageSearch {
    uintptr_t self;
    uintptr_t first;
    uintptr_t last;
    int found;
};

static int image_search(struct dl_phdr_info *info, size_t size, void *data) {
    struct ImageSearch *s = data;
    uintptr_t first = UINTPTR_MAX;
    uintptr_t last = 0;
    int holds = 0;
    int i;

    for (i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        uintptr_t lo;
        uintptr_t hi;
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) {
            continue;
        }
        lo = info->dlpi_addr + ph->p_vaddr;
        hi = lo + ph->p_memsz - 1;
        if (lo < first) {
            first = lo;
        }
        if (hi > last) {
            last = hi;
        }
        if (s->self >= lo && s->self <= hi) {
            holds = 1;
        }
    }
    if (!holds) {
        return 0;
    }
    s->first = first;
    s->last = last;
    s->found = 1;
    return 1;
}

int rs64_host_image_bounds(uintptr_t self, uintptr_t *first, uintptr_t *last) {
    struct ImageSearch s;

    s.self = self;
    s.found = 0;
    dl_iterate_phdr(image_search, &s);
    if (!s.found) {
        return -1;
    }
    *first = s.first;
    *last = s.last;
    return 0;
}

static int reserve(unsigned long long from, unsigned long long to) {
    void *p;

    if (to <= from) {
        return 1;
    }
    p = mmap((void *)(uintptr_t)from, (size_t)(to - from), PROT_NONE,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
    return p != MAP_FAILED;
}

int rs64_in_stack_room(unsigned long long from, unsigned long long to, unsigned long long stack_top) {
    return stack_top != 0 && from < stack_top && to > stack_top - RS64_STACK_ROOM;
}

static void reserve_window(unsigned long long at, unsigned long long stack_top) {
    unsigned long long piece = 1024 * 1024;
    unsigned long long i;

    if (!rs64_in_stack_room(at, at + RS64_ARENA_SIZE, stack_top) && reserve(at, at + RS64_ARENA_SIZE)) {
        return;
    }
    for (i = 0; i < RS64_ARENA_SIZE; i += piece) {
        if (!rs64_in_stack_room(at + i, at + i + piece, stack_top)) {
            reserve(at + i, at + i + piece);
        }
    }
}

static int add_block(unsigned long long *blocks, int count, int room, unsigned long long block) {
    int i;

    for (i = 0; i < count; i++) {
        if (blocks[i] == block) {
            return count;
        }
    }
    if (count < room) {
        blocks[count++] = block;
    }
    return count;
}

static void reserve_aliases(const unsigned long long *blocks, int count, unsigned long long stack_top) {
    unsigned long long done[MAX_BLOCKS * (BLOCKS_BELOW + 1 + BLOCKS_ABOVE)];
    int done_count = 0;
    int i;
    int near;

    for (i = 0; i < count; i++) {
        for (near = -BLOCKS_BELOW; near <= BLOCKS_ABOVE; near++) {
            unsigned long long block = blocks[i] + near;
            int before = done_count;

            if (block == 0 || block > blocks[i] + BLOCKS_ABOVE) {
                continue;
            }
            done_count = add_block(done, done_count, sizeof(done) / sizeof(done[0]), block);
            if (done_count == before) {
                continue;
            }
            reserve_window(block * RS64_LOW_END + RS64_ARENA_ADDRESS, stack_top);
            reserve_window(block * RS64_LOW_END + RS64_ARENA_ADDRESS + RS64_LOW_END / 2, stack_top);
        }
    }
}

static void guard_memory(int guard_low) {
    rs64_rdram_base();
#ifdef __linux__
    FILE *maps = fopen("/proc/self/maps", "r");
    unsigned long long cursor = RS64_LOW_START;
    unsigned long long blocks[MAX_BLOCKS];
    int block_count = 0;
    unsigned long long stack_top = 0;
    char line[512];
    if (maps == NULL) {
        fprintf(stderr, "rs64: warning: no /proc/self/maps, so pointers cut to 32 bits will not fault\n");
        return;
    }
    while (fgets(line, sizeof(line), maps) != NULL) {
        unsigned long long lo, hi;
        if (sscanf(line, "%llx-%llx", &lo, &hi) != 2) {
            continue;
        }
        if (lo >= RS64_LOW_END) {
            rs64_warn_if_aliased(lo, hi);
            if (strstr(line, "[stack]") != NULL) {
                stack_top = hi;
            }
            block_count = add_block(blocks, block_count, MAX_BLOCKS, lo / RS64_LOW_END);
        }
        if (!guard_low || cursor >= RS64_LOW_END) {
            continue;
        }
        if (lo > cursor) {
            reserve(cursor, lo < RS64_LOW_END ? lo : RS64_LOW_END);
        }
        if (hi > cursor) {
            cursor = hi;
        }
    }
    fclose(maps);
    if (guard_low && cursor < RS64_LOW_END) {
        reserve(cursor, RS64_LOW_END);
    }
    reserve_aliases(blocks, block_count, stack_top);
#endif
}

void rs64_guard_low_memory(void) {
    guard_memory(1);
}

void rs64_guard_arena_aliases(void) {
    guard_memory(0);
}

static char *put_text(char *out, const char *s) {
    while (*s != '\0') {
        *out++ = *s++;
    }
    return out;
}

static char *put_hex(char *out, uintptr_t v) {
    char digits[16];
    int n = 0;
    *out++ = '0';
    *out++ = 'x';
    do {
        digits[n++] = "0123456789abcdef"[v & 15];
        v >>= 4;
    } while (v != 0);
    while (n > 0) {
        *out++ = digits[--n];
    }
    return out;
}

void rs64_crash_set_image_base(uintptr_t base) {
    image_base = base;
}

void rs64_stop_core_dumps(void) {
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
}

static volatile sig_atomic_t crash_reported;

static void on_crash(int sig, siginfo_t *info, void *ctx) {
    char msg[160];
    char *out = msg;
    void *frames[64];
    ucontext_t *uc = ctx;
    void *pc = NULL;
    struct sigaction dfl;
    int n;
    if (crash_reported) {
        _exit(128 + sig);
    }
    crash_reported = 1;
#if defined(__x86_64__)
    pc = (void *)uc->uc_mcontext.gregs[REG_RIP];
#elif defined(__aarch64__)
    pc = (void *)uc->uc_mcontext.pc;
#endif
    out = put_text(out, "crash: signal ");
    if (sig >= 10) {
        *out++ = (char)('0' + sig / 10);
    }
    *out++ = (char)('0' + sig % 10);
    out = put_text(out, " at address ");
    out = put_hex(out, (uintptr_t)info->si_addr);
    out = put_text(out, " pc ");
    out = put_hex(out, (uintptr_t)pc);
    *out++ = '\n';
    out = put_text(out, "crash: image base ");
    out = put_hex(out, image_base);
    *out++ = '\n';
    if (write(2, msg, (size_t)(out - msg)) < 0) {
    }
    n = backtrace(frames, 64);
    backtrace_symbols_fd(frames, n, 2);
    rs64_stop_core_dumps();
    memset(&dfl, 0, sizeof(dfl));
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    sigaction(sig, &dfl, NULL);
}

void rs64_install_crash_handler(void) {
    struct sigaction sa;
    stack_t alt;
    void *frames[1];
    backtrace(frames, 1);
    alt.ss_sp = malloc(RS64_ALT_STACK_SIZE);
    alt.ss_size = RS64_ALT_STACK_SIZE;
    alt.ss_flags = 0;
    sigaltstack(&alt, NULL);
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = on_crash;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
}
