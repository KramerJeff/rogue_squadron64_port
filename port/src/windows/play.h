#ifndef RS64_WINDOWS_PLAY_H
#define RS64_WINDOWS_PLAY_H

#include <stddef.h>

#define RS64_PLAY_OWN_ARGS 6

enum { RS64_PLAY_READY, RS64_PLAY_RESTART, RS64_PLAY_CLOSED, RS64_PLAY_FAILED };

typedef struct {
    int (*pick)(char *path, size_t size);
    int (*again)(const char *message);
    int (*load)(const char *path, char *err, size_t errlen);
} Rs64PlayUi;

int rs64_play_folders(const char *root);
int rs64_play_rom(const char *root, const Rs64PlayUi *ui);
void rs64_play_forget_rom(const char *root);
char **rs64_play_args(const char *root, int argc, char **argv);

#endif
