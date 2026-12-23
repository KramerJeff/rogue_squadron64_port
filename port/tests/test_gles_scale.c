#include <stdio.h>

#include "../src/gles/gles.h"

#include "rs64_test.h"

static void span(float a, float b, float scale, int start, int length) {
    int s = -1;
    int l = -1;

    rs64_gles_span(a, b, scale, 0, &s, &l);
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
    check(rs64_gles_virtual_width(320, 1440, 1080, 1, 1.0f) == 320.0f, "a 4:3 target keeps 320 columns");
    check(rs64_gles_virtual_width(320, 1920, 1080, 0, 1.0f) == 320.0f, "widescreen off keeps 320 columns");
    check(rs64_gles_virtual_width(320, 1920, 1080, 1, 1.0f) > 426.66f && rs64_gles_virtual_width(320, 1920, 1080, 1, 1.0f) < 426.67f,
          "16:9 shows 426.67 columns");
    check(rs64_gles_virtual_width(320, 2400, 1080, 1, 1.0f) > 533.33f && rs64_gles_virtual_width(320, 2400, 1080, 1, 1.0f) < 533.34f,
          "Thor fill shows 533.33 columns");
}

static void picture(int out_w, int out_h, int wide, int start, int length) {
    double scale = 0;
    double offset = 0;
    int s = -1;
    int l = -1;

    rs64_gles_columns(320, out_w, out_h, wide, 1.0f, &scale, &offset);
    rs64_gles_span(0, 320, scale, offset, &s, &l);
    checkf(s == start && l == length, "%dx%d wide %d: the picture covers %d+%d, want %d+%d", out_w, out_h, wide, s, l,
           start, length);
}

TEST(the_picture_fills_whole_columns) {
    double scale = 0;
    double offset = 0;
    int s = -1;
    int l = -1;

    picture(1920, 1080, 1, 240, 1440);
    picture(1280, 720, 1, 160, 960);
    picture(3840, 2160, 1, 480, 2880);
    picture(2400, 1080, 1, 480, 1440);
    picture(1440, 1080, 1, 0, 1440);
    picture(320, 240, 1, 0, 320);
    picture(1920, 1080, 0, 0, 1920);
    picture(1280, 720, 0, 0, 1280);
    picture(1600, 1200, 1, 0, 1600);
    rs64_gles_columns(320, 1920, 1080, 1, 1.0f, &scale, &offset);
    rs64_gles_span(-offset / scale, 320 + offset / scale, scale, offset, &s, &l);
    checkf(s == 0 && l == 1920, "1920x1080 wide: a full-width scissor covers %d+%d, want 0+1920", s, l);
    rs64_gles_span(160, 320, scale, offset, &s, &l);
    checkf(s == 960 && l == 720, "1920x1080 wide: the right half covers %d+%d, want 960+720", s, l);
}

static void zoomed(int out_w, int out_h, float zoom, float want_width, int start, int length) {
    float width = rs64_gles_virtual_width(512, out_w, out_h, 1, zoom);
    double scale = 0;
    double offset = 0;
    double want = zoom * 4.0 * out_h / (3.0 * 512);
    int s = -1;
    int l = -1;

    rs64_gles_columns(512, out_w, out_h, 1, zoom, &scale, &offset);
    rs64_gles_span(0, 512, scale, offset, &s, &l);
    checkf(width > want_width - 0.01f && width < want_width + 0.01f, "%dx%d zoom %g: %g columns, want %g", out_w, out_h, zoom,
           width, want_width);
    checkf(scale > want - 1e-3 && scale < want + 1e-3, "%dx%d zoom %g: column scale %g, want %g", out_w, out_h, zoom, scale,
           want);
    checkf(s == start && l == length, "%dx%d zoom %g: the picture covers %d+%d, want %d+%d", out_w, out_h, zoom, s, l, start,
           length);
}

TEST(a_zoom_keeps_the_pixel_shape) {
    zoomed(1920, 1080, 1.5f, 455.111f, -120, 2160);
    zoomed(2400, 1080, 1.5f, 568.889f, 120, 2160);
    zoomed(1920, 1080, 4.0f / 3.0f, 512.0f, 0, 1920);
    zoomed(1920, 1080, 1.0f, 682.667f, 240, 1440);
}

static void flight(int out_w, int out_h, float zoom, float want_width) {
    float width = rs64_gles_virtual_width(320, out_w, out_h, 1, zoom);
    double scale = 0;
    double offset = 0;
    int s = -1;
    int l = -1;

    rs64_gles_columns(320, out_w, out_h, 1, zoom, &scale, &offset);
    checkf(width > want_width - 0.01f && width < want_width + 0.01f, "flight %dx%d: %g columns, want %g", out_w, out_h, width,
           want_width);
    checkf(scale > zoom * out_h / 240.0 - 1e-3 && scale < zoom * out_h / 240.0 + 1e-3,
           "flight %dx%d: a column is %g wide, a line %g high", out_w, out_h, scale, zoom * out_h / 240.0);
    rs64_gles_span(-(width - 320) / 2, 320 + (width - 320) / 2, scale, offset, &s, &l);
    checkf(s == 0 && l == out_w, "flight %dx%d: a full-width scissor covers %d+%d", out_w, out_h, s, l);
}

TEST(flight_shows_fewer_columns_under_the_zoom) {
    flight(1920, 1080, 240.0f / 221.0f, 392.889f);
    flight(2400, 1080, 240.0f / 221.0f, 491.111f);
    flight(1920, 1080, 240.0f / 229.0f, 407.111f);
    flight(2400, 1080, 240.0f / 229.0f, 508.889f);
    flight(854, 480, 240.0f / 229.0f, 407.429f);
    flight(1200, 540, 240.0f / 229.0f, 508.889f);
}

TEST(a_zoom_needs_widescreen) {
    double scale = 0;
    double offset = 0;

    check(rs64_gles_virtual_width(512, 1920, 1080, 0, 1.5f) == 512.0f, "off: a zoom changes no width");
    check(rs64_gles_virtual_width(512, 1440, 1080, 1, 1.5f) == 512.0f, "4:3: a zoom changes no width");
    rs64_gles_columns(512, 1440, 1080, 1, 1.5f, &scale, &offset);
    check(scale == 1440.0 / 512 && offset == 0.0, "4:3: a zoom changes no columns");
    rs64_gles_columns(512, 1920, 1080, 0, 1.5f, &scale, &offset);
    check(scale == 1920.0 / 512 && offset == 0.0, "off: a zoom changes no columns");
}
