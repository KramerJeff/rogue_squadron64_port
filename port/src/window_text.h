#ifndef RS64_PORT_WINDOW_TEXT_H
#define RS64_PORT_WINDOW_TEXT_H

#include "frame_stats.h"
#include "gfx/gfx.h"

void rs64_window_text_build(Rs64GfxFrame *f, const Rs64FrameStats *stats, int w, int h, int tw, int th);

#endif
