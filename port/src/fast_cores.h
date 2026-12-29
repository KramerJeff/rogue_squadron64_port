#ifndef RS64_FAST_CORES_H
#define RS64_FAST_CORES_H

int rs64_fast_cores_start(const char *cpu_dir, int (*wanted)(void), int (*apply)(int tid, unsigned cores));
unsigned rs64_fast_cores_pick(const long *khz, int count);
void rs64_fast_cores_join(void);
void rs64_fast_cores_frame(long long now_ns);

#endif
