#include <math.h>
#include <string.h>

#include <PR/ultratypes.h>

#include "rs64_native.h"
#include "../src/sun.h"

#include "rs64_test.h"

static float level_camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {-10, 2, -30}};
static const float down[3] = {0, 3, 4};
static u32 words[RS64_SUN_WORDS];

static float word(int i) {
    float f;
    memcpy(&f, &words[i], sizeof(f));
    return f;
}

static int look(int mode, int scene, const float *light) {
    rs64_sun_set(mode);
    rs64_sun_latch();
    return rs64_sun_words(scene, level_camera, light, words);
}

static int near(float a, float b) {
    return fabsf(a - b) < 0.0001f;
}

TEST(off_sends_nothing_and_keeps_the_flat_shadows) {
    static const float at[3] = {10, 0, 40};
    check(look(RS64_SUN_OFF, 1, down) == 0, "no words");
    check(!rs64_sun_hides_flat(1, at) && !rs64_sun_hides_flat(0, at), "every flat shadow stays");
}

TEST(the_words_hold_the_camera_and_the_way_to_the_sun) {
    check(look(RS64_SUN_ALL, 1, down) == RS64_SUN_WORDS, "a scene sends every word");
    check(word(0) == 1 && word(4) == 1 && word(8) == 1 && word(9) == -10 && word(10) == 2 && word(11) == -30, "the camera");
    check(near(word(12), 0) && near(word(13), -0.6f) && near(word(14), -0.8f), "the way to the sun, one long");
    check(words[15] == 1, "the last word says on");
}

TEST(the_camera_is_turned_to_rows) {
    static float turned[4][3] = {{0, 5, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, 0}};
    rs64_sun_set(RS64_SUN_ALL);
    rs64_sun_latch();
    rs64_sun_words(1, turned, down, words);
    check(word(1) == -1 && word(3) == 5, "rows and columns swap");
}

TEST(a_picture_without_a_sun_says_off) {
    static const float up[3] = {0, -1, 0};
    static const float level[3] = {1, 0.01f, 0};
    static const float none[3] = {0, 0, 0};
    static const float at[3] = {10, 0, 40};
    check(look(RS64_SUN_ALL, 0, down) == 1 && words[0] == 0, "a menu says off");
    check(look(RS64_SUN_ALL, 1, NULL) == 1, "no light");
    check(look(RS64_SUN_ALL, 1, none) == 1, "a light without a direction");
    check(look(RS64_SUN_ALL, 1, up) == 1, "a light from below");
    check(look(RS64_SUN_ALL, 1, level) == 1, "a light along the ground");
    check(!rs64_sun_hides_flat(1, at), "the flat shadow stays");
}

static void sky(int on) {
    rs64_sky_set(on);
    rs64_sun_latch();
}

TEST(a_sky_needs_the_camera_but_no_shadows) {
    static const float at[3] = {10, 0, 40};
    static int player;
    sky(1);
    check(look(RS64_SUN_OFF, 1, down) == RS64_SUN_WORDS, "the sky alone sends every word");
    check(!rs64_sun_hides_flat(1, at), "the flat shadows stay");
    rs64_sun_submit(&player, 1, "xwing");
    rs64_sun_object(&player);
    rs64_sun_drawn(0, 1, 0, 0);
    check(!rs64_sun_casts(0, 0), "nothing casts");
    sky(0);
    check(look(RS64_SUN_OFF, 1, down) == 0, "without it there are no words");
}

TEST(a_sky_without_a_usable_light_still_gets_the_camera) {
    static const float level[3] = {3, 0.01f, 4};
    static const float at[3] = {10, 0, 40};
    sky(1);
    check(look(RS64_SUN_ALL, 1, level) == RS64_SUN_WORDS, "a light along the ground");
    check(words[15] == 2, "the last word says camera only");
    check(word(9) == -10 && word(12) < 0 && word(13) < -0.3f && word(14) < 0, "the light is lifted towards its own side");
    check(!rs64_sun_hides_flat(1, at), "the flat shadow stays");
    check(look(RS64_SUN_ALL, 1, NULL) == RS64_SUN_WORDS && word(13) < -0.3f, "no light at all");
    check(look(RS64_SUN_ALL, 0, down) == 1, "a menu still says off");
    sky(0);
}

TEST(the_sky_clock_runs_with_the_game) {
    u32 first;
    u32 later;
    float a;
    float b;
    sky(0);
    check(!rs64_sky_word(&first), "off sends no time");
    rs64_sky_set(1);
    check(!rs64_sky_word(&first), "a change waits for the next frame");
    rs64_sun_latch();
    check(rs64_sky_word(&first), "on sends the time");
    rs64_sky_tick(0.5f);
    rs64_sky_word(&later);
    memcpy(&a, &first, sizeof(a));
    memcpy(&b, &later, sizeof(b));
    check(near(b - a, 0.5f), "half a second later");
    sky(0);
}

TEST(flat_shadows_go_only_where_the_sun_draws_one) {
    static const float close[3] = {10, 0, 40};
    static const float far[3] = {10, 0, 75};
    static const float behind[3] = {10, 0, 10};
    look(RS64_SUN_ALL, 1, down);
    check(rs64_sun_hides_flat(0, close) && rs64_sun_hides_flat(1, close), "ALL hides both close by");
    check(!rs64_sun_hides_flat(0, far), "one past the shadow map stays");
    check(!rs64_sun_hides_flat(0, behind), "one behind the map stays");
    look(RS64_SUN_CRAFT, 1, down);
    check(rs64_sun_hides_flat(1, close), "CRAFT hides the player's");
    check(!rs64_sun_hides_flat(0, close), "CRAFT keeps the others'");
    look(RS64_SUN_ALL, 0, down);
    check(rs64_sun_hides_flat(0, close), "the HUD's camera does not bring them back");
    look(RS64_SUN_ALL, 1, down);
    {
        static float hud[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
        rs64_sun_words(1, hud, down, words);
    }
    check(rs64_sun_hides_flat(1, close), "a later camera in the same frame does not move the map");
}

static int casts(const void *node) {
    rs64_sun_object(node);
    rs64_sun_drawn(3, 5, 7, 8);
    check(rs64_sun_casts(0, 3) == rs64_sun_casts(0, 4) && rs64_sun_casts(0, 3) == rs64_sun_casts(1, 7),
          "every mesh of one object is the same");
    return rs64_sun_casts(0, 3);
}

TEST(craft_casts_the_players_craft_only) {
    static int player, other;
    look(RS64_SUN_CRAFT, 1, down);
    rs64_sun_submit(&player, 1, "xwing");
    rs64_sun_submit(&other, 0, "tie");
    check(casts(&player), "the player's craft");
    check(!casts(&other), "another craft");
    look(RS64_SUN_ALL, 1, down);
    check(casts(&player) && casts(&other), "ALL casts both");
    look(RS64_SUN_CRAFT, 1, down);
    rs64_sun_submit(&player, 0, "tie");
    check(!casts(&player), "memory used again for another object is not the player's");
}

TEST(painted_shadows_and_lights_do_not_cast) {
    static const char *const never[] = {"v_rtr_hi", "red_laser", "green_laser", "wake", "shock_big", "shock_sph", "engybeam", "wtrspray"};
    static int object;
    unsigned i;
    look(RS64_SUN_ALL, 1, down);
    for (i = 0; i < sizeof(never) / sizeof(never[0]); i++) {
        rs64_sun_submit(&object, 0, never[i]);
        checkf(casts(&object) != RS64_CASTS, "%s casts", never[i]);
    }
    {
        static int bolts[200];
        for (i = 0; i < 200; i++) {
            rs64_sun_submit(&bolts[i], 0, "red_laser");
        }
        check(casts(&bolts[0]) != RS64_CASTS && casts(&bolts[199]) != RS64_CASTS, "a sky full of bolts casts nothing");
    }
    rs64_sun_submit(&object, 0, "atat");
    check(casts(&object), "the memory used again for a walker casts");
    rs64_sun_submit(&object, 0, NULL);
    check(casts(&object), "an object without a name casts");
}

TEST(a_bolt_gives_light_and_takes_none) {
    static int bolt, wake;
    look(RS64_SUN_ALL, 1, down);
    rs64_sun_submit(&bolt, 0, "red_laser");
    rs64_sun_submit(&wake, 0, "wake");
    check(casts(&bolt) == RS64_SHINES && casts(&wake) == RS64_NO_CAST, "a bolt is marked, a wake is not");
    look(RS64_SUN_OFF, 1, down);
    check(casts(&bolt) == RS64_NO_CAST, "nothing is marked with every effect off");
    rs64_sun_camera_set(1);
    look(RS64_SUN_OFF, 1, down);
    check(casts(&bolt) == RS64_SHINES, "lamps alone need the mark too");
    rs64_sun_camera_set(0);
    look(RS64_SUN_OFF, 1, down);
}

TEST(the_list_ends_are_safe) {
    look(RS64_SUN_ALL, 1, down);
    rs64_sun_object(words);
    rs64_sun_drawn(0x1FF, 0x300, -1, 0x300);
    check(rs64_sun_casts(0, 0x1FF) == 1 && rs64_sun_casts(0, 0x200) == 0 && rs64_sun_casts(1, -1) == 0, "past the end is no caster");
}

TEST(the_terrain_gets_the_camera_without_shadows) {
    static const float up[3] = {0, -1, 0};
    static const float low[3] = {3, 0, 4};
    static const float at[3] = {10, 0, 40};

    rs64_sun_camera_set(1);
    check(look(RS64_SUN_OFF, 1, down) == RS64_SUN_WORDS && words[15] == RS64_SUN_FULL, "SUN SHADOWS off, a level with a sun");
    check(near(word(13), -0.6f), "the way to its sun");
    check(!rs64_sun_hides_flat(1, at), "the flat shadow stays");
    check(look(RS64_SUN_ALL, 1, low) == RS64_SUN_WORDS && words[15] == RS64_SUN_CAMERA_ONLY, "a light too low for shadows");
    check(near(word(12), -0.564f) && near(word(13), -0.342f) && near(word(14), -0.752f), "is lifted");
    check(!rs64_sun_hides_flat(1, at), "and the flat shadow stays");
    check(look(RS64_SUN_OFF, 1, up) == RS64_SUN_WORDS && word(13) < -0.6f, "a light from below turns into one from above");
    check(look(RS64_SUN_OFF, 1, NULL) == RS64_SUN_WORDS, "so does none");
    check(look(RS64_SUN_OFF, 0, down) == 1 && words[0] == 0, "a menu says off");
    rs64_sun_camera_set(0);
    check(look(RS64_SUN_OFF, 1, down) == 0, "nothing once it is off");
}
