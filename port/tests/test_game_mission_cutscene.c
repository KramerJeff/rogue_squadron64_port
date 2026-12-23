#include "mission_overlay/mission_flow.c"

#include "main/scene_slot_types.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

struct SceneViewSlot gSceneViewSlots[1];
f32 sinf(f32);
f32 cosf(f32);
f32 fabsf(f32);

static int bars;
static int bar_top;
static int bar_bottom;
static f32 terrain_scale;

s32 setScreenColorOverlay(s32 mode UNUSED, s32 x0 UNUSED, s32 y0, s32 x1 UNUSED, u16 y1, u8 r UNUSED, u8 g UNUSED, u8 b UNUSED) {
    bars = 1;
    bar_top = y0;
    bar_bottom = y1;
    return 1;
}

s32 disableScreenColorOverlay(void) {
    bars = 0;
    return 1;
}

void setTerrainViewDistanceScale(f32 scale) {
    terrain_scale = scale;
}

u16 getScreenHeight(void) {
    return 224;
}

u16 getScreenWidth(void) {
    return 320;
}

static int text_y;

void setSubtitleOverlayScreenPos(s16 x UNUSED, s16 y) {
    text_y = y;
}

static float text_line(const struct SceneViewCamera *cam) {
    return 112.0f + cam->height / 2.0f + text_y;
}

static void n64_cutscene(struct SceneViewCamera *cam) {
    cam->width = 320;
    cam->height = 170;
    cam->fov = RS64_CUTSCENE_FOV;
    bars = 1;
    text_y = -4;
}

static float half_height(const struct SceneViewCamera *cam) {
    float half = cam->fov * 0.008726646f;

    return sinf(half) / cosf(half) / cam->height;
}

TEST(a_mission_cutscene_has_no_bars_when_wide) {
    struct SceneViewCamera *cam = &gSceneViewSlots[0].cam;
    float n64_scale;
    float n64_line;

    rs64_widescreen_set_current(4.0f / 3.0f);
    n64_cutscene(cam);
    n64_scale = half_height(cam);
    n64_line = text_line(cam);
    rs64FrameCutscene();
    check(cam->height == 170 && cam->fov == RS64_CUTSCENE_FOV && bars == 1, "off: the N64 bars stay");
    rs64_widescreen_set_current(16.0f / 9.0f);
    rs64FrameCutscene();
    check(cam->height == 224, "wide: the picture has its full height");
    check(bars == 0, "wide: no bars");
    checkf(text_line(cam) == n64_line, "wide: the subtitles are on line %.0f, the N64's on %.0f", text_line(cam), n64_line);
    check(terrain_scale == 1.0f, "wide: the terrain reaches as far as in flight");
    checkf(fabsf(half_height(cam) / n64_scale - 1.0f) < 0.0001f, "wide: one pixel covers %f of the N64's",
           half_height(cam) / n64_scale);
    rs64FrameCutscene();
    check(cam->height == 224 && cam->fov == RS64_CUTSCENE_FULL_FOV && bars == 0, "wide: the next frame is the same");
    rs64_widescreen_set_current(4.0f / 3.0f);
    rs64FrameCutscene();
    check(cam->height == 170 && cam->fov == RS64_CUTSCENE_FOV, "switched off: the N64 picture comes back");
    checkf(text_line(cam) == n64_line, "switched off: the subtitles are on line %.0f", text_line(cam));
    check(bars == 1 && bar_top == 27 && bar_bottom == 224 - 28, "switched off: so do the bars");
    check(terrain_scale > 1.317f && terrain_scale < 1.318f, "switched off: so does the terrain reach");
    cam->height = 224;
    cam->fov = 65.0f;
    rs64_widescreen_set_current(16.0f / 9.0f);
    rs64FrameCutscene();
    check(cam->height == 224 && cam->fov == 65.0f, "flight is left alone");
    rs64_widescreen_set_current(4.0f / 3.0f);
}
