#include "../gles/gles.h"
#include "debug.h"

static const float magenta[3] = {1.0f, 0.0f, 1.0f};

void rs64_paint_bars(void) {
    rs64_gles_bar_colour = magenta;
}
