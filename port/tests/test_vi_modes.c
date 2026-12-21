#include "PR/ultratypes.h"
#include <PR/os_vi.h>
#include <PR/rcp.h>
#include <stdio.h>

#include "../src/os/os_internal.h"

#include "rs64_test.h"

TEST(every_entry_has_its_own_type) {
    int i;
    int ok = 1;
    for (i = 0; i < OS_VI_FPAL_LPN1; i++) {
        ok &= osViModeTable[i].type == i;
    }
    check(ok, "every_entry_has_its_own_type");
}

TEST(ntsc_lpn1) {
    const OSViMode *m = &osViModeTable[OS_VI_NTSC_LPN1];
    check(m->comRegs.width == 320, "ntsc_lpn1: width 320");
    check(m->comRegs.xScale == 0x200, "ntsc_lpn1: xScale 0.5");
    check(m->comRegs.ctrl == (VI_CTRL_TYPE_16 | VI_CTRL_GAMMA_DITHER_ON | VI_CTRL_GAMMA_ON | VI_CTRL_ANTIALIAS_MODE_2 |
                              VI_CTRL_PIXEL_ADV_3),
          "ntsc_lpn1: ctrl");
    check(m->fldRegs[0].origin == 640 && m->fldRegs[1].origin == 640, "ntsc_lpn1: origin 640");
    check(m->fldRegs[0].yScale == 0x400 && m->fldRegs[1].yScale == 0x400, "ntsc_lpn1: yScale 1.0");
    check(m->fldRegs[0].vStart == ((37u << 16) | 511) && m->fldRegs[1].vStart == ((37u << 16) | 511),
          "ntsc_lpn1: vStart 37..511");
}

TEST(ntsc_lpf1) {
    const OSViMode *m = &osViModeTable[OS_VI_NTSC_LPF1];
    check(m->fldRegs[0].yScale == 0x01000400 && m->fldRegs[1].yScale == 0x03000400, "ntsc_lpf1: yScale offsets");
    check(m->fldRegs[0].vStart == ((35u << 16) | 509), "ntsc_lpf1: field 0 vStart 35..509");
}

TEST(ntsc_hpn1) {
    const OSViMode *m = &osViModeTable[OS_VI_NTSC_HPN1];
    check(m->comRegs.width == 1280, "ntsc_hpn1: width 1280");
    check(m->comRegs.xScale == 0x400, "ntsc_hpn1: xScale 1.0");
    check((m->comRegs.ctrl & VI_CTRL_SERRATE_ON) != 0, "ntsc_hpn1: interlaced");
    check(m->fldRegs[0].origin == 1280 && m->fldRegs[1].origin == 2560, "ntsc_hpn1: origins 1280 and 2560");
    check(m->fldRegs[0].vStart == ((35u << 16) | 509) && m->fldRegs[1].vStart == ((37u << 16) | 511),
          "ntsc_hpn1: vStart 35..509 and 37..511");
}

TEST(ntsc_han1) {
    const OSViMode *m = &osViModeTable[OS_VI_NTSC_HAN1];
    check(m->comRegs.width == 1280 && m->fldRegs[0].vStart == ((35u << 16) | 509), "ntsc_han1: like hpn1");
}

TEST(set_mode_keeps_a_copy) {
    OSViMode m = osViModeTable[OS_VI_NTSC_HPN1];
    OSViMode got;
    u32 features = 0;
    check(rs64_vi_mode(&got, &features) == 0, "set_mode_keeps_a_copy: no mode before osViSetMode");
    osViSetMode(&m);
    m.fldRegs[0].vStart = 0;
    check(rs64_vi_mode(&got, &features) == 1, "set_mode_keeps_a_copy: a mode after osViSetMode");
    check(got.fldRegs[0].vStart == ((35u << 16) | 509), "set_mode_keeps_a_copy: the copy is taken at the call");
    osViSetSpecialFeatures(OS_VI_DITHER_FILTER_ON);
    osViSetSpecialFeatures(OS_VI_GAMMA_OFF);
    rs64_vi_mode(&got, &features);
    check((features & OS_VI_DITHER_FILTER_ON) != 0 && (features & OS_VI_GAMMA_OFF) != 0,
          "set_mode_keeps_a_copy: special features recorded");
    osViSetSpecialFeatures(OS_VI_GAMMA_ON);
    rs64_vi_mode(&got, &features);
    check((features & OS_VI_GAMMA_ON) != 0 && (features & OS_VI_GAMMA_OFF) == 0,
          "set_mode_keeps_a_copy: gamma on replaces gamma off");
    osViSetMode(&m);
    rs64_vi_mode(&got, &features);
    check(features == 0, "set_mode_keeps_a_copy: a new mode clears the features");
}
