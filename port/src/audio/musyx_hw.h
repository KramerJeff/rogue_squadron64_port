#ifndef RS64_MUSYX_HW_H
#define RS64_MUSYX_HW_H

#include "PR/ultratypes.h"

typedef struct RS64MusyxBuffers {
    u8 *ring;
    u32 ring_count;
    u8 *stream;
    u32 stream_count;
    u8 *const *ai;
} RS64MusyxBuffers;

extern void (*rs64_audio_init_hook)(void);

void rs64_musyx_buffers(RS64MusyxBuffers *out);

#endif
