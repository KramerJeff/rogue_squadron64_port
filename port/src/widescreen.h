#ifndef RS64_WIDESCREEN_H
#define RS64_WIDESCREEN_H

#define RS64_WIDE_MARK_AREA 0x00575301u
#define RS64_WIDE_MARK_SHIFT 0x00575302u
#define RS64_WIDE_MARK_STRETCH 0x00575303u
#define RS64_FAR_SKY_MARK 0x00575401u
#define RS64_SCENE_END_MARK 0x00575402u
#define RS64_AREA_WIDE 1u
#define RS64_AREA_ZOOM 2u
#define RS64_AREA_SIDES 4u
#define RS64_AREA_FIT 8u
#define RS64_TV_LINES 240.0f
#define RS64_VI_LINES 237.0f
#define RS64_AREA_SEEN_WIDTH 0.86f

static inline float rs64_area_zoom(float lines, float fit, unsigned area) {
    float zoom = RS64_TV_LINES / lines;

    if (!(area & RS64_AREA_FIT)) {
        fit /= RS64_AREA_SEEN_WIDTH;
    }
    if (fit < zoom) {
        zoom = fit;
    }
    return zoom > 1.0f ? zoom : 1.0f;
}

static inline float rs64_shown_lines(int borders, int interlaced) {
    return RS64_VI_LINES - (interlaced ? borders / 2.0f : (float)borders);
}

float rs64_widescreen_x_scale(float aspect);
int rs64_widescreen_hud_x(int n64_x, float aspect);
void rs64_widescreen_set_current(float aspect);
float rs64_widescreen_current(void);
float rs64_widescreen_wide_scale(void);
void rs64_widescreen_set_original_art(int on);
int rs64_widescreen_original_art(void);
int rs64_widescreen_wide_art(void);
void rs64_widescreen_set_flight_lines(float lines);
int rs64_widescreen_hud_shift(int x, int screen_width);
void rs64_widescreen_shift_set(const void *key, int dx);
int rs64_widescreen_shift_for(const void *key);
void rs64_widescreen_stretch_set(const void *key, int on);
int rs64_widescreen_stretched(const void *key);
void rs64_widescreen_shift_clear(void);
unsigned rs64_screen_area(int mission_camera);
int rs64_far_sky(int mission_camera);
float rs64_camera_wide_scale(int mission_camera, float picture_aspect);
int rs64_cutscene_cells(int n64_cells);
float rs64_terrain_wide_scale(int mission_camera, float picture_aspect);
void rs64_fit_screen_wipe(float m[4][3]);
int rs64_boot_logos_showing(void);
void rs64_scene_marks_set(int on);
void rs64_scene_marks_latch(void);
int rs64_scene_marks(void);
void rs64_scene_end_next(void);
int rs64_scene_end_take(void);

#endif
