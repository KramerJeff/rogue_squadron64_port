#include <stddef.h>
#include <string.h>

#include "../app_start.h"
#include "../audio/musyx_frame.h"
#include "../audio/musyx_hw.h"
#include "capture.h"
#include "debug.h"
#include "pacing_log.h"

static void capture_regions(const OSTask *task, RS64CaptureList *list) {
    RS64MusyxBuffers b;
    u32 i;
    rs64_musyx_buffers(&b);
    rs64_capture_add(list, task->t.data_ptr, task->t.data_size * RS64_TASK_BLOCK_SIZE, RS64_CAPTURE_TASK_BLOCKS);
    if (rs64_synth.renderState != NULL) {
        rs64_capture_add(list, rs64_synth.renderState, 0x298, RS64_CAPTURE_U16);
    }
    if (rs64_synth.echo != NULL) {
        rs64_capture_add(list, rs64_synth.echo, sizeof(RS64Echo), RS64_CAPTURE_ECHO);
        rs64_capture_add(list, RS64_PTR(void, rs64_synth.echo->buf), rs64_synth.echo->size * 2, RS64_CAPTURE_S16);
    }
    if (b.ring != NULL) {
        rs64_capture_add(list, b.ring, b.ring_count * RS64_DECODE_BLOCK_BYTES, RS64_CAPTURE_RAW);
    }
    if (b.stream != NULL) {
        rs64_capture_add(list, b.stream, b.stream_count * RS64_STREAM_BLOCK_BYTES, RS64_CAPTURE_RAW);
    }
    if (b.ai[0] != NULL) {
        for (i = 0; i < 16; i++) {
            rs64_capture_add(list, b.ai[i], 0x300, RS64_CAPTURE_RAW);
        }
    }
}

static void audio_started(void) {
    rs64_audio_capture_install(capture_regions);
    rs64_audio_slow_install();
}

#ifndef __ANDROID__
static int option(const char *name, const char *value) {
    if (strcmp(name, "--screen") == 0) {
        return rs64_screen_parse(value) ? 2 : -1;
    }
    if (strcmp(name, "--paint-bars") == 0) {
        rs64_paint_bars();
        return 1;
    }
    return 0;
}
#endif

void rs64_debug_install(void) {
#ifndef __ANDROID__
    rs64_option_hook = option;
#else
    rs64_option_hook = rs64_timing_option;
#endif
    rs64_audio_init_hook = audio_started;
    rs64_draw_survey_from_env();
#ifndef _WIN32
    rs64_pacing_log_from_env();
#endif
}
