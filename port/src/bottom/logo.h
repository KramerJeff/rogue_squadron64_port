#ifndef RS64_BOTTOM_LOGO_H
#define RS64_BOTTOM_LOGO_H

#include "../gfx/gfx.h"

enum { RS64_LOGO_W = 384, RS64_LOGO_H = 96 };

u32 *rs64_bottom_logo_decode(const u8 *data, u32 size);
void rs64_bottom_logo_load(void);
int rs64_bottom_logo_texture(Rs64GfxFrame *f);

#endif
