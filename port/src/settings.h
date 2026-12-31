#ifndef RS64_SETTINGS_H
#define RS64_SETTINGS_H

typedef enum {
    RS64_SET_RESOLUTION,
    RS64_SET_ANTI_ALIASING,
    RS64_SET_SUPERSAMPLING,
    RS64_SET_WIDESCREEN,
    RS64_SET_FRAME_RATE,
    RS64_SET_DRAW_DISTANCE,
    RS64_SET_SHIP_DETAIL,
    RS64_SET_HD_TEXTURES,
    RS64_SET_FRAME_TIMES,
    RS64_SET_PERFORMANCE_LOG,
    RS64_SET_MENU_ART,
    RS64_SET_TEXTURE_FILTER,
    RS64_SET_MEDAL_PAGE,
    RS64_SET_LOOK,
    RS64_SET_LOOK_GLOW,
    RS64_SET_LOOK_HDR,
    RS64_SET_LOOK_GRADING,
    RS64_SET_LOOK_FOG,
    RS64_SET_LOOK_WATER,
    RS64_SET_LOOK_SHINE,
    RS64_SET_LOOK_SUN,
    RS64_SET_LOOK_SKY,
    RS64_SET_LOOK_LAND,
    RS64_SET_LOOK_BUILDINGS,
    RS64_SET_LOOK_SHIPS,
    RS64_SET_LOOK_LAMPS,
    RS64_SET_LOOK_HILLS,
    RS64_SET_LOOK_TRENCH,
    RS64_SET_BOTTOM_LOGO,
    RS64_SET_PERFORMANCE_PAGE,
    RS64_SET_HUD_RADAR,
    RS64_SET_HUD_SHIELDS,
    RS64_SET_HUD_WEAPON,
    RS64_SET_COUNT
} Rs64Setting;

enum { RS64_RES_FULL, RS64_RES_N64 };
enum { RS64_AA_OFF, RS64_AA_2X, RS64_AA_4X };
enum { RS64_SS_OFF, RS64_SS_ON };
enum { RS64_WIDE_OFF, RS64_WIDE_16_9, RS64_WIDE_FILL };
enum { RS64_FPS_30, RS64_FPS_60 };
enum { RS64_DIST_N64, RS64_DIST_FAR, RS64_DIST_MAX };
enum { RS64_SHIPS_HIGH, RS64_SHIPS_LOW };
enum { RS64_ART_WIDE, RS64_ART_ORIGINAL };
enum { RS64_FILTER_N64, RS64_FILTER_SHARP };
enum { RS64_MEDALS_ON, RS64_MEDALS_OFF };
enum { RS64_LOOK_N64, RS64_LOOK_REMASTER, RS64_LOOK_CUSTOM };
enum { RS64_GLOW_OFF, RS64_GLOW_SOFT, RS64_GLOW_STRONG };
enum { RS64_WATER_N64, RS64_WATER_SMOOTH, RS64_WATER_REAL };
enum { RS64_SHINE_MEDIUM, RS64_SHINE_HIGH, RS64_SHINE_LOW };
enum { RS64_SUN_OFF, RS64_SUN_CRAFT, RS64_SUN_ALL };
enum { RS64_SKY_N64, RS64_SKY_REAL };
enum { RS64_LAND_N64, RS64_LAND_DETAIL };
enum { RS64_LOGO_ON, RS64_LOGO_OFF };
enum { RS64_PERF_PAGE_ON, RS64_PERF_PAGE_OFF };
enum { RS64_HUD_AT_BOTTOM, RS64_HUD_AT_TOP, RS64_HUD_AT_BOTH };

int rs64_settings_get(Rs64Setting s);
void rs64_settings_set(Rs64Setting s, int value);
void rs64_settings_override(Rs64Setting s, int value);
int rs64_settings_stored(Rs64Setting s);
int rs64_settings_startup(Rs64Setting s);
int rs64_settings_values(Rs64Setting s);
const char *rs64_settings_label(Rs64Setting s);
const char *rs64_settings_value_label(Rs64Setting s, int value);
const char *rs64_settings_key(Rs64Setting s);
const char *rs64_settings_value_name(Rs64Setting s, int value);
void rs64_look_set_ready(Rs64Setting effect, int ready);
int rs64_look_value(Rs64Setting effect);
void rs64_look_set(Rs64Setting effect, int value);
void rs64_look_step(int dir);
void rs64_look_toggle(void);
void rs64_look_restore(void);
int rs64_look_remastered(void);
unsigned rs64_settings_generation(void);
void rs64_settings_reset(void);
int rs64_settings_load(const char *path);
int rs64_settings_save(const char *path);
const char *rs64_settings_path(void);
void rs64_settings_set_path(const char *path);

#endif
