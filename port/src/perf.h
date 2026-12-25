#ifndef RS64_PERF_H
#define RS64_PERF_H

#include <stddef.h>

enum Rs64PerfStage {
    RS64_PERF_GAME,
    RS64_PERF_INTERPRET,
    RS64_PERF_TEXTURE,
    RS64_PERF_GL_SUBMIT,
    RS64_PERF_AUDIO,
    RS64_PERF_BOTTOM,
    RS64_PERF_PRESENT_WAIT,
    RS64_PERF_SWAP,
    RS64_PERF_STAGES
};

enum Rs64PerfCounter {
    RS64_PERF_DRAWS,
    RS64_PERF_VERTICES,
    RS64_PERF_TEX_DECODES,
    RS64_PERF_TEX_UPLOADS,
    RS64_PERF_TMEM_HASHES,
    RS64_PERF_GL_CALLS,
    RS64_PERF_PROGRAM_CHANGES,
    RS64_PERF_THREAD_SWITCHES,
    RS64_PERF_TILE_DISCARDS,
    RS64_PERF_SHADER_LINKS,
    RS64_PERF_BOTTOM_REBUILDS,
    RS64_PERF_COUNTERS
};

struct Rs64PerfFrame {
    unsigned long long frame;
    long long stage_ns[RS64_PERF_STAGES];
    unsigned long long counter[RS64_PERF_COUNTERS];
    long long gpu_ns;
    int gpu_valid;
    unsigned long long gpu_samples;
    int core[RS64_PERF_STAGES];
};

struct Rs64PerfSum {
    unsigned long long frames;
    long long stage_ns[RS64_PERF_STAGES];
    unsigned long long counter[RS64_PERF_COUNTERS];
    long long gpu_ns;
    unsigned long long gpu_samples;
};

extern int rs64_perf_on;

void rs64_perf_begin(enum Rs64PerfStage s);
void rs64_perf_end(enum Rs64PerfStage s);
void rs64_perf_count(enum Rs64PerfCounter c, unsigned n);
void rs64_perf_gpu(long long ns);
void rs64_perf_frame_end(void);
const struct Rs64PerfFrame *rs64_perf_last(void);

int rs64_perf_enabled(void);
void rs64_perf_enable(int on);
void rs64_perf_log_stages(int on);
void rs64_perf_set_clock(long long (*clock)(void));
unsigned long rs64_perf_lock_count(void);
void rs64_perf_format(char *out, size_t size, const char *tag, const struct Rs64PerfSum *sum);
const char *rs64_perf_stage_name(enum Rs64PerfStage s);
const char *rs64_perf_counter_name(enum Rs64PerfCounter c);

#define RS64_GL(fn) ((rs64_perf_on ? rs64_perf_count(RS64_PERF_GL_CALLS, 1) : (void)0), fn)

#endif
