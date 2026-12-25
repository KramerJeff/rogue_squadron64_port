#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "os_internal.h"
#include <PR/os_eeprom.h>

#define EEPROM_BYTES 512

static u8 store[EEPROM_BYTES];
static char save_path[1024];
int (*rs64_eeprom_rename)(const char *from, const char *to) = rename;
int (*rs64_eeprom_fsync)(int fd) = fsync;

void rs64_eeprom_set_path(const char *path) {
    FILE *f;
    snprintf(save_path, sizeof(save_path), "%s", path);
    f = fopen(save_path, "rb");
    if (f != NULL) {
        if (fread(store, 1, EEPROM_BYTES, f) != EEPROM_BYTES) {
            memset(store, 0, EEPROM_BYTES);
        }
        fclose(f);
    }
}

s32 osEepromProbe(OSMesgQueue *mq) {
    return EEPROM_TYPE_4K;
}

static int in_range(u8 address, int nbytes) {
    return nbytes >= 0 && (int)address * 8 + nbytes <= EEPROM_BYTES;
}

s32 osEepromLongRead(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes) {
    if (!in_range(address, nbytes)) {
        return -1;
    }
    memcpy(buffer, store + address * 8, (size_t)nbytes);
    return 0;
}

static void report(int err) {
    fprintf(stderr, "rs64: could not save %s: %s\n", save_path, strerror(err));
}

static void sync_dir(void) {
#ifndef _WIN32
    char dir[sizeof(save_path)];
    char *slash;
    int fd;
    snprintf(dir, sizeof(dir), "%s", save_path);
    slash = strrchr(dir, '/');
    if (slash == NULL) {
        snprintf(dir, sizeof(dir), ".");
    } else if (slash == dir) {
        slash[1] = '\0';
    } else {
        *slash = '\0';
    }
    fd = open(dir, O_RDONLY | O_DIRECTORY);
    if (fd < 0 || rs64_eeprom_fsync(fd) != 0) {
        report(errno);
    }
    if (fd >= 0) {
        close(fd);
    }
#endif
}

static void save(void) {
    char tmp[sizeof(save_path) + 4];
    FILE *f;
    int err = 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", save_path);
    f = fopen(tmp, "wb");
    if (f == NULL) {
        report(errno);
        return;
    }
    errno = 0;
    if (fwrite(store, 1, EEPROM_BYTES, f) != EEPROM_BYTES || fflush(f) != 0 || rs64_eeprom_fsync(fileno(f)) != 0) {
        err = errno != 0 ? errno : EIO;
    }
    if (fclose(f) != 0 && err == 0) {
        err = errno;
    }
    errno = 0;
    if (err == 0 && rs64_eeprom_rename(tmp, save_path) != 0) {
        err = errno != 0 ? errno : EIO;
    }
    if (err != 0) {
        report(err);
        unlink(tmp);
        return;
    }
    sync_dir();
}

s32 osEepromLongWrite(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes) {
    if (!in_range(address, nbytes)) {
        return -1;
    }
    memcpy(store + address * 8, buffer, (size_t)nbytes);
    if (save_path[0] != '\0') {
        rs64_os_host_wait(1);
        save();
        rs64_os_host_wait(0);
    }
    return 0;
}
