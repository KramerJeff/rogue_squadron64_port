#ifndef RS64_SCREEN_BOOT_H
#define RS64_SCREEN_BOOT_H

typedef struct Rs64Screen {
    int cutscene;
    int screen;
    int level;
    int type;
} Rs64Screen;

const Rs64Screen *rs64_screen_boot(void);
float rs64_screen_step(float dt);
void rs64_screen_end(void);
int rs64_wipe_direction(int picked);
extern const Rs64Screen *(*rs64_screen_boot_hook)(void);
extern float (*rs64_screen_step_hook)(float dt);
extern int (*rs64_wipe_direction_hook)(int picked);

#endif
