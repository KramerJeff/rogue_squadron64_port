#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/gfx/gfx.h"
#include "../src/widescreen.h"

#include "rs64_test.h"
#include "fixtures.h"

static OSViMode title_mode(void) {
    OSViMode m;
    memset(&m, 0, sizeof(m));
    m.comRegs.ctrl = 0x3016 | 0x40;
    m.comRegs.width = 1024;
    m.comRegs.xScale = 0x333;
    m.fldRegs[0].origin = 1024;
    m.fldRegs[1].origin = 2048;
    m.fldRegs[0].yScale = 0x400;
    m.fldRegs[1].yScale = 0x400;
    m.fldRegs[0].vStart = (51u << 16) | 493;
    m.fldRegs[1].vStart = (53u << 16) | 495;
    return m;
}

static OSViMode mission_mode(void) {
    OSViMode m;
    memset(&m, 0, sizeof(m));
    m.comRegs.ctrl = 0x3016;
    m.comRegs.width = 320;
    m.comRegs.xScale = 0x200;
    m.fldRegs[0].origin = 640;
    m.fldRegs[1].origin = 640;
    m.fldRegs[0].yScale = 0x400;
    m.fldRegs[1].yScale = 0x400;
    m.fldRegs[0].vStart = (53u << 16) | 495;
    m.fldRegs[1].vStart = (53u << 16) | 495;
    return m;
}

TEST(title_is_one_row_per_tv_line) {
    OSViMode m = title_mode();
    Rs64ViPlace p;
    check(rs64_vi_place(&m, 512, &p) == 1 && p.valid, "title: placed");
    check(near(p.top, 8.0f, 1e-4f), "title: picture top 8 lines down");
    check(near(p.height, 221.0f, 1e-4f), "title: 221 lines tall");
    check(near(p.first_row, 1.0f, 1e-4f), "title: the origin starts the picture at row 1");
    check(near(p.lines_per_row, 0.5f, 1e-4f), "title: each row covers half a line");
}

TEST(blanked_mode_shows_nothing) {
    OSViMode m = title_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    m.fldRegs[0].vStart = (51u << 16) | 51;
    check(rs64_vi_place(&m, 512, &p) == 1 && near(p.height, 0.0f, 1e-4f), "blanked: placed with no lines");
    rs64_vi_place_output(&p, 240, 1.0f, &o);
    check(near(o.top, o.bottom, 1e-4f), "blanked: an empty picture");
}

TEST(title_output_240) {
    OSViMode m = title_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    rs64_vi_place(&m, 512, &p);
    rs64_vi_place_output(&p, 240, 1.0f, &o);
    check(near(o.offset, 7.5f, 1e-4f), "title 240: row 0 at 7.5");
    check(near(o.scale, 0.5f, 1e-4f), "title 240: half an output row per row");
    check(near(o.top, 8.0f, 1e-4f) && near(o.bottom, 229.0f, 1e-4f), "title 240: picture rows 8 to 229");
}

TEST(title_output_480) {
    OSViMode m = title_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    rs64_vi_place(&m, 512, &p);
    rs64_vi_place_output(&p, 480, 1.0f, &o);
    check(near(o.offset, 15.0f, 1e-4f) && near(o.scale, 1.0f, 1e-4f), "title 480: row r on capture row 15 + r");
    check(near(o.top, 16.0f, 1e-4f) && near(o.bottom, 458.0f, 1e-4f), "title 480: capture rows 16 to 457");
}

TEST(mission_output) {
    OSViMode m = mission_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    check(rs64_vi_place(&m, 320, &p) == 1, "mission: placed");
    check(near(p.top, 8.0f, 1e-4f) && near(p.height, 221.0f, 1e-4f), "mission: 221 lines from line 8");
    check(near(p.first_row, 1.0f, 1e-4f) && near(p.lines_per_row, 1.0f, 1e-4f), "mission: one row per line from row 1");
    rs64_vi_place_output(&p, 240, 1.0f, &o);
    check(near(o.offset, 7.0f, 1e-4f) && near(o.scale, 1.0f, 1e-4f), "mission 240: row r on line 7 + r");
    check(near(o.top, 8.0f, 1e-4f) && near(o.bottom, 229.0f, 1e-4f), "mission 240: picture rows 8 to 229");
}

TEST(boot_lpn1_output) {
    OSViMode m = mission_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    m.fldRegs[0].vStart = (37u << 16) | 511;
    rs64_vi_place(&m, 320, &p);
    rs64_vi_place_output(&p, 240, 1.0f, &o);
    check(near(o.top, 0.0f, 1e-4f) && near(o.bottom, 237.0f, 1e-4f), "boot lpn1: 237 lines from the top");
}

TEST(thirty_two_bit_rows) {
    OSViMode m = mission_mode();
    Rs64ViPlace p;
    m.comRegs.ctrl = (m.comRegs.ctrl & ~3u) | 3;
    m.fldRegs[0].origin = 1280;
    rs64_vi_place(&m, 320, &p);
    check(near(p.first_row, 1.0f, 1e-4f), "32-bit: origin counted in 4-byte pixels");
}

TEST(unusable_modes_are_not_placed) {
    OSViMode m = title_mode();
    Rs64ViPlace p;
    check(rs64_vi_place(&m, 0, &p) == 0 && !p.valid, "no framebuffer width");
    m.fldRegs[0].vStart = (300u << 16) | 200;
    check(rs64_vi_place(&m, 512, &p) == 0 && !p.valid, "end before start");
    m = title_mode();
    m.fldRegs[0].yScale = 0;
    check(rs64_vi_place(&m, 512, &p) == 0 && !p.valid, "zero y scale");
    m = title_mode();
    m.comRegs.width = 0;
    check(rs64_vi_place(&m, 512, &p) == 0 && !p.valid, "zero width");
}

typedef struct {
    const char *name;
    u32 fb_width, border, interlaced;
    u32 area;
    float height;
    float zoom_16_10, zoom_16_9, zoom_fill;
} Screen;

static const Screen screens[] = {
    {"level cutscene", 640, 35, 0, RS64_AREA_ZOOM, 167.0f, 1.2f / 0.86f, 240.0f / 167.0f, 240.0f / 167.0f},
    {"hi-res cutscene", 640, 70, 1, RS64_AREA_ZOOM, 167.0f, 1.2f / 0.86f, 240.0f / 167.0f, 240.0f / 167.0f},
    {"hangar", 512, 70, 1, RS64_AREA_ZOOM, 167.0f, 1.2f / 0.86f, 240.0f / 167.0f, 240.0f / 167.0f},
    {"crawl", 640, 90, 1, RS64_AREA_ZOOM | RS64_AREA_FIT, 147.0f, 1.2f, 4.0f / 3.0f, 240.0f / 147.0f},
    {"concert hall", 512, 90, 1, RS64_AREA_ZOOM | RS64_AREA_FIT, 147.0f, 1.2f, 4.0f / 3.0f, 240.0f / 147.0f},
    {"title", 512, 16, 1, RS64_AREA_ZOOM, 221.0f, 240.0f / 221.0f, 240.0f / 221.0f, 240.0f / 221.0f},
    {"boot logo", 640, 8, 0, RS64_AREA_WIDE | RS64_AREA_ZOOM, 221.0f, 240.0f / 221.0f, 240.0f / 221.0f, 240.0f / 221.0f},
    {"wide without a zoom", 320, 8, 0, RS64_AREA_WIDE, 221.0f, 1.0f, 1.0f, 1.0f},
    {"mission", 320, 8, 0, RS64_AREA_WIDE | RS64_AREA_ZOOM, 221.0f, 240.0f / 221.0f, 240.0f / 221.0f, 240.0f / 221.0f},
    {"hi-res mission", 512, 8, 1, RS64_AREA_WIDE | RS64_AREA_ZOOM, 229.0f, 240.0f / 229.0f, 240.0f / 229.0f, 240.0f / 229.0f},
    {"legal", 640, 0, 1, 0, 237.0f, 1.0f, 1.0f, 1.0f},
};

static Rs64ViPlace screen_place(const Screen *s) {
    OSViMode m = s->interlaced ? title_mode() : mission_mode();
    u32 lines = s->interlaced ? s->border : s->border * 2;
    u32 base = s->interlaced ? 35 : 37;
    Rs64ViPlace p;

    m.comRegs.width = s->interlaced ? s->fb_width * 2 : s->fb_width;
    m.fldRegs[0].origin = s->fb_width * 2;
    m.fldRegs[0].vStart = ((base + lines) << 16) | (base + 474 - lines);
    checkf(rs64_vi_place(&m, s->fb_width, &p) == 1 && near(p.height, s->height, 1e-3f), "%s: %f lines, want %f", s->name,
           p.height, s->height);
    return p;
}

TEST(each_screen_zooms_by_its_own_rule) {
    u32 i;

    for (i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
        const Screen *s = &screens[i];
        Rs64ViPlace p = screen_place(s);
        float z43 = rs64_vi_place_zoom(&p, 1440, 1080, s->area);
        float z1610 = rs64_vi_place_zoom(&p, 1920, 1200, s->area);
        float z169 = rs64_vi_place_zoom(&p, 1920, 1080, s->area);
        float zfill = rs64_vi_place_zoom(&p, 2400, 1080, s->area);

        checkf(z43 == 1.0f, "%s: no zoom at 4:3, got %f", s->name, z43);
        checkf(near(z1610, s->zoom_16_10, 1e-4f), "%s: zoom at 16:10 is %f, want %f", s->name, z1610, s->zoom_16_10);
        checkf(near(z169, s->zoom_16_9, 1e-4f), "%s: zoom at 16:9 is %f, want %f", s->name, z169, s->zoom_16_9);
        checkf(near(zfill, s->zoom_fill, 1e-4f), "%s: zoom at 2.22 is %f, want %f", s->name, zfill, s->zoom_fill);
        check(rs64_vi_place_zoom(&p, 1920, 1080, s->area & RS64_AREA_WIDE) == 1.0f, "no zoom without the zoom flag");
    }
}

TEST(subtitles_stay_on_every_display) {
    Rs64ViPlace p = screen_place(&screens[0]);
    float worst = 1080.0f;
    int worst_w = 0;
    int w;

    for (w = 1440; w <= 2700; w++) {
        float z = rs64_vi_place_zoom(&p, w, 1080, RS64_AREA_ZOOM);
        float picture = 1440.0f * z;
        float left = (w - picture) / 2.0f + picture * 0.075f;

        if (left < worst) {
            worst = left;
            worst_w = w;
        }
    }
    checkf(worst >= 0.0f, "%dx1080: subtitles start at %f", worst_w, worst);
}

TEST(a_filled_height_has_no_bands) {
    Rs64ViPlace p = screen_place(&screens[2]);
    Rs64ViOutput plain;
    Rs64ViOutput o;
    float z = rs64_vi_place_zoom(&p, 1920, 1080, RS64_AREA_ZOOM);

    rs64_vi_place_output(&p, 1080, 1.0f, &plain);
    rs64_vi_place_output(&p, 1080, z, &o);
    check(near(plain.top, 157.5f, 1e-2f), "hangar: a band above without the zoom");
    checkf(near(o.top, 0.0f, 1e-2f) && near(o.bottom, 1080.0f, 1e-2f), "hangar: rows %f to %f, want 0 to 1080", o.top,
           o.bottom);
    check(near(o.scale, plain.scale * z, 1e-4f), "hangar: rows grow by the zoom");
    check(near(o.offset + p.first_row * o.scale, 0.0f, 1e-2f), "hangar: the first visible row is at the top");
}

TEST(a_fitted_picture_stays_centred) {
    Rs64ViPlace p = screen_place(&screens[3]);
    Rs64ViOutput o;
    float z = rs64_vi_place_zoom(&p, 1920, 1080, RS64_AREA_ZOOM | RS64_AREA_FIT);

    rs64_vi_place_output(&p, 1080, z, &o);
    checkf(near(o.top, 99.0f, 1e-2f) && near(o.bottom, 981.0f, 1e-2f), "crawl 16:9: rows %f to %f, want 99 to 981", o.top,
           o.bottom);
}

TEST(a_blanked_mode_does_not_zoom) {
    Rs64ViPlace p = screen_place(&screens[2]);

    p.height = 0.0f;
    check(rs64_vi_place_zoom(&p, 1920, 1080, RS64_AREA_ZOOM) == 1.0f, "no lines: no zoom");
    p.height = 167.0f;
    p.valid = 0;
    check(rs64_vi_place_zoom(&p, 1920, 1080, RS64_AREA_ZOOM) == 1.0f, "no placement: no zoom");
}

static void check_flight_rows(const Screen *s, int w, int h) {
    Rs64ViPlace p = screen_place(s);
    Rs64ViOutput plain;
    Rs64ViOutput o;
    float z = rs64_vi_place_zoom(&p, w, h, s->area);

    rs64_vi_place_output(&p, h, 1.0f, &plain);
    rs64_vi_place_output(&p, h, z, &o);
    checkf(plain.top > 0.0f && plain.bottom < h, "%s %dx%d: rows %f to %f without the zoom", s->name, w, h, plain.top,
           plain.bottom);
    checkf(near(o.top, 0.0f, 1e-2f) && near(o.bottom, h, 1e-2f), "%s %dx%d: rows %f to %f, want the whole height", s->name,
           w, h, o.top, o.bottom);
    checkf(near(p.height, rs64_shown_lines((int)s->border * 2, (int)s->interlaced), 1e-3f),
           "%s: the game is told %f lines, the VI shows %f", s->name,
           rs64_shown_lines((int)s->border * 2, (int)s->interlaced), p.height);
}

TEST(flight_fills_the_height) {
    u32 i;
    int seen = 0;

    for (i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
        if (strstr(screens[i].name, "mission") != NULL && (screens[i].area & RS64_AREA_ZOOM)) {
            check_flight_rows(&screens[i], 1920, 1080);
            check_flight_rows(&screens[i], 2400, 1080);
            seen++;
        }
    }
    check(seen == 2, "both flight modes are checked");
}
