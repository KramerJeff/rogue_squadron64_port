#include "trace.h"
#include "cuts_load.h"

#define FIXED 0x25AC
#define ENTRIES 0x13D8
#define ENTRY_SIZE 0x4C
#define ENTRY_NAME 0x1C
#define KEY_COUNT 0x25A8

int rs64_cuts_swap(u8 *file, u32 size) {
    u32 keys, i;

    if (size < FIXED) {
        fprintf(stderr, "asset: cuts file too short (0x%X)\n", size);
        return -1;
    }
    keys = be32(file + KEY_COUNT);
    if (keys > (size - FIXED) / 12) {
        fprintf(stderr, "asset: cuts key count %u out of range\n", keys);
        return -1;
    }
    be_swap32(file + 0x40, 2);
    be_swap16(file + 0x48, 4);
    be_swap32(file + 0x50, (ENTRIES - 0x50) / 4);
    for (i = 0; i < 60; i++) {
        be_swap32(file + ENTRIES + i * ENTRY_SIZE + ENTRY_NAME, (ENTRY_SIZE - ENTRY_NAME) / 4);
    }
    be_swap32(file + KEY_COUNT, 1 + keys * 3);
    asset_trace("cuts %.64s frames %u keys %u\n", (char *)file, *(u32 *)(file + 0x44), keys);
    return 0;
}
