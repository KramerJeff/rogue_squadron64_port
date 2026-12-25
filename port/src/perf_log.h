#ifndef RS64_PERF_LOG_H
#define RS64_PERF_LOG_H

#include "perf_scene.h"

extern void (*rs64_perf_log_scene)(Rs64PerfScene *out);
extern int (*rs64_perf_log_battery)(int *milliamps, int *millivolts, int *plugged);

void rs64_perf_log_set_dir(const char *dir);
void rs64_perf_log_default_dir(const char *save_dir);
void rs64_perf_log_set_limit(long bytes);
void rs64_perf_log_frame(long long now_ns, long long frame_ns);

#endif
