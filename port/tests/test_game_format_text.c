#include "menu_overlay/format_text_elements.c"

#include <stdio.h>
#include <string.h>

#include "main/scene_slot_types.h"

#include "../src/widescreen.h"

#include "rs64_test.h"

RS64_ZERO_STUB(insertLookupEntry);
RS64_ZERO_STUB(requestViFlagsClear);
RS64_ZERO_STUB(setLookupEntryActive);
RS64_ZERO_STUB(removeLookupTableEntry);
RS64_ZERO_STUB(requestViFlagsSet);

static struct FormatMsgReply reply;
static int reply_ready;

struct game_config gBootConfig;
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
