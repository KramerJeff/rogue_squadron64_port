#ifndef RS64_PORT_OVERLAY_H
#define RS64_PORT_OVERLAY_H

#include "frame_stats.h"

#define RS64_OVERLAY_LINES 4
#define RS64_OVERLAY_COLUMNS 10
#define RS64_OVERLAY_GLYPH_W 5
#define RS64_OVERLAY_GLYPH_H 7
#define RS64_OVERLAY_MARGIN 3
#define RS64_OVERLAY_W (RS64_OVERLAY_COLUMNS * (RS64_OVERLAY_GLYPH_W + 1) - 1 + 2 * RS64_OVERLAY_MARGIN)
#define RS64_OVERLAY_H (RS64_OVERLAY_LINES * (RS64_OVERLAY_GLYPH_H + 2) - 2 + 2 * RS64_OVERLAY_MARGIN)

void rs64_overlay_place(int w, int h, int tw, int th, int *x, int *y, int *pw, int *ph);
void rs64_overlay_lines(const Rs64FrameStats *s, char lines[RS64_OVERLAY_LINES][16]);
int rs64_overlay_glyph(char c, unsigned char rows[RS64_OVERLAY_GLYPH_H]);
void rs64_overlay_toggle(void);
void rs64_overlay_set(int on);
int rs64_overlay_on(void);

#endif
