#include <stdio.h>
#include <string.h>

#include "PR/ultratypes.h"
#include "../src/assets/medal_info_load.h"

#include "rs64_test.h"

struct medal {
    f32 time;
    u16 enemies;
    u16 accuracy;
    u16 friendlies;
    u16 bonus;
};

TEST(medal_records_swap) {
    static const u8 file[28] = { 0x40, 0x40, 0x00, 0x00, 0x00, 0x1E, 0x00, 0x32, 0x00, 0x05, 0x00, 0x01,
                                 0x3F, 0x80, 0x00, 0x00, 0x01, 0x2C, 0x00, 0x64, 0x00, 0x00, 0x00, 0x02,
                                 0x12, 0x34, 0x56, 0x78 };
    struct medal m[2];
    u8 tail[4];
    memcpy(m, file, 24);
    memcpy(tail, file + 24, 4);
    rs64_medal_info_swap(m, 24);
    check(m[0].time == 3.0f, "the completion time is a big-endian float");
    check(m[0].enemies == 30 && m[0].accuracy == 50 && m[0].friendlies == 5 && m[0].bonus == 1,
          "the four counts are big-endian halfwords");
    check(m[1].time == 1.0f && m[1].enemies == 300 && m[1].accuracy == 100 && m[1].bonus == 2, "every record is swapped");
    rs64_medal_info_swap(tail, 4);
    check(tail[0] == 0x12 && tail[3] == 0x78, "a partial record is left alone");
}
