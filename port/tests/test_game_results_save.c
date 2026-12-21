#include "main/save_eeprom_pak.c"
#include "medals.h"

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

static u8 level_medal(struct account_data *acct, int level) {
    return (acct->packedMedals[level >> 2] >> ((level & 3) * 2)) & 3;
}

static FILE *save;

TEST(results_screen_reaches_the_save) {
    static const u8 asset[0x20] = { 'N', 'R', 'S', 'E', 0, 0, 2, 0, 0, 0, 0, 0xB0, 0, 0, 0, 2 };
    struct SaveDataBody body;
    struct account_data *acct;
    int copy;
    FILE *f = save;

    check(fread(eeprom, 1, sizeof(eeprom), f) == sizeof(eeprom), "save file holds 512 bytes");
    fclose(f);
    check(initSaveData((void *)asset, no_repair) == 1, "initSaveData accepts the save");
    for (copy = 0; copy < 2; copy++) {
        memset(&body, 0, sizeof(body));
        check(readSaveRecord(1, 0, copy, &body, 0xB0) == 0, "record checksums");
        check(body.saveMarker == 0x3A, "save marker");
        check(body.lastAccountIndex < 3, "last account index");
        acct = &body.accounts[body.lastAccountIndex < 3 ? body.lastAccountIndex : 0];
        check(acct->maxUnlockedLevel >= 1, "level 1 unlocked");
        check(level_medal(acct, 0) == MEDAL_NONE, "level 0 medal: none, as the results screen says after 20 s with one kill");
        check(level_medal(acct, 1) == MEDAL_NONE, "no medal for level 1");
        check(acct->playerRank == 0, "rank stays trainee");
    }
}

int main(void) {
    const char *path = getenv("RS64_SAVE");

    if (path == NULL || (save = fopen(path, "rb")) == NULL) {
        fprintf(stderr, "SKIP no save file; mission_results writes it from the ROM\n");
        return 77;
    }
    return rs64_test_run();
}
