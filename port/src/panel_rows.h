#ifndef RS64_PANEL_ROWS_H
#define RS64_PANEL_ROWS_H

#include "settings.h"

typedef struct {
    Rs64Setting setting;
    int page;
    const char *label;
    const char *values[3];
    const char *help;
    const char *note;
} Rs64PanelSetting;

extern const Rs64PanelSetting rs64_panel_settings[];
extern const int rs64_panel_setting_count;

int rs64_panel_setting_step(Rs64Setting s, int value, int dir);

#endif
