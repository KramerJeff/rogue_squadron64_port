#include "main/font_and_player_anim.c"
#include "layout_check.h"

RS64_SAME_PLACE(struct ui_element, prev, struct TypewriterText, elem);

RS64_SAME_FIELD(struct ui_element, prev, struct ui_element_mk2, prev);
RS64_SAME_FIELD(struct ui_element, next, struct ui_element_mk2, next);
RS64_SAME_FIELD(struct ui_element, texture_count, struct ui_element_mk2, texture_count);
RS64_SAME_FIELD(struct ui_element, tileRows, struct ui_element_mk2, tileRows);
RS64_SAME_FIELD(struct ui_element, texture_id_pointer, struct ui_element_mk2, texture_id_pointer);
RS64_SAME_FIELD(struct ui_element, xy_offset_pointer, struct ui_element_mk2, xy_offset_pointer);
RS64_SAME_FIELD(struct ui_element, flags, struct ui_element_mk2, flags);
RS64_SAME_FIELD(struct ui_element, xpos, struct ui_element_mk2, xpos);
RS64_SAME_FIELD(struct ui_element, ypos, struct ui_element_mk2, ypos);
RS64_SAME_FIELD(struct ui_element, zero, struct ui_element_mk2, zero);
RS64_SAME_FIELD(struct ui_element, width_scale, struct ui_element_mk2, width_scale);
RS64_SAME_FIELD(struct ui_element, height_scale, struct ui_element_mk2, height_scale);
RS64_SAME_FIELD(struct ui_element, rgba, struct ui_element_mk2, rgba);
