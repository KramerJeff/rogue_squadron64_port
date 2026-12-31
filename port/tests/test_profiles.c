#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../src/profiles.h"
#include "../src/settings.h"

#include "rs64_test.h"

#define PATH "test_profiles.ini"

static void write_file(const char *text) {
    FILE *f = fopen(PATH, "wb");
    fputs(text, f);
    fclose(f);
}

static void load(const char *text) {
    write_file(text);
    check(rs64_settings_load(PATH) == 1, "the file loads");
}

static int named(int profile, const char *want) {
    char name[RS64_PROFILE_NAME_MAX + 1];
    rs64_profile_name(profile, name);
    return strcmp(name, want) == 0;
}

static void change(Rs64Setting s, int value) {
    if (rs64_profile_before_change() != RS64_PROFILE_FULL) {
        rs64_settings_set(s, value);
        rs64_profile_after_change();
    }
}

static void change_look(Rs64Setting s, int value) {
    if (rs64_profile_before_change() != RS64_PROFILE_FULL) {
        rs64_look_set(s, value);
        rs64_profile_after_change();
    }
}

TEST(a_new_player_starts_on_n64) {
    rs64_settings_reset();
    check(rs64_profile_count() == 2, "two built-in profiles");
    check(rs64_profile_current() == RS64_PROFILE_N64 && rs64_profile_locked(), "N64 is in use and locked");
    check(named(0, "N64") && named(1, "Remaster"), "their names");
}

TEST(remaster_has_the_owners_values) {
    rs64_settings_reset();
    rs64_profile_select(RS64_PROFILE_REMASTER);
    check(rs64_settings_get(RS64_SET_RESOLUTION) == RS64_RES_FULL, "full resolution");
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == RS64_AA_4X, "4x");
    check(rs64_settings_get(RS64_SET_SUPERSAMPLING) == RS64_SS_OFF, "no supersampling");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == RS64_WIDE_FILL, "fill");
    check(rs64_settings_get(RS64_SET_FRAME_RATE) == RS64_FPS_60, "60 fps");
    check(rs64_settings_get(RS64_SET_DRAW_DISTANCE) == RS64_DIST_MAX, "max distance");
    check(rs64_settings_get(RS64_SET_HD_TEXTURES) == 0, "no HD textures");
    check(rs64_settings_get(RS64_SET_TEXTURE_FILTER) == RS64_FILTER_SHARP, "distant textures");
    check(rs64_look_value(RS64_SET_LOOK_WATER) == RS64_WATER_REAL, "real water");
    check(rs64_look_value(RS64_SET_LOOK_SHINE) == RS64_SHINE_MEDIUM, "medium shine");
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_SOFT, "soft glow");
    check(rs64_look_value(RS64_SET_LOOK_GRADING) == 1, "grading");
    check(rs64_look_value(RS64_SET_LOOK_SUN) == RS64_SUN_ALL, "sun shadows");
    check(rs64_look_value(RS64_SET_LOOK_SKY) == RS64_SKY_REAL, "sky");
    check(rs64_look_value(RS64_SET_LOOK_LAND) == RS64_LAND_DETAIL, "terrain");
    check(rs64_look_value(RS64_SET_LOOK_BUILDINGS) == 1, "buildings");
    check(rs64_look_value(RS64_SET_LOOK_SHIPS) == 1, "ships");
    check(rs64_look_value(RS64_SET_LOOK_LAMPS) == 1, "lamp light");
    check(rs64_look_value(RS64_SET_LOOK_HILLS) == 1, "hill shadows");
    check(rs64_look_value(RS64_SET_LOOK_TRENCH) == 1, "film trench");
    check(rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON, "medal page");
    check(rs64_settings_get(RS64_SET_BOTTOM_LOGO) == RS64_LOGO_ON, "logo");
}

TEST(a_profile_keeps_the_hud_placement) {
    rs64_settings_reset();
    change(RS64_SET_HUD_RADAR, RS64_HUD_AT_TOP);
    check(rs64_profile_current() == 2, "moving the radar on N64 makes a copy");
    rs64_profile_select(RS64_PROFILE_REMASTER);
    check(rs64_settings_get(RS64_SET_HUD_RADAR) == RS64_HUD_AT_BOTTOM, "Remaster has it at the bottom");
    rs64_profile_select(RS64_PROFILE_N64);
    check(rs64_settings_get(RS64_SET_HUD_RADAR) == RS64_HUD_AT_BOTTOM, "so has N64");
    rs64_profile_select(2);
    check(rs64_settings_get(RS64_SET_HUD_RADAR) == RS64_HUD_AT_TOP, "the own profile kept it");
    load("profile=1\nprofile_1_name=Old\nprofile_1_look=n64\n");
    check(rs64_settings_get(RS64_SET_HUD_RADAR) == RS64_HUD_AT_BOTTOM, "an older profile means the bottom");
    rs64_settings_reset();
}

TEST(speed_numbers_are_shared) {
    rs64_settings_reset();
    rs64_settings_set(RS64_SET_FRAME_TIMES, 1);
    rs64_settings_set(RS64_SET_PERFORMANCE_LOG, 1);
    check(!rs64_profile_holds(RS64_SET_FRAME_TIMES) && !rs64_profile_holds(RS64_SET_PERFORMANCE_LOG), "not held");
    rs64_profile_step(1);
    check(rs64_settings_get(RS64_SET_FRAME_TIMES) == 1 && rs64_settings_get(RS64_SET_PERFORMANCE_LOG) == 1, "kept");
}

TEST(changing_a_built_in_makes_a_copy) {
    rs64_settings_reset();
    rs64_profile_select(RS64_PROFILE_REMASTER);
    check(rs64_profile_before_change() == RS64_PROFILE_COPIED, "it is copied");
    rs64_look_set(RS64_SET_LOOK_GLOW, RS64_GLOW_STRONG);
    rs64_profile_after_change();
    check(rs64_profile_current() == 2 && named(2, "Profile 1") && !rs64_profile_locked(), "the copy is in use");
    check(rs64_look_value(RS64_SET_LOOK_WATER) == RS64_WATER_REAL, "the rest came along");
    rs64_profile_select(RS64_PROFILE_REMASTER);
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_SOFT, "Remaster is as it was");
    rs64_profile_select(2);
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_STRONG, "the change was kept");
    check(rs64_profile_before_change() == RS64_PROFILE_KEPT, "an own profile is changed in place");
}

TEST(stepping_wraps_through_all) {
    rs64_settings_reset();
    rs64_profile_copy();
    check(rs64_profile_current() == 2, "the copy is in use");
    rs64_profile_step(1);
    check(rs64_profile_current() == 0, "past the last is the first");
    rs64_profile_step(-1);
    check(rs64_profile_current() == 2, "and back");
}

TEST(six_own_profiles_at_most) {
    int i;
    rs64_settings_reset();
    for (i = 0; i < RS64_PROFILES_OWN_MAX; i++) {
        check(rs64_profile_copy() == 1, "there is room");
    }
    check(rs64_profile_copy() == 0 && rs64_profile_count() == 8, "the seventh is refused");
    rs64_profile_select(0);
    check(rs64_profile_before_change() == RS64_PROFILE_FULL && rs64_profile_current() == 0, "so is a change to N64");
}

TEST(names) {
    rs64_settings_reset();
    check(rs64_profile_rename("Mine") == 0 && named(0, "N64"), "a built-in keeps its name");
    rs64_profile_copy();
    check(rs64_profile_rename("  Battery saver and more ") == 1 && named(2, "Battery saver"), "trimmed to 13");
    check(rs64_profile_rename("   ") == 0 && named(2, "Battery saver"), "an empty name is refused");
    check(rs64_profile_rename("a=b\n%") == 1 && named(2, "ab"), "only letters, digits and spaces");
    rs64_profile_copy();
    check(named(3, "Profile 1"), "the first free number");
    rs64_profile_copy();
    check(named(4, "Profile 2"), "then the next");
}

TEST(deleting) {
    rs64_settings_reset();
    check(rs64_profile_delete() == 0 && rs64_profile_count() == 2, "a built-in stays");
    rs64_profile_copy();
    change(RS64_SET_ANTI_ALIASING, RS64_AA_2X);
    rs64_profile_copy();
    rs64_profile_rename("Second");
    rs64_profile_select(2);
    check(rs64_profile_delete() == 1 && rs64_profile_count() == 3 && named(2, "Second"), "the rest move up");
    check(rs64_profile_current() == RS64_PROFILE_REMASTER, "Remaster is used next");
    check(rs64_settings_get(RS64_SET_ANTI_ALIASING) == RS64_AA_4X, "with its values");
}

TEST(saved_and_loaded) {
    rs64_settings_reset();
    rs64_profile_copy();
    change(RS64_SET_WIDESCREEN, RS64_WIDE_16_9);
    rs64_profile_rename("Battery saver");
    rs64_profile_select(RS64_PROFILE_REMASTER);
    rs64_profile_copy();
    change_look(RS64_SET_LOOK_SUN, RS64_SUN_CRAFT);
    check(rs64_settings_save(PATH) == 1, "saved");
    rs64_settings_reset();
    check(rs64_settings_load(PATH) == 1, "loaded");
    check(rs64_profile_count() == 4 && rs64_profile_current() == 3, "both are back, the last in use");
    check(rs64_look_value(RS64_SET_LOOK_SUN) == RS64_SUN_CRAFT && rs64_look_value(RS64_SET_LOOK_WATER) == RS64_WATER_REAL,
          "with its look");
    check(named(2, "Battery saver"), "the name keeps its capitals");
    rs64_profile_select(2);
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == RS64_WIDE_16_9 && rs64_settings_get(RS64_SET_ANTI_ALIASING) == 0,
          "and the other its own values");
}

TEST(a_built_in_in_use_is_remembered) {
    rs64_settings_reset();
    rs64_profile_select(RS64_PROFILE_REMASTER);
    rs64_settings_save(PATH);
    rs64_settings_load(PATH);
    check(rs64_profile_current() == RS64_PROFILE_REMASTER && rs64_profile_count() == 2, "Remaster, and no copy");
    check(rs64_settings_startup(RS64_SET_ANTI_ALIASING) == RS64_AA_4X, "its values count as the start values");
}

TEST(an_old_file_becomes_profile_1) {
    load("widescreen=fill\nframe_times=on\nlook=custom\nlook_glow=strong\n");
    check(rs64_profile_count() == 3 && rs64_profile_current() == 2 && named(2, "Profile 1"), "Profile 1");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == RS64_WIDE_FILL, "with its picture");
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_STRONG, "and its look");
    check(rs64_settings_get(RS64_SET_FRAME_TIMES) == 1, "and the shared rows");
}

TEST(an_old_remaster_file_keeps_smooth_water) {
    load("look=remaster\nlook_glow=strong\n");
    check(rs64_profile_current() == 2, "Profile 1");
    check(rs64_look_value(RS64_SET_LOOK_WATER) == RS64_WATER_SMOOTH, "smooth water");
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_SOFT, "the glow REMASTER showed");
    check(rs64_look_value(RS64_SET_LOOK_LAND) == RS64_LAND_DETAIL && rs64_look_value(RS64_SET_LOOK_SKY) == RS64_SKY_REAL,
          "and the rest");
}

TEST(a_hand_edit_of_the_values_in_use_counts) {
    load("widescreen=16:9\nprofile=1\nprofile_1_name=Mine\nprofile_1_widescreen=fill\n");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == RS64_WIDE_16_9, "the value in use wins");
    rs64_profile_select(0);
    rs64_profile_select(2);
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == RS64_WIDE_16_9, "and is the profile's");
}

TEST(damaged_files) {
    load("widescreen=fill\nprofile=4\nprofile_1_name=One\nprofile_1_widescreen=16:9\n");
    check(rs64_profile_count() == 4 && rs64_profile_current() == 3, "an unknown profile becomes a new one");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == RS64_WIDE_FILL, "with the values in use");
    load("profile=2\nprofile_1_widescreen=16:9\nprofile_2_name=Two\nprofile_2_widescreen=huge\nprofile_9_name=No\n"
         "profile_2_colour=red\nprofile_x\nprofile_2_name\n");
    check(rs64_profile_count() == 3 && named(2, "Two") && rs64_profile_current() == 2, "only named slots count");
    load("profile_1_name=A\nprofile_2_name=B\nprofile_3_name=C\nprofile_4_name=D\nprofile_5_name=E\nprofile_6_name=F\n"
         "profile_1_widescreen=16:9\nprofile=?\nwidescreen=fill\n");
    check(rs64_profile_count() == 8 && rs64_profile_current() == 2, "no room: the first own profile");
    check(rs64_settings_get(RS64_SET_WIDESCREEN) == RS64_WIDE_16_9, "with its own values");
    load("profile=1\nprofile_1_name=%%%\n");
    check(rs64_profile_count() == 3 && named(2, "Profile 1"), "a name with nothing usable gets a number");
}

TEST(the_look_toggle_is_not_saved_in_a_profile) {
    rs64_settings_reset();
    rs64_profile_select(RS64_PROFILE_REMASTER);
    rs64_look_toggle();
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_OFF, "N64 is shown");
    rs64_profile_copy();
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_SOFT, "the copy has the profile's look");
    rs64_look_toggle();
    rs64_look_restore();
    check(rs64_look_value(RS64_SET_LOOK_GLOW) == RS64_GLOW_SOFT, "restore ends the comparison");
    unlink(PATH);
}
