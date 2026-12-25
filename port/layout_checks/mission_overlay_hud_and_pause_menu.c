#include "mission_overlay/hud_and_pause_menu.c"
#include "layout_check.h"

RS64_SAME_PLACE(struct HudState, barTexIds, struct PauseScreenHud, barTexId);
RS64_SAME_FIELD(struct HudState, player, struct PauseScreenHud, player);
RS64_SAME_FIELD(struct HudState, medal, struct PauseScreenHud, medal);
RS64_SAME_FIELD(struct HudState, medalModel, struct PauseScreenHud, medalModel);
RS64_SAME_FIELD(struct HudState, dimState, struct PauseScreenHud, dimState);

RS64_SAME_FIELD(struct PauseMenuElem, next, struct ui_element_mk2, prev);
RS64_SAME_FIELD(struct PauseMenuElem, prev, struct ui_element_mk2, next);
RS64_SAME_FIELD(struct PauseMenuElem, count, struct ui_element_mk2, texture_count);
RS64_SAME_FIELD(struct PauseMenuElem, unk0A, struct ui_element_mk2, tileRows);
RS64_SAME_FIELD(struct PauseMenuElem, texIds, struct ui_element_mk2, texture_id_pointer);
RS64_SAME_FIELD(struct PauseMenuElem, xy, struct ui_element_mk2, xy_offset_pointer);
RS64_SAME_FIELD(struct PauseMenuElem, flags, struct ui_element_mk2, flags);
RS64_SAME_FIELD(struct PauseMenuElem, xpos, struct ui_element_mk2, xpos);
RS64_SAME_FIELD(struct PauseMenuElem, ypos, struct ui_element_mk2, ypos);
RS64_SAME_FIELD(struct PauseMenuElem, zpos, struct ui_element_mk2, zero);
RS64_SAME_FIELD(struct PauseMenuElem, xscale, struct ui_element_mk2, width_scale);
RS64_SAME_FIELD(struct PauseMenuElem, yscale, struct ui_element_mk2, height_scale);
RS64_SAME_FIELD(struct PauseMenuElem, rgba, struct ui_element_mk2, rgba);

RS64_SAME_FIELD(struct meshdef1, unk10, struct PauseMedalModel, light);
