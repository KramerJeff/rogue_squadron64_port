#include "main/save_eeprom_pak.c"
#include "game_settings.h"

#include <stdio.h>
#include <stdlib.h>

static u8 eeprom[0x200];

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

RS64_ZERO_STUB(releaseSerialLock);
RS64_ZERO_STUB(waitForSerialIdle);

void *rs_malloc(u32 size, u16 tag) {
    return calloc(1, (size_t)size);
}

void rs_free(void *p) {
    free(p);
}

void rs_memset(void *p, u8 v, u32 n) {
    memset(p, v, (size_t)n);
}

s32 osEepromProbe(OSMesgQueue *mq) {
    return 1;
}

s32 osEepromLongRead(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes) {
    if (address * 8 + nbytes > (int)sizeof(eeprom)) {
        return -1;
    }
    memcpy(buffer, eeprom + address * 8, (size_t)nbytes);
    return 0;
}

s32 osEepromLongWrite(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes) {
    check(0, "the loader must not write the save");
    return -1;
}

static s32 no_repair(s32 code) {
    check(0, "the save header is valid");
    return 0;
}

static FILE *save;

TEST(pause_menu_settings_reach_the_save) {
    static const u8 asset[0x20] = { 'N', 'R', 'S', 'E', 0, 0, 2, 0, 0, 0, 0, 0xB0, 0, 0, 0, 2 };
    struct SaveDataBody body;
    int copy;
    FILE *f = save;

    check(fread(eeprom, 1, sizeof(eeprom), f) == sizeof(eeprom), "save file holds 512 bytes");
    fclose(f);
    check(initSaveData((void *)asset, no_repair) == 1, "initSaveData accepts the save");
    for (copy = 0; copy < 2; copy++) {
        memset(&body, 0, sizeof(body));
        check(readSaveRecord(1, 0, copy, &body, 0xB0) == 0, "record checksums");
        check(body.saveMarker == 0x3A, "save marker");
        check((body.controlOptionFlags & (1 << GAME_SETTINGS_AUTO_ROLL)) == 0, "auto roll turned off in the pause menu");
        check((body.controlOptionFlags & 0x89) == 0x89, "other control options keep their defaults");
        check((body.settingsFlags1 & (1 << GAME_SETTINGS_DISABLE_SUBTITLES)) == 0, "subtitles bit flipped in the pause menu");
        check((body.settingsFlags1 & 1) == 1, "high resolution keeps its default");
    }
}

int main(void) {
    const char *path = getenv("RS64_SAVE");

    if (path == NULL || (save = fopen(path, "rb")) == NULL) {
        fprintf(stderr, "SKIP no save file; mission_roundtrip writes it from the ROM\n");
        return 77;
    }
    return rs64_test_run();
}
