#ifndef RS64_PORT_PANEL_H
#define RS64_PORT_PANEL_H

#include "input/input.h"
#include "profiles.h"
#include "settings.h"

#define RS64_PANEL_ROWS 17
#define RS64_PANEL_PROFILE_ROW (-1)

enum {
    RS64_PANEL_PICTURE,
    RS64_PANEL_PERFORMANCE,
    RS64_PANEL_LOOK,
    RS64_PANEL_CONTROLS,
    RS64_PANEL_SECOND_SCREEN,
    RS64_PANEL_PAGES
};

enum { RS64_PANEL_LIST, RS64_PANEL_MENU, RS64_PANEL_RENAME, RS64_PANEL_DELETE };

enum { RS64_PANEL_KEY_ERASE, RS64_PANEL_KEY_SAVE, RS64_PANEL_KEY_CANCEL };

typedef struct {
    char label[24];
    char value[16];
    int steps;
} Rs64PanelRow;

typedef struct {
    char profile[RS64_PROFILE_NAME_MAX + 1];
    int page;
    int mode;
    int capturing;
    int selected;
    int count;
    Rs64PanelRow rows[RS64_PANEL_ROWS];
    char help[112];
    char note[48];
    char name[RS64_PROFILE_NAME_MAX + 1];
    int cursor;
} Rs64PanelView;

extern long long (*rs64_panel_now_ms)(void);
extern unsigned (*rs64_panel_frames)(void);

void rs64_panel_input(const RS64InputState *in);
void rs64_panel_request_open(void);
int rs64_panel_open(void);
int rs64_panel_swallowing(void);
int rs64_panel_capturing(void);
int rs64_panel_typing(void);
void rs64_panel_type(const char *text);
void rs64_panel_type_key(int key);
int rs64_panel_page(void);
const char *rs64_panel_page_name(int page);
void rs64_panel_view(Rs64PanelView *out);
void rs64_panel_set_hidden(Rs64Setting s, int hidden);

#endif
