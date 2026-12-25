#include "menu_overlay/format_text_elements.c"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "main/scene_slot_types.h"

#include "../src/widescreen.h"

#include "rs64_test.h"

RS64_ZERO_STUB(insertLookupEntry);
RS64_ZERO_STUB(requestViFlagsClear);
RS64_ZERO_STUB(setLookupEntryActive);
RS64_ZERO_STUB(removeLookupTableEntry);
RS64_ZERO_STUB(requestViFlagsSet);
RS64_ZERO_STUB(jfifReadTile);
RS64_ZERO_STUB(freeJfifDecodeState);
RS64_ZERO_STUB(yieldThreadRet1);

static struct FormatMsgReply reply;
static int reply_ready;

struct game_config gBootConfig;
char strTileIndexFmt[] = "%d";
OSId gMainLoopWorkerId;

OSMesg tryRecvServiceMessage(OSId id) {
    if (!reply_ready) {
        return NULL;
    }
    reply_ready = 0;
    return &reply;
}

TEST(reply_gives_the_low_byte_of_the_token) {
    u8 token = 0;
    memset(&reply, 0xEE, sizeof(reply));
    reply.token = 0x12345607;
    reply_ready = 1;
    check(pollBackdropDecodeReply(&token) == 1, "reply_gives_the_low_byte_of_the_token: got a reply");
    check(token == 0x07, "reply_gives_the_low_byte_of_the_token: token");
    check(pollBackdropDecodeReply(&token) == 0, "reply_gives_the_low_byte_of_the_token: no second reply");
}

TEST(fade_covers_the_camera_viewport) {
    static struct ui_element sprite;
    static struct TextureContext ctx;
    struct SceneViewCamera cam;

    memset(&cam, 0, sizeof(cam));
    cam.scene = (void *)0x1111111111111111ull;
    cam.lights = (void *)0x2222222222222222ull;
    cam.lateList = (void *)0x3333333333333333ull;
    cam.earlyList = (void *)0x4444444444444444ull;
    cam.width = 320;
    cam.height = 240;
    ctx.uiElement = &sprite;
    gScreenFadeSprite = &ctx;
    gScreenFadeActive = NULL;
    startScreenFade(NULL, &cam, 16.0f);
    check(sprite.width_scale == 320.0f / 64.0f, "fade_covers_the_camera_viewport: width");
    check(sprite.height_scale == 240.0f / 16.0f, "fade_covers_the_camera_viewport: height");
    check(sprite.xpos == -160.0f && sprite.ypos == -120.0f, "fade_covers_the_camera_viewport: corner");
    check(rs64_widescreen_stretched(&sprite), "fade_covers_the_camera_viewport: spans a wide display");
    endScreenFade(NULL, &cam);
    check(!rs64_widescreen_stretched(&sprite), "fade_covers_the_camera_viewport: the end lets the sprite go");
}

#define TILES 6

static struct {
    char name[0x40];
    unsigned index;
    unsigned short tile_width, tile_height, width, height;
} pending, seen[TILES];
static int seen_count;
static u16 jfif_size[2] = {128, 96};
static struct FormatMsgReq request;
static jmp_buf worker_exit;
static int worker_messages;
static int worker_requests = 1;
static struct FormatMsgReply *sent[2];
static int sent_count;

s32 sendServiceMessage(OSId from, OSId to, struct ServiceMessage *msg, s32 block) {
    if (sent_count < 2) {
        sent[sent_count] = (struct FormatMsgReply *)msg;
    }
    sent_count++;
    return 1;
}

void rs64_gfx_set_pending_backdrop_tile(const char *name, unsigned int index, unsigned short tile_width,
                                        unsigned short tile_height, unsigned short width, unsigned short height) {
    snprintf(pending.name, sizeof(pending.name), "%s", name);
    pending.index = index;
    pending.tile_width = tile_width;
    pending.tile_height = tile_height;
    pending.width = width;
    pending.height = height;
}

void rs64_gfx_set_pending_asset_key(const char *key) {
    if (key == NULL) {
        memset(&pending, 0, sizeof(pending));
    }
}

u16 registerHmtTextureInTable(struct material_entry *mat, struct texture_entry *tex, u8 initParams) {
    if (seen_count < TILES) {
        seen[seen_count] = pending;
    }
    return (u16)seen_count++;
}

u16 reloadMaterialSlot(u16 slot, struct material_entry *mat, struct texture_entry *tex, u8 initParams) {
    registerHmtTextureInTable(mat, tex, initParams);
    return slot;
}

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size + 64);
}

void rs_free(void *p) {
}

void rs_memset(void *p, u8 value, u32 size) {
    memset(p, value, size);
}

char *rs_strcpy(char *to, char *from) {
    return strcpy(to, from);
}

struct JfifState *loadJfifAsset(char *path, void *params, u8 *err, OSId worker) {
    return (struct JfifState *)jfif_size;
}

unsigned short rs64_jfif_width(void *state) {
    return ((u16 *)state)[0];
}

unsigned short rs64_jfif_height(void *state) {
    return ((u16 *)state)[1];
}

OSMesg recvServiceMessage(OSId id) {
    if (worker_messages++ == worker_requests) {
        longjmp(worker_exit, 1);
    }
    request.token = worker_messages;
    return &request;
}

static void check_tiles(const char *what, const char *name) {
    unsigned i;
    checkf(seen_count == TILES, "%s: %d tiles", what, seen_count);
    for (i = 0; i < TILES; i++) {
        checkf(strcmp(seen[i].name, name) == 0 && seen[i].index == i, "%s: tile %u is named %s %u", what, i,
               seen[i].name, seen[i].index);
        checkf(seen[i].tile_width == 64 && seen[i].tile_height == 32 && seen[i].width == 128 && seen[i].height == 96,
               "%s: tile %u has the sizes", what, i);
    }
}

TEST(backdrop_tiles_are_named_before_they_load) {
    struct TextureContext *ctx;

    seen_count = 0;
    ctx = loadBackdropTextureContext("title", 2, 64, 32, 0, 0);
    check_tiles("on the calling thread", "title");
    check(pending.name[0] == '\0', "on the calling thread: no name is left for the next texture");
    seen_count = 0;
    worker_messages = 0;
    request.ctx = ctx;
    strcpy(request.name, "back3");
    if (setjmp(worker_exit) == 0) {
        OSId id = 0;
        runBackdropDecodeWorker(&id);
    }
    check_tiles("on the worker", "back3");
    check(pending.name[0] == '\0', "on the worker: no name is left for the next texture");
}

TEST(replies_not_yet_read_keep_their_tokens) {
    struct TextureContext *ctx = loadBackdropTextureContext("title", 2, 64, 32, 0, 0);

    worker_messages = 0;
    worker_requests = 2;
    sent_count = 0;
    request.ctx = ctx;
    if (setjmp(worker_exit) == 0) {
        OSId id = 0;
        runBackdropDecodeWorker(&id);
    }
    worker_requests = 1;
    check(sent_count == 2, "replies_not_yet_read_keep_their_tokens: two replies");
    check(sent[0]->token == 1 && sent[1]->token == 2, "replies_not_yet_read_keep_their_tokens: tokens");
}
