#include "menu_overlay/menu_screens.c"

#include <setjmp.h>
#include <stdio.h>

#include "npc_common.h"
#include "rs64_test.h"
RS64_ZERO_STUB(HobbiesControllerSettings);
RS64_ZERO_STUB(JansonsControllerSettings);
RS64_ZERO_STUB(LukesControllerSettings);
RS64_ZERO_STUB(WedgesControllerSettings);
RS64_ZERO_STUB(allocAllInitialNpcSlots);
RS64_ZERO_STUB(allocAndInitParticlePool);
RS64_ZERO_STUB(allocAnimationPhasePool);
RS64_ZERO_STUB(allocNpcContextArrays);
RS64_ZERO_STUB(allocateSlotTable);
RS64_ZERO_STUB(buildTranslationMat34);
RS64_ZERO_STUB(clearAccountRecordAndMarkInactive);
RS64_ZERO_STUB(copyPolledControllerPads);
RS64_ZERO_STUB(extractFrameFromMat34);
RS64_ZERO_STUB(findLoadedSongFile);
RS64_ZERO_STUB(frameStartReset);
RS64_ZERO_STUB(gFrameCounter);
RS64_ZERO_STUB(gGameSettings);
RS64_ZERO_STUB(gMainLoopWorkerId);
RS64_ZERO_STUB(gMissionState);
RS64_ZERO_STUB(initBackdropDecodeWorker);
RS64_ZERO_STUB(initMeshObjectTables);
RS64_ZERO_STUB(initNpcSlotList);
RS64_ZERO_STUB(initRenderStateArrays);
RS64_ZERO_STUB(initSpeechSubsystem);
RS64_ZERO_STUB(initWaterSprayEffectAndSfx);
RS64_ZERO_STUB(insertFontTextElements);
RS64_ZERO_STUB(insertLookupEntry);
RS64_ZERO_STUB(isViModeTypePal);
RS64_ZERO_STUB(loadBackdropTextureContext);
RS64_ZERO_STUB(loadFont);
RS64_ZERO_STUB(loadNamedTextureDescriptor);
RS64_ZERO_STUB(loadSongFileById);
RS64_ZERO_STUB(load_full_header_image);
RS64_ZERO_STUB(load_hmt_and_hob);
RS64_ZERO_STUB(pushSndGroup);
RS64_ZERO_STUB(rebuildActiveDisplayObjectList);
RS64_ZERO_STUB(registerServiceWorker);
RS64_ZERO_STUB(resetMeshFrameStamp);
RS64_ZERO_STUB(rs_memset);
RS64_ZERO_STUB(scaleFontTextAboutCenter);
RS64_ZERO_STUB(selectRenderPresetByIndex);
RS64_ZERO_STUB(selectSecondaryPresetByIndex);
RS64_ZERO_STUB(setClearColorEnabled);
RS64_ZERO_STUB(setClearDepth);
RS64_ZERO_STUB(setClearEnabled);
RS64_ZERO_STUB(setEchoConfigIfSynthActive);
RS64_ZERO_STUB(setFontText);
RS64_ZERO_STUB(setFontTextAlpha);
RS64_ZERO_STUB(setFontTextColor);
RS64_ZERO_STUB(setLookupEntryActive);
RS64_ZERO_STUB(setLookupEntryPriority);
RS64_ZERO_STUB(setMat34Identity);
RS64_ZERO_STUB(setNewAndPreviousButtonsPressed);
RS64_ZERO_STUB(setTextLayout);
RS64_ZERO_STUB(setTextureContextPos);
RS64_ZERO_STUB(sndFXStart);
RS64_ZERO_STUB(sndSeqGetValid);
RS64_ZERO_STUB(sndSeqPlay);
RS64_ZERO_STUB(sndVolume);
RS64_ZERO_STUB(startServiceWorker);
RS64_ZERO_STUB(strMenuController);
RS64_ZERO_STUB(strMenuControllerHob);
RS64_ZERO_STUB(strMenuHelmet);
RS64_ZERO_STUB(strMenuHelmetHob);
RS64_ZERO_STUB(strMenuLayer0);
RS64_ZERO_STUB(strMenuLayerFmt);
RS64_ZERO_STUB(strMenuMedalSh);
RS64_ZERO_STUB(strMenuRegisteredGlyph);
RS64_ZERO_STUB(strMenuTrademarkGlyph);
RS64_ZERO_STUB(strMenuTyComplete);
RS64_ZERO_STUB(strMenuTyFailed);
RS64_ZERO_STUB(strMenuTyOver);
RS64_ZERO_STUB(waitForPrevFrameDone);
RS64_ZERO_STUB(zmemcpy);



void *calloc(unsigned long count, unsigned long size);

static jmp_buf frameDone;
static void *scenes[2];
static int passes;
static struct ui_element sprite;
static struct ui_element_mk2 text;
static u32 sizes[32];
static void *blocks[32];
static int allocs;
static u32 buttons;
static char creditsText[] = "#m:0~";

char *gCreditsTextPtr = creditsText;

void *rs_malloc(u32 size, u16 flags) {
    void *block = calloc(1, size + 0x100);

    if (allocs < 32) {
        sizes[allocs] = size;
        blocks[allocs] = block;
    }
    allocs++;
    return block;
}

struct ui_element *getTextureContextUiElement(struct TextureContext *ctx) {
    return &sprite;
}

struct ui_element_mk2 *getFontTextElement(u16 font, u16 id) {
    return &text;
}

char *getGameOrFrontText(s32 id) {
    return "text";
}

char *rs_strcpy(char *dst, char *src) {
    return __builtin_strcpy(dst, src);
}

f32 advanceFrameAndGetDeltaTime(void) {
    return 0.0f;
}

f32 quadraticEaseInOut(f32 t) {
    return t;
}

u32 getControllerNewButtonsPressed(u8 port) {
    return buttons;
}

s32 setupCameraMatrices(struct CameraSetup *cam) {
    scenes[passes++] = ((struct MenuCameraSetup *)cam)->scene;
    if (passes == 2) {
        longjmp(frameDone, 1);
    }
    return 1;
}

TEST(second_pass_draws_the_glow_scene) {
    if (setjmp(frameDone) == 0) {
        runConcertHallScreen(0);
    }
    check(((unsigned long)&gConcertHallGlowNode >> 32) != 0, "the glow node lies above 4 GiB, as in the app");
    check(scenes[0] == NULL, "the first pass draws the backdrop with no scene");
    check(scenes[1] == &gConcertHallGlowNode, "the second pass gets the glow node's whole address back");
}

TEST(credits_state_reads_the_text_from_its_start) {
    struct CreditsState *credits;

    allocs = 0;
    credits = (void *)allocCreditsState();
    check(((unsigned long)gCreditsTextPtr >> 32) != 0, "the credits text lies above 4 GiB, as in the app");
    check(credits->cursor == (u8 *)gCreditsTextPtr, "the cursor starts at the credits text");
    check(credits->textStart == (u8 *)gCreditsTextPtr, "the restart point is the credits text");
    check(sizes[0] == sizeof(struct CreditsState), "the state is allocated at its native size");
}

TEST(credits_line_buffers_land_where_the_scroller_reads_them) {
    static struct CreditsState credits;
    int i;

    allocs = 0;
    allocCreditsLineBuffers((void *)&credits);
    for (i = 0; i < 14; i++) {
        checkf(credits.lineBuffers[i] != NULL && credits.lineBuffers[i] == blocks[i], "line buffer %d", i);
    }
    check(credits.leftColumn != NULL && credits.leftColumn == blocks[14], "left column");
    check(credits.rightColumn != NULL && credits.rightColumn == blocks[15], "right column");
    check(credits.scrollY == 0.0f && credits.scrollSpeed == 18.5f, "scroll position and speed");
}

TEST(erased_slot_has_no_account_and_a_blank_name) {
    static u8 account[0x100];
    static struct MenuView view;
    struct MenuSaveSlot *slot = &gMenuSaveSlots[1];

    gSelectedSaveSlot = 1;
    slot->account = (void *)account;
    __builtin_memcpy(slot->name, "ABC", 4);
    gEraseConfirmStep = 2;
    gEraseConfirmCount = 1;
    view.cursor = 3;
    buttons = 0x8000;
    check(runEraseAccountConfirm(0, 0, 0.0f, &view, 1.0f, 0) == 9, "the second confirmation erases the account");
    check((void *)slot->account == NULL, "the slot has no account after the erase");
    check(slot->name[0] == '-' && slot->name[1] == '-' && slot->name[2] == '-' && slot->name[3] == 0,
          "the slot's name is blank after the erase");
}

TEST(pending_title_is_set_only_when_no_title_fades) {
    static struct MenuView view;
    char *title = "title";

    setPendingMenuTitle(&view, title);
    check(view.pendingTitle == title, "the title waits in pendingTitle");
    check(view.entry[2] == 0 && view.entry[4] == 0 && view.entry[5] == 0, "the menu entries stay as they were");
    view.pendingTitle = NULL;
    view.titleFade = 0.5f;
    setPendingMenuTitle(&view, title);
    check(view.pendingTitle == NULL, "a title that is still fading keeps the new one out");
}

TEST(row_reset_clears_the_count_and_the_active_rows) {
    static struct MenuView view;

    view.count = 5;
    view.activeRows = 0x1F;
    __builtin_memset(view.scale, 0xFF, sizeof(view.scale));
    resetMenuElementInputState(&view);
    check(view.count == 0, "no rows are left");
    check(view.activeRows == 0, "no row is active");
    check(((u8 *)view.scale)[0x95 - __builtin_offsetof(struct MenuView, scale)] == 0xFF &&
              ((u8 *)view.scale)[0x98 - __builtin_offsetof(struct MenuView, scale)] == 0xFF,
          "the row scales stay as they were");
}

TEST(backdrop_craft_has_room_for_its_glow_node) {
    allocs = 0;
    initMenuBackdropAndPickRandom();
    check(sizes[0] >= __builtin_offsetof(struct BackdropCraftState, glow) + sizeof(struct GlowNode),
          "the glow node fits in the allocated block");
}

TEST(concert_hall_song_name_is_written_to_a_buffer) {
    struct MenuView *view;

    gConcertHallDisplayIndex = 1;
    view = setupMenuData(11, 0, 0);
    check(__builtin_strcmp(view->text[1], concertHallSongs[1].name) == 0, "the middle row shows the song's name");
    __builtin_memset(view->text[1], 'A', 29);
    check(view->text[1][28] == 'A', "the row's text can be written over by the next song");
}

static int enhancements_row(const struct MenuView *view) {
    int i;
    for (i = 0; i < view->count; i++) {
        if (view->kind[i] == 0x1E && __builtin_strcmp(view->text[i], "ENHANCEMENTS") == 0 && (view->activeRows >> i & 1)) {
            return i;
        }
    }
    return -1;
}

TEST(options_has_a_row_for_the_drawer) {
    gGameSettings.cheatCodeFlags[0] = 0;
    check(enhancements_row(setupMenuData(2, 0, 0)) == 3, "the fourth row of Options");
    check(enhancements_row(setupMenuData(3, 0, 0)) == -1, "not in Game settings");
    gGameSettings.cheatCodeFlags[0] = 0x180000;
    check(enhancements_row(setupMenuData(2, 0, 0)) == -1, "a cheat fills Options up");
    check(enhancements_row(setupMenuData(3, 0, 0)) >= 0, "so it moves to Game settings");
    gGameSettings.cheatCodeFlags[0] = 0;
}
