#include "main/display_list_builder.c"

#include <stdio.h>
#include <string.h>

#include "levels.h"
#include "../src/new_buildings.h"
#include "../src/new_people.h"
#include "../src/new_ships.h"
#include "../src/lamps.h"
#include "../src/sun.h"
#include "../src/water.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

#define CHUNKS 256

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
struct hmp_context gLevelTerrain;
Vec3f gWorldLightColor;

u16 gGroundTroopAnimSlots[8];

f32 getPoolEntryPhase(u16 idx) {
    (void)idx;
    return 0.5f;
}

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

static Gfx *scene_end_word(void) {
    int i;
    int j;

    for (i = 0; i < CHUNKS; i++) {
        for (j = 0; j < 0x20; j++) {
            if (chunks[i].displayList[j].words.w0 == RS64_SCENE_END_MARK) {
                return &chunks[i].displayList[j];
            }
        }
    }
    return NULL;
}

static void scene_marks(int on) {
    rs64_scene_marks_set(on);
    rs64_scene_marks_latch();
}

static void marked_frame(int marks) {
    gCurrentLevel = LEVEL_HOTH;
    scene_marks(marks);
    rs64_scene_end_next();
    wide_words_in_a_frame(4.0f / 3.0f);
}

TEST(scene_end_is_silent_when_off) {
    gCinematicActive = 1;
    marked_frame(0);
    beginFrameDLChunk();
    check(mark_count(RS64_SCENE_END_MARK) == 0, "scene end: no word with marks off");
    gCinematicActive = 0;
    scene_marks(1);
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_SCENE_END_MARK) == 0, "scene end: a request made with marks off does not linger");
    scene_marks(0);
}

TEST(flight_marks_only_the_camera_asked_for) {
    Gfx *word;

    marked_frame(1);
    beginFrameDLChunk();
    word = scene_end_word();
    check(mark_count(RS64_SCENE_END_MARK) == 1, "scene end: one word in flight");
    check(word != NULL && word->words.w1 == LEVEL_HOTH + 1, "scene end: the word names the level");
    check(word != NULL && (Gfx *)(uintptr_t)gOrderedDrawDl[0].dl <= word && word < (Gfx *)(uintptr_t)gOrderedDrawDl[0].dl + 0x20,
          "scene end: the word is in the first camera's own setup list");
    scene_marks(0);
}

TEST(cutscenes_mark_before_the_late_text) {
    Gfx *word;

    gCinematicActive = 1;
    scene_marks(1);
    wide_words_in_a_frame(4.0f / 3.0f);
    beginFrameDLChunk();
    word = scene_end_word();
    check(mark_count(RS64_SCENE_END_MARK) == 2, "scene end: one word for each cutscene pass");
    check(word != NULL && word[1].words.w0 >> 24 == (u8)G_DL && word[1].words.w1 == (u32)gTextDLs[0] - 8,
          "scene end: the late text follows the word");
    gMenuOverlayActive = 1;
    wide_words_in_a_frame(4.0f / 3.0f);
    beginFrameDLChunk();
    check(mark_count(RS64_SCENE_END_MARK) == 0, "scene end: no word in a menu");
    gCinematicActive = gMenuOverlayActive = 0;
    scene_marks(0);
}
TEST(marks_keep_one_value_for_a_whole_frame) {
    scene_marks(1);
    rs64_scene_marks_set(0);
    check(rs64_scene_marks() == 1, "scene end: a change waits for the next frame");
    rs64_scene_marks_latch();
    check(rs64_scene_marks() == 0, "scene end: the next frame takes it");
}

static void sun(int mode) {
    rs64_sun_set(mode);
    rs64_sun_latch();
}

TEST(the_scene_camera_sends_the_sun) {
    static struct light_object light = { .location = { 0.0f, 1.0f, 0.0f } };

    gLevelTerrain.lights[0] = &light;
    sun(RS64_SUN_OFF);
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_SUN_MARK + 15) == 0, "sun: no words at OFF");
    sun(RS64_SUN_ALL);
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_SUN_MARK) == 1 && mark_count(RS64_SUN_MARK + 14) == 1, "sun: the flight camera sends them all");
    check(mark_count(RS64_SUN_MARK + 15) == 2, "sun: the other camera only says off");
    check(mark_count(RS64_LIGHT_MARK) == 1 && mark_count(RS64_LIGHT_MARK + RS64_LIGHT_WORDS - 1) == 1, "sun: the level's light go with it");
    gLevelTerrain.lights[0] = NULL;
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_SUN_MARK) == 0 && mark_count(RS64_SUN_MARK + 15) == 2, "sun: a level without a light says off");
    check(mark_count(RS64_LIGHT_MARK) == 0, "sun: and sends no light");
    sun(RS64_SUN_OFF);
}

TEST(the_scene_camera_sends_the_lamps) {
    float (*eye)[3] = ((struct CameraSetup *)&gSceneViewSlots[0].cam)->mtx;
    static const float grid[3] = {0, 0, 0};
    static const float white[3] = {255, 255, 255};
    float place[3];
    int i;

    wide_words_in_a_frame(4.0f / 3.0f);
    for (i = 0; i < 3; i++) {
        place[i] = -(eye[i][0] * eye[3][0] + eye[i][1] * eye[3][1] + eye[i][2] * eye[3][2]);
    }
    rs64_lamp_lit(&place, grid, 10, white, place);
    check(mark_count(RS64_LAMP_MARK) == 0, "lamps: no words at OFF");
    rs64_lamps_set(1);
    wide_words_in_a_frame(4.0f / 3.0f);
    checkf(mark_count(RS64_LAMP_MARK) == 1 && mark_count(RS64_LAMP_MARK + RS64_LAMP_WORDS - 1) == 1, "lamps: %d of the first word", mark_count(RS64_LAMP_MARK));
    rs64_lamps_set(0);
    rs64_lamps_clear();
}

TEST(the_scene_camera_sends_the_sky_time) {
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_SKY_MARK) == 0, "sky: no word at N64");
    rs64_sky_set(1);
    rs64_sun_latch();
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_SKY_MARK) == 2, "sky: one word a camera");
    rs64_sky_set(0);
    rs64_sun_latch();
}

static int setup_list_ends_in_bounds(u32 list) {
    const struct DisplayListBuffer *chunk =
        (const struct DisplayListBuffer *)(uintptr_t)(list - (u32)offsetof(struct DisplayListBuffer, displayList));
    const u32 room = sizeof(chunk->displayList) / sizeof(chunk->displayList[0]);
    u32 i = 0;

    while (chunk != NULL && i < room) {
        u32 op = chunk->displayList[i].words.w0 >> 24;
        if (op == (u8)G_ENDDL) {
            return 1;
        }
        i++;
        if (op == (u8)G_LINE3D) {
            chunk = chunk->next;
            i = 0;
        }
    }
    return 0;
}

TEST(the_sun_leaves_room_for_the_rest_of_the_setup) {
    static struct light_object light = { .location = { 0.0f, 1.0f, 0.0f } };

    gLevelTerrain.lights[0] = &light;
    sun(RS64_SUN_ALL);
    wide_words_in_a_frame(16.0f / 9.0f);
    check(setup_list_ends_in_bounds(gOrderedDrawDl[0].dl), "sun: the setup list stays inside its chunks");
    gLevelTerrain.lights[0] = NULL;
    sun(RS64_SUN_OFF);
}

static u32 cast_marks(int mode) {
    static struct DisplayListBuffer mesh;
    u16 last;

    sun(mode);
    wide_words_in_a_frame(4.0f / 3.0f);
    last = gPassOrderedDrawStart[1].orderedEnd;
    gOrderedDrawDl[last].dl = gOrderedDrawDl[last + 1].dl = (u32)(uintptr_t)(mesh.displayList + 1);
    gOrderedDrawDl[last].mtx = gOrderedDrawDl[last + 1].mtx = 0;
    gPassOrderedDrawStart[1].orderedEnd += 2;
    rs64_sun_object(&mesh);
    rs64_sun_drawn(last, last + 2, 0, 0);
    beginFrameDLChunk();
    sun(RS64_SUN_OFF);
    return mark_count(RS64_CAST_MARK);
}

TEST(casters_are_marked_in_the_list) {
    check(cast_marks(RS64_SUN_ALL) == 2, "sun: one word before the casters and one after");
    check(cast_marks(RS64_SUN_OFF) == 0, "sun: no caster words at OFF");
}

static struct object_entry house_object;
static struct meshdef1 house;
static struct meshdef1 house_node;

static void load_house(void) {
    static struct meshdef1_prelude prelude;

    strcpy(house_object.object_name, "b_me1_hi");
    prelude.meshdef0_count = 1;
    prelude.meshdef1_offsets_mostly[0] = &house;
    house_object.offs.hdr.meshdef1_prelude_offsets[0] = &prelude;
    house_node.sourceMesh = &house;
    rs64_buildings_loaded(&house_object, 1);
}

static void house_frame(int on) {
    static struct light_object light = { .location = { 0.0f, 1.0f, 0.0f } };
    static struct DisplayListBuffer faces;
    static struct DepthDrawEntry *entry = gDepthDrawEntries;
    u16 last;

    rs64_buildings_set(on);
    rs64_buildings_latch();
    gLevelTerrain.lights[0] = &light;
    wide_words_in_a_frame(4.0f / 3.0f);
    last = gPassOrderedDrawStart[1].orderedEnd++;
    gOrderedDrawDl[last].dl = (u32)(uintptr_t)(faces.displayList + 1);
    gOrderedDrawDl[last].mtx = 0;
    gOrderedDrawDl[last].node = (uintptr_t)&house_node;
    memset(entry, 0, sizeof(*entry));
    entry->dl = faces.displayList + 1;
    entry->node = (void *)&house_node;
    gRenderPassBuckets[1].meshBuckets[0] = entry;
    beginFrameDLChunk();
    gRenderPassBuckets[1].meshBuckets[0] = NULL;
    gLevelTerrain.lights[0] = NULL;
}

TEST(the_draw_list_keeps_whole_addresses) {
    check(sizeof(gOrderedDrawDl[0].node) == sizeof(void *), "a mesh inside the program needs all of its address");
}

TEST(new_buildings_wrap_their_faces) {
    u32 hides = 0;
    u32 models = 0;
    int i;
    int j;

    load_house();
    house_frame(0);
    check(mark_count(RS64_WHOLE_MARK) == 0 && mark_count(RS64_WHOLE_TINT_MARK) == 0 && mark_count(RS64_LIGHT_MARK) == 0,
          "new buildings: no words at OFF");
    house_frame(1);
    check(mark_count(RS64_WHOLE_MARK) == 4, "new buildings: a word before and after each list");
    check(mark_count(RS64_LIGHT_MARK) == 2 && mark_count(RS64_LIGHT_MARK + RS64_LIGHT_WORDS - 1) == 2, "new buildings: a light for each camera");
    for (i = 0; i < CHUNKS; i++) {
        for (j = 0; j < 0x20; j++) {
            const Gfx *g = &chunks[i].displayList[j];
            if (g->words.w0 == RS64_WHOLE_MARK && g->words.w1 != 0) {
                hides += (g->words.w1 & RS64_WHOLE_HIDE) != 0;
                models += (g->words.w1 & RS64_WHOLE_HIDE) == 0;
            }
        }
    }
    check(models == 1 && hides == 1, "new buildings: drawn with the solid faces, not again with the see-through ones");
    rs64_buildings_forget(&house, sizeof(house));
    house_frame(1);
    check(mark_count(RS64_WHOLE_MARK) == 0 && mark_count(RS64_LIGHT_MARK) == 0, "new buildings: none left after the level is freed");
    rs64_buildings_set(0);
    rs64_buildings_latch();
}

TEST(people_wrap_their_cards_with_a_pose) {
    static struct light_object light = { .location = { 0.0f, 1.0f, 0.0f } };
    static struct DisplayListBuffer faces;
    static struct object_entry object;
    static struct meshdef1_prelude prelude;
    static struct meshdef1 card;
    static struct meshdef0_inner trooper;
    int pass;

    strcpy(object.object_name, "gt_stsht");
    prelude.meshdef0_count = 1;
    prelude.meshdef1_offsets_mostly[0] = &card;
    object.offs.hdr.meshdef1_prelude_offsets[0] = &prelude;
    rs64_people_loaded(&object, 1);
    trooper.meshdef1_pointer = &card;
    trooper.mtx[0][0] = trooper.mtx[1][1] = trooper.mtx[2][2] = 1.0f;
    gLevelTerrain.lights[0] = &light;
    for (pass = 1; pass >= 0; pass--) {
        u32 poses = 0;
        u16 last;
        int i;
        int j;

        rs64_people_set(pass);
        rs64_buildings_latch();
        wide_words_in_a_frame(4.0f / 3.0f);
        last = gPassOrderedDrawStart[1].orderedEnd++;
        gOrderedDrawDl[last].dl = (u32)(uintptr_t)(faces.displayList + 1);
        gOrderedDrawDl[last].mtx = 0;
        gOrderedDrawDl[last].node = (uintptr_t)&card;
        rs64_people_object(&trooper);
        rs64_people_drawn(last, last + 1, 0, 0);
        beginFrameDLChunk();
        for (i = 0; i < CHUNKS; i++) {
            for (j = 0; j < 0x20; j++) {
                const Gfx *g = &chunks[i].displayList[j];

                poses += g->words.w0 == RS64_WHOLE_POSE_MARK && g->words.w1 == 35;
            }
        }
        check(poses == (u32)pass, "people: one pose, halfway through the shot, only when on");
        check(mark_count(RS64_WHOLE_MARK) == (u32)pass * 2, "people: a word before and after the cards");
        check(mark_count(RS64_LIGHT_MARK) == (u32)pass * 2, "people: a light for each camera");
    }
    rs64_people_forget(&card, sizeof(card));
    gLevelTerrain.lights[0] = NULL;
}

TEST(new_ships_get_the_light_of_the_level) {
    static struct light_object light = { .location = { 0.0f, 1.0f, 0.0f }, .rgb_intensity = { 52.0f, 80.0f, 114.0f } };
    static struct object_entry object;
    static struct meshdef1_prelude prelude;
    static struct meshdef1 mesh;

    strcpy(object.object_name, "tie_fighter");
    prelude.meshdef0_count = 1;
    prelude.meshdef1_offsets_mostly[0] = &mesh;
    object.offs.hdr.meshdef1_prelude_offsets[0] = &prelude;
    rs64_ships_loaded(&object, 1);
    gLevelTerrain.lights[0] = &light;
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_LIGHT_MARK) == 0, "new ships: no light at OFF");
    rs64_ships_set(1);
    rs64_buildings_latch();
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_LIGHT_MARK) == 2 && mark_count(RS64_LIGHT_MARK + RS64_LIGHT_WORDS - 1) == 2,
          "new ships: a light for each camera");
    check(setup_list_ends_in_bounds(gOrderedDrawDl[0].dl), "new ships: the setup list stays inside its chunks");
    rs64_ships_forget(&mesh, sizeof(mesh));
    rs64_ships_set(0);
    rs64_buildings_latch();
    gLevelTerrain.lights[0] = NULL;
}

TEST(a_sea_marks_each_camera) {
    static u8 heights[4 * 30];

    gCurrentLevel = LEVEL_CORELLIA;
    rs64_water_reset();
    rs64_water_set(RS64_WATER_REAL, RS64_SHINE_MEDIUM);
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_WATER_MARK) == 0, "water: no word on a level without a sea");
    rs64_water_waves(1, heights, 10, 4.0f, 0.0f, 0.0f, 0.1f);
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_WATER_MARK) == 2, "water: one word a camera");
    rs64_water_set(RS64_WATER_N64, RS64_SHINE_MEDIUM);
    rs64_water_waves(0, heights, 10, 4.0f, 0.0f, 0.0f, 0.1f);
    wide_words_in_a_frame(4.0f / 3.0f);
    check(mark_count(RS64_WATER_MARK) == 0, "water: no word at N64");
    rs64_water_reset();
}

TEST(the_clear_keeps_its_place_at_the_end_of_a_chunk) {
    int at;

    wide_words_in_a_frame(4.0f / 3.0f);
    for (at = 0; at < 0x1C; at++) {
        gDisplayListHead = allocateDisplayListBuffer() + at;
        gColorImageCmdCount = 0;
        emitFrameClearDl(1, 1);
        checkf(gColorImageCmdCount == 1 && gColorImageCmds[0]->words.w0 >> 24 == (u8)G_SETCIMG,
               "clear from command %d: the noted command is %02x", at, (unsigned)(gColorImageCmds[0]->words.w0 >> 24));
    }
}
