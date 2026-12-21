#include "PR/ultratypes.h"
#include <PR/os_eeprom.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/os/os_internal.h"

#define BYTES 512

static char dir[256];
static char path[512];
static char tmp[520];
static int hook_saw_new;

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static int renamed;
static int dir_synced_after_rename;

static int file_is(const char *p, u8 first, u8 rest) {
    u8 data[BYTES + 1];
    size_t n;
    int i;
    FILE *f = fopen(p, "rb");
    if (f == NULL) {
        return 0;
    }
    n = fread(data, 1, sizeof(data), f);
    fclose(f);
    if (n != BYTES) {
        return 0;
    }
    for (i = 0; i < BYTES; i++) {
        if (data[i] != (i < 8 ? first : rest)) {
            return 0;
        }
    }
    return 1;
}

static void write_old_save(void) {
    u8 data[BYTES];
    FILE *f = fopen(path, "wb");
    memset(data, 0xAA, sizeof(data));
    fwrite(data, 1, sizeof(data), f);
    fclose(f);
}

static int crash_before_rename(const char *from, const char *to) {
    hook_saw_new = strcmp(from, tmp) == 0 && strcmp(to, path) == 0 && file_is(from, 0x55, 0xAA);
    return -1;
}

TEST(test_eeprom_write_is_atomic) {
    u8 block[8];
    u8 back[8];
    write_old_save();
    rs64_eeprom_set_path(path);
    memset(block, 0x55, sizeof(block));
    rs64_eeprom_rename = crash_before_rename;
    check(osEepromLongWrite(NULL, 0, block, 8) == 0, "write reports success");
    check(hook_saw_new, "the new save went to <path>.tmp before the rename");
    check(file_is(path, 0xAA, 0xAA), "the old save is intact after a crash before the rename");
    rs64_eeprom_rename = rename;
    rs64_eeprom_set_path(path);
    osEepromLongRead(NULL, 0, back, 8);
    check(back[0] == 0xAA && back[7] == 0xAA, "the old save reads back after a crash before the rename");
    check(osEepromLongWrite(NULL, 0, block, 8) == 0, "second write reports success");
    check(file_is(path, 0x55, 0xAA), "the new save is in place after the rename");
    check(access(tmp, F_OK) != 0, "no temporary file is left behind");
}

TEST(test_unwritable_temp_keeps_old_save) {
    u8 block[8];
    unlink(tmp);
    write_old_save();
    rs64_eeprom_set_path(path);
    mkdir(tmp, 0700);
    memset(block, 0x55, sizeof(block));
    osEepromLongWrite(NULL, 0, block, 8);
    check(file_is(path, 0xAA, 0xAA), "the old save is intact when the temporary file cannot be written");
    rmdir(tmp);
}

static int rename_and_note(const char *from, const char *to) {
    int r = rename(from, to);
    renamed = r == 0;
    return r;
}

static int fsync_and_note(int fd) {
    struct stat st;
    if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode) && renamed) {
        dir_synced_after_rename = 1;
    }
    return fsync(fd);
}

TEST(test_directory_synced_after_rename) {
    u8 block[8];
    unlink(tmp);
    write_old_save();
    rs64_eeprom_set_path(path);
    memset(block, 0x55, sizeof(block));
    rs64_eeprom_rename = rename_and_note;
    rs64_eeprom_fsync = fsync_and_note;
    osEepromLongWrite(NULL, 0, block, 8);
    rs64_eeprom_rename = rename;
    rs64_eeprom_fsync = fsync;
    check(renamed, "the save was renamed into place");
    check(dir_synced_after_rename, "the save directory is synced after the rename");
}

TEST(test_failed_write_is_reported) {
    u8 block[8];
    char log[600];
    char want[700];
    char got[1024];
    size_t n;
    int saved;
    int fd;
    FILE *f;
    unlink(tmp);
    write_old_save();
    rs64_eeprom_set_path(path);
    mkdir(tmp, 0700);
    snprintf(log, sizeof(log), "%s/stderr.txt", dir);
    fflush(stderr);
    saved = dup(2);
    fd = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    dup2(fd, 2);
    close(fd);
    memset(block, 0x55, sizeof(block));
    check(osEepromLongWrite(NULL, 0, block, 8) == 0, "a failed save still reports success to the game");
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    rmdir(tmp);
    f = fopen(log, "rb");
    n = f != NULL ? fread(got, 1, sizeof(got) - 1, f) : 0;
    if (f != NULL) {
        fclose(f);
    }
    got[n] = '\0';
    unlink(log);
    snprintf(want, sizeof(want), "rs64: could not save %s: Is a directory\n", path);
    check(strstr(got, want) != NULL, "a failed save prints what failed");
}

int main(void) {
    int result;

    snprintf(dir, sizeof(dir), "/tmp/rs64_eeprom_atomic_XXXXXX");
    if (mkdtemp(dir) == NULL) {
        return 1;
    }
    snprintf(path, sizeof(path), "%s/eeprom.bin", dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    result = rs64_test_run();
    unlink(tmp);
    unlink(path);
    rmdir(dir);
    return result;
}
