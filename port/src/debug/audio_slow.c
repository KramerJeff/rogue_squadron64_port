#include <stdlib.h>
#include <unistd.h>

#include "PR/ultratypes.h"
#include <PR/sptask.h>

#include "debug.h"

extern void (*rs64_audio_task_hook)(OSTask *task);

static void (*run_task)(OSTask *task);
static int slow_ms;

static void slow_hook(OSTask *task) {
    usleep((useconds_t)slow_ms * 1000);
    if (run_task != NULL) {
        run_task(task);
    }
}

void rs64_audio_slow_install(void) {
    const char *slow = getenv("RS64_AUDIO_SLOW");

    slow_ms = slow == NULL ? 0 : atoi(slow);
    if (slow_ms <= 0 || rs64_audio_task_hook == slow_hook) {
        return;
    }
    run_task = rs64_audio_task_hook;
    rs64_audio_task_hook = slow_hook;
}
