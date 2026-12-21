#include "main/save_eeprom_pak.c"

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

TEST(menu_account_reaches_the_save) {
    static const u8 asset[0x20] = { 'N', 'R', 'S', 'E', 0, 0, 2, 0, 0, 0, 0, 0xB0, 0, 0, 0, 2 };
    struct SaveDataBody body;
    FILE *f = save;

    check(fread(eeprom, 1, sizeof(eeprom), f) == sizeof(eeprom), "save file holds 512 bytes");
    fclose(f);
    check(initSaveData((void *)asset, no_repair) == 1, "initSaveData accepts the save");
    memset(&body, 0, sizeof(body));
    check(readSaveRecord(1, 0, 0, &body, 0xB0) == 0, "record 0 checksums");
    check((body.activeAccountsMask & 1) != 0, "account 0 active");
    check(memcmp(body.accounts[0].name, "AAA", 4) == 0, "account 0 named AAA");
    check(body.saveMarker == 0x3A, "save marker");
    memset(&body, 0, sizeof(body));
    check(readSaveRecord(1, 0, 1, &body, 0xB0) == 0, "record 1 checksums");
    check(memcmp(body.accounts[0].name, "AAA", 4) == 0, "copy 1 named AAA");
}

int main(void) {
    const char *path = getenv("RS64_SAVE");

    if (path == NULL || (save = fopen(path, "rb")) == NULL) {
        fprintf(stderr, "SKIP no save file; menus_bridge writes it from the ROM\n");
        return 77;
    }
    return rs64_test_run();
}
