#include "cinematic_overlay/cutscene_player.c"

#include <stdio.h>
#include <string.h>

#include "../src/widescreen.h"

#include "rs64_test.h"

RS64_ZERO_STUB(insertLookupEntry);
RS64_ZERO_STUB(setLookupEntryActive);
RS64_ZERO_STUB(removeLookupTableEntry);
RS64_ZERO_STUB(requestViFlagsClear);
RS64_ZERO_STUB(requestViFlagsSet);
RS64_ZERO_STUB(registerHmtTextureInTable);
RS64_ZERO_STUB(rs_free);

struct game_config gBootConfig;

void *rs_malloc(u32 size, u16 flags) {
    static u8 pool[0x1000] __attribute__((aligned(16)));
    static u32 used;
    u8 *p = &pool[used];

    (void)flags;
    used += (size + 15) & ~15u;
    return used <= sizeof(pool) ? p : NULL;
}

void rs_memset(void *p, u8 value, u32 size) {
    memset(p, value, size);
}

TEST(cutscene_fade_spans_a_wide_display) {
    struct CinematicViewport view;
    struct ui_element_mk2 *elem;

    memset(&view, 0, sizeof(view));
    view.width = 320;
    view.height = 170;
    startCutsceneFadeOut(NULL, &view, 16.0f);
    elem = (struct ui_element_mk2 *)gCutsceneFadeOverlay->elem;
    check(elem->width_scale == 320.0f / 64.0f && elem->xpos == -160.0f, "the fade keeps its N64 width and x");
    check(rs64_widescreen_stretched(elem), "the fade is a full-width element");
    removeCutsceneFadeOut(NULL, NULL);
    check(!rs64_widescreen_stretched(elem), "the end of the fade lets its element go");
}
