#ifndef RS64_PAD_SAVE_H
#define RS64_PAD_SAVE_H

#include "PR/ultratypes.h"
#pragma push_macro("errno")
#undef errno
#include <PR/os_cont.h>
#pragma pop_macro("errno")
#include <stdio.h>

struct Rs64PadSave {
    FILE *out;
    OSContPad pad;
    int ticks;
};

void rs64_pad_save_begin(struct Rs64PadSave *s);
void rs64_pad_save_add(struct Rs64PadSave *s, const OSContPad *pad, int ticks);
void rs64_pad_save_end(struct Rs64PadSave *s);

#endif
