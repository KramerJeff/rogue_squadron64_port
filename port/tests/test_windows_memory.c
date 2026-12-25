#include <windows.h>

#include "PR/ultratypes.h"

#include "../src/host_memory.h"
#include "../src/rdram.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static char self_path[MAX_PATH];

TEST(the_arena_is_at_its_fixed_address) {
    u8 *base = rs64_rdram_base();
    CHECK((uintptr_t)base == 0x10000000u);
    CHECK(rs64_rdram_end() - base == 32 * 1024 * 1024);
    base[0] = 1;
    rs64_rdram_end()[-1] = 2;
    CHECK(base[0] == 1);
}

TEST(the_low_block_fits_32_bits) {
    u8 *p = rs64_low_alloc(100);
    p[99] = 3;
    CHECK((uintptr_t)p < 0x100000000ULL);
}

TEST(a_taken_address_is_refused) {
    CHECK(rs64_host_map((uintptr_t)rs64_rdram_base(), 65536) == NULL);
}

TEST(the_program_is_clear_of_the_arena) {
    uintptr_t first;
    uintptr_t last;
    CHECK(rs64_host_image_bounds((uintptr_t)&self_path, &first, &last) == 0);
    CHECK((uintptr_t)&self_path >= first && (uintptr_t)&self_path <= last);
    CHECK(!rs64_range_aliases(first, last + 1));
}

TEST(low_memory_is_reserved) {
    MEMORY_BASIC_INFORMATION info;
    rs64_guard_low_memory();
    CHECK(VirtualQuery((void *)0x40000000, &info, sizeof(info)) != 0);
    CHECK(info.State != MEM_FREE);
    CHECK(rs64_rdram_base()[0] == 1);
}

static int __attribute__((noinline)) recurse(volatile int depth) {
    volatile char pad[1024];
    pad[0] = (char)depth;
    return recurse(depth + 1) + pad[0];
}

static int crash(const char *how) {
    rs64_install_crash_handler();
    if (strcmp(how, "null") == 0) {
        *(volatile int *)(uintptr_t)8 = 1;
    } else if (strcmp(how, "stack") == 0) {
        return recurse(0);
    } else if (strcmp(how, "abort") == 0) {
        abort();
    }
    return 0;
}

static int run_child(const char *how, char *out, size_t size) {
    char command[1200];
    FILE *p;
    size_t n;
    snprintf(command, sizeof(command), "\"\"%s\" %s 2>&1\"", self_path, how);
    p = _popen(command, "rb");
    n = fread(out, 1, size - 1, p);
    out[n] = '\0';
    return _pclose(p);
}

TEST(a_crash_is_reported_with_its_address) {
    char out[8192];
    CHECK(run_child("null", out, sizeof(out)) == 139);
    checkf(strstr(out, "crash: signal 11 at address 0x8 pc 0x") != NULL, "report was: %s", out);
    CHECK(strstr(out, "rs64(+0x") != NULL);
}

TEST(a_stack_overflow_is_reported) {
    char out[8192];
    CHECK(run_child("stack", out, sizeof(out)) == 139);
    checkf(strstr(out, "crash: signal 11") != NULL, "report was: %s", out);
}

TEST(an_abort_is_reported) {
    char out[8192];
    CHECK(run_child("abort", out, sizeof(out)) == 134);
    checkf(strstr(out, "crash: signal 6") != NULL, "report was: %s", out);
}

int main(int argc, char **argv) {
    if (argc > 1) {
        return crash(argv[1]);
    }
    GetModuleFileNameA(NULL, self_path, sizeof(self_path));
    return rs64_test_run();
}
