#include <windows.h>

#include <signal.h>
#include <stdint.h>

#include "../rdram.h"
#include "../host_memory.h"
#include "include/execinfo.h"

#define GRANULE 0x10000ULL
#define MAX_FRAMES 64

static uintptr_t image_base;
static volatile LONG crash_reported;

void *rs64_host_map(uintptr_t at, size_t size) {
    return VirtualAlloc((void *)at, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
}

void rs64_host_unmap(void *p, size_t size) {
    VirtualFree(p, 0, MEM_RELEASE);
}

int rs64_host_image_bounds(uintptr_t self, uintptr_t *first, uintptr_t *last) {
    HMODULE module = NULL;
    const IMAGE_NT_HEADERS *nt;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (const char *)self, &module)) {
        return -1;
    }
    nt = (const IMAGE_NT_HEADERS *)((const char *)module + ((const IMAGE_DOS_HEADER *)module)->e_lfanew);
    *first = (uintptr_t)module;
    *last = (uintptr_t)module + nt->OptionalHeader.SizeOfImage - 1;
    return 0;
}

void rs64_guard_low_memory(void) {
    MEMORY_BASIC_INFORMATION info;
    unsigned long long at = RS64_LOW_START;
    rs64_rdram_base();
    while (VirtualQuery((void *)(uintptr_t)at, &info, sizeof(info)) != 0) {
        unsigned long long lo = (uintptr_t)info.BaseAddress;
        unsigned long long hi = lo + info.RegionSize;
        if (info.State == MEM_FREE && at < RS64_LOW_END) {
            unsigned long long from = (lo + GRANULE - 1) & ~(GRANULE - 1);
            unsigned long long to = hi < RS64_LOW_END ? hi : RS64_LOW_END;
            if (from < to) {
                VirtualAlloc((void *)(uintptr_t)from, (size_t)(to - from), MEM_RESERVE, PAGE_NOACCESS);
            }
        } else if (info.State == MEM_COMMIT && lo >= RS64_LOW_END) {
            rs64_warn_if_aliased(lo, hi);
        }
        at = hi;
    }
}

void rs64_guard_arena_aliases(void) {
}

void rs64_crash_set_image_base(uintptr_t base) {
    image_base = base;
}

void rs64_stop_core_dumps(void) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
}

static void print_stack(CONTEXT at) {
    int i;
    for (i = 0; i < MAX_FRAMES && at.Rip != 0; i++) {
        DWORD64 base;
        DWORD64 frame;
        void *data = NULL;
        void *pc;
        RUNTIME_FUNCTION *fn;
        pc = (void *)(uintptr_t)at.Rip;
        backtrace_symbols_fd(&pc, 1, 2);
        fn = RtlLookupFunctionEntry(at.Rip, &base, NULL);
        if (fn == NULL) {
            if (i > 0 || IsBadReadPtr((void *)at.Rsp, 8)) {
                return;
            }
            at.Rip = *(DWORD64 *)at.Rsp;
            at.Rsp += 8;
            continue;
        }
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, at.Rip, fn, &at, &data, &frame, NULL);
    }
}

static int signal_of(DWORD code) {
    switch (code) {
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
            return 4;
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_INT_OVERFLOW:
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        case EXCEPTION_FLT_INVALID_OPERATION:
            return 8;
        default:
            return 11;
    }
}

static void report(int sig, uintptr_t address, const CONTEXT *at) {
    char msg[160];
    int n;
    if (InterlockedExchange(&crash_reported, 1) != 0) {
        TerminateProcess(GetCurrentProcess(), (UINT)(128 + sig));
    }
    n = snprintf(msg, sizeof(msg), "crash: signal %d at address 0x%llx pc 0x%llx\ncrash: image base 0x%llx\n", sig,
                 (unsigned long long)address, (unsigned long long)at->Rip, (unsigned long long)image_base);
    _write(2, msg, (unsigned)n);
    print_stack(*at);
    TerminateProcess(GetCurrentProcess(), (UINT)(128 + sig));
}

static LONG WINAPI on_exception(EXCEPTION_POINTERS *e) {
    const EXCEPTION_RECORD *r = e->ExceptionRecord;
    uintptr_t address = (uintptr_t)r->ExceptionAddress;
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
        address = r->ExceptionInformation[1];
    }
    report(signal_of(r->ExceptionCode), address, e->ContextRecord);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void on_abort(int sig) {
    CONTEXT at;
    RtlCaptureContext(&at);
    report(6, 0, &at);
}

void rs64_install_crash_handler(void) {
    stack_t stack = {0};
    rs64_stop_core_dumps();
    sigaltstack(&stack, NULL);
    SetUnhandledExceptionFilter(on_exception);
    signal(SIGABRT, on_abort);
}
