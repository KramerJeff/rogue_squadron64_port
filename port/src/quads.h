#ifndef RS64_PORT_QUADS_H
#define RS64_PORT_QUADS_H

#include "gfx/gfx.h"

typedef struct {
    Rs64GfxFrame *f;
    float opacity;
} Rs64Quads;

void rs64_quads_begin(Rs64Quads *b, Rs64GfxFrame *f, int width, int height, float opacity);
u64 rs64_quads_key(const u32 *rgba, int w, int h);
int rs64_quads_texture(Rs64GfxFrame *f, u32 *rgba, int w, int h, int wrap, u64 key);
Rs64GfxDraw *rs64_quads_draw(Rs64Quads *b, int texture);
void rs64_quads_vertex(Rs64Quads *b, Rs64GfxDraw *d, float x, float y, float s, float t, u32 c);
void rs64_quads_quad(Rs64Quads *b, Rs64GfxDraw *d, float x0, float y0, float x1, float y1, float s0, float t0, float s1,
                     float t1, u32 c);
void rs64_quads_rect(Rs64Quads *b, float x0, float y0, float x1, float y1, u32 c);
void rs64_quads_image(Rs64Quads *b, int texture, float x0, float y0, float x1, float y1, u32 c);

#endif
