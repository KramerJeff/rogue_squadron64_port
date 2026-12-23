#ifndef RS64_BOTTOM_DRAW_H
#define RS64_BOTTOM_DRAW_H

#include "../quads.h"
#include "snapshot.h"

#define BLACK RS64_RGBA(0x00, 0x00, 0x00, 0xFF)
#define WHITE RS64_RGBA(0xFF, 0xFF, 0xFF, 0xFF)
#define GOLD RS64_RGBA(0xE1, 0xAF, 0x00, 0xFF)
#define DONE RS64_RGBA(0xA0, 0x7D, 0x00, 0xFF)
#define RULE RS64_RGBA(0x4A, 0x3A, 0x00, 0xFF)

int rs64_bottom_text(Rs64Quads *b, int font, const char *s, int len, int scale, float x, float y, u32 c);
void rs64_bottom_line(Rs64Quads *b, float x0, float y0, float x1, float y1, float width, u32 c);
unsigned rs64_bottom_text_composed(void);

#endif
