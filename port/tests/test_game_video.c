#include "main/video_scheduler.c"

#include <stdio.h>
#include <stdint.h>

struct FrameRenderState gFrameRenderState;
u8 gVideoFlags[12];

#include "rs64_test.h"

RS64_ZERO_STUB(discardFramebufferHeap);
RS64_ZERO_STUB(getViModeType);
RS64_ZERO_STUB(osCreateMesgQueue);
RS64_ZERO_STUB(osRecvMesg);
RS64_ZERO_STUB(osSendMesg);
RS64_ZERO_STUB(osViSetSpecialFeatures);
RS64_ZERO_STUB(osViSwapBuffer);
RS64_ZERO_STUB(osWritebackDCache);
RS64_ZERO_STUB(osYieldThread);
RS64_ZERO_STUB(rs_memset);

static OSViMode *set_mode;
static u16 fb_a[512 * 448];
static u16 fb_b[512 * 448];

void osViSetMode(OSViMode *mode) {
    set_mode = mode;
}

static void init(s16 width, s16 height, u16 top, u16 bottom, u8 interlace, u8 shared) {
    u32 fbs[3];
    fbs[0] = (u32)(uintptr_t)fb_a;
    fbs[1] = (u32)(uintptr_t)fb_b;
    fbs[2] = 0;
    set_mode = NULL;
    initVideoSubsystem(width, height, top, bottom, 16, 1, 1, 0, 0, interlace, shared, 0, 0, fbs, 1, 1);
}

TEST(title_mode) {
    int i;
    init(512, 448, 16, 16, 1, 1);
    check(set_mode == &gViModes[0], "title: antialiased mode 0 set");
    for (i = 0; i < 4; i++) {
        check(gViModes[i].fldRegs[0].vStart == ((51u << 16) | 493), "title: field 0 vStart 51..493");
        check(gViModes[i].fldRegs[1].vStart == ((53u << 16) | 495), "title: field 1 vStart 53..495");
        check(gViModes[i].comRegs.width == 1024, "title: VI width 1024");
        check((gViModes[i].fldRegs[0].yScale & 0xFFF) == 0x400, "title: yScale 1.0");
        check(gViModes[i].fldRegs[0].origin == 1024 && gViModes[i].fldRegs[1].origin == 2048, "title: origins");
    }
}

TEST(mission_mode) {
    int i;
    init(320, 224, 8, 8, 0, 0);
    check(set_mode == &gViModes[0], "mission: antialiased mode 0 set");
    for (i = 0; i < 4; i++) {
        check(gViModes[i].fldRegs[0].vStart == ((53u << 16) | 495), "mission: field 0 vStart 53..495");
        check(gViModes[i].fldRegs[1].vStart == ((53u << 16) | 495), "mission: field 1 vStart 53..495");
        check(gViModes[i].comRegs.width == 320, "mission: VI width 320");
        check(gViModes[i].fldRegs[0].yScale == 0x400, "mission: yScale 1.0");
        check(gViModes[i].fldRegs[0].origin == 640, "mission: origin one row down");
    }
}

TEST(hi_res_mission_mode) {
    int i;
    init(512, 448, 8, 8, 1, 0);
    for (i = 0; i < 4; i++) {
        check(gViModes[i].fldRegs[0].vStart == ((43u << 16) | 501), "hi-res mission: field 0 vStart 43..501");
        check(gViModes[i].fldRegs[1].vStart == ((45u << 16) | 503), "hi-res mission: field 1 vStart 45..503");
        check(gViModes[i].comRegs.width == 512, "hi-res mission: VI width 512");
        check(gViModes[i].fldRegs[0].origin == 1024, "hi-res mission: origin one row down");
    }
}

TEST(blanking_keeps_the_first_line) {
    init(512, 448, 16, 16, 1, 1);
    swapBufferWithViMode();
    check(set_mode == &gCurrentViMode.mode, "swap: the copy is set");
    check(gCurrentViMode.mode.fldRegs[0].vStart == ((51u << 16) | 51), "swap: field 0 blanked at line 51");
    check(gCurrentViMode.mode.fldRegs[1].vStart == ((53u << 16) | 53), "swap: field 1 blanked at line 53");
    init(320, 224, 8, 8, 0, 0);
    selectAndApplyViMode();
    check(gCurrentViMode.mode.fldRegs[0].vStart == ((53u << 16) | 53), "select: field 0 blanked at line 53");
    check(gCurrentViMode.mode.fldRegs[1].vStart == ((53u << 16) | 53), "select: field 1 blanked at line 53");
}
