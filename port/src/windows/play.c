#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../os/os_internal.h"
#include "play.h"

#define ROM_NAME "rogue_squadron.z64"
#define PATH_SIZE 1024

static int path_in(char *out, const char *root, const char *name) {
    return snprintf(out, PATH_SIZE, "%s/%s", root, name) < PATH_SIZE ? 0 : -1;
}

static int make_folder(const char *path) {
    return mkdir(path, 0700) == 0 || errno == EEXIST ? 0 : -1;
}

int rs64_play_folders(const char *root) {
    char save[PATH_SIZE];
    char logs[PATH_SIZE];
    if (path_in(save, root, "save") != 0 || path_in(logs, root, "logs") != 0) {
        return -1;
    }
    return make_folder(root) == 0 && make_folder(save) == 0 && make_folder(logs) == 0 ? 0 : -1;
}

void rs64_play_forget_rom(const char *root) {
    char path[PATH_SIZE];
    if (path_in(path, root, ROM_NAME) == 0) {
        remove(path);
    }
}

static int keep_rom(const char *root) {
    char path[PATH_SIZE];
    char part[PATH_SIZE];
    size_t len;
    const u8 *data = rs64_rom_data(&len);
    FILE *f;
    int ok;
    if (path_in(path, root, ROM_NAME) != 0 || path_in(part, root, ROM_NAME ".part") != 0) {
        return -1;
    }
    f = fopen(part, "wb");
    if (f == NULL) {
        return -1;
    }
    ok = fwrite(data, 1, len, f) == len && fflush(f) == 0 && fsync(fileno(f)) == 0;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(part, path) != 0) {
        remove(part);
        return -1;
    }
    return 0;
}

int rs64_play_rom(const char *root, const Rs64PlayUi *ui) {
    char path[PATH_SIZE];
    char err[256];
    char message[512];
    struct stat st;
    if (path_in(path, root, ROM_NAME) != 0) {
        return RS64_PLAY_FAILED;
    }
    if (stat(path, &st) == 0) {
        return RS64_PLAY_READY;
    }
    while (ui->pick(path, sizeof(path))) {
        if (ui->load(path, err, sizeof(err)) == 0) {
            return keep_rom(root) == 0 ? RS64_PLAY_RESTART : RS64_PLAY_FAILED;
        }
        snprintf(message, sizeof(message), "That file can't be used: %s.\n\nPick Star Wars: Rogue Squadron (USA 1.0) as a .z64 file.", err);
        if (!ui->again(message)) {
            break;
        }
    }
    return RS64_PLAY_CLOSED;
}

char **rs64_play_args(const char *root, int argc, char **argv) {
    static char rom[PATH_SIZE];
    static char save[PATH_SIZE];
    static char logs[PATH_SIZE];
    char *own[RS64_PLAY_OWN_ARGS] = {"--rom", rom, "--save-dir", save, "--log-dir", logs};
    char **out = calloc((size_t)argc + RS64_PLAY_OWN_ARGS + 1, sizeof(*out));
    if (out == NULL || path_in(rom, root, ROM_NAME) != 0 || path_in(save, root, "save") != 0 ||
        path_in(logs, root, "logs") != 0) {
        free(out);
        return NULL;
    }
    out[0] = argv[0];
    memcpy(out + 1, own, sizeof(own));
    memcpy(out + 1 + RS64_PLAY_OWN_ARGS, argv + 1, (size_t)(argc - 1) * sizeof(*out));
    return out;
}
