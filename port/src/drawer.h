#ifndef RS64_DRAWER_H
#define RS64_DRAWER_H

#include "panel.h"
#include "quads.h"

int rs64_drawer_width(int w, int h);
void rs64_drawer_build(Rs64Quads *b, const Rs64PanelView *view, int w, int h);

#endif
