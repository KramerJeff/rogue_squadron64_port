#ifndef RS64_AUDIO_CAPTURE_H
#define RS64_AUDIO_CAPTURE_H

#include "PR/ultratypes.h"
#include <PR/sptask.h>

#define RS64_CAPTURE_MAX_REGIONS 64

enum {
    RS64_CAPTURE_RAW,
    RS64_CAPTURE_U16,
    RS64_CAPTURE_S16,
    RS64_CAPTURE_TASK_BLOCKS,
    RS64_CAPTURE_ECHO
};

typedef struct RS64AudioCaptureHeader {
    char magic[8];
    u32 type;
    u32 flags;
    u32 ucodeBoot;
    u32 ucodeBootSize;
    u32 ucode;
    u32 ucodeSize;
    u32 ucodeData;
    u32 ucodeDataSize;
    u32 dramStack;
    u32 dramStackSize;
    u32 outputBuff;
    u32 outputBuffSize;
    u32 dataPtr;
    u32 dataSize;
    u32 yieldDataPtr;
    u32 yieldDataSize;
    u32 regionCount;
} RS64AudioCaptureHeader;

typedef struct RS64CaptureRegion {
    const void *data;
    u32 size;
    u32 kind;
} RS64CaptureRegion;

typedef struct RS64CaptureList {
    RS64CaptureRegion regions[RS64_CAPTURE_MAX_REGIONS];
    u32 count;
} RS64CaptureList;

typedef void (*RS64CaptureLister)(const OSTask *task, RS64CaptureList *list);

void rs64_capture_add(RS64CaptureList *list, const void *data, u32 size, u32 kind);
int rs64_capture_write(const char *path, const OSTask *task, const RS64CaptureList *list);
void rs64_audio_capture_install(RS64CaptureLister lister);
void rs64_audio_capture_flush(void);

#endif
