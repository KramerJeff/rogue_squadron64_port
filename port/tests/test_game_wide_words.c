#include "main/display_list_builder.c"

#include <stdio.h>
#include <string.h>

#include "levels.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

#define CHUNKS 32

struct FaceBuckets gMaterialBuckets;
struct FaceBucketNode *gDepthBucketHeads[0x400];
u8 gDepthBucketStamps[0x400];
struct SceneViewSlot gSceneViewSlots[2];
u16 gFieldScissorCmdCount;
Gfx *gFieldScissorCmds[0x20];
u16 gColorImageCmdCount;
Gfx *gColorImageCmds[0x20];
u8 gMenuOverlayActive;
u16 gMenuOverlayScreen;
u8 gCinematicActive;
enum Level gCurrentLevel;

RS64_ZERO_STUB(guPerspective);
RS64_ZERO_STUB(guScale);
RS64_ZERO_STUB(guMtxCatL);

static struct DisplayListBuffer chunks[CHUNKS];

static u32 mark_count(u32 mark) {
    u32 n = 0;
    int i;
    int j;

    for (i = 0; i < CHUNKS; i++) {
        for (j = 0; j < 0x20; j++) {
            n += chunks[i].displayList[j].words.w0 == mark;
        }
    }
    return n;
}

static int wide_words_in_a_frame(float aspect) {
    static struct DisplayListBuffer *head;
    static struct DisplayListBuffer *tail;
    static Gfx matrices[64];
    static u16 blank[1] = { 0xFFFF };
    static struct GlyphPos at[1];
    static struct SubtitleNode text;
    static struct CameraSetup menu;
    struct CameraSetup *mission = (struct CameraSetup *)&gSceneViewSlots[0].cam;
    int words = 0;
    int i;
    int j;

    memset(chunks, 0, sizeof(chunks));
    for (i = 0; i < CHUNKS - 1; i++) {
        chunks[i].next = &chunks[i + 1];
        chunks[i + 1].prev = &chunks[i];
    }
    gDLChunkFreeList = chunks;
    head = tail = NULL;
    gCurDLChunkHead = &head;
    gCurDLChunkTail = &tail;
    gMtxBufferHead = matrices;
    gOrderedDrawCount = gRenderPassCount = gTextDLCount = 0;
    gFieldScissorCmdCount = gColorImageCmdCount = 0;
    gBucketClearsPerFrame = 0;
    gScreenWidth = 320;
    gScreenHeight = gDisplayFullHeight = 240;

    memset(&text, 0, sizeof(text));
    text.cols = text.rows = 1;
    text.glyphs = blank;
    text.pos = at;
    text.flags = 0x10;
    text.scaleX = text.scaleY = 1.0f;
    menu.width = 320;
    menu.height = 240;
    menu.centerX = 160;
    menu.centerY = 120;
    menu.nearPlane = 1.0f;
    menu.farPlane = 100.0f;
    *mission = menu;
    mission->late = &text;
    gSceneViewSlots[0].active = 1;

    rs64_widescreen_set_current(aspect);
    rs64_widescreen_shift_clear();
    rs64_widescreen_shift_set(&text, rs64_widescreen_hud_shift(300, 320));
    rs64_widescreen_stretch_set(&text, 1);
    setupCameraMatrices(mission);
    setupCameraMatrices(&menu);
    for (i = 0; i < CHUNKS; i++) {
        for (j = 0; j < 0x20; j++) {
            words += (chunks[i].displayList[j].words.w0 >> 8) == (RS64_WIDE_MARK_AREA >> 8);
        }
    }
    return words;
}

static void far_sky(int mission, int other, const char *when) {
    int first = -1;
    int second = -1;
    int i;
    int j;

    wide_words_in_a_frame(4.0f / 3.0f);
    checkf(mark_count(RS64_FAR_SKY_MARK) == 2, "far sky, %s: %u words, want one a camera", when,
           (unsigned)mark_count(RS64_FAR_SKY_MARK));
    for (i = 0; i < CHUNKS; i++) {
        for (j = 0; j < 0x20; j++) {
            if (chunks[i].displayList[j].words.w0 == RS64_FAR_SKY_MARK) {
                second = first < 0 ? second : (int)chunks[i].displayList[j].words.w1;
                first = first < 0 ? (int)chunks[i].displayList[j].words.w1 : first;
            }
        }
    }
    checkf(first == mission && second == other, "far sky, %s: %d for the mission camera and %d for the other", when,
           first, second);
}

TEST(flight_and_cutscenes_mark_the_far_sky) {
    far_sky(1, 0, "in flight");
    gCinematicActive = 1;
    far_sky(1, 1, "in a level cutscene");
    gMenuOverlayActive = 1;
    far_sky(1, 0, "in a menu");
    gCinematicActive = gMenuOverlayActive = 0;
}

TEST(no_widescreen_words_at_off) {
    int off = wide_words_in_a_frame(4.0f / 3.0f);
    int fill = wide_words_in_a_frame(20.0f / 9.0f);

    checkf(off == 0, "no_widescreen_words_at_off: %d words at OFF", off);
    checkf(fill >= 6, "no_widescreen_words_at_off: only %d words at FILL, so the search misses them", fill);
    checkf(mark_count(RS64_WIDE_MARK_AREA) == 2 && mark_count(RS64_WIDE_MARK_SHIFT) == 2 && mark_count(RS64_WIDE_MARK_STRETCH) == 2,
           "no_widescreen_words_at_off: at FILL %u area, %u shift and %u stretch words, want 2 of each",
           (unsigned)mark_count(RS64_WIDE_MARK_AREA), (unsigned)mark_count(RS64_WIDE_MARK_SHIFT),
           (unsigned)mark_count(RS64_WIDE_MARK_STRETCH));
}
