#ifndef RS64_APP_START_H
#define RS64_APP_START_H

#include <stdint.h>

#define RS64_APP_MEMORY_MESSAGE "Couldn't set up the game's memory; open the app again"
#define RS64_APP_WINDOW_MESSAGE "Couldn't open the game's screen; open the app again"
#define RS64_EXIT_RELAUNCH 3

typedef struct {
    void (*relaunch)(void);
    void (*fatal)(const char *message);
    void (*rom_rejected)(const char *message);
} Rs64AppHooks;

extern int (*rs64_option_hook)(const char *name, const char *value);
int rs64_main(int argc, char **argv);
void rs64_app_hooks_set(const Rs64AppHooks *hooks);
const Rs64AppHooks *rs64_app_hooks(void);
int rs64_app_place(const Rs64AppHooks *app, uintptr_t first, uintptr_t last);
int rs64_app_rom_failed(const Rs64AppHooks *app, const char *message);
int rs64_app_window_failed(const Rs64AppHooks *app, int have_window);
int rs64_app_run_beside(int (*body)(int argc, char **argv), int argc, char **argv, void (*pump)(void));

#endif
