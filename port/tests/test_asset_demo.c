#include <stdio.h>
#include <string.h>

#include "PR/ultratypes.h"
#include "demo.h"
#include "../src/assets/demo_load.h"

#include "rs64_test.h"

TEST(demo_records_swap) {
    static const u8 file[16] = { 0x3D, 0x08, 0x88, 0x89, 0x80, 0x01, 0xFE, 0x05,
                                 0x3D, 0x4C, 0xCC, 0xCC, 0x00, 0x20, 0x12, 0x80 };
    struct demoInput in[2];
    memcpy(in, file, sizeof(file));
    rs64_demo_swap(in, 2);
    check(in[0].timestep > 0.0333f && in[0].timestep < 0.0334f, "demo timestep is a big-endian float");
    check(in[0].button == 0x8001, "demo buttons are a big-endian halfword");
    check(in[0].stick_x == -2 && in[0].stick_y == 5, "demo stick bytes stay as they are");
    check(in[1].timestep > 0.0499f && in[1].timestep < 0.0501f && in[1].button == 0x0020, "every demo record is swapped");
    check(in[1].stick_x == 0x12 && in[1].stick_y == -128, "second demo record sticks");
}
