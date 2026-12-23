#ifndef RS64_PORT_PANEL_H
#define RS64_PORT_PANEL_H

#include "input/input.h"
#include "settings.h"

#define RS64_PANEL_CONTROL_ROWS 15
#define RS64_PANEL_LINES (RS64_PANEL_CONTROL_ROWS + 4)
#define RS64_PANEL_COLUMNS 30
#define RS64_PANEL_MARGIN 4
#define RS64_PANEL_W (RS64_PANEL_COLUMNS * 6 - 1 + 2 * RS64_PANEL_MARGIN)
#define RS64_PANEL_H (RS64_PANEL_LINES * 9 - 2 + 2 * RS64_PANEL_MARGIN)

enum { RS64_PANEL_PAGE_GRAPHICS, RS64_PANEL_PAGE_CONTROLS, RS64_PANEL_PAGE_LOOK, RS64_PANEL_PAGES };

extern long long (*rs64_panel_now_ms)(void);

int rs64_panel_page(void);
int rs64_panel_capturing(void);
void rs64_panel_input(const RS64InputState *in);
int rs64_panel_open(void);
int rs64_panel_swallowing(void);
int rs64_panel_selected(void);
void rs64_panel_lines(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1]);
int rs64_panel_height(void);
int rs64_panel_text(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1], int *sel_line);
void rs64_panel_place(int w, int h, int *x, int *y, int *pw, int *ph);
void rs64_panel_set_hidden(Rs64Setting s, int hidden);

#endif
