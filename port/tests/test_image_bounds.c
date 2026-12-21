#include "PR/ultratypes.h"
#include <stdint.h>
#include <stdio.h>

#include "../src/gfx/gfx.h"

extern char __executable_start[];
extern char _end[];

#include "rs64_test.h"

static int marker = 1;

TEST(test_bounds_contain_own_code) {
    uintptr_t first = 0;
    uintptr_t last = 0;

    check(rs64_image_bounds(&first, &last) == 0, "the image's bounds are found");
    check(first < last, "the image's first byte comes before its last");
    check((uintptr_t)&rs64_image_bounds >= first && (uintptr_t)&rs64_image_bounds <= last,
          "the bounds hold rs64_image_bounds itself");
    check((uintptr_t)&marker >= first && (uintptr_t)&marker <= last, "the bounds hold a static variable");
}

TEST(test_bounds_on_desktop_match_executable) {
    uintptr_t first = 0;
    uintptr_t last = 0;

    rs64_image_bounds(&first, &last);
    check(first == (uintptr_t)__executable_start, "the first byte is __executable_start");
    check(last == (uintptr_t)_end - 1, "the last byte is _end - 1");
}
