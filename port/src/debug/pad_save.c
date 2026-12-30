#include "../input/script.h"
#include "pad_save.h"

#define NAMES 64

static void flush(struct Rs64PadSave *s) {
    char names[NAMES];

    if (s->ticks == 0) {
        return;
    }
    rs64_script_buttons(s->pad.button, names, sizeof(names));
    fprintf(s->out, "pad %s %d %d %d\n", names, s->pad.stick_x, s->pad.stick_y, s->ticks);
    fflush(s->out);
    s->ticks = 0;
}

void rs64_pad_save_begin(struct Rs64PadSave *s) {
    s->ticks = 0;
    fputs("wait mission_start\n", s->out);
    fflush(s->out);
}

void rs64_pad_save_add(struct Rs64PadSave *s, const OSContPad *pad, int ticks) {
    if (s->ticks != 0 && (pad->button != s->pad.button || pad->stick_x != s->pad.stick_x || pad->stick_y != s->pad.stick_y)) {
        flush(s);
    }
    s->pad = *pad;
    s->ticks += ticks;
}

void rs64_pad_save_end(struct Rs64PadSave *s) {
    flush(s);
}
