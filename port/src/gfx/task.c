#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "gfx.h"
#include "../os/os_internal.h"
#include "../present.h"
#include "../perf.h"
#include "../widescreen.h"

static int stats = -1;
static unsigned long task_count;
static unsigned long far_sky_draws;
static Rs64GfxFrame frame;

static void print_op_stats(void) {
    u32 op;
    for (op = 0; op < 256; op++) {
        if (rs64_gfx_op_count(op) != 0) {
            fprintf(stderr, "gfx: op 0x%02x count %lu handled %s\n", (unsigned)op, (unsigned long)rs64_gfx_op_count(op),
                    rs64_gfx_op_handled(op) ? "yes" : "no");
        }
    }
    fprintf(stderr, "gfx: widescreen words %lu\n", (unsigned long)rs64_gfx_wide_words());
    fprintf(stderr, "gfx: far sky draws %lu\n", far_sky_draws);
}

void rs64_gfx_run_task(OSTask *task) {
    u32 list = (u32)(uintptr_t)task->t.data_ptr;
    if (stats < 0) {
        const char *env = getenv("RS64_GFX_STATS");
        stats = env != NULL && env[0] == '1';
        if (stats) {
            atexit(print_op_stats);
        }
    }
    task_count++;
    rs64_gfx_task_begin();
    rs64_gfx_frame_reset(&frame);
    frame.boot_logos = (u8)rs64_boot_logos_showing();
    rs64_perf_begin(RS64_PERF_INTERPRET);
    rs64_gfx_interpret(list, &frame);
    rs64_perf_end(RS64_PERF_INTERPRET);
    {
        OSViMode mode;
        u32 features;
        frame.vi.valid = 0;
        if (rs64_vi_mode(&mode, &features)) {
            rs64_vi_place(&mode, frame.width, &frame.vi);
        }
    }
    if (stats) {
        u32 i;
        for (i = 0; i < frame.draw_count; i++) {
            far_sky_draws += (unsigned long)rs64_gfx_at_far_plane(&frame.draws[i]);
        }
        fprintf(stderr, "gfx: task %lu list 0x%08x commands %lu unknown %lu errors %lu\n", task_count, (unsigned)list,
                (unsigned long)frame.commands, (unsigned long)frame.unknown, (unsigned long)frame.errors);
    }
    rs64_present_submit(&frame);
}
