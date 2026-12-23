#ifndef RS64_PACING_LOG_H
#define RS64_PACING_LOG_H

#include "pacing_stats.h"

typedef struct {
    unsigned long long frame;
    const void *surface;
} Rs64PacingId;

typedef struct {
    long long (*now)(void);
    long long (*paused)(void);
    void (*periods)(long long *panel_ns, long long *callback_ns);
    int (*on_retrace)(void);
    int (*frame_id)(Rs64PacingId *id);
    int (*display_time)(const Rs64PacingId *id, long long *ns);
    void (*write)(const char *line);
} Rs64PacingSource;

void rs64_pacing_log_start(const Rs64PacingSource *source);
void rs64_pacing_log_event(int event);
void rs64_pacing_log_wait(void);
void rs64_pacing_log_wake(void);
int rs64_pacing_log_drain(void);
void rs64_pacing_log_total(void);
void rs64_pacing_log_install(void (*write)(const char *line));
void rs64_pacing_log_from_env(void);

#endif
