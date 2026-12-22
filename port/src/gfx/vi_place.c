#include <PR/rcp.h>

#include "gfx.h"
#include "../widescreen.h"

#define NTSC_FIELD0_FIRST_LINE 35
#define NTSC_FIRST_LINE 37
#define LINES 240.0f
#define SEEN_WIDTH 0.86f

int rs64_vi_place(const OSViMode *m, u32 fb_width, Rs64ViPlace *p) {
    u32 start = (m->fldRegs[0].vStart >> 16) & 0x3FF;
    u32 end = m->fldRegs[0].vStart & 0x3FF;
    u32 yscale = m->fldRegs[0].yScale & 0xFFF;
    u32 width = m->comRegs.width & 0xFFF;
    u32 base = (m->comRegs.ctrl & VI_CTRL_SERRATE_ON) ? NTSC_FIELD0_FIRST_LINE : NTSC_FIRST_LINE;
    u32 pixel_bytes = (m->comRegs.ctrl & 3) == VI_CTRL_TYPE_32 ? 4 : 2;
    float rows_per_line;

    p->valid = 0;
    if (fb_width == 0 || end < start || start < base || yscale == 0 || width == 0) {
        return 0;
    }
    rows_per_line = (yscale / 1024.0f) * ((float)width / (float)fb_width);
    p->top = (start - base) / 2.0f;
    p->height = (end - start) / 2.0f;
    p->first_row = (float)m->fldRegs[0].origin / (float)(pixel_bytes * fb_width);
    p->lines_per_row = 1.0f / rows_per_line;
    p->valid = 1;
    return 1;
}

float rs64_vi_place_zoom(const Rs64ViPlace *p, int out_w, int out_h, u32 area) {
    float zoom;
    float fit;

    if (!(area & RS64_AREA_ZOOM) || !p->valid || !(p->height > 0.0f) || (long long)out_w * 3 <= (long long)out_h * 4) {
        return 1.0f;
    }
    zoom = LINES / p->height;
    fit = (float)out_w * 3.0f / ((float)out_h * 4.0f);
    if (!(area & RS64_AREA_FIT)) {
        fit /= SEEN_WIDTH;
    }
    if (fit < zoom) {
        zoom = fit;
    }
    return zoom > 1.0f ? zoom : 1.0f;
}

void rs64_vi_place_output(const Rs64ViPlace *p, int out_h, float zoom, Rs64ViOutput *o) {
    float k = out_h / LINES * zoom;
    float shift = zoom > 1.0f ? out_h / 2.0f - (p->top + p->height / 2.0f) * k : 0.0f;
    float bottom = (p->top + p->height) * k + shift;

    o->offset = (p->top - p->first_row * p->lines_per_row) * k + shift;
    o->scale = p->lines_per_row * k;
    o->top = p->top * k + shift;
    o->bottom = bottom < out_h ? bottom : (float)out_h;
}
