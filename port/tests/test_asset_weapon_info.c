#include <stdio.h>
#include <string.h>

#include "PR/ultratypes.h"
#include "../src/assets/weapon_info_load.h"

#include "rs64_test.h"

TEST(weapon_table_swaps) {
    static const u8 file[18] = { 0x00, 0x0A, 0x00, 0x0A, 0x00, 0x0A, 0x00, 0x14,
                                 0x01, 0xF4, 0x00, 0xC8, 0x00, 0x32, 0x00, 0x64, 0x12, 0x34 };
    u16 info[9];
    memcpy(info, file, sizeof(file));
    rs64_weapon_info_swap(info, 16);
    check(info[0] == 10, "the enemy blaster damage is a big-endian halfword");
    check(info[3] == 20, "each difficulty column is swapped");
    check(info[4] == 500 && info[5] == 200 && info[6] == 50 && info[7] == 100, "every halfword of the table is swapped");
    check(info[8] == 0x3412, "nothing past the size is touched");
}
