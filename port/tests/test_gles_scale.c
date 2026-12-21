#include <stdio.h>

#include "../src/gles/gles.h"

#include "rs64_test.h"

static void span(float a, float b, float scale, int start, int length) {
    int s = -1;
    int l = -1;

    rs64_gles_span(a, b, scale, &s, &l);
    checkf(s == start && l == length, "span(%g, %g, %g) gives %d+%d, want %d+%d", a, b, scale, s, l, start, length);
}

TEST(decal_factor_spans_and_virtual_width) {
    check(rs64_gles_decal_factor(240) == -1.0f, "decal factor is -1 at 240 rows");
    check(rs64_gles_decal_factor(1080) == -4.5f, "decal factor is -4.5 at 1080 rows");
    span(10, 20, 1, 10, 10);
    span(10, 20, 4.5f, 45, 45);
    span(20, 30, 4.5f, 90, 45);
    span(10.25f, 20.5f, 1, 10, 10);
    span(30, 10, 2, 60, 0);
    check(rs64_gles_virtual_width(320, 1440, 1080, 1) == 320.0f, "a 4:3 target keeps 320 columns");
    check(rs64_gles_virtual_width(320, 1920, 1080, 0) == 320.0f, "widescreen off keeps 320 columns");
    check(rs64_gles_virtual_width(320, 1920, 1080, 1) > 426.66f && rs64_gles_virtual_width(320, 1920, 1080, 1) < 426.67f,
          "16:9 shows 426.67 columns");
    check(rs64_gles_virtual_width(320, 2400, 1080, 1) > 533.33f && rs64_gles_virtual_width(320, 2400, 1080, 1) < 533.34f,
          "Thor fill shows 533.33 columns");
}
