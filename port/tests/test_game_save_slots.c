#include "menu_overlay/menu_screens.c"

#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "rs64_test.h"

static char requested[3][0x20];
static int requests;
static struct account_data *high_account;
static struct ui_element dummy_element;
static struct ui_element_mk2 dummy_text;

char *rs_strcpy(char *d, char *s) {
    return strcpy(d, s);
}

s32 rs_strcmp(char *a, char *b) {
    return strcmp(a, b);
}

u8 requestBackdropDecode(struct TextureContext *ctx, char *name) {
    if (requests < 3) {
        strncpy(requested[requests], name, sizeof(requested[0]) - 1);
    }
    requests++;
    return (u8)(0x40 + requests);
}

static u8 reply_token;

s32 pollBackdropDecodeReply(u8 *token) {
    *token = reply_token;
    return 1;
}

struct ui_element *getTextureContextUiElement(struct TextureContext *ctx) {
    return &dummy_element;
}

void setLookupEntryActive(struct UiLookupTable *t, void *e, u8 on) {
}

s32 getActiveAccountsBitmask(void) {
    return 1;
}

s32 getLastSelectedAccount(void) {
    return 0;
}

struct account_data *getAccountDataPtr(u8 i) {
    return high_account;
}

static struct account_data *last_parsed;
static char label_text[] = "RANK";

void parseAccountDataBytes(struct account_data *a, u8 *medals) {
    last_parsed = a;
    memset(medals, 0, 0x13);
}

char *getGameOrFrontText(s32 textId) {
    return label_text;
}

struct ui_element *setFontText(u16 fontId, char *text, u16 slot, s16 x, s16 y) {
    return &dummy_element;
}

void setLookupEntryPriority(struct UiLookupTable *t, struct ui_element_mk2 *e, u8 p) {
}

struct ui_element_mk2 *getFontTextElement(u16 font, u16 slot) {
    return &dummy_text;
}

void setFontTextColor(u16 font, u16 slot, struct rgba *c) {
}

f32 scaleFontTextAboutCenter(u16 fontId, u16 slot, f32 scale) {
    return 0.0f;
}

void setFontTextAlpha(u16 fontId, u16 slot, u8 alpha) {
}

void copyTextureContextTiles(struct TextureContext *a, struct TextureContext *b, u16 n) {
}

void buildScaleMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    memset(m, 0, sizeof(Mat4x3));
    m[0][0] = x;
    m[1][1] = y;
    m[2][2] = z;
}

void rotateMat34X(Mat4x3 m, f32 a) {
}

void rotateMat34Y(Mat4x3 m, f32 a) {
}

void rotateMat34Z(Mat4x3 m, f32 a) {
}

void translateMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    m[3][0] += x;
    m[3][1] += y;
    m[3][2] += z;
}

f32 floatModulo(f32 a, f32 b) {
    return 0.0f;
}

f32 quadraticEaseInOut(f32 t) {
    return t;
}

TEST(high_score_medal_counts_unpack) {
    struct EliteRogueData d;
    d.medals.as_short = (3 << 10) | (2 << 5) | 1;
    check(d.medals.as_bit_field.golds == 3, "golds are bits 10-14");
    check(d.medals.as_bit_field.silvers == 2, "silvers are bits 5-9");
    check(d.medals.as_bit_field.bronzes == 1, "bronzes are bits 0-4");
}

TEST(slot_images_are_requested_by_name) {
    int i;
    memset(gMenuSaveSlots, 0, sizeof(gMenuSaveSlots));
    for (i = 0; i < 3; i++) {
        gMenuSaveSlots[i].imageState = 3;
    }
    requests = 0;
    gSelectedSaveSlot = 0;
    queueSaveSlotImage(0, "empty");
    queueSaveSlotImage(1, "level0");
    queueSaveSlotImage(2, "level3");
    updateSaveSlotImages(0, NULL, 0.1f);
    check(requests == 3, "slot_images_are_requested_by_name: three requests");
    check(strcmp(requested[0], "empty") == 0, "slot_images_are_requested_by_name: slot 0");
    check(strcmp(requested[1], "level0") == 0, "slot_images_are_requested_by_name: slot 1");
    check(strcmp(requested[2], "level3") == 0, "slot_images_are_requested_by_name: slot 2");
}

TEST(slot_reply_marks_the_empty_image) {
    reply_token = gMenuSaveSlots[0].imageRequest;
    gMenuSaveSlots[0].isEmpty = 0;
    updateSaveSlotImages(0, NULL, 0.1f);
    check(gMenuSaveSlots[0].imageReady == 1, "slot_reply_marks_the_empty_image: ready");
    check(gMenuSaveSlots[0].isEmpty == 1, "slot_reply_marks_the_empty_image: empty");
    reply_token = gMenuSaveSlots[1].imageRequest;
    gMenuSaveSlots[1].isEmpty = 1;
    updateSaveSlotImages(0, NULL, 0.1f);
    check(gMenuSaveSlots[1].imageReady == 1, "slot_reply_marks_the_empty_image: level0 ready");
    check(gMenuSaveSlots[1].isEmpty == 0, "slot_reply_marks_the_empty_image: level0 not empty");
}

TEST(account_above_4gb_is_read) {
    void *page = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    check(page != MAP_FAILED && (uintptr_t)page > 0xFFFFFFFFu, "account_above_4gb_is_read: high page");
    if (page == MAP_FAILED) {
        return;
    }
    high_account = page;
    memcpy(high_account->name, "AAA", 4);
    high_account->playerRank = 5;
    high_account->maxUnlockedLevel = 2;
    memset(gMenuSaveSlots, 0, sizeof(gMenuSaveSlots));
    requests = 0;
    readAccountForSelectionScreen();
    check((void *)gMenuSaveSlots[0].account == (void *)high_account, "account_above_4gb_is_read: pointer kept");
    check(strcmp(gMenuSaveSlots[0].name, "AAA") == 0, "account_above_4gb_is_read: name");
    check(gMenuSaveSlots[0].rank == 5, "account_above_4gb_is_read: rank");
    check(strcmp(gMenuSaveSlots[0].pendingImage, "level2") == 0, "account_above_4gb_is_read: image");
    check(gMenuSaveSlots[1].account == 0 && strcmp(gMenuSaveSlots[1].pendingImage, "empty") == 0, "account_above_4gb_is_read: empty slot");
}

TEST(account_label_reads_a_high_account) {
    struct MenuView view;
    void *page = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    check(page != MAP_FAILED && (uintptr_t)page > 0xFFFFFFFFu, "account_label_reads_a_high_account: high page");
    if (page == MAP_FAILED) {
        return;
    }
    memset(&view, 0, sizeof(view));
    memset(gMenuSaveSlots, 0, sizeof(gMenuSaveSlots));
    gSaveCarouselIndex = 0;
    gMenuSaveSlots[0].account = (intptr_t)page;
    last_parsed = NULL;
    cycleAccountLabelText(&view);
    check((void *)last_parsed == page, "account_label_reads_a_high_account: pointer kept");
}

TEST(slot_logo_matrix_goes_in_the_node) {
    static struct MeshInstance inst;
    struct meshdef1 *mesh = (struct meshdef1 *)&inst.meshdef1[0];
    int i;

    memset(&inst, 0, sizeof(inst));
    inst.meshdef0[0].meshdef1_pointer = mesh;
    memset(gMenuSaveSlots, 0, sizeof(gMenuSaveSlots));
    for (i = 0; i < 3; i++) {
        gRogueLogoModels[i] = (struct MenuModelObject *)&inst;
    }
    gMenuSaveSlots[0].isEmpty = 1;
    gMenuSaveSlots[0].scale = 1.0f;
    gMenuSaveSlots[0].imageFade = 1.0f;
    gMenuSaveSlots[0].alpha = 1.0f;
    gSaveSlotLogoRenderList = NULL;
    drawSaveSlotLogos(NULL, 1.0f);
    check(gSaveSlotLogoRenderList == (struct MenuRenderLink *)&inst.meshdef0[0], "slot_logo_matrix_goes_in_the_node: linked");
    check(inst.meshdef0[0].meshdef1_pointer == mesh, "slot_logo_matrix_goes_in_the_node: mesh pointer kept");
    check(inst.meshdef0[0].parent == NULL && inst.meshdef0[0].firstChild == NULL, "slot_logo_matrix_goes_in_the_node: tree pointers kept");
    check(inst.meshdef0[0].mtx[0][0] == 0.4f && inst.meshdef0[0].mtx[3][2] == 15.0f, "slot_logo_matrix_goes_in_the_node: matrix");
}

TEST(elite_rogues_reset_hands_back_the_state) {
    gEliteRoguesState.state = 3;
    gEliteRoguesState.start = 5;
    gEliteRoguesState.timer = 7;
    check(resetEliteRoguesState() == &gEliteRoguesState, "resetEliteRoguesState returns the state, as v0 holds it on the N64");
    check(gEliteRoguesState.state == 0 && gEliteRoguesState.start == 0 && gEliteRoguesState.timer == 0,
          "resetEliteRoguesState clears the state");
}
