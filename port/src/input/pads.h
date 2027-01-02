#ifndef RS64_PADS_H
#define RS64_PADS_H

typedef struct Rs64PadId {
    char name[128];
    int vendor;
    int product;
} Rs64PadId;

int rs64_input_pick_port0(const int *is_builtin, int count);
int rs64_input_is_builtin(const Rs64PadId *pad, const Rs64PadId *internal, int count);
int rs64_input_is_own_pad(const char *name, int external);
int rs64_input_rumble(int on);
extern int (*rs64_input_internal_pads)(Rs64PadId *out, int max);

#endif
