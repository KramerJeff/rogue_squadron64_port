#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/controls.h"
#include "../src/settings.h"

static int failures;

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

static void make_dir(char *dir, size_t size) {
    const char *base = getenv("TMPDIR");
    if (base == NULL) {
        base = "/tmp";
    }
    snprintf(dir, size, "%s/rs64_settings_XXXXXX", base);
    if (mkdtemp(dir) == NULL) {
        fprintf(stderr, "cannot make a temp dir\n");
        exit(1);
    }
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    fputs(text, f);
    fclose(f);
}

static void test_defaults_are_zero(void) {
    int i;
    rs64_settings_reset();
    for (i = 0; i < RS64_SET_COUNT; i++) {
        check(rs64_settings_get((Rs64Setting)i) == 0, "every setting defaults to 0");
    }
}

static void test_set_ignores_out_of_range(void) {
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_ANTI_ALIASING, 3);
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 0, "AA 3 is ignored");
    rs64_settings_set(RS64_SET_ANTI_ALIASING, -1);
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 0, "AA -1 is ignored");
    rs64_settings_set(RS64_SET_WIDESCREEN, 3);
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 0, "widescreen 3 is ignored");
}

static void test_set_bumps_generation_only_on_change(void) {
    rs64_settings_reset();
    unsigned g = rs64_settings_generation();
    rs64_settings_set(RS64_SET_HD_TEXTURES, 0);
    check(rs64_settings_generation() == g, "setting the same value keeps the generation");
    rs64_settings_set(RS64_SET_HD_TEXTURES, 1);
    check(rs64_settings_generation() != g, "a changed value bumps the generation");
    g = rs64_settings_generation();
    rs64_settings_set(RS64_SET_HD_TEXTURES, 1);
    check(rs64_settings_generation() == g, "repeating a value keeps the generation");
    rs64_settings_override(RS64_SET_HD_TEXTURES, 0);
    check(rs64_settings_generation() != g, "an override that changes the value bumps the generation");
    g = rs64_settings_generation();
    rs64_settings_override(RS64_SET_HD_TEXTURES, 0);
    check(rs64_settings_generation() == g, "an override that changes nothing keeps the generation");
}

static void test_override_not_saved(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_ANTI_ALIASING, 1);
    rs64_settings_override(RS64_SET_ANTI_ALIASING, 2);
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 2, "get returns the override");
    check(rs64_settings_save(path) == 1, "save works");
    rs64_settings_reset();
    check(rs64_settings_load(path) == 1, "load works");
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 1, "the saved value is the set value");
}

static void test_round_trip(void) {
    int i;
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    rs64_settings_reset();
    for (i = 0; i < RS64_SET_COUNT; i++) {
        rs64_settings_set((Rs64Setting)i, rs64_settings_values((Rs64Setting)i) - 1);
    }
    check(rs64_settings_save(path) == 1, "save works");
    rs64_settings_reset();
    check(rs64_settings_load(path) == 1, "load works");
    for (i = 0; i < RS64_SET_COUNT; i++) {
        check(rs64_settings_get((Rs64Setting)i) == rs64_settings_values((Rs64Setting)i) - 1, "value survives the file");
    }
}

static void test_missing_file_returns_0(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/none.ini", dir);
    check(rs64_settings_load(path) == 0, "a missing file returns 0");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 0, "a missing file leaves defaults");
}

static void test_load_tolerates_junk(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "\r\nwidescreen=16:9\r\nbogus=1\nframe_rate=90\nanti_aliasing=4x");
    check(rs64_settings_load(path) == 1, "a junk file is still read");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 1, "widescreen read through CRLF");
    check(rs64_settings_get(RS64_SET_FRAME_RATE) == 0, "an out-of-range frame rate defaults");
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 2, "the last line without a newline is read");
}

static void test_save_to_unwritable_folder_returns_0(void) {
    char dir[512], path[700];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/missing/settings.ini", dir);
    check(rs64_settings_save(path) == 0, "saving into a missing folder returns 0");
}

static void test_startup_is_loaded_value(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "hd_textures=on\n");
    rs64_settings_load(path);
    rs64_settings_set(RS64_SET_HD_TEXTURES, 0);
    check(rs64_settings_startup(RS64_SET_HD_TEXTURES) == 1, "startup keeps the loaded value");
    check(rs64_settings_get(RS64_SET_HD_TEXTURES) == 0, "get follows the later set");
}

static void test_labels(void) {
    check(strcmp(rs64_settings_value_label(RS64_SET_WIDESCREEN, 1), "16:9") == 0, "widescreen value label");
    check(strcmp(rs64_settings_label(RS64_SET_ANTI_ALIASING), "ANTI-ALIASING") == 0, "AA label");
    check(strcmp(rs64_settings_label(RS64_SET_DRAW_DISTANCE), "DRAW DISTANCE") == 0, "draw distance label");
    check(strcmp(rs64_settings_value_label(RS64_SET_DRAW_DISTANCE, 2), "MAX") == 0, "draw distance max label");
    check(strcmp(rs64_settings_value_label(RS64_SET_FRAME_RATE, 1), "60") == 0, "frame rate label");
    check(rs64_settings_values(RS64_SET_ANTI_ALIASING) == 3, "AA has 3 values");
    check(rs64_settings_values(RS64_SET_HD_TEXTURES) == 2, "HD has 2 values");
}

static void test_fill_label_and_file_value(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    check(strcmp(rs64_settings_value_label(RS64_SET_WIDESCREEN, 2), "FILL") == 0, "widescreen fill label");
    write_file(path, "widescreen=fill\n");
    rs64_settings_reset();
    check(rs64_settings_load(path) == 1, "fill file loads");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 2, "widescreen=fill loads as 2");
}

static void test_controls_round_trip(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    rs64_settings_reset();
    rs64_controls_bind(RS64_N64_Z, RS64_SRC_X);
    rs64_controls_set_dead_zone_step(1);
    rs64_controls_set_response(RS64_RESPONSE_SMOOTH);
    rs64_controls_set_invert_y(1);
    rs64_settings_set(RS64_SET_WIDESCREEN, 2);
    check(rs64_settings_save(path) == 1, "save works with controls");
    rs64_settings_reset();
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "reset restores Z");
    check(rs64_settings_load(path) == 1, "load works with controls");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_X, "Z binding survives the file");
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_A, "other bindings survive the file");
    check(rs64_controls_dead_zone_step() == 1, "dead zone survives the file");
    check(rs64_controls_response() == RS64_RESPONSE_SMOOTH, "response survives the file");
    check(rs64_controls_invert_y() == 1, "invert survives the file");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 2, "graphics keys survive beside controls");
    rs64_settings_reset();
}

static void test_controls_bad_values_keep_defaults(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "bind_z=banana\nstick_dead_zone=7\nstick_response=wobbly\ninvert_y=maybe\n");
    check(rs64_settings_load(path) == 1, "a file with bad controls loads");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "bad bind keeps Z on LT");
    check(rs64_controls_dead_zone_step() == 3, "bad dead zone keeps step 3");
    check(rs64_controls_response() == RS64_RESPONSE_LINEAR, "bad response keeps linear");
    check(rs64_controls_invert_y() == 0, "bad invert keeps off");
}

static void test_controls_duplicate_binds_stay_one_to_one(void) {
    int b, c, seen;
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "bind_a=pad_x\nbind_b=pad_x\n");
    check(rs64_settings_load(path) == 1, "a duplicate file loads");
    check(rs64_controls_binding(RS64_N64_B) == RS64_SRC_X, "B ends on X");
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_B, "A takes B's old source");
    for (b = 0; b < RS64_N64_COUNT; b++) {
        seen = 0;
        for (c = 0; c < RS64_N64_COUNT; c++) {
            if (rs64_controls_binding((Rs64N64Button)c) == rs64_controls_binding((Rs64N64Button)b)) {
                seen++;
            }
        }
        check(seen == 1, "no source drives two buttons");
    }
    rs64_settings_reset();
}

static void test_controls_missing_file_resets(void) {
    char dir[512], path[600];
    make_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/none.ini", dir);
    rs64_controls_bind(RS64_N64_A, RS64_SRC_Y);
    rs64_controls_set_invert_y(1);
    check(rs64_settings_load(path) == 0, "a missing file returns 0");
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_A, "a missing file restores A");
    check(rs64_controls_invert_y() == 0, "a missing file restores invert");
}

int main(void) {
    test_controls_round_trip();
    test_controls_bad_values_keep_defaults();
    test_controls_duplicate_binds_stay_one_to_one();
    test_controls_missing_file_resets();
    test_defaults_are_zero();
    test_set_ignores_out_of_range();
    test_set_bumps_generation_only_on_change();
    test_override_not_saved();
    test_round_trip();
    test_missing_file_returns_0();
    test_load_tolerates_junk();
    test_save_to_unwritable_folder_returns_0();
    test_startup_is_loaded_value();
    test_labels();
    test_fill_label_and_file_value();
    if (failures != 0) {
        return 1;
    }
    printf("test_settings: ok\n");
    return 0;
}
