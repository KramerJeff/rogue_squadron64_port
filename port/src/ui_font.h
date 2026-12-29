#ifndef RS64_UI_FONT_H
#define RS64_UI_FONT_H

#include "quads.h"

#define RS64_UI_FONT_FIRST 32
#define RS64_UI_FONT_GLYPHS 95
#define RS64_UI_FONT_SIZES 5

int rs64_ui_font_texture(Rs64GfxFrame *f, const int sizes[RS64_UI_FONT_SIZES]);
float rs64_ui_font_width(int size, const char *text, int length);
void rs64_ui_font_draw(Rs64Quads *b, Rs64GfxDraw *d, int size, const char *text, int length, float x, float baseline,
                       u32 colour);

#endif
