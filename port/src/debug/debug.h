#ifndef RS64_DEBUG_H
#define RS64_DEBUG_H

void rs64_debug_install(void);
void rs64_audio_slow_install(void);
void rs64_paint_bars(void);
void rs64_wipe_direction_install(void);
void rs64_sky_tool_install(void);
int rs64_screen_parse(const char *name);
int rs64_timing_option(const char *name, const char *value);
void rs64_draw_survey_from_env(void);

#endif
