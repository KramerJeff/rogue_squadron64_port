#include "settings.h"
#include "controls.h"
#include "profiles.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *key;
    const char *label;
    int count;
    const char *values[3];
    const char *value_labels[3];
    int remaster;
} SettingInfo;

static const SettingInfo infos[RS64_SET_COUNT] = {
    {"resolution", "RESOLUTION", 2, {"full", "n64", 0}, {"FULL", "N64", 0}},
    {"anti_aliasing", "ANTI-ALIASING", 3, {"off", "2x", "4x"}, {"OFF", "2X", "4X"}},
    {"supersampling", "SUPERSAMPLING", 2, {"off", "on", 0}, {"OFF", "ON", 0}},
    {"widescreen", "WIDESCREEN", 3, {"off", "16:9", "fill"}, {"OFF", "16:9", "FILL"}},
    {"frame_rate", "FRAME RATE", 2, {"30", "60", 0}, {"30", "60", 0}},
    {"draw_distance", "DRAW DISTANCE", 3, {"n64", "far", "max"}, {"N64", "FAR", "MAX"}},
    {"ship_detail", "SHIP DETAIL", 2, {"high", "low", 0}, {"HIGH", "LOW", 0}},
    {"hd_textures", "HD TEXTURES", 2, {"off", "on", 0}, {"OFF", "ON", 0}},
    {"frame_times", "FRAME TIMES", 2, {"off", "on", 0}, {"OFF", "ON", 0}},
    {"performance_log", "PERFORMANCE LOG", 2, {"off", "on", 0}, {"OFF", "ON", 0}},
    {"menu_art", "MENU ART", 2, {"wide", "original", 0}, {"WIDE", "ORIGINAL", 0}},
    {"texture_filter", "TEXTURE FILTER", 2, {"n64", "sharp", 0}, {"N64", "SHARP", 0}},
    {"medal_page", "MEDAL PAGE", 2, {"on", "off", 0}, {"ON", "OFF", 0}},
    {"look", "PRESET", 3, {"n64", "remaster", "custom"}, {"N64", "REMASTER", "CUSTOM"}},
    {"look_glow", "GLOW", 3, {"off", "soft", "strong"}, {"OFF", "SOFT", "STRONG"}, RS64_GLOW_SOFT},
    {"look_hdr", "HDR", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"look_grading", "COLOUR GRADING", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"look_fog", "SMOOTH FOG", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"look_water", "WATER", 3, {"n64", "smooth", "real"}, {"N64", "SMOOTH", "REAL"}, RS64_WATER_REAL},
    {"look_shine", "WATER SHINE", 3, {"medium", "high", "low"}, {"MEDIUM", "HIGH", "LOW"}, RS64_SHINE_MEDIUM},
    {"look_sun", "SUN SHADOWS", 3, {"off", "craft", "all"}, {"OFF", "CRAFT", "ALL"}, RS64_SUN_ALL},
    {"look_sky", "SKY", 2, {"n64", "real", 0}, {"N64", "REAL", 0}, RS64_SKY_REAL},
    {"look_land", "TERRAIN", 2, {"n64", "detail", 0}, {"N64", "DETAIL", 0}, RS64_LAND_DETAIL},
    {"look_buildings", "NEW BUILDINGS", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"look_ships", "NEW SHIPS", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"look_lamps", "LAMP LIGHT", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"look_hills", "HILL SHADOWS", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"look_trench", "FILM TRENCH", 2, {"off", "on", 0}, {"OFF", "ON", 0}, 1},
    {"bottom_logo", "BOTTOM LOGO", 2, {"on", "off", 0}, {"ON", "OFF", 0}},
    {"performance_page", "PERFORMANCE PAGE", 2, {"on", "off", 0}, {"ON", "OFF", 0}},
    {"hud_radar", "RADAR", 3, {"bottom", "top", "both"}, {"BOTTOM", "TOP", "BOTH"}},
    {"hud_shields", "SHIELDS AND LIVES", 3, {"bottom", "top", "both"}, {"BOTTOM", "TOP", "BOTH"}},
    {"hud_weapon", "WEAPON", 3, {"bottom", "top", "both"}, {"BOTTOM", "TOP", "BOTH"}},
};

static int stored[RS64_SET_COUNT];
static int effective[RS64_SET_COUNT];
static int startup_values[RS64_SET_COUNT];
static int unready[RS64_SET_COUNT];
static unsigned generation;
static char settings_path[1024];
static int settings_path_set;

const char *rs64_settings_path(void) {
    return settings_path_set ? settings_path : NULL;
}

void rs64_settings_set_path(const char *path) {
    if (path == NULL || strlen(path) >= sizeof settings_path) {
        settings_path_set = 0;
        settings_path[0] = 0;
        return;
    }
    strcpy(settings_path, path);
    settings_path_set = 1;
}

static int valid_setting(Rs64Setting s) {
    return (int)s >= 0 && (int)s < RS64_SET_COUNT;
}

static int valid_value(Rs64Setting s, int value) {
    return valid_setting(s) && value >= 0 && value < infos[s].count;
}

static void store_value(Rs64Setting s, int value) {
    int before;
    before = __atomic_load_n(&effective[s], __ATOMIC_RELAXED);
    __atomic_store_n(&stored[s], value, __ATOMIC_RELAXED);
    __atomic_store_n(&effective[s], value, __ATOMIC_RELEASE);
    if (before != value) {
        __atomic_fetch_add(&generation, 1, __ATOMIC_RELEASE);
    }
}

int rs64_settings_get(Rs64Setting s) {
    if (!valid_setting(s)) {
        return 0;
    }
    return __atomic_load_n(&effective[s], __ATOMIC_ACQUIRE);
}

void rs64_settings_set(Rs64Setting s, int value) {
    if (!valid_value(s, value)) {
        return;
    }
    store_value(s, value);
}

void rs64_settings_override(Rs64Setting s, int value) {
    int before;
    if (!valid_value(s, value)) {
        return;
    }
    before = __atomic_exchange_n(&effective[s], value, __ATOMIC_ACQ_REL);
    if (before != value) {
        __atomic_fetch_add(&generation, 1, __ATOMIC_RELEASE);
    }
}

int rs64_settings_stored(Rs64Setting s) {
    return valid_setting(s) ? __atomic_load_n(&stored[s], __ATOMIC_ACQUIRE) : 0;
}

int rs64_settings_startup(Rs64Setting s) {
    if (!valid_setting(s)) {
        return 0;
    }
    return __atomic_load_n(&startup_values[s], __ATOMIC_ACQUIRE);
}

int rs64_settings_values(Rs64Setting s) {
    return valid_setting(s) ? infos[s].count : 0;
}

const char *rs64_settings_label(Rs64Setting s) {
    return valid_setting(s) ? infos[s].label : "";
}

const char *rs64_settings_value_label(Rs64Setting s, int value) {
    return valid_value(s, value) ? infos[s].value_labels[value] : "";
}

const char *rs64_settings_key(Rs64Setting s) {
    return infos[s].key;
}

const char *rs64_settings_value_name(Rs64Setting s, int value) {
    return valid_value(s, value) ? infos[s].values[value] : "";
}

unsigned rs64_settings_generation(void) {
    return __atomic_load_n(&generation, __ATOMIC_ACQUIRE) + rs64_controls_generation();
}

static int is_effect(Rs64Setting s) {
    return s > RS64_SET_LOOK && s < RS64_SET_BOTTOM_LOGO;
}

static int is_ready(Rs64Setting s) {
    return is_effect(s) && !__atomic_load_n(&unready[s], __ATOMIC_ACQUIRE);
}

void rs64_look_set_ready(Rs64Setting effect, int ready) {
    if (is_effect(effect)) {
        __atomic_store_n(&unready[effect], !ready, __ATOMIC_RELEASE);
    }
}

int rs64_look_value(Rs64Setting effect) {
    if (!is_ready(effect)) {
        return 0;
    }
    switch (rs64_settings_get(RS64_SET_LOOK)) {
    case RS64_LOOK_REMASTER:
        return infos[effect].remaster;
    case RS64_LOOK_CUSTOM:
        return rs64_settings_get(effect);
    default:
        return 0;
    }
}

void rs64_look_set(Rs64Setting effect, int value) {
    int i;
    if (!is_ready(effect) || !valid_value(effect, value) || value == rs64_look_value(effect)) {
        return;
    }
    for (i = RS64_SET_LOOK + 1; i < RS64_SET_BOTTOM_LOGO; i++) {
        store_value((Rs64Setting)i, rs64_look_value((Rs64Setting)i));
    }
    store_value(effect, value);
    store_value(RS64_SET_LOOK, RS64_LOOK_CUSTOM);
}

static int custom_is_empty(void) {
    int i;
    for (i = RS64_SET_LOOK + 1; i < RS64_SET_BOTTOM_LOGO; i++) {
        if (i != RS64_SET_LOOK_SHINE && is_ready((Rs64Setting)i) && rs64_settings_get((Rs64Setting)i) != 0) {
            return 0;
        }
    }
    return 1;
}

void rs64_look_step(int dir) {
    int n = infos[RS64_SET_LOOK].count;
    int v = (rs64_settings_get(RS64_SET_LOOK) + dir + n) % n;
    if (v == RS64_LOOK_CUSTOM && custom_is_empty()) {
        v = (v + dir + n) % n;
    }
    store_value(RS64_SET_LOOK, v);
}

void rs64_look_toggle(void) {
    int shown = rs64_settings_get(RS64_SET_LOOK);
    int preset = __atomic_load_n(&stored[RS64_SET_LOOK], __ATOMIC_ACQUIRE);
    int empty = custom_is_empty();

    if (shown == RS64_LOOK_REMASTER || (shown == RS64_LOOK_CUSTOM && !empty)) {
        preset = RS64_LOOK_N64;
    } else if (preset == RS64_LOOK_N64 || (preset == RS64_LOOK_CUSTOM && empty)) {
        preset = RS64_LOOK_REMASTER;
    }
    rs64_settings_override(RS64_SET_LOOK, preset);
}

int rs64_look_remastered(void) {
    int look = rs64_settings_get(RS64_SET_LOOK);

    return look == RS64_LOOK_REMASTER || (look == RS64_LOOK_CUSTOM && !custom_is_empty());
}

void rs64_look_restore(void) {
    rs64_settings_override(RS64_SET_LOOK, rs64_settings_stored(RS64_SET_LOOK));
}

void rs64_settings_reset(void) {
    rs64_controls_reset();
    rs64_profiles_reset();
    int i;
    for (i = 0; i < RS64_SET_COUNT; i++) {
        store_value((Rs64Setting)i, 0);
        __atomic_store_n(&startup_values[i], 0, __ATOMIC_RELEASE);
    }
}

static void trim(char *text) {
    size_t n = strlen(text);
    while (n > 0 && isspace((unsigned char)text[n - 1])) {
        text[--n] = 0;
    }
}

static void parse_line(char *line) {
    int i, v;
    char *p;
    char *eq = strchr(line, '=');
    if (eq == NULL) {
        return;
    }
    *eq = 0;
    char *key = line;
    char *val = eq + 1;
    while (isspace((unsigned char)*key)) {
        key++;
    }
    while (isspace((unsigned char)*val)) {
        val++;
    }
    trim(key);
    trim(val);
    if (rs64_profiles_parse(key, val)) {
        return;
    }
    for (p = val; *p; p++) {
        *p = (char)tolower((unsigned char)*p);
    }
    for (i = 0; i < RS64_SET_COUNT; i++) {
        if (strcmp(key, infos[i].key) != 0) {
            continue;
        }
        for (v = 0; v < infos[i].count; v++) {
            if (strcmp(val, infos[i].values[v]) == 0) {
                store_value((Rs64Setting)i, v);
                return;
            }
        }
        return;
    }
    rs64_controls_parse(key, val);
}

int rs64_settings_load(const char *path) {
    int i;
    rs64_settings_reset();
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    char line[256];
    while (fgets(line, sizeof line, f) != NULL) {
        parse_line(line);
    }
    fclose(f);
    rs64_profiles_loaded();
    rs64_controls_loaded();
    for (i = 0; i < RS64_SET_COUNT; i++) {
        __atomic_store_n(&startup_values[i], __atomic_load_n(&effective[i], __ATOMIC_RELAXED), __ATOMIC_RELEASE);
    }
    return 1;
}

int rs64_settings_save(const char *path) {
    int i;
    char tmp[1024];
    int n = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (n < 0 || n >= (int)sizeof tmp) {
        return 0;
    }
    FILE *f = fopen(tmp, "wb");
    if (f == NULL) {
        return 0;
    }
    int ok = 1;
    for (i = 0; i < RS64_SET_COUNT; i++) {
        int v = __atomic_load_n(&stored[i], __ATOMIC_ACQUIRE);
        if (fprintf(f, "%s=%s\n", infos[i].key, infos[i].values[v]) < 0) {
            ok = 0;
        }
    }
    if (!rs64_controls_write(f)) {
        ok = 0;
    }
    if (!rs64_profiles_write(f)) {
        ok = 0;
    }
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok || rename(tmp, path) != 0) {
        remove(tmp);
        return 0;
    }
    return 1;
}
