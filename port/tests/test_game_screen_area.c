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
u8 gCinematicActive;
enum Level gCurrentLevel;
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

TEST(each_screen_has_its_flags) {
    menu(0, 2, "hangar");
    menu(1, 2, "briefing");
    menu(2, 2, "title and main menu");
    menu(3, 2, "results");
    menu(4, 0, "difficulty chooser");
    menu(5, 0, "controller chooser");
    menu(6, 10, "crawl");
    menu(7, 0, "cutscene chooser");
    menu(8, 10, "credits");
    menu(9, 0, "legal screen");
    menu(10, 10, "concert hall");
    menu(11, 0, "leaving the menus");
    menu(12, 0, "leaving the menus for the title");
    menu(200, 0, "an unknown screen");
    cutscene(0, 2, "level 0 cutscene");
    cutscene(15, 2, "level 15 cutscene");
    cutscene(0x13, 3, "boot logos");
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
    check(rs64_screen_area(1) == 1, "a cutscene in a mission keeps its bars: wide only");
    flight_screen(512, 448, 16, 1, 340);
    check(rs64_screen_area(1) == 1, "a high resolution cutscene in a mission: wide only");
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
    checkf(about(columns(), 426.667f), "cutscene in a mission: %f columns, want 426.667", columns());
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
    check(draw_camera(&other, &value) == 1 && value == 2, "16:9: the hangar zooms");
    in_flight();
    gCinematicActive = 1;
    gCurrentLevel = 0x13;
    check(draw_camera(&other, &value) == 1 && value == 3, "16:9: the boot logo zooms and is wide");
}
