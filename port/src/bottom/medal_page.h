#ifndef RS64_BOTTOM_MEDAL_PAGE_H
#define RS64_BOTTOM_MEDAL_PAGE_H

#include "../quads.h"
#include "medal_state.h"

enum { RS64_MEDAL_ICON_W = 32, RS64_MEDAL_ICON_H = 40 };

u32 *rs64_medal_icon_decode(const u8 *data, u32 size);
void rs64_medal_icons_load(void);
void rs64_medal_page_draw(Rs64Quads *b, const Rs64Medals *m);

#endif
