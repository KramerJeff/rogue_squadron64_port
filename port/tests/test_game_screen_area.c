#include "main/display_list_builder.c"

#include <stdio.h>
#include <string.h>

#include "levels.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

RS64_ZERO_STUB(guScale);
RS64_ZERO_STUB(guMtxCatL);

u8 gMenuOverlayActive;
u16 gMenuOverlayScreen;
s32 gCutsceneFrame;
u8 gCinematicActive;
enum Level gCurrentLevel;
struct hmp_context gLevelTerrain;
struct SceneViewSlot gSceneViewSlots[1];

static struct DisplayListBuffer chunks[8];
static Mtx matrices[4];
Gfx *gColorImageCmds[8];
u16 gColorImageCmdCount;

void guPerspective(Mtx *m, u16 *norm, f32 fov, f32 aspect, f32 near, f32 far, f32 scale) {
    memset(m, 0, sizeof(*m));
    *norm = 0xFFFF;
}

static void in_flight(void) {
    gMenuOverlayActive = 0;
    gCinematicActive = 0;
    gCurrentLevel = 0;
}

static void menu(int screen, u32 want, const char *name) {
    u32 got;

    in_flight();
    gMenuOverlayActive = 1;
    gMenuOverlayScreen = (u16)screen;
    got = rs64_screen_area(0);
    checkf(got == want, "%s: area %u, want %u", name, (unsigned)got, (unsigned)want);
}

static void cutscene(int level, u32 want, const char *name) {
    u32 got;

    in_flight();
    gCinematicActive = 1;
    gCurrentLevel = level;
    got = rs64_screen_area(0);
    checkf(got == want, "%s: area %u, want %u", name, (unsigned)got, (unsigned)want);
}

int rs64_new_models_lit(void) {
    return 0;
}

int rs64_people_lit(void) {
    return 0;
}

TEST(each_screen_has_its_flags) {
    menu(0, 3, "hangar");
    menu(1, 3, "briefing");
    menu(2, 2, "title and main menu");
    menu(3, 2, "results");
    menu(4, 0, "difficulty chooser");
    menu(5, 0, "controller chooser");
    menu(6, 11, "crawl");
    menu(7, 0, "cutscene chooser");
    menu(8, 10, "credits");
    menu(9, 0, "legal screen");
    menu(10, 10, "concert hall");
    menu(11, 0, "leaving the menus");
    menu(12, 0, "leaving the menus for the title");
    menu(200, 0, "an unknown screen");
    cutscene(0, 3, "level 0 cutscene");
    cutscene(15, 3, "level 15 cutscene");
    cutscene(3, 3, "the ending");
    cutscene(0x13, 3, "boot logos");
}

TEST(the_boot_logos_are_told_apart) {
    in_flight();
    check(!rs64_boot_logos_showing(), "not in flight");
    cutscene(0x13, 3, "boot logos");
    check(rs64_boot_logos_showing(), "in the boot logos");
    gCinematicActive = 0;
    check(!rs64_boot_logos_showing(), "not once their cutscene is over");
    cutscene(1, 3, "level 1 cutscene");
    check(!rs64_boot_logos_showing(), "not in another cutscene");
}

static void flight_screen(int width, int height, int borders, int interlaced, int camera_height) {
    in_flight();
    gScreenWidth = width;
    gScreenHeight = height;
    gDisplayFullHeight = height + borders;
    gVideoFlags[3] = interlaced;
    gSceneViewSlots[0].cam.height = camera_height;
}

static float columns(void) {
    return 320.0f * rs64_widescreen_wide_scale();
}

static int about(float got, float want) {
    return got > want - 0.01f && got < want + 0.01f;
}

TEST(the_mission_camera_is_wide_and_zooms) {
    flight_screen(320, 224, 16, 0, 224);
    check(rs64_screen_area(1) == 3, "mission camera: wide and zoomed");
    check(rs64_screen_area(0) == 0, "another camera in flight: nothing");
    check(rs64_screen_area(0x100) == 3, "any true value is the mission camera");
    flight_screen(512, 448, 16, 1, 448);
    check(rs64_screen_area(1) == 3, "high resolution mission camera: wide and zoomed");
    flight_screen(320, 224, 16, 0, 170);
    check(rs64_screen_area(1) == 3, "a cutscene in a mission zooms as flight does");
    flight_screen(512, 448, 16, 1, 340);
    check(rs64_screen_area(1) == 3, "a high resolution cutscene in a mission zooms too");
}

TEST(the_visible_width_follows_the_flight_zoom) {
    rs64_widescreen_set_current(16.0f / 9.0f);
    flight_screen(320, 224, 16, 0, 224);
    rs64_screen_area(1);
    checkf(about(columns(), 392.889f), "low resolution: %f columns, want 392.889", columns());
    rs64_screen_area(0);
    checkf(about(columns(), 392.889f), "another camera in flight: %f columns, want 392.889", columns());
    flight_screen(512, 448, 16, 1, 448);
    rs64_screen_area(1);
    checkf(about(columns(), 407.111f), "high resolution: %f columns, want 407.111", columns());
    flight_screen(512, 448, 16, 1, 340);
    rs64_screen_area(1);
    checkf(about(columns(), 407.111f), "cutscene in a mission: %f columns, want flight's 407.111", columns());
    flight_screen(512, 448, 16, 1, 448);
    rs64_screen_area(1);
    gMenuOverlayActive = 1;
    rs64_screen_area(0);
    checkf(about(columns(), 426.667f), "a menu after flight: %f columns, want 426.667", columns());
    flight_screen(512, 448, 16, 1, 448);
    rs64_screen_area(1);
    gCinematicActive = 1;
    rs64_screen_area(0);
    checkf(about(columns(), 426.667f), "a cutscene after flight: %f columns, want 426.667", columns());
    in_flight();
    rs64_widescreen_set_current(4.0f / 3.0f);
}

static int draw_camera(struct CameraSetup *cam, u32 *value) {
    struct DisplayListBuffer *head = NULL;
    struct DisplayListBuffer *tail = NULL;
    const Gfx *g;
    int marks = 0;
    int i;

    memset(chunks, 0, sizeof(chunks));
    for (i = 0; i < 7; i++) {
        chunks[i].next = &chunks[i + 1];
    }
    gDLChunkFreeList = chunks;
    gCurDLChunkHead = &head;
    gCurDLChunkTail = &tail;
    gMtxBufferHead = (Gfx *)matrices;
    gOrderedDrawCount = 0;
    gRenderPassCount = 0;
    gScreenWidth = 320;
    gScreenHeight = 224;
    gDisplayFullHeight = 240;
    gViewAspectScale = 4.0f / 3.0f;
    gFramebufferBpp = 16;
    gFrameRenderState.clearEnabled = 0;
    gFrameRenderState.fogNear = 100.0f;
    gFrameRenderState.fogFar = 200.0f;
    gScreenOverlayFillPending = 0;
    gColorImageCmdCount = 0;
    setupCameraMatrices(cam);
    for (i = 0; i < 8; i++) {
        for (g = chunks[i].displayList; g < chunks[i].displayList + 0x20; g++) {
            if (g->words.w0 == RS64_WIDE_MARK_AREA) {
                marks++;
                *value = g->words.w1;
            }
        }
    }
    return marks;
}

static void camera(struct CameraSetup *cam) {
    memset(cam, 0, offsetof(struct CameraSetup, mtx));
    cam->width = 320;
    cam->height = 224;
    cam->centerX = 160;
    cam->centerY = 112;
    cam->fov = 65.0f;
    cam->nearPlane = 0.5f;
    cam->farPlane = 90.0f;
}

TEST(the_word_is_written_only_when_wide) {
    struct CameraSetup *mission = (struct CameraSetup *)&gSceneViewSlots[0].cam;
    struct CameraSetup other;
    u32 value = 99;

    camera(mission);
    camera(&other);
    in_flight();
    gMenuOverlayActive = 1;
    gMenuOverlayScreen = 0;
    rs64_widescreen_set_current(4.0f / 3.0f);
    check(draw_camera(&other, &value) == 0, "off: no area word in the hangar");
    in_flight();
    gSceneViewSlots[0].active = 1;
    check(draw_camera(mission, &value) == 0, "off: no area word for the mission camera");
    rs64_widescreen_set_current(16.0f / 9.0f);
    check(draw_camera(mission, &value) == 1 && value == 3, "16:9: the mission camera is wide and zooms");
    check(draw_camera(&other, &value) == 1 && value == 0, "16:9: another camera is not");
    gMenuOverlayActive = 1;
    check(draw_camera(&other, &value) == 1 && value == 3, "16:9: the hangar zooms and is wide");
    in_flight();
    gCinematicActive = 1;
    gCurrentLevel = 0x13;
    check(draw_camera(&other, &value) == 1 && value == 3, "16:9: the boot logo zooms and is wide");
}

static void scale(int mission, float picture, float want, const char *name) {
    float got = rs64_camera_wide_scale(mission, picture);

    checkf(got > want - 0.0001f && got < want + 0.0001f, "%s: scale %f, want %f", name, got, want);
}

TEST(a_camera_widens_to_the_display) {
    float cutscene_aspect = 640.0f / 170.0f / 2.0f;
    float fill = 20.0f / 9.0f;

    in_flight();
    gCinematicActive = 1;
    rs64_widescreen_set_current(4.0f / 3.0f);
    check(rs64_camera_wide_scale(0, cutscene_aspect) == 1.0f, "off: a cutscene keeps the N64 cone");
    check(rs64_camera_wide_scale(1, 4.0f / 3.0f) == 1.0f, "off: the mission camera keeps the N64 cone");
    rs64_widescreen_set_current(16.0f / 9.0f);
    check(rs64_camera_wide_scale(0, cutscene_aspect) == 1.0f, "16:9: the zoom already fills a cutscene");
    scale(1, 1.0f, 4.0f / 3.0f, "16:9: the mission camera follows the display alone");
    rs64_widescreen_set_current(fill);
    scale(0, cutscene_aspect, fill / cutscene_aspect, "fill: a cutscene reaches the sides");
    scale(1, cutscene_aspect, fill * 0.75f, "fill: the mission camera follows the display alone");
    check(rs64_camera_wide_scale(0, 0.0f) == 1.0f, "a camera with no shape keeps the N64 cone");
    in_flight();
    check(rs64_camera_wide_scale(0, cutscene_aspect) == 1.0f, "fill: another camera in flight keeps the N64 cone");
    gMenuOverlayActive = 1;
    gMenuOverlayScreen = 2;
    check(rs64_camera_wide_scale(0, 1.43f) == 1.0f, "fill: the title keeps the N64 cone");
    gMenuOverlayScreen = 0;
    scale(0, cutscene_aspect, fill / cutscene_aspect, "fill: the hangar reaches the sides");
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(the_first_logo_shot_has_no_ground) {
    in_flight();
    gCinematicActive = 1;
    gCurrentLevel = LEVEL_LOGO;
    rs64_widescreen_set_current(20.0f / 9.0f);
    rs64_cutscene_cells(400);
    gCutsceneFrame = 60;
    check(rs64_terrain_wide_scale(0, 4.0f / 3.0f) < 0.2f, "fill: no ground beside the Nintendo logo");
    rs64_widescreen_set_current(4.0f / 3.0f);
    check(rs64_terrain_wide_scale(0, 4.0f / 3.0f) == 1.0f, "off: the N64's ground");
    rs64_widescreen_set_current(20.0f / 9.0f);
    gCutsceneFrame = 110;
    check(rs64_terrain_wide_scale(0, 4.0f / 3.0f) > 1.6f, "fill: the flight after it is wide");
    gCutsceneFrame = 60;
    gCurrentLevel = 1;
    rs64_cutscene_cells(400);
    check(rs64_terrain_wide_scale(0, 640.0f / 340.0f) > 1.1f, "fill: other cutscenes are wide from the start");
    rs64_widescreen_set_current(4.0f / 3.0f);
    in_flight();
}

#define WIPE_DEPTH 2.41421f
#define WIPE_ASPECT (10.0f / 7.0f)

static int pack_open;
static int wide_art_only;

int rs64_hd_pack_is_open(void) {
    return pack_open;
}

int rs64_hd_pack_wide_art_only(void) {
    return wide_art_only;
}

static void game_wipe_matrix(float m[4][3]) {
    memset(m, 0, 12 * sizeof(float));
    m[0][0] = 0.35664f;
    m[1][1] = 0.14275f;
    m[2][2] = 1.0f;
    m[3][0] = -0.00168f;
    m[3][1] = -0.00081f;
    m[3][2] = WIPE_DEPTH;
}

static void check_wipe_on_tiles(const char *name) {
    float m[4][3];
    int i;

    game_wipe_matrix(m);
    rs64_fit_screen_wipe(m);
    checkf(m[3][2] == WIPE_DEPTH && m[2][2] == 1.0f, "%s: the wipe keeps its depth", name);
    for (i = 0; i <= 8; i++) {
        float x = 256.0f + (m[0][0] * (i - 4) + m[3][0]) * 256.0f / WIPE_ASPECT;
        checkf(x > i * 64 - 0.01f && x < i * 64 + 0.01f, "%s: column %d starts at %.3f, not %d", name, i, x, i * 64);
    }
    for (i = 0; i <= 14; i++) {
        float y = 224.0f + (m[1][1] * (i - 7) + m[3][1]) * 224.0f;
        checkf(y > i * 32 - 0.01f && y < i * 32 + 0.01f, "%s: row %d starts at %.3f, not %d", name, i, y, i * 32);
    }
}

TEST(the_wipe_lies_on_the_backdrop_tiles) {
    float before[4][3];
    float after[4][3];

    game_wipe_matrix(before);
    game_wipe_matrix(after);
    pack_open = 0;
    rs64_widescreen_set_current(4.0f / 3.0f);
    rs64_fit_screen_wipe(after);
    check(memcmp(before, after, sizeof(before)) == 0, "off without a pack: the wipe's matrix does not change");
    pack_open = 1;
    check_wipe_on_tiles("off with a pack");
    wide_art_only = 1;
    game_wipe_matrix(after);
    rs64_fit_screen_wipe(after);
    check(memcmp(before, after, sizeof(before)) == 0, "off with HD textures off: the wipe's matrix does not change");
    wide_art_only = 0;
    pack_open = 0;
    rs64_widescreen_set_current(16.0f / 9.0f);
    check_wipe_on_tiles("16:9");
    rs64_widescreen_set_current(2400.0f / 1080.0f);
    check_wipe_on_tiles("fill");
    rs64_widescreen_set_current(4.0f / 3.0f);
}

TEST(the_wipe_covers_the_side_art_that_shows) {
    pack_open = 1;
    wide_art_only = 0;
    rs64_widescreen_set_current(4.0f / 3.0f);
    check(rs64_wipe_side_columns(8) == 0, "4:3 has no sides");
    rs64_widescreen_set_current(16.0f / 9.0f);
    check(rs64_wipe_side_columns(8) == 2, "16:9 shows up to two columns on each side");
    rs64_widescreen_set_current(2400.0f / 1080.0f);
    check(rs64_wipe_side_columns(8) == 3, "20:9 shows three");
    rs64_widescreen_set_current(32.0f / 9.0f);
    check(rs64_wipe_side_columns(8) == 4, "never more than four");
    rs64_widescreen_set_original_art(1);
    check(rs64_wipe_side_columns(8) == 0, "original art has none");
    rs64_widescreen_set_original_art(0);
    pack_open = 0;
    check(rs64_wipe_side_columns(8) == 0, "nor does the game without a pack");
    rs64_widescreen_set_current(4.0f / 3.0f);
}
