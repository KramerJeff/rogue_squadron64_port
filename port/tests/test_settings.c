#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/controls.h"
#include "../src/settings.h"

#include "rs64_test.h"
#include "fixtures.h"

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    fputs(text, f);
    fclose(f);
}

TEST(test_controls_round_trip) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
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

TEST(test_controls_bad_values_keep_defaults) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "bind_z=banana\nstick_dead_zone=7\nstick_response=wobbly\ninvert_y=maybe\n");
    check(rs64_settings_load(path) == 1, "a file with bad controls loads");
    check(rs64_controls_binding(RS64_N64_Z) == RS64_SRC_LT, "bad bind keeps Z on LT");
    check(rs64_controls_dead_zone_step() == 3, "bad dead zone keeps step 3");
    check(rs64_controls_response() == RS64_RESPONSE_LINEAR, "bad response keeps linear");
    check(rs64_controls_invert_y() == 0, "bad invert keeps off");
}

TEST(test_controls_duplicate_binds_stay_one_to_one) {
    int b, c, seen;
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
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

TEST(test_controls_missing_file_resets) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/none.ini", dir);
    rs64_controls_bind(RS64_N64_A, RS64_SRC_Y);
    rs64_controls_set_invert_y(1);
    check(rs64_settings_load(path) == 0, "a missing file returns 0");
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_A, "a missing file restores A");
    check(rs64_controls_invert_y() == 0, "a missing file restores invert");
}

TEST(test_defaults_are_zero) {
    int i;
    rs64_settings_reset();
    for (i = 0; i < RS64_SET_COUNT; i++) {
        check(rs64_settings_get((Rs64Setting)i) == 0, "every setting defaults to 0");
    }
}

TEST(test_set_ignores_out_of_range) {
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_ANTI_ALIASING, 3);
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 0, "AA 3 is ignored");
    rs64_settings_set(RS64_SET_ANTI_ALIASING, -1);
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 0, "AA -1 is ignored");
    rs64_settings_set(RS64_SET_WIDESCREEN, 3);
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 0, "widescreen 3 is ignored");
}

TEST(test_set_bumps_generation_only_on_change) {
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

TEST(test_override_not_saved) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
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

TEST(test_round_trip) {
    int i;
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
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

TEST(test_missing_file_returns_0) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/none.ini", dir);
    check(rs64_settings_load(path) == 0, "a missing file returns 0");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 0, "a missing file leaves defaults");
}

TEST(test_load_tolerates_junk) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "\r\nwidescreen=16:9\r\nbogus=1\nframe_rate=90\nanti_aliasing=4x");
    check(rs64_settings_load(path) == 1, "a junk file is still read");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 1, "widescreen read through CRLF");
    check(rs64_settings_get(RS64_SET_FRAME_RATE) == 0, "an out-of-range frame rate defaults");
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == 2, "the last line without a newline is read");
}

TEST(test_save_to_unwritable_folder_returns_0) {
    char dir[512], path[700];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/missing/settings.ini", dir);
    check(rs64_settings_save(path) == 0, "saving into a missing folder returns 0");
}

TEST(test_startup_is_loaded_value) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "hd_textures=on\n");
    rs64_settings_load(path);
    rs64_settings_set(RS64_SET_HD_TEXTURES, 0);
    check(rs64_settings_startup(RS64_SET_HD_TEXTURES) == 1, "startup keeps the loaded value");
    check(rs64_settings_get(RS64_SET_HD_TEXTURES) == 0, "get follows the later set");
}

TEST(test_labels) {
    check(strcmp(rs64_settings_value_label(RS64_SET_WIDESCREEN, 1), "16:9") == 0, "widescreen value label");
    check(strcmp(rs64_settings_label(RS64_SET_ANTI_ALIASING), "ANTI-ALIASING") == 0, "AA label");
    check(strcmp(rs64_settings_label(RS64_SET_DRAW_DISTANCE), "DRAW DISTANCE") == 0, "draw distance label");
    check(strcmp(rs64_settings_value_label(RS64_SET_DRAW_DISTANCE, 2), "MAX") == 0, "draw distance max label");
    check(strcmp(rs64_settings_value_label(RS64_SET_FRAME_RATE, 1), "60") == 0, "frame rate label");
    check(rs64_settings_values(RS64_SET_ANTI_ALIASING) == 3, "AA has 3 values");
    check(rs64_settings_values(RS64_SET_HD_TEXTURES) == 2, "HD has 2 values");
}

TEST(test_fill_label_and_file_value) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    check(strcmp(rs64_settings_value_label(RS64_SET_WIDESCREEN, 2), "FILL") == 0, "widescreen fill label");
    write_file(path, "widescreen=fill\n");
    rs64_settings_reset();
    check(rs64_settings_load(path) == 1, "fill file loads");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == 2, "widescreen=fill loads as 2");
}

static int load_text(const char *text) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, text);
    return rs64_settings_load(path);
}

TEST(menu_art_defaults_to_wide) {
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_WIDE, "menu art starts WIDE");
    check(strcmp(rs64_settings_label(RS64_SET_MENU_ART), "MENU ART") == 0, "the row is MENU ART");
    check(rs64_settings_values(RS64_SET_MENU_ART) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_MENU_ART, RS64_ART_WIDE), "WIDE") == 0, "WIDE label");
    check(strcmp(rs64_settings_value_label(RS64_SET_MENU_ART, RS64_ART_ORIGINAL), "ORIGINAL") == 0, "ORIGINAL label");
}

TEST(menu_art_file_values) {
    rs64_settings_reset();
    check(load_text("menu_art=original\n") == 1 && rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_ORIGINAL,
          "menu_art=original loads");
    check(load_text("menu_art=wide\n") == 1 && rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_WIDE, "menu_art=wide loads");
    check(load_text("menu_art=narrow\n") == 1 && rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_WIDE,
          "an unknown value means WIDE");
    check(load_text("widescreen=fill\n") == 1 && rs64_settings_get(RS64_SET_MENU_ART) == RS64_ART_WIDE,
          "a file without the key means WIDE");
    rs64_settings_reset();
}

static void saved_text(char *text, size_t size) {
    char dir[512], path[600];
    size_t n;
    FILE *f;
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    check(rs64_settings_save(path) == 1, "save works");
    f = fopen(path, "rb");
    n = f != NULL ? fread(text, 1, size - 1, f) : 0;
    text[n] = 0;
    if (f != NULL) {
        fclose(f);
    }
}

TEST(menu_art_is_saved_by_name) {
    char text[4096];
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_MENU_ART, RS64_ART_ORIGINAL);
    saved_text(text, sizeof text);
    check(strstr(text, "menu_art=original\n") != NULL, "the file has menu_art=original");
    rs64_settings_reset();
}

TEST(supersampling_defaults_to_off) {
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_OFF, "supersampling starts OFF");
    check(strcmp(rs64_settings_label(RS64_SET_SUPERSAMPLING), "SUPERSAMPLING") == 0, "the row is SUPERSAMPLING");
    check(rs64_settings_values(RS64_SET_SUPERSAMPLING) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_SUPERSAMPLING, RS64_SS_OFF), "OFF") == 0, "OFF label");
    check(strcmp(rs64_settings_value_label(RS64_SET_SUPERSAMPLING, RS64_SS_ON), "ON") == 0, "ON label");
    check(RS64_SET_ANTI_ALIASING + 1 == RS64_SET_SUPERSAMPLING, "it follows ANTI-ALIASING");
}

TEST(supersampling_file_values) {
    char text[4096];
    check(load_text("supersampling=on\n") == 1 && rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_ON,
          "supersampling=on loads");
    saved_text(text, sizeof text);
    check(strstr(text, "supersampling=on\n") != NULL, "it is saved by name");
    check(load_text("supersampling=off\n") == 1 && rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_OFF,
          "supersampling=off loads");
    check(load_text("supersampling=8x\n") == 1 && rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_OFF,
          "an unknown value means OFF");
    check(load_text("anti_aliasing=4x\n") == 1 && rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_OFF,
          "a file without the key means OFF");
    rs64_settings_reset();
}

TEST(texture_filter_defaults_to_n64) {
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_N64, "the filter starts at N64");
    check(strcmp(rs64_settings_label(RS64_SET_TEXTURE_FILTER), "TEXTURE FILTER") == 0, "the row is TEXTURE FILTER");
    check(rs64_settings_values(RS64_SET_TEXTURE_FILTER) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_TEXTURE_FILTER, RS64_FILTER_N64), "N64") == 0, "N64 label");
    check(strcmp(rs64_settings_value_label(RS64_SET_TEXTURE_FILTER, RS64_FILTER_SHARP), "SHARP") == 0, "SHARP label");
    check(RS64_SET_MENU_ART + 1 == RS64_SET_TEXTURE_FILTER && RS64_SET_TEXTURE_FILTER + 1 == RS64_SET_MEDAL_PAGE,
          "it follows MENU ART and comes before MEDAL PAGE");
}

TEST(texture_filter_file_values) {
    check(load_text("texture_filter=sharp\n") == 1 && rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_SHARP,
          "texture_filter=sharp loads");
    check(load_text("texture_filter=n64\n") == 1 && rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_N64,
          "texture_filter=n64 loads");
    check(load_text("texture_filter=blurry\n") == 1 && rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_N64,
          "an unknown value means N64");
    rs64_settings_reset();
}

TEST(an_older_file_keeps_everything_and_gains_the_filter_at_n64) {
    static const char *const older[] = {
        "resolution=n64\n", "anti_aliasing=4x\n", "widescreen=fill\n", "frame_rate=60\n", "draw_distance=far\n",
        "hd_textures=on\n", "frame_times=on\n", "menu_art=original\n", "look=custom\n", "look_glow=soft\n",
        "look_hdr=off\n", "look_grading=on\n", "look_fog=off\n", "bind_z=pad_x\n", "invert_y=on\n",
    };
    char file[1024] = "";
    char text[4096];
    size_t i;

    for (i = 0; i < sizeof older / sizeof older[0]; i++) {
        strcat(file, older[i]);
    }
    check(load_text(file) == 1, "the older file loads");
    check(rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_N64, "a file without the key means N64");
    rs64_settings_set(RS64_SET_TEXTURE_FILTER, RS64_FILTER_SHARP);
    saved_text(text, sizeof text);
    for (i = 0; i < sizeof older / sizeof older[0]; i++) {
        checkf(strstr(text, older[i]) != NULL, "saving keeps %s", older[i]);
    }
    check(strstr(text, "texture_filter=sharp\n") != NULL, "the file gains texture_filter=sharp");
    rs64_settings_reset();
}

TEST(performance_log_defaults_to_off) {
    char text[4096];
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_PERFORMANCE_LOG) == 0, "the log starts OFF");
    check(strcmp(rs64_settings_label(RS64_SET_PERFORMANCE_LOG), "PERFORMANCE LOG") == 0, "the row is PERFORMANCE LOG");
    check(rs64_settings_values(RS64_SET_PERFORMANCE_LOG) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_PERFORMANCE_LOG, 0), "OFF") == 0, "OFF label");
    check(strcmp(rs64_settings_value_label(RS64_SET_PERFORMANCE_LOG, 1), "ON") == 0, "ON label");
    check(RS64_SET_FRAME_TIMES + 1 == RS64_SET_PERFORMANCE_LOG, "it follows FRAME TIMES");
    check(load_text("performance_log=on\n") == 1 && rs64_settings_get(RS64_SET_PERFORMANCE_LOG) == 1, "on loads");
    saved_text(text, sizeof text);
    check(strstr(text, "performance_log=on\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(settings_give_their_names_in_the_file) {
    check(strcmp(rs64_settings_key(RS64_SET_ANTI_ALIASING), "anti_aliasing") == 0, "the key");
    check(strcmp(rs64_settings_value_name(RS64_SET_ANTI_ALIASING, RS64_AA_4X), "4x") == 0, "the value");
    check(strcmp(rs64_settings_value_name(RS64_SET_ANTI_ALIASING, 9), "") == 0, "no name for a value it does not have");
}

TEST(medal_page_defaults_to_on) {
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON, "the medal page starts ON");
    check(strcmp(rs64_settings_label(RS64_SET_MEDAL_PAGE), "MEDAL PAGE") == 0, "the row is MEDAL PAGE");
    check(rs64_settings_values(RS64_SET_MEDAL_PAGE) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_MEDAL_PAGE, RS64_MEDALS_ON), "ON") == 0, "ON label");
    check(strcmp(rs64_settings_value_label(RS64_SET_MEDAL_PAGE, RS64_MEDALS_OFF), "OFF") == 0, "OFF label");
    check(RS64_SET_MEDAL_PAGE + 1 == RS64_SET_LOOK, "it is the last row before the LOOK page");
}

TEST(medal_page_file_values) {
    char text[4096];
    check(load_text("medal_page=off\n") == 1 && rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_OFF,
          "medal_page=off loads");
    saved_text(text, sizeof text);
    check(strstr(text, "medal_page=off\n") != NULL, "it is saved by name");
    check(load_text("medal_page=on\n") == 1 && rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON, "medal_page=on loads");
    check(load_text("medal_page=maybe\n") == 1 && rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON,
          "an unknown value means ON");
    rs64_settings_reset();
}

static const char *const old_file =
    "resolution=n64\nanti_aliasing=4x\nwidescreen=fill\nframe_rate=60\ndraw_distance=far\nhd_textures=on\n"
    "frame_times=on\nmenu_art=original\ntexture_filter=sharp\nlook=custom\nlook_glow=soft\nlook_hdr=off\n"
    "look_grading=on\nlook_fog=off\n";

static void check_every_line_kept(const char *file, const char *text) {
    char line[128];
    while (*file != 0) {
        size_t n = strcspn(file, "\n") + 1;
        snprintf(line, sizeof line, "%.*s", (int)n, file);
        checkf(strstr(text, line) != NULL, "saving keeps %s", line);
        file += n;
    }
}

TEST(an_older_file_keeps_everything_and_gains_the_page_keys) {
    static const char *const binds =
        "bind_a=pad_x\nbind_b=pad_b\nbind_z=pad_lt\nbind_l=pad_lb\nbind_r=pad_rt\nbind_start=pad_start\n"
        "bind_c_up=rs_up\nbind_c_down=rs_down\nbind_c_left=rs_left\nbind_c_right=rs_right\n"
        "stick_dead_zone=1\nstick_response=smooth\ninvert_y=on\n";
    char file[1024];
    char text[4096];
    snprintf(file, sizeof file, "%s%s", old_file, binds);
    check(load_text(file) == 1, "the older file loads");
    check(rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON, "a file without the key means ON");
    check(rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_RB, "a file without the binding means RB");
    saved_text(text, sizeof text);
    check_every_line_kept(file, text);
    check(strstr(text, "medal_page=on\n") != NULL && strstr(text, "bind_page=pad_rb\n") != NULL, "the file gains both keys");
    rs64_settings_reset();
}

TEST(an_older_file_with_the_old_defaults_gets_lb_for_page_back) {
    static const char *const binds =
        "bind_a=pad_a\nbind_b=pad_b\nbind_z=pad_lt\nbind_l=pad_lb\nbind_r=pad_rt\nbind_start=pad_start\n"
        "bind_page=pad_rb\nbind_look=pad_y\n";
    char text[4096];
    check(load_text(binds) == 1, "the older file loads");
    check(rs64_controls_binding(RS64_N64_PAGE_BACK) == RS64_SRC_LB && rs64_controls_binding(RS64_N64_L) == RS64_SRC_X,
          "LB goes back and L moves to X");
    saved_text(text, sizeof text);
    check(strstr(text, "bind_page_back=pad_lb\n") != NULL && strstr(text, "bind_l=pad_x\n") != NULL, "and that is saved");
    rs64_settings_reset();
}

TEST(a_newer_file_may_keep_l_on_lb) {
    check(load_text("bind_l=pad_lb\nbind_page_back=pad_x\n") == 1, "the file loads");
    check(rs64_controls_binding(RS64_N64_L) == RS64_SRC_LB && rs64_controls_binding(RS64_N64_PAGE_BACK) == RS64_SRC_X,
          "a choice made after the change stays");
    rs64_settings_reset();
}

TEST(a_changed_binding_bumps_the_generation) {
    unsigned g;
    rs64_settings_reset();
    g = rs64_settings_generation();
    rs64_controls_bind(RS64_N64_PAGE, RS64_SRC_RB);
    check(rs64_settings_generation() == g, "the same input does not");
    rs64_controls_bind(RS64_N64_PAGE, RS64_SRC_LT);
    check(rs64_settings_generation() != g, "a new one does, so the bottom screen is drawn again");
    rs64_settings_reset();
}

TEST(an_older_file_that_uses_rb_keeps_it) {
    static const char *const binds =
        "bind_a=pad_rb\nbind_b=pad_a\nbind_z=pad_lt\nbind_l=pad_b\nbind_r=pad_rt\nbind_start=pad_start\n"
        "bind_c_up=rs_up\nbind_c_down=rs_down\nbind_c_left=rs_left\nbind_c_right=rs_right\n";
    char text[4096];
    check(load_text(binds) == 1, "the older file loads");
    check(rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_X && rs64_controls_binding(RS64_N64_PAGE_BACK) == RS64_SRC_LB,
          "the page button takes the input the others left over");
    saved_text(text, sizeof text);
    check_every_line_kept(binds, text);
    check(load_text(text) == 1 && rs64_controls_binding(RS64_N64_PAGE) == RS64_SRC_X &&
              rs64_controls_binding(RS64_N64_A) == RS64_SRC_RB,
          "the saved file gives the same layout");
    rs64_settings_reset();
}

static const Rs64Setting effects[] = {RS64_SET_LOOK_GLOW, RS64_SET_LOOK_HDR, RS64_SET_LOOK_GRADING, RS64_SET_LOOK_FOG,
                                     RS64_SET_LOOK_WATER};
enum { EFFECTS = sizeof(effects) / sizeof(effects[0]) };

static void store_effects(int value) {
    int i;
    for (i = 0; i < EFFECTS; i++) {
        rs64_settings_set(effects[i], value);
    }
}

static int all_effects(int value) {
    int i;
    for (i = 0; i < EFFECTS; i++) {
        int real = effects[i] == RS64_SET_LOOK_WATER && rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER;
        if (rs64_look_value(effects[i]) != (real ? RS64_WATER_REAL : value)) {
            return 0;
        }
    }
    return 1;
}

TEST(look_defaults_to_n64) {
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "the look starts at N64");
    check(all_effects(0), "every effect starts off");
    check(strcmp(rs64_settings_label(RS64_SET_LOOK), "PRESET") == 0, "the row is PRESET");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK, RS64_LOOK_N64), "N64") == 0, "N64 label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK, RS64_LOOK_REMASTER), "REMASTER") == 0, "REMASTER label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK, RS64_LOOK_CUSTOM), "CUSTOM") == 0, "CUSTOM label");
}

TEST(n64_reads_every_effect_off) {
    rs64_settings_reset();
    store_effects(1);
    check(all_effects(0), "N64 reads every effect as off, whatever is stored");
    check(rs64_look_value(RS64_SET_WIDESCREEN) == 0 && rs64_look_value(RS64_SET_LOOK) == 0 &&
              rs64_look_value(RS64_SET_COUNT) == 0,
          "a setting that is not an effect reads 0");
    rs64_settings_reset();
}

TEST(remaster_reads_the_table) {
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(all_effects(1), "REMASTER turns HDR, colour grading and smooth fog on, the glow SOFT and the water REAL");
    check(rs64_settings_get(RS64_SET_LOOK_GLOW) == 0, "the stored values are untouched");
    rs64_settings_reset();
}

TEST(edit_copies_then_goes_custom) {
    unsigned g;
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    rs64_look_set(RS64_SET_LOOK_HDR, 0);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM, "an edit sets CUSTOM");
    check(rs64_look_value(RS64_SET_LOOK_HDR) == 0, "the edited effect is off");
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == 1 && rs64_look_value(RS64_SET_LOOK_GRADING) == 1 &&
              rs64_look_value(RS64_SET_LOOK_FOG) == 1,
          "the others keep the values REMASTER had");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_N64);
    rs64_look_set(RS64_SET_LOOK_FOG, 1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM, "an edit at N64 sets CUSTOM");
    check(rs64_look_value(RS64_SET_LOOK_FOG) == 1 && rs64_look_value(RS64_SET_LOOK_GLOW) == 0,
          "an edit at N64 replaces the stored values");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_N64);
    g = rs64_settings_generation();
    rs64_look_set(RS64_SET_LOOK_FOG, 2);
    rs64_look_set(RS64_SET_LOOK_FOG, -1);
    rs64_look_set(RS64_SET_LOOK_FOG, 0);
    rs64_look_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    rs64_look_set(RS64_SET_HD_TEXTURES, 1);
    check(rs64_settings_generation() == g && rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64,
          "a bad value, the value in use or a setting that is not an effect changes nothing");
    rs64_settings_reset();
}

TEST(custom_is_skipped_when_all_off) {
    rs64_settings_reset();
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "right gives REMASTER");
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "right again skips CUSTOM");
    rs64_look_step(-1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "left skips CUSTOM too");
    rs64_settings_set(RS64_SET_LOOK_GRADING, 1);
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM, "CUSTOM joins once a stored effect is on");
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "right from CUSTOM gives N64");
    rs64_look_step(-1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM, "left from N64 gives CUSTOM");
    rs64_look_step(-1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "left from CUSTOM gives REMASTER");
    rs64_settings_reset();
}

TEST(custom_values_survive_a_preset_change) {
    rs64_settings_reset();
    rs64_look_set(RS64_SET_LOOK_GLOW, 1);
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64 && all_effects(0), "N64 is all off");
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER && all_effects(1), "REMASTER is all on");
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM, "back at CUSTOM");
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == 1 && rs64_look_value(RS64_SET_LOOK_HDR) == 0 &&
              rs64_look_value(RS64_SET_LOOK_GRADING) == 0 && rs64_look_value(RS64_SET_LOOK_FOG) == 0,
          "the custom values are kept");
    rs64_settings_reset();
}

TEST(look_keys_round_trip) {
    static const char *const lines[] = {"look=custom\n", "look_glow=soft\n", "look_hdr=off\n", "look_grading=on\n",
                                        "look_fog=off\n"};
    char dir[512], path[600], text[2048];
    size_t n, i;
    FILE *f;
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    rs64_settings_reset();
    rs64_look_set(RS64_SET_LOOK_GLOW, 1);
    rs64_look_set(RS64_SET_LOOK_GRADING, 1);
    check(rs64_settings_save(path) == 1, "save works");
    f = fopen(path, "rb");
    n = f != NULL ? fread(text, 1, sizeof text - 1, f) : 0;
    text[n] = 0;
    if (f != NULL) {
        fclose(f);
    }
    for (i = 0; i < sizeof lines / sizeof lines[0]; i++) {
        checkf(strstr(text, lines[i]) != NULL, "the file has %s", lines[i]);
    }
    rs64_settings_reset();
    check(rs64_settings_load(path) == 1, "load works");
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM, "the preset survives the file");
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == 1 && rs64_look_value(RS64_SET_LOOK_HDR) == 0 &&
              rs64_look_value(RS64_SET_LOOK_GRADING) == 1 && rs64_look_value(RS64_SET_LOOK_FOG) == 0,
          "the effects survive the file");
    rs64_settings_reset();
}

TEST(bad_look_value_keeps_n64) {
    char dir[512], path[600];
    make_temp_dir(dir, sizeof dir, "rs64_settings");
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    write_file(path, "look=classic\nlook_glow=soft\nlook_hdr=2\n");
    check(rs64_settings_load(path) == 1, "a file with a bad look loads");
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64 && all_effects(0), "a bad look keeps N64");
    check(rs64_settings_get(RS64_SET_LOOK_HDR) == 0, "a bad effect value keeps off");
    rs64_settings_reset();
}

TEST(hidden_effects_are_off_and_never_stored_as_on) {
    rs64_settings_reset();
    rs64_look_set_ready(RS64_SET_LOOK_HDR, 0);
    rs64_look_set_ready(RS64_SET_LOOK_GRADING, 0);
    rs64_look_set_ready(RS64_SET_LOOK_FOG, 0);
    rs64_look_set_ready(RS64_SET_LOOK_WATER, 0);
    rs64_look_set_ready(RS64_SET_LOOK_SUN, 0);
    rs64_look_set_ready(RS64_SET_LOOK_SKY, 0);
    rs64_look_set_ready(RS64_SET_LOOK_LAND, 0);
    rs64_look_set_ready(RS64_SET_LOOK_BUILDINGS, 0);
    rs64_look_set_ready(RS64_SET_LOOK_SHIPS, 0);
    rs64_look_set_ready(RS64_SET_LOOK_LAMPS, 0);
    rs64_look_set_ready(RS64_SET_LOOK_HILLS, 0);
    rs64_look_set_ready(RS64_SET_LOOK_TRENCH, 0);
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == 1, "a ready effect is on at REMASTER");
    check(rs64_look_value(RS64_SET_LOOK_HDR) == 0, "an effect that is not ready is off at REMASTER");
    rs64_look_set(RS64_SET_LOOK_HDR, 1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "an effect that is not ready cannot be edited");
    rs64_look_set(RS64_SET_LOOK_GLOW, 0);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM, "the edit sets CUSTOM");
    check(rs64_settings_get(RS64_SET_LOOK_HDR) == 0 && rs64_settings_get(RS64_SET_LOOK_GRADING) == 0 &&
              rs64_settings_get(RS64_SET_LOOK_FOG) == 0,
          "effects that are not ready are stored as off");
    rs64_look_step(-1);
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "CUSTOM is skipped with every ready effect off");
    rs64_settings_set(RS64_SET_LOOK_FOG, 1);
    rs64_look_step(-1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "a stored effect that is not ready does not bring CUSTOM");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_CUSTOM);
    check(rs64_look_value(RS64_SET_LOOK_FOG) == 0, "an effect that is not ready is off at CUSTOM too");
    rs64_look_set_ready(RS64_SET_LOOK_FOG, 1);
    check(rs64_look_value(RS64_SET_LOOK_FOG) == 1, "once ready it reads its stored value");
    rs64_look_set_ready(RS64_SET_LOOK_HDR, 1);
    rs64_look_set_ready(RS64_SET_LOOK_GRADING, 1);
    rs64_look_set_ready(RS64_SET_LOOK_WATER, 1);
    rs64_look_set_ready(RS64_SET_LOOK_SUN, 1);
    rs64_look_set_ready(RS64_SET_LOOK_SKY, 1);
    rs64_look_set_ready(RS64_SET_LOOK_LAND, 1);
    rs64_look_set_ready(RS64_SET_LOOK_BUILDINGS, 1);
    rs64_look_set_ready(RS64_SET_LOOK_SHIPS, 1);
    rs64_look_set_ready(RS64_SET_LOOK_LAMPS, 1);
    rs64_look_set_ready(RS64_SET_LOOK_HILLS, 1);
    rs64_look_set_ready(RS64_SET_LOOK_TRENCH, 1);
    rs64_settings_reset();
}

TEST(water_rows) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_WATER), "WATER") == 0, "the row is WATER");
    check(rs64_settings_values(RS64_SET_LOOK_WATER) == 3, "it has three values");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_WATER, RS64_WATER_N64), "N64") == 0, "N64 label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_WATER, RS64_WATER_SMOOTH), "SMOOTH") == 0, "SMOOTH label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_WATER, RS64_WATER_REAL), "REAL") == 0, "REAL label");
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_SHINE), "WATER SHINE") == 0, "the row is WATER SHINE");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SHINE, RS64_SHINE_LOW), "LOW") == 0, "LOW label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SHINE, RS64_SHINE_MEDIUM), "MEDIUM") == 0, "MEDIUM label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SHINE, RS64_SHINE_HIGH), "HIGH") == 0, "HIGH label");
    rs64_look_set(RS64_SET_LOOK_WATER, RS64_WATER_REAL);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM && rs64_look_value(RS64_SET_LOOK_WATER) == RS64_WATER_REAL,
          "REAL sets CUSTOM");
    check(rs64_look_value(RS64_SET_LOOK_SHINE) == RS64_SHINE_MEDIUM, "the shine starts at MEDIUM");
    rs64_look_set(RS64_SET_LOOK_SHINE, RS64_SHINE_HIGH);
    saved_text(text, sizeof text);
    check(strstr(text, "look_water=real\n") != NULL && strstr(text, "look_shine=high\n") != NULL, "both are saved by name");
    rs64_look_set(RS64_SET_LOOK_WATER, RS64_WATER_N64);
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "a shine alone does not bring CUSTOM");
    rs64_settings_reset();
}

TEST(glow_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_GLOW), "GLOW") == 0, "the row is GLOW");
    check(rs64_settings_values(RS64_SET_LOOK_GLOW) == 3, "it has three values");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_GLOW, RS64_GLOW_OFF), "OFF") == 0, "OFF label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_GLOW, RS64_GLOW_SOFT), "SOFT") == 0, "SOFT label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_GLOW, RS64_GLOW_STRONG), "STRONG") == 0, "STRONG label");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_SOFT, "REMASTER uses SOFT");
    rs64_look_set(RS64_SET_LOOK_GLOW, RS64_GLOW_STRONG);
    saved_text(text, sizeof text);
    check(strstr(text, "look_glow=strong\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(sun_shadows_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_SUN), "SUN SHADOWS") == 0, "the row is SUN SHADOWS");
    check(rs64_settings_values(RS64_SET_LOOK_SUN) == 3, "it has three values");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SUN, RS64_SUN_OFF), "OFF") == 0, "OFF label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SUN, RS64_SUN_CRAFT), "CRAFT") == 0, "CRAFT label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SUN, RS64_SUN_ALL), "ALL") == 0, "ALL label");
    check(rs64_look_value(RS64_SET_LOOK_SUN) == RS64_SUN_OFF, "N64 has none");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_SUN) == RS64_SUN_ALL, "REMASTER uses ALL");
    rs64_look_set(RS64_SET_LOOK_SUN, RS64_SUN_CRAFT);
    saved_text(text, sizeof text);
    check(strstr(text, "look_sun=craft\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(sky_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_SKY), "SKY") == 0, "the row is SKY");
    check(rs64_settings_values(RS64_SET_LOOK_SKY) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SKY, RS64_SKY_N64), "N64") == 0, "N64 label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SKY, RS64_SKY_REAL), "REAL") == 0, "REAL label");
    check(rs64_look_value(RS64_SET_LOOK_SKY) == RS64_SKY_N64, "the N64 look keeps the painted sky");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_SKY) == RS64_SKY_REAL, "REMASTER uses REAL");
    rs64_look_set(RS64_SET_LOOK_SKY, RS64_SKY_N64);
    saved_text(text, sizeof text);
    check(strstr(text, "look_sky=n64\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(terrain_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_LAND), "TERRAIN") == 0, "the row is TERRAIN");
    check(rs64_settings_values(RS64_SET_LOOK_LAND) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_LAND, RS64_LAND_N64), "N64") == 0, "N64 label");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_LAND, RS64_LAND_DETAIL), "DETAIL") == 0, "DETAIL label");
    check(rs64_look_value(RS64_SET_LOOK_LAND) == RS64_LAND_N64, "the N64 look keeps the plain ground");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_LAND) == RS64_LAND_DETAIL, "REMASTER uses DETAIL");
    rs64_look_set(RS64_SET_LOOK_LAND, RS64_LAND_N64);
    saved_text(text, sizeof text);
    check(strstr(text, "look_land=n64\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(new_buildings_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_BUILDINGS), "NEW BUILDINGS") == 0, "the row is NEW BUILDINGS");
    check(rs64_settings_values(RS64_SET_LOOK_BUILDINGS) == 2, "it is off or on");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_BUILDINGS, 1), "ON") == 0, "ON label");
    check(rs64_look_value(RS64_SET_LOOK_BUILDINGS) == 0, "N64 keeps the original buildings");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_BUILDINGS) == 1, "REMASTER uses the new ones");
    rs64_look_set(RS64_SET_LOOK_BUILDINGS, 0);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM && rs64_look_value(RS64_SET_LOOK_BUILDINGS) == 0,
          "turning it off sets CUSTOM");
    rs64_look_set(RS64_SET_LOOK_BUILDINGS, 1);
    saved_text(text, sizeof text);
    check(strstr(text, "look_buildings=on\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(new_ships_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_SHIPS), "NEW SHIPS") == 0, "the row is NEW SHIPS");
    check(rs64_settings_values(RS64_SET_LOOK_SHIPS) == 2, "it is off or on");
    check(strcmp(rs64_settings_value_label(RS64_SET_LOOK_SHIPS, 1), "ON") == 0, "ON label");
    check(rs64_look_value(RS64_SET_LOOK_SHIPS) == 0, "N64 keeps the original ships");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_SHIPS) == 1, "REMASTER uses the new ones");
    rs64_look_set(RS64_SET_LOOK_SHIPS, 0);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM && rs64_look_value(RS64_SET_LOOK_SHIPS) == 0,
          "turning it off sets CUSTOM");
    rs64_look_set(RS64_SET_LOOK_SHIPS, 1);
    saved_text(text, sizeof text);
    check(strstr(text, "look_ships=on\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(lamp_light_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_LAMPS), "LAMP LIGHT") == 0, "the row is LAMP LIGHT");
    check(rs64_settings_values(RS64_SET_LOOK_LAMPS) == 2, "it is off or on");
    check(rs64_look_value(RS64_SET_LOOK_LAMPS) == 0, "N64 lights only the ground");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_LAMPS) == 1, "REMASTER lights ships and buildings too");
    rs64_look_set(RS64_SET_LOOK_GLOW, RS64_GLOW_OFF);
    saved_text(text, sizeof text);
    check(strstr(text, "look_lamps=on\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(hill_shadows_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_HILLS), "HILL SHADOWS") == 0, "the row is HILL SHADOWS");
    check(rs64_settings_values(RS64_SET_LOOK_HILLS) == 2, "it is off or on");
    check(rs64_look_value(RS64_SET_LOOK_HILLS) == 0, "N64 hills cast none");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_HILLS) == 1, "REMASTER hills do");
    rs64_look_set(RS64_SET_LOOK_GLOW, RS64_GLOW_OFF);
    saved_text(text, sizeof text);
    check(strstr(text, "look_hills=on\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(film_trench_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_LOOK_TRENCH), "FILM TRENCH") == 0, "the row is FILM TRENCH");
    check(rs64_settings_values(RS64_SET_LOOK_TRENCH) == 2, "it is off or on");
    check(rs64_look_value(RS64_SET_LOOK_TRENCH) == 0, "N64 keeps its own");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_TRENCH) == 1, "REMASTER has the film one");
    rs64_look_set(RS64_SET_LOOK_GLOW, RS64_GLOW_OFF);
    saved_text(text, sizeof text);
    check(strstr(text, "look_trench=on\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(ship_detail_row) {
    char text[4096];
    rs64_settings_reset();
    check(strcmp(rs64_settings_label(RS64_SET_SHIP_DETAIL), "SHIP DETAIL") == 0, "the row is SHIP DETAIL");
    check(rs64_settings_get(RS64_SET_SHIP_DETAIL) == RS64_SHIPS_HIGH, "it starts at HIGH");
    check(strcmp(rs64_settings_value_label(RS64_SET_SHIP_DETAIL, RS64_SHIPS_LOW), "LOW") == 0, "LOW label");
    check(rs64_settings_values(RS64_SET_SHIP_DETAIL) == 2, "HIGH and LOW only");
    rs64_settings_set(RS64_SET_SHIP_DETAIL, RS64_SHIPS_LOW);
    saved_text(text, sizeof text);
    check(strstr(text, "ship_detail=low\n") != NULL, "it is saved by name");
    rs64_settings_reset();
}

TEST(bottom_logo_defaults_to_on) {
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_ON, "the logo starts ON");
    check(strcmp(rs64_settings_label(RS64_SET_BOTTOM_LOGO), "BOTTOM LOGO") == 0, "the row is BOTTOM LOGO");
    check(rs64_settings_values(RS64_SET_BOTTOM_LOGO) == 2, "it has two values");
    check(strcmp(rs64_settings_value_label(RS64_SET_BOTTOM_LOGO, RS64_LOGO_ON), "ON") == 0, "ON label");
    check(strcmp(rs64_settings_value_label(RS64_SET_BOTTOM_LOGO, RS64_LOGO_OFF), "OFF") == 0, "OFF label");
}

TEST(performance_page_values) {
    char text[4096];
    rs64_settings_reset();
    check(rs64_settings_get(RS64_SET_PERFORMANCE_PAGE) == RS64_PERF_PAGE_ON, "the performance page starts ON");
    check(strcmp(rs64_settings_label(RS64_SET_PERFORMANCE_PAGE), "PERFORMANCE PAGE") == 0, "its name");
    check(load_text("performance_page=off\n") == 1 && rs64_settings_get(RS64_SET_PERFORMANCE_PAGE) == RS64_PERF_PAGE_OFF,
          "performance_page=off loads");
    saved_text(text, sizeof text);
    check(strstr(text, "performance_page=off\n") != NULL, "it is saved by name");
    check(load_text("medal_page=on\n") == 1 && rs64_settings_get(RS64_SET_PERFORMANCE_PAGE) == RS64_PERF_PAGE_ON,
          "an older file means ON");
    rs64_look_set(RS64_SET_PERFORMANCE_PAGE, RS64_PERF_PAGE_OFF);
    check(rs64_settings_get(RS64_SET_PERFORMANCE_PAGE) == RS64_PERF_PAGE_ON, "it is not a look effect");
    rs64_settings_reset();
}

TEST(hud_placement_values) {
    static const Rs64Setting rows[3] = {RS64_SET_HUD_RADAR, RS64_SET_HUD_SHIELDS, RS64_SET_HUD_WEAPON};
    static const char *const keys[3] = {"hud_radar", "hud_shields", "hud_weapon"};
    static const char *const values[3] = {"bottom", "top", "both"};
    char line[64];
    char text[4096];
    int i, v;

    for (i = 0; i < 3; i++) {
        rs64_settings_reset();
        checkf(rs64_settings_get(rows[i]) == RS64_HUD_AT_BOTTOM, "%s starts at the bottom", keys[i]);
        checkf(rs64_settings_values(rows[i]) == 3, "%s has three values", keys[i]);
        for (v = 0; v < 3; v++) {
            snprintf(line, sizeof line, "%s=%s\n", keys[i], values[v]);
            checkf(load_text(line) == 1 && rs64_settings_get(rows[i]) == v, "%s=%s loads", keys[i], values[v]);
            saved_text(text, sizeof text);
            checkf(strstr(text, line) != NULL, "%s=%s is saved by name", keys[i], values[v]);
        }
        snprintf(line, sizeof line, "%s=left\n", keys[i]);
        checkf(load_text(line) == 1 && rs64_settings_get(rows[i]) == RS64_HUD_AT_BOTTOM, "an unknown %s means bottom", keys[i]);
        rs64_look_set(rows[i], RS64_HUD_AT_TOP);
        checkf(rs64_settings_get(rows[i]) == RS64_HUD_AT_BOTTOM, "%s is not a look effect", keys[i]);
    }
    rs64_settings_reset();
}

TEST(bottom_logo_file_values) {
    char text[4096];
    check(load_text("bottom_logo=off\n") == 1 && rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_OFF,
          "bottom_logo=off loads");
    saved_text(text, sizeof text);
    check(strstr(text, "bottom_logo=off\n") != NULL, "it is saved by name");
    check(load_text("bottom_logo=on\n") == 1 && rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_ON,
          "bottom_logo=on loads");
    check(load_text("bottom_logo=maybe\n") == 1 && rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_ON,
          "an unknown value means ON");
    rs64_settings_reset();
}

TEST(an_older_file_keeps_everything_and_gains_the_logo_on) {
    static const char *const older[] = {
        "resolution=n64\n", "anti_aliasing=4x\n", "widescreen=fill\n", "frame_rate=60\n", "draw_distance=far\n",
        "hd_textures=on\n", "frame_times=on\n", "menu_art=original\n", "texture_filter=sharp\n", "look=custom\n",
        "look_glow=soft\n", "look_hdr=off\n", "look_grading=on\n", "look_fog=off\n", "bind_z=pad_x\n", "invert_y=on\n",
    };
    char file[1024] = "";
    char text[4096];
    size_t i;

    for (i = 0; i < sizeof older / sizeof older[0]; i++) {
        strcat(file, older[i]);
    }
    check(load_text(file) == 1, "the older file loads");
    check(rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_ON, "a file without the key means ON");
    saved_text(text, sizeof text);
    for (i = 0; i < sizeof older / sizeof older[0]; i++) {
        checkf(strstr(text, older[i]) != NULL, "saving keeps %s", older[i]);
    }
    check(strstr(text, "bottom_logo=on\n") != NULL, "the file gains bottom_logo=on");
    rs64_settings_reset();
}

TEST(the_bottom_logo_is_not_part_of_the_preset) {
    int i;

    rs64_settings_reset();
    for (i = 0; i < EFFECTS; i++) {
        rs64_look_set_ready(effects[i], 1);
    }
    rs64_settings_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_OFF);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "turning the logo off keeps the preset");
    for (i = 0; i < 4; i++) {
        rs64_look_step(1);
        check(rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_OFF, "a preset step keeps the logo off");
        check(rs64_settings_get(RS64_SET_LOOK) != RS64_LOOK_CUSTOM, "the logo does not bring CUSTOM into the choices");
    }
    rs64_look_set(RS64_SET_LOOK_GLOW, 1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_CUSTOM && rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_OFF,
          "an effect edit keeps the logo off");
    rs64_look_set(RS64_SET_BOTTOM_LOGO, RS64_LOGO_ON);
    check(rs64_look_value(RS64_SET_BOTTOM_LOGO) == 0 && rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_OFF,
          "the logo is not an effect");
    rs64_settings_reset();
}

static void check_toggle(int preset, int other) {
    char text[4096];
    char line[32];

    rs64_settings_reset();
    rs64_settings_set(RS64_SET_LOOK_GRADING, 1);
    rs64_settings_set(RS64_SET_LOOK, preset);
    rs64_look_toggle();
    checkf(rs64_settings_get(RS64_SET_LOOK) == other, "preset %d swaps to %d", preset, other);
    saved_text(text, sizeof text);
    snprintf(line, sizeof line, "look=%s\n", preset == RS64_LOOK_N64 ? "n64" : preset == RS64_LOOK_REMASTER ? "remaster" : "custom");
    checkf(strstr(text, line) != NULL, "a save after a swap keeps preset %d", preset);
    rs64_look_toggle();
    checkf(rs64_settings_get(RS64_SET_LOOK) == preset, "preset %d comes back", preset);
    rs64_settings_reset();
}

TEST(toggle_swaps_and_keeps_the_saved_preset) {
    check_toggle(RS64_LOOK_N64, RS64_LOOK_REMASTER);
    check_toggle(RS64_LOOK_REMASTER, RS64_LOOK_N64);
    check_toggle(RS64_LOOK_CUSTOM, RS64_LOOK_N64);
}

TEST(an_empty_custom_swaps_like_n64) {
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_CUSTOM);
    rs64_look_toggle();
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "CUSTOM with every effect off swaps to REMASTER");
    rs64_look_toggle();
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_N64, "then to N64");
    rs64_look_toggle();
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "and never back to an empty CUSTOM");
    rs64_settings_reset();
}

TEST(a_look_is_remastered_unless_it_is_n64) {
    rs64_settings_reset();
    check(!rs64_look_remastered(), "N64");
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    check(rs64_look_remastered(), "REMASTER");
    rs64_look_set(RS64_SET_LOOK_SHIPS, 0);
    check(rs64_look_remastered(), "REMASTER without new ships");
    rs64_look_toggle();
    check(!rs64_look_remastered(), "swapped to N64");
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_CUSTOM);
    check(!rs64_look_remastered(), "every effect off");
    rs64_settings_reset();
}

TEST(the_preset_row_steps_from_what_is_shown) {
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_REMASTER);
    rs64_look_toggle();
    rs64_look_step(1);
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "right from a swapped N64 gives REMASTER");
    rs64_look_step(1);
    rs64_look_toggle();
    check(rs64_settings_get(RS64_SET_LOOK) == RS64_LOOK_REMASTER, "a stored N64 swaps to REMASTER");
    rs64_settings_reset();
}

TEST(an_older_file_that_uses_y_keeps_it) {
    static const char *const binds = "bind_a=pad_y\nbind_b=pad_b\n";
    char text[4096];

    check(load_text("bind_a=pad_x\n") == 1 && rs64_controls_binding(RS64_N64_LOOK) == RS64_SRC_Y,
          "a file without the binding means Y");
    check(load_text(binds) == 1, "the older file loads");
    check(rs64_controls_binding(RS64_N64_A) == RS64_SRC_Y && rs64_controls_binding(RS64_N64_LOOK) == RS64_SRC_A,
          "A keeps Y and the toggle takes the input left over");
    saved_text(text, sizeof text);
    check(strstr(text, "bind_look=pad_a\n") != NULL, "the file gains the key");
    rs64_settings_reset();
}
