#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../src/gfx/gfx.h"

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
    rs64_vi_place_output(&p, 240, &o);
    check(near(o.top, o.bottom, 1e-4f), "blanked: an empty picture");
}

TEST(title_output_240) {
    OSViMode m = title_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    rs64_vi_place(&m, 512, &p);
    rs64_vi_place_output(&p, 240, &o);
    check(near(o.offset, 7.5f, 1e-4f), "title 240: row 0 at 7.5");
    check(near(o.scale, 0.5f, 1e-4f), "title 240: half an output row per row");
    check(near(o.top, 8.0f, 1e-4f) && near(o.bottom, 229.0f, 1e-4f), "title 240: picture rows 8 to 229");
}

TEST(title_output_480) {
    OSViMode m = title_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    rs64_vi_place(&m, 512, &p);
    rs64_vi_place_output(&p, 480, &o);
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
    rs64_vi_place_output(&p, 240, &o);
    check(near(o.offset, 7.0f, 1e-4f) && near(o.scale, 1.0f, 1e-4f), "mission 240: row r on line 7 + r");
    check(near(o.top, 8.0f, 1e-4f) && near(o.bottom, 229.0f, 1e-4f), "mission 240: picture rows 8 to 229");
}

TEST(boot_lpn1_output) {
    OSViMode m = mission_mode();
    Rs64ViPlace p;
    Rs64ViOutput o;
    m.fldRegs[0].vStart = (37u << 16) | 511;
    rs64_vi_place(&m, 320, &p);
    rs64_vi_place_output(&p, 240, &o);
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
